#include "gauntlet/framework/resources/animation.hpp"
#include "gauntlet/framework/resources/animation.serial.hpp"

#include <gauntlet/engine/core/asset_header.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/json.hpp>

#include <algorithm>
#include <cmath>
#include <cereal/archives/portable_binary.hpp>
#include <cstring>
#include <fstream>
#include <sstream>

// An .animation is JSON (RESOURCE_SYSTEM.md, "Asset formats"):
//   "animation": {
//       "name": "Walk", "duration": 24, "ticksPerSecond": 30,
//       "events": [ { "time": 0.4, "name": "Footstep" } ],
//       "channels": {
//           "Hips": {
//               "position": [ [tick, x, y, z], ... ],
//               "rotation": [ [tick, x, y, z, w], ... ],
//               "scale": [ [tick, x, y, z], ... ]
//           }
//       }
//   }
// Key times and the duration are in ticks (ticksPerSecond of them a second), as imported; event
// times are in seconds. One key per line keeps the files short and easy to read and diff.
// Or binary, the same extension (the "GRES" header, then cereal's portable binary): imported files
// can be, to stay small ("Binary Imported Animations"). Loading reads either; saving keeps the form.

namespace
{
	void AppendKey(String& out, f32 time, const f32* values, SizeType count)
	{
		out += '[';
		Json::AppendNumber(out, time);
		for (SizeType i = 0; i < count; ++i)
		{
			out += ", ";
			Json::AppendNumber(out, values[i]);
		}
		out += ']';
	}

	template <typename TKey, typename TValues>
	void AppendTrack(String& out, const char* name, const List<TKey>& keys, TValues values, SizeType count, bool& first)
	{
		if (keys.empty())
			return;
		out += first ? "\n                \"" : ",\n                \"";
		first = false;
		out += name;
		out += "\": [";
		for (SizeType i = 0; i < keys.size(); ++i)
		{
			out += i == 0 ? "\n                    " : ",\n                    ";
			AppendKey(out, keys[i].timeStamp, values(keys[i]), count);
		}
		out += "\n                ]";
	}
}

template<>
bool Resource<Animation>::Save(const String& filename, const Animation& data, const AssetHeader& header)
{
	if (data.m_binaryFile)
	{
		// The header, then cereal's portable binary.
		std::ostringstream out(std::ios::binary);
		if (header.IsValid())
			AssetFile::WriteBinaryHeader(out, header);
		{
			cereal::PortableBinaryOutputArchive archive(out);
			archive(cereal::make_nvp("animation", data));
		}
		return WriteFileAtomic(filename, out.str());
	}

	String text = "{\n    \"animation\": {\n        \"name\": ";
	Json::AppendString(text, data.m_name);
	text += ",\n        \"duration\": ";
	Json::AppendNumber(text, data.m_duration);
	text += ",\n        \"ticksPerSecond\": ";
	Json::AppendNumber(text, data.m_ticksPerSecond);

	text += ",\n        \"events\": [";
	for (SizeType i = 0; i < data.m_events.size(); ++i)
	{
		text += i == 0 ? "\n            { \"time\": " : ",\n            { \"time\": ";
		Json::AppendNumber(text, data.m_events[i].time);
		text += ", \"name\": ";
		Json::AppendString(text, data.m_events[i].name);
		text += " }";
	}
	text += data.m_events.empty() ? "]" : "\n        ]";

	// Channels sorted by bone name, so a reimport that changes nothing writes the same file.
	List<const std::pair<const String, Animation::Keyframes>*> channels;
	for (const auto& entry : data.m_channels)
		channels.emplace_back(&entry);
	std::sort(channels.begin(), channels.end(), [](auto* a, auto* b) { return a->first < b->first; });

	text += ",\n        \"channels\": {";
	for (SizeType c = 0; c < channels.size(); ++c)
	{
		text += c == 0 ? "\n            " : ",\n            ";
		Json::AppendString(text, channels[c]->first);
		text += ": {";
		const Animation::Keyframes& keys = channels[c]->second;
		bool first = true;
		AppendTrack(text, "position", keys.positionKeys, [](const Animation::PositionKey& k) { return k.position.data; }, 3, first);
		AppendTrack(text, "rotation", keys.rotationKeys, [](const Animation::RotationKey& k) { return k.rotation.data; }, 4, first);
		AppendTrack(text, "scale", keys.scaleKeys, [](const Animation::ScaleKey& k) { return k.scale.data; }, 3, first);
		text += first ? "}" : "\n            }";
	}
	text += channels.empty() ? "}\n    }\n}\n" : "\n        }\n    }\n}\n";
	if (header.IsValid())
		AssetFile::SpliceJsonHeader(text, header);

	std::ofstream stream(File::GetPath(filename), std::ios::binary | std::ios::trunc);
	if (stream.fail())
		return false;
	stream << text;
	return stream.good();
}

