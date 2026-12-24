#include "gauntlet/framework/resources/animation.hpp"
#include "gauntlet/framework/resources/animation.serial.hpp"

#include <gauntlet/engine/core/asset_header.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/json.hpp>

#include <algorithm>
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

	// The old binary format: anything that isn't a JSON object.
	bool IsBinary(const String& filename)
	{
		InputFile streamFile = File::Open(filename);
		std::istream& stream = streamFile.Stream();
		char c = 0;
		while (stream.get(c) && (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\xEF' || c == '\xBB' || c == '\xBF'))
			;
		return stream && c != '{';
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

template<>
bool Resource<Animation>::Load(const String& filename, Animation& data)
{
	if (IsBinary(filename))
	{
		InputFile streamFile = File::Open(filename);
		std::istream& stream = streamFile.Stream();
		AssetFile::ReadBinaryHeader(stream, nullptr);
		cereal::PortableBinaryInputArchive archive(stream);
		archive(cereal::make_nvp("animation", data));
		data.m_binaryFile = true;
		return true;
	}

	const JsonDocument doc = JsonDocument::ParseFile(filename);
	const JsonValue root = doc ? doc.Root()["animation"] : JsonValue();
	if (!root.IsObject())
		return false;

	data = Animation();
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
void Resource<Animation>::Unload(const Animation& data)
{
}
