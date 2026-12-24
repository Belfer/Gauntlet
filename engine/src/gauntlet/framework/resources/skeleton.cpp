#include "gauntlet/framework/resources/skeleton.hpp"
#include "gauntlet/framework/resources/skeleton.serial.hpp"

#include <gauntlet/engine/core/asset_header.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/json.hpp>

#include <cereal/archives/portable_binary.hpp>
#include <cstring>
#include <fstream>
#include <sstream>

// A .skeleton is JSON (RESOURCE_SYSTEM.md, "Asset formats"):
//   "skeleton": {
//       "bones": [ { "name": "Hips", "parent": "Armature", "local": [16 numbers], "offset": [16 numbers] }, ... ],
//       "sockets": [ { "name": "hand_r_weapon", "bone": "hand.r", "position": [x, y, z], "rotation": [x, y, z, w], "scale": [x, y, z] } ]
//   }
// Bones are in index order (meshes' bone weights refer to them by index); matrices are column-major.
// Or binary, the same extension (the "GRES" header, then cereal's portable binary): imported files
// can be, to stay small ("Binary Imported Animations"). Loading reads either; saving keeps the form.

const String& Skeleton::GetBoneName(SizeType index) const
{
	static const String s_none;
	for (const auto& entry : m_boneMap)
		if (entry.second == index)
			return entry.first;
	return s_none;
}

String Skeleton::GetParentName(const String& bone) const
{
	static std::hash<String> hashFn;
	const TreeNodeId id = hashFn(bone);
	if (!m_boneTree.IsValid(id))
		return String();
	const TreeNodeId parent = m_boneTree.GetNode(id).parent;
	return parent != INVALID_TREENODE_ID && m_boneTree.IsValid(parent) ? m_boneTree.GetNode(parent).data : String();
}

const Skeleton::Socket* Skeleton::FindSocket(const String& name) const
{
	for (const auto& socket : m_sockets)
		if (socket.name == name)
			return &socket;
	return nullptr;
}

namespace
{
	void AppendFloats(String& out, const f32* values, SizeType count)
	{
		out += '[';
		for (SizeType i = 0; i < count; ++i)
		{
			if (i > 0)
				out += ", ";
			Json::AppendNumber(out, values[i]);
		}
		out += ']';
	}

	void ReadFloats(JsonValue array, f32* out, SizeType count)
	{
		for (SizeType i = 0; i < count && i < array.Size(); ++i)
			out[i] = (f32)array.At(i).GetNumber();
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
bool Resource<Skeleton>::Save(const String& filename, const Skeleton& data, const AssetHeader& header)
{
	if (data.m_binaryFile)
	{
		// The header, then cereal's portable binary.
		std::ostringstream out(std::ios::binary);
		if (header.IsValid())
			AssetFile::WriteBinaryHeader(out, header);
		{
			cereal::PortableBinaryOutputArchive archive(out);
			archive(cereal::make_nvp("skeleton", data));
		}
		return WriteFileAtomic(filename, out.str());
	}

	String text = "{\n    \"skeleton\": {\n        \"bones\": [";
	for (SizeType i = 0; i < data.m_bones.size(); ++i)
	{
		const String& name = data.GetBoneName(i);
		text += i == 0 ? "\n            { \"name\": " : ",\n            { \"name\": ";
		Json::AppendString(text, name);
		text += ", \"parent\": ";
		Json::AppendString(text, data.GetParentName(name));
		text += ",\n              \"local\": ";
		AppendFloats(text, data.m_bones[i].local.data, 16);
		text += ",\n              \"offset\": ";
		AppendFloats(text, data.m_bones[i].offset.data, 16);
		text += " }";
	}
	text += "\n        ],\n        \"sockets\": [";
	for (SizeType i = 0; i < data.m_sockets.size(); ++i)
	{
		const auto& socket = data.m_sockets[i];
		text += i == 0 ? "\n            { \"name\": " : ",\n            { \"name\": ";
		Json::AppendString(text, socket.name);
		text += ", \"bone\": ";
		Json::AppendString(text, socket.bone);
		text += ", \"position\": ";
		AppendFloats(text, socket.position.data, 3);
		text += ", \"rotation\": ";
		AppendFloats(text, socket.rotation.data, 4);
		text += ", \"scale\": ";
		AppendFloats(text, socket.scale.data, 3);
		text += " }";
	}
	text += data.m_sockets.empty() ? "]\n    }\n}\n" : "\n        ]\n    }\n}\n";
	if (header.IsValid())
		AssetFile::SpliceJsonHeader(text, header);

	std::ofstream stream(File::GetPath(filename), std::ios::binary | std::ios::trunc);
	if (stream.fail())
		return false;
	stream << text;
	return stream.good();
}

template<>
bool Resource<Skeleton>::Load(const String& filename, Skeleton& data)
{
	if (IsBinary(filename))
	{
		InputFile streamFile = File::Open(filename);
		std::istream& stream = streamFile.Stream();
		AssetFile::ReadBinaryHeader(stream, nullptr);
		cereal::PortableBinaryInputArchive archive(stream);
		archive(cereal::make_nvp("skeleton", data));
		data.m_binaryFile = true;
		return true;
	}

	const JsonDocument doc = JsonDocument::ParseFile(filename);
	const JsonValue root = doc ? doc.Root()["skeleton"] : JsonValue();
	if (!root.IsObject())
		return false;

	data = Skeleton();
	List<String> parents;
	root["bones"].ForEachElement([&](JsonValue bone)
		{
			Skeleton::Bone b;
			ReadFloats(bone["local"], b.local.data, 16);
			ReadFloats(bone["offset"], b.offset.data, 16);
			data.m_boneMap[bone["name"].GetString()] = data.m_bones.size();
			data.m_bones.emplace_back(b);
			parents.emplace_back(bone["parent"].GetString());
		});

	// The tree: the root (the bone without a parent) first, then each bone under its parent.
	List<String> names(data.m_bones.size());
	for (const auto& entry : data.m_boneMap)
		names[entry.second] = entry.first;
	for (SizeType i = 0; i < names.size(); ++i)
		if (parents[i].empty())
			data.m_boneTree.CreateNode(names[i]);
	List<TreeNodeId> ids(names.size());
	for (SizeType i = 0; i < names.size(); ++i)
		ids[i] = parents[i].empty() ? std::hash<String>()(names[i]) : data.m_boneTree.CreateNode(names[i]);
	for (SizeType i = 0; i < names.size(); ++i)
		if (!parents[i].empty() && data.m_boneTree.IsValid(std::hash<String>()(parents[i])))
			data.m_boneTree.AddChild(std::hash<String>()(parents[i]), ids[i]);

	root["sockets"].ForEachElement([&](JsonValue s)
		{
			Skeleton::Socket socket;
			socket.name = s["name"].GetString();
			socket.bone = s["bone"].GetString();
			ReadFloats(s["position"], socket.position.data, 3);
			ReadFloats(s["rotation"], socket.rotation.data, 4);
			ReadFloats(s["scale"], socket.scale.data, 3);
			data.m_sockets.emplace_back(socket);
		});
	return true;
}

template<>
void Resource<Skeleton>::Unload(const Skeleton& data)
{
}
