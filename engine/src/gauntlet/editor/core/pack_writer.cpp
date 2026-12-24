#include "gauntlet/editor/core/pack_writer.hpp"
#include "gauntlet/editor/core/texture_cook.hpp"
#include "gauntlet/editor/core/mesh_cook.hpp"
#include "gauntlet/editor/core/anim_cook.hpp"

#include <zstd.h>

#include <algorithm>
#include <cctype>
#include <cinttypes>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>

namespace fs = std::filesystem;

namespace
{
	struct Blob
	{
		Pack::Codec codec = Pack::Codec::RAW;
		List<char> stored;
		u64 rawSize = 0;
		u64 hash = 0;
		bool cached = false;
		bool cooked = false;	// changed by its cooker (this run)
		u64 sourceSize = 0;
		String error;
	};

	bool ReadAll(const fs::path& path, List<char>& out)
	{
		std::ifstream in(path, std::ios::binary | std::ios::ate);
		if (!in)
			return false;
		const auto size = in.tellg();
		in.seekg(0);
		out.resize(static_cast<size_t>(size));
		return out.empty() || static_cast<bool>(in.read(out.data(), size));
	}

	bool WriteAll(const fs::path& path, const char* data, size_t size)
	{
		std::error_code ec;
		const fs::path temp = path.string() + ".tmp";
		{
			std::ofstream out(temp, std::ios::binary | std::ios::trunc);
			if (!out || (size && !out.write(data, static_cast<std::streamsize>(size))))
				return false;
		}
		fs::rename(temp, path, ec);
		if (ec)
			fs::remove(temp, ec);
		return !ec;
	}

	// Data zstd can't shrink: stored as is without trying.
	bool AlreadyCompressed(const String& relative)
	{
		String ext = fs::path(relative).extension().string();
		for (auto& c : ext)
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		return ext == ".ogg" || ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".zip" || ext == ".gpak";
	}

	String Extension(const String& relative)
	{
		String ext = fs::path(relative).extension().string();
		for (auto& c : ext)
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		return ext;
	}

	// The cook step: textures to their GPU format (texture_cook.hpp), meshes packed and
	// reordered (mesh_cook.hpp); everything else as it is.
	bool Cook(const String& relative, const PackWriteOptions& options, List<char>& data, String& error)
	{
		const String ext = Extension(relative);
		if (ext == ".texture")
			return TextureCook::CookFile(data, options.textures, error);
		if (ext == ".mesh")
			return MeshCook::CookFile(data, options.meshes, error);
		if (ext == ".animation")
			return AnimCook::CookFile(data, options.animations, error);
		return true;
	}

	// The settings that change what a file cooks to, for its cache key.
	String CookSettings(const String& relative, const PackWriteOptions& options)
	{
		const String ext = Extension(relative);
		if (ext == ".texture")
			return options.textures.Key();
		if (ext == ".mesh")
			return options.meshes ? "mesh1" : "mesh-off";
		if (ext == ".animation")
			return options.animations ? "anim1" : "anim-off";
		return String();
	}

	// A cache entry is named by the source's hash, the cook settings that apply to it, the zstd
	// level and the cooker's version. It holds the cooked blob's hash, raw size and codec, then
	// the stored bytes, or none when the blob is the source as it is (zstd didn't help, nothing
	// was cooked).
	constexpr size_t CACHE_HEADER = 8 + 8 + 1 + 1;

	String CacheName(u64 sourceHash, u64 settingsHash, int level)
	{
		char name[96];
		std::snprintf(name, sizeof(name), "%016" PRIx64 "-%08" PRIx64 "-z%d-v%u.blob", sourceHash, settingsHash & 0xFFFFFFFFu, level, PackWriter::COOK_VERSION);
		return name;
	}

