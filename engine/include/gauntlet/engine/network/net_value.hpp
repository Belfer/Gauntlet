#pragma once

#include <gauntlet/engine/core/byte_types.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/string.hpp>

// A value sent as an RPC argument (see MULTIPLAYER_PLAN.md): what scripts may pass, as a plain
// tree the network can write and read without the scripting VM. The script layer turns Wren
// values into these and back; a GameObject travels as its network id.
struct NetValue
{
	enum class Type : u8 { Null, Bool, Number, String, List, Map, Vec2, Vec3, Vec4, Quat, Object };

	Type type = Type::Null;
	bool boolean = false;
	f64 number = 0.0;
	String text;
	f32 v[4] = { 0.0f, 0.0f, 0.0f, 0.0f }; // Vec2..Vec4, Quat (x, y, z, w)
	u32 object = 0;                         // a network id
	List<NetValue> items;                   // a list's items; a map's keys and values, alternating

	static NetValue Null() { return NetValue{}; }
	static NetValue Bool(bool b) { NetValue n; n.type = Type::Bool; n.boolean = b; return n; }
	static NetValue Number(f64 x) { NetValue n; n.type = Type::Number; n.number = x; return n; }
	static NetValue Text(String s) { NetValue n; n.type = Type::String; n.text = std::move(s); return n; }
	static NetValue Object(u32 id) { NetValue n; n.type = Type::Object; n.object = id; return n; }

	bool operator ==(const NetValue& o) const;
	bool operator !=(const NetValue& o) const { return !(*this == o); }
};

namespace NetCodec
{
	// Lists and maps inside lists and maps, at most this deep.
	constexpr int MaxDepth = 8;

	// Appends the values (an RPC's arguments); false if they nest too deep or a string or
	// collection is too long (65535).
	bool WriteValues(List<u8>& out, const List<NetValue>& values);
	// Reads values written by WriteValues from data[pos..size); false on anything malformed.
	bool ReadValues(const u8* data, u32 size, u32& pos, List<NetValue>& out);

	bool WriteValue(List<u8>& out, const NetValue& value, int depth = 0);
	bool ReadValue(const u8* data, u32 size, u32& pos, NetValue& out, int depth = 0);
}