namespace
{
	constexpr f32 SQRT2 = 1.41421356237f;

	// Smallest three: the largest component is dropped (and made positive, which is the same
	// rotation), the others are in -1/sqrt2..1/sqrt2 and stored in 16 bits each.
	void PackRotation(const Quat& q, u16 out[3], u8& dropped)
	{
		f32 c[4] = { q.data[0], q.data[1], q.data[2], q.data[3] };
		const f32 length = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2] + c[3] * c[3]);
		for (f32& v : c)
			v = length > 0.0f ? v / length : 0.0f;
		int largest = 0;
		for (int i = 1; i < 4; i++)
			if (std::fabs(c[i]) > std::fabs(c[largest]))
				largest = i;
		const f32 sign = c[largest] < 0.0f ? -1.0f : 1.0f;
		dropped = static_cast<u8>(largest);
		for (int i = 0, k = 0; i < 4; i++)
		{
			if (i == largest)
				continue;
			const f32 v = Math::Clamp(c[i] * sign * SQRT2 * 0.5f + 0.5f, 0.0f, 1.0f);
			out[k++] = static_cast<u16>(std::lround(v * 65535.0f));
		}
	}

	Quat UnpackRotation(const u16 in[3], u8 dropped)
	{
		Quat q;
		f32 sum = 0.0f;
		for (int i = 0, k = 0; i < 4; i++)
		{
			if (i == dropped)
				continue;
			const f32 v = (in[k++] / 65535.0f - 0.5f) * 2.0f / SQRT2;
			q.data[i] = v;
			sum += v * v;
		}
		q.data[dropped & 3] = std::sqrt(Math::Max(0.0f, 1.0f - sum));
		return q;
	}

	bool ReadCooked(std::istream& stream, Animation::Keyframes* (*channelFor)(void*, const String&), void* context,
		String& name, f32& duration, f32& tps, List<Animation::Event>& events)
	{
		cereal::PortableBinaryInputArchive archive(stream);
		u32 eventCount = 0, channelCount = 0;
		archive(name, duration, tps, eventCount);
		events.resize(eventCount);
		for (auto& e : events)
			archive(e.time, e.name);
		archive(channelCount);
		for (u32 c = 0; c < channelCount; c++)
		{
			String bone;
			List<f32> positions, rotationTimes, scales;
			List<u16> rotations;
			List<u8> dropped;
			archive(bone, positions, rotationTimes, rotations, dropped, scales);
			if (positions.size() % 4 != 0 || scales.size() % 4 != 0 || rotations.size() != rotationTimes.size() * 3 || dropped.size() != rotationTimes.size())
				return false;
			Animation::Keyframes& keys = *channelFor(context, bone);
			for (SizeType i = 0; i < positions.size(); i += 4)
				keys.positionKeys.push_back({ Vec3(positions[i + 1], positions[i + 2], positions[i + 3]), positions[i] });
			for (SizeType i = 0; i < rotationTimes.size(); i++)
				keys.rotationKeys.push_back({ UnpackRotation(&rotations[i * 3], dropped[i]), rotationTimes[i] });
			for (SizeType i = 0; i < scales.size(); i += 4)
				keys.scaleKeys.push_back({ Vec3(scales[i + 1], scales[i + 2], scales[i + 3]), scales[i] });
		}
		return true;
	}
}