	void MakeBlob(const PackInput& input, const PackWriteOptions& options, Blob& blob)
	{
		List<char> raw;
		if (input.source.empty())
			raw = input.data;
		else if (!ReadAll(fs::u8path(input.source), raw))
		{
			blob.error = "can't read " + input.source;
			return;
		}
		blob.sourceSize = raw.size();

		if (raw.empty() || AlreadyCompressed(input.relative))
		{
			blob.rawSize = raw.size();
			blob.hash = Pack::Hash(raw.data(), raw.size());
			blob.stored = std::move(raw);
			return;
		}

		// Inline data (the secrets) never goes in the cache.
		const bool useCache = !options.cacheDir.empty() && !input.source.empty();
		const String settings = CookSettings(input.relative, options);
		const fs::path cachePath = useCache
			? fs::u8path(options.cacheDir) / CacheName(Pack::Hash(raw.data(), raw.size()), Pack::Hash(settings.data(), settings.size()), options.level)
			: fs::path();
		if (useCache)
		{
			List<char> entry;
			if (ReadAll(cachePath, entry) && entry.size() >= CACHE_HEADER)
			{
				blob.hash = Pack::GetU64(entry.data());
				blob.rawSize = Pack::GetU64(entry.data() + 8);
				blob.codec = static_cast<Pack::Codec>(static_cast<u8>(entry[16]));
				const bool asSource = entry[17] != 0;
				if (asSource)
					blob.stored = std::move(raw);
				else
					blob.stored.assign(entry.begin() + CACHE_HEADER, entry.end());
				blob.cached = true;
				if (!asSource || blob.stored.size() == blob.rawSize)
					return;
				blob = Blob();	// the entry doesn't match the file: cook it again
				blob.sourceSize = raw.size();
			}
		}

		const SizeType sourceSize = raw.size();
		const u64 sourceHash = Pack::Hash(raw.data(), raw.size());
		String error;
		if (!Cook(input.relative, options, raw, error))
		{
			blob.error = input.relative + ": " + error;
			return;
		}
		blob.rawSize = raw.size();
		blob.hash = Pack::Hash(raw.data(), raw.size());
		const bool cooked = raw.size() != sourceSize || blob.hash != sourceHash;
		if (cooked)
			blob.cooked = true;

		List<char> frame(ZSTD_compressBound(raw.size()));
		const size_t size = ZSTD_compress(frame.data(), frame.size(), raw.data(), raw.size(), options.level);
		const bool helps = !ZSTD_isError(size) && size < raw.size() - raw.size() / 20;	// saves 5% or more
		if (helps)
		{
			frame.resize(size);
			blob.codec = Pack::Codec::ZSTD;
			blob.stored = std::move(frame);
		}
		else
		{
			blob.stored = std::move(raw);
		}

		if (useCache)
		{
			const bool asSource = !helps && !cooked;
			List<char> entry;
			Pack::PutU64(entry, blob.hash);
			Pack::PutU64(entry, blob.rawSize);
			entry.push_back(static_cast<char>(static_cast<u8>(blob.codec)));
			entry.push_back(asSource ? 1 : 0);
			if (!asSource)
				entry.insert(entry.end(), blob.stored.begin(), blob.stored.end());
			WriteAll(cachePath, entry.data(), entry.size());
		}
	}
}

