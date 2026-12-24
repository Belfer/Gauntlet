#include "gauntlet/editor/core/pack_writer.hpp"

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

	// The cook step. Every file is shipped as it is for now; texture and mesh cookers plug in here.
	void Cook(const String& /*relative*/, List<char>& /*data*/)
	{
	}

	String CacheName(u64 hash, int level)
	{
		char name[64];
		std::snprintf(name, sizeof(name), "%016" PRIx64 "-z%d-v%u", hash, level, PackWriter::COOK_VERSION);
		return name;
	}

	void MakeBlob(const PackInput& input, const PackWriteOptions& options, Blob& blob)
	{
		List<char> raw;
		if (!ReadAll(fs::u8path(input.source), raw))
		{
			blob.error = "can't read " + input.source;
			return;
		}
		Cook(input.relative, raw);
		blob.rawSize = raw.size();
		blob.hash = Pack::Hash(raw.data(), raw.size());

		if (raw.empty() || AlreadyCompressed(input.relative))
		{
			blob.stored = std::move(raw);
			return;
		}

		// The cache holds the zstd frame, or an empty ".raw" marker when zstd didn't help.
		const fs::path cacheBase = options.cacheDir.empty() ? fs::path() : fs::u8path(options.cacheDir) / CacheName(blob.hash, options.level);
		if (!options.cacheDir.empty())
		{
			std::error_code ec;
			if (fs::exists(cacheBase.string() + ".raw", ec))
			{
				blob.stored = std::move(raw);
				blob.cached = true;
				return;
			}
			List<char> frame;
			if (ReadAll(cacheBase.string() + ".zst", frame) && ZSTD_getFrameContentSize(frame.data(), frame.size()) == blob.rawSize)
			{
				blob.codec = Pack::Codec::ZSTD;
				blob.stored = std::move(frame);
				blob.cached = true;
				return;
			}
		}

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

		if (!options.cacheDir.empty())
		{
			if (helps)
				WriteAll(cacheBase.string() + ".zst", blob.stored.data(), blob.stored.size());
			else
				WriteAll(cacheBase.string() + ".raw", nullptr, 0);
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
				options.progress(static_cast<float>(finished) / static_cast<float>(std::max<SizeType>(1, inputs.size())), "Cooking " + inputs[i].relative);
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

	List<char> toc;
	for (const SizeType i : order)
	{
		align();
		const Blob& blob = blobs[i];
		const u64 at = offset;
		write(blob.stored.data(), blob.stored.size());

		const String& path = inputs[i].relative;
		Pack::PutU16(toc, static_cast<u16>(path.size()));
		toc.insert(toc.end(), path.begin(), path.end());
		Pack::PutU64(toc, at);
		Pack::PutU64(toc, blob.stored.size());
		Pack::PutU64(toc, blob.rawSize);
		toc.push_back(static_cast<char>(blob.codec));
		toc.push_back(0);	// flags
		Pack::PutU16(toc, 0);
		Pack::PutU64(toc, blob.hash);

		result.rawBytes += blob.rawSize;
		result.cached += blob.cached ? 1 : 0;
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
	write(tocFrame.data(), tocSize);

	header.clear();
	header.insert(header.end(), Pack::MAGIC, Pack::MAGIC + 4);
	Pack::PutU32(header, Pack::FORMAT);
	Pack::PutU32(header, 0);	// flags
	Pack::PutU32(header, static_cast<u32>(inputs.size()));
	Pack::PutU64(header, tocOffset);
	Pack::PutU64(header, tocSize);
	Pack::PutU64(header, toc.size());
	Pack::PutU32(header, static_cast<u32>(Pack::Codec::ZSTD));
	Pack::PutU32(header, 0);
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
	result.files = inputs.size();
	result.storedBytes = offset;
	return true;
}