bool Animation::WriteCooked(std::ostream& stream, const Animation& data, const AssetHeader& header)
{
	AssetHeader written = header;
	written.version = COOKED_VERSION;
	if (written.type.empty())
		written.type = "Animation";
	AssetFile::WriteBinaryHeader(stream, written);

	cereal::PortableBinaryOutputArchive archive(stream);
	archive(data.m_name, data.m_duration, data.m_ticksPerSecond, static_cast<u32>(data.m_events.size()));
	for (const auto& e : data.m_events)
		archive(e.time, e.name);

	// Sorted by bone name, so the same clip cooks to the same bytes.
	List<const std::pair<const String, Keyframes>*> channels;
	for (const auto& entry : data.m_channels)
		channels.emplace_back(&entry);
	std::sort(channels.begin(), channels.end(), [](auto* a, auto* b) { return a->first < b->first; });
	archive(static_cast<u32>(channels.size()));
	for (const auto* channel : channels)
	{
		const Keyframes& keys = channel->second;
		List<f32> positions, rotationTimes, scales;
		List<u16> rotations;
		List<u8> dropped;
		for (const auto& k : keys.positionKeys)
			positions.insert(positions.end(), { k.timeStamp, k.position.x, k.position.y, k.position.z });
		for (const auto& k : keys.rotationKeys)
		{
			u16 packed[3];
			u8 index = 0;
			PackRotation(k.rotation, packed, index);
			rotationTimes.push_back(k.timeStamp);
			rotations.insert(rotations.end(), packed, packed + 3);
			dropped.push_back(index);
		}
		for (const auto& k : keys.scaleKeys)
			scales.insert(scales.end(), { k.timeStamp, k.scale.x, k.scale.y, k.scale.z });
		archive(channel->first, positions, rotationTimes, rotations, dropped, scales);
	}
	return static_cast<bool>(stream);
}

bool Animation::Read(const List<char>& bytes, Animation& data, AssetHeader* header)
{
	SizeType start = 0;
	while (start < bytes.size() && (bytes[start] == ' ' || bytes[start] == '\t' || bytes[start] == '\r' || bytes[start] == '\n'
		|| bytes[start] == '\xEF' || bytes[start] == '\xBB' || bytes[start] == '\xBF'))
		start++;
	data = Animation();

	if (start < bytes.size() && bytes[start] != '{')
	{
		try
		{
			std::istringstream stream(std::string(bytes.data(), bytes.size()), std::ios::binary);
			AssetHeader read;
			const bool hasHeader = AssetFile::ReadBinaryHeader(stream, &read);
			if (header)
				*header = read;
			data.m_binaryFile = true;
			if (hasHeader && read.version >= COOKED_VERSION)
				return ReadCooked(stream, [](void* self, const String& bone) { return &static_cast<Animation*>(self)->m_channels[bone]; }, &data,
					data.m_name, data.m_duration, data.m_ticksPerSecond, data.m_events);
			cereal::PortableBinaryInputArchive archive(stream);
			archive(cereal::make_nvp("animation", data));
			data.m_binaryFile = true;
			return true;
		}
		catch (std::exception&)
		{
			return false;
		}
	}

	const JsonDocument doc = JsonDocument::Parse(std::string_view(bytes.data() + start, bytes.size() - start));
	if (header && doc)
		AssetHeader::Read(doc.Root()["meta"], *header);
	const JsonValue root = doc ? doc.Root()["animation"] : JsonValue();
	if (!root.IsObject())
		return false;

	data.m_name = root["name"].GetString();
	data.m_duration = (f32)root["duration"].GetNumber();
	data.m_ticksPerSecond = (f32)root["ticksPerSecond"].GetNumber();
	root["events"].ForEachElement([&](JsonValue e)
		{
			data.m_events.push_back({ (f32)e["time"].GetNumber(), e["name"].GetString() });
		});

	auto readKey = [](JsonValue key, f32& time, f32* values, SizeType count)
	{
		time = (f32)key.At(0).GetNumber();
		for (SizeType i = 0; i < count; ++i)
			values[i] = (f32)key.At(i + 1).GetNumber();
	};
	root["channels"].ForEachMember([&](std::string_view bone, JsonValue channel)
		{
			Animation::Keyframes& keys = data.m_channels[String(bone)];
			channel["position"].ForEachElement([&](JsonValue k)
				{
					Animation::PositionKey key;
					readKey(k, key.timeStamp, key.position.data, 3);
					keys.positionKeys.emplace_back(key);
				});
			channel["rotation"].ForEachElement([&](JsonValue k)
				{
					Animation::RotationKey key;
					readKey(k, key.timeStamp, key.rotation.data, 4);
					keys.rotationKeys.emplace_back(key);
				});
			channel["scale"].ForEachElement([&](JsonValue k)
				{
					Animation::ScaleKey key;
					readKey(k, key.timeStamp, key.scale.data, 3);
					keys.scaleKeys.emplace_back(key);
				});
		});
	return true;
}

template<>
bool Resource<Animation>::Load(const String& filename, Animation& data)
{
	return Animation::Read(File::ReadBinaryFile(filename), data);
}

template<>
void Resource<Animation>::Unload(const Animation& data)
{
}