bool PackWriter::Write(const String& packPath, const List<PackInput>& inputs, const PackWriteOptions& options, PackWriteResult& result)
{
	result = PackWriteResult();
	if (!options.cacheDir.empty())
	{
		std::error_code ec;
		fs::create_directories(fs::u8path(options.cacheDir), ec);
	}

	// Sorted by path, so the same inputs make the same pack.
	List<SizeType> order(inputs.size());
	for (SizeType i = 0; i < order.size(); i++)
		order[i] = i;
	std::sort(order.begin(), order.end(), [&](SizeType a, SizeType b) { return inputs[a].relative < inputs[b].relative; });

	List<Blob> blobs(inputs.size());
	std::atomic<SizeType> next{ 0 };
	std::atomic<SizeType> done{ 0 };
	const unsigned workers = std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
	std::mutex progressMutex;
	const auto work = [&]()
	{
		for (SizeType i = next++; i < inputs.size(); i = next++)
		{
			MakeBlob(inputs[i], options, blobs[i]);
			const SizeType finished = ++done;
			if (options.progress)
			{
				std::lock_guard<std::mutex> lock(progressMutex);
				options.progress(static_cast<float>(finished) / static_cast<float>(std::max<SizeType>(1, inputs.size())), "Cooking " + (inputs[i].hidden ? String("(hidden)") : inputs[i].relative));
			}
		}
	};
	List<std::thread> threads;
	for (unsigned t = 1; t < workers; t++)
		threads.emplace_back(work);
	work();
	for (auto& thread : threads)
		thread.join();

	for (const auto& blob : blobs)
	{
		if (!blob.error.empty())
		{
			result.error = blob.error;
			return false;
		}
	}

	const fs::path target = fs::u8path(packPath);
	const fs::path temp = target.string() + ".tmp";
	std::ofstream out(temp, std::ios::binary | std::ios::trunc);
	if (!out)
	{
		result.error = "can't write " + packPath;
		return false;
	}

	u64 offset = 0;
	const auto write = [&](const char* data, size_t size)
	{
		out.write(data, static_cast<std::streamsize>(size));
		offset += size;
	};
	const auto align = [&]()
	{
		static const char zeros[Pack::ALIGNMENT] = {};
		const u64 pad = (Pack::ALIGNMENT - offset % Pack::ALIGNMENT) % Pack::ALIGNMENT;
		write(zeros, static_cast<size_t>(pad));
	};

	// Header placeholder, filled in at the end.
	List<char> header(Pack::HEADER_SIZE, 0);
	write(header.data(), header.size());

	// A patch pack leaves out what the packs it goes on top of already have.
	if (options.unchanged)
	{
		List<SizeType> changed;
		for (const SizeType i : order)
		{
			if (options.unchanged(inputs[i].relative, blobs[i].hash))
				result.unchanged++;
			else
				changed.push_back(i);
		}
		order = std::move(changed);
	}

	List<char> toc;
	for (const SizeType i : order)
	{
		align();
		Blob& blob = blobs[i];
		const String& path = inputs[i].relative;
		u8 flags = inputs[i].hidden ? Pack::ENTRY_HIDDEN : 0;
		if (options.key.valid)
		{
			Pack::Seal(options.key, path, blob.stored);
			flags |= Pack::ENTRY_ENCRYPTED;
		}
		const u64 at = offset;
		write(blob.stored.data(), blob.stored.size());

		Pack::PutU16(toc, static_cast<u16>(path.size()));
		toc.insert(toc.end(), path.begin(), path.end());
		Pack::PutU64(toc, at);
		Pack::PutU64(toc, blob.stored.size());
		Pack::PutU64(toc, blob.rawSize);
		toc.push_back(static_cast<char>(blob.codec));
		toc.push_back(static_cast<char>(flags));
		Pack::PutU16(toc, 0);
		Pack::PutU64(toc, blob.hash);

		result.entries.push_back({ path, blob.sourceSize, blob.rawSize, static_cast<u64>(blob.stored.size()), blob.cached, blob.cooked, inputs[i].hidden });
		result.rawBytes += blob.rawSize;
		result.cached += blob.cached ? 1 : 0;
		result.cooked += blob.cooked ? 1 : 0;
		result.stored += (blob.codec == Pack::Codec::RAW) ? 1 : 0;
	}

	align();
	const u64 tocOffset = offset;
	List<char> tocFrame(ZSTD_compressBound(toc.size()));
	const size_t tocSize = ZSTD_compress(tocFrame.data(), tocFrame.size(), toc.data(), toc.size(), options.level);
	if (ZSTD_isError(tocSize))
	{
		result.error = "can't compress the table of contents";
		return false;
	}
	tocFrame.resize(tocSize);
	if (options.key.valid)
		Pack::Seal(options.key, "gpak-toc", tocFrame);
	write(tocFrame.data(), tocFrame.size());

	header.clear();
	header.insert(header.end(), Pack::MAGIC, Pack::MAGIC + 4);
	Pack::PutU32(header, Pack::FORMAT);
	Pack::PutU32(header, options.key.valid ? Pack::FLAG_ENCRYPTED : 0);
	Pack::PutU32(header, static_cast<u32>(order.size()));
	Pack::PutU64(header, tocOffset);
	Pack::PutU64(header, tocFrame.size());
	Pack::PutU64(header, toc.size());
	Pack::PutU32(header, static_cast<u32>(Pack::Codec::ZSTD));
	Pack::PutU32(header, options.key.valid ? options.key.Check() : 0);
	out.seekp(0);
	out.write(header.data(), static_cast<std::streamsize>(header.size()));
	out.close();
	if (!out)
	{
		result.error = "writing " + packPath + " failed (disk full?)";
		return false;
	}

	std::error_code ec;
	fs::remove(target, ec);
	fs::rename(temp, target, ec);
	if (ec)
	{
		result.error = "can't replace " + packPath + ": " + ec.message();
		return false;
	}
	result.files = order.size();
	result.storedBytes = offset;
	return true;
}
