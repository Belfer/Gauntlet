#include "gauntlet/engine/network/net_value.hpp"

#include <cmath>
#include <cstring>

// A value is a tag byte, then:
//   NULL, FALSE, TRUE      nothing
//   INT                    i32 (whole numbers that fit: most counts and ids)
//   NUMBER                 f64
//   STRING                 u16 length, bytes
//   LIST                   u16 count, values
//   MAP                    u16 count, key and value for each
//   VEC2, VEC3, VEC4, QUAT 2, 3, 4, 4 f32
//   OBJECT                 u32 network id
// Values are written one after another, after a u8 count (WriteValues). Little-endian.

namespace
{
	enum Tag : u8
	{
		NUL = 0, FALSE_ = 1, TRUE_ = 2, INT = 3, NUMBER = 4, STRING = 5, LIST = 6, MAP = 7,
		VEC2 = 8, VEC3 = 9, VEC4 = 10, QUAT = 11, OBJECT = 12,
	};

	void Put(List<u8>& out, const void* p, u32 n)
	{
		const u8* b = static_cast<const u8*>(p);
		out.insert(out.end(), b, b + n); // little-endian machines only (x86, ARM)
	}

	void PutU16(List<u8>& out, u16 v) { Put(out, &v, 2); }

	struct In
	{
		const u8* data;
		u32 size;
		u32& pos;

		bool Get(void* p, u32 n)
		{
			if (pos > size || n > size - pos)
				return false;
			std::memcpy(p, data + pos, n);
			pos += n;
			return true;
		}
	};

	u32 VecSize(NetValue::Type t)
	{
		switch (t)
		{
		case NetValue::Type::Vec2: return 2;
		case NetValue::Type::Vec3: return 3;
		default: return 4;
		}
	}
}

bool NetValue::operator ==(const NetValue& o) const
{
	if (type != o.type)
		return false;
	switch (type)
	{
	case Type::Null: return true;
	case Type::Bool: return boolean == o.boolean;
	case Type::Number: return number == o.number || (std::isnan(number) && std::isnan(o.number));
	case Type::String: return text == o.text;
	case Type::List:
	case Type::Map: return items == o.items;
	case Type::Object: return object == o.object;
	default:
		for (u32 i = 0; i < VecSize(type); ++i)
			if (v[i] != o.v[i])
				return false;
		return true;
	}
}

bool NetCodec::WriteValue(List<u8>& out, const NetValue& value, int depth)
{
	switch (value.type)
	{
	case NetValue::Type::Null:
		out.push_back(NUL);
		return true;
	case NetValue::Type::Bool:
		out.push_back(value.boolean ? TRUE_ : FALSE_);
		return true;
	case NetValue::Type::Number:
	{
		const f64 x = value.number;
		if (std::isfinite(x) && x == std::floor(x) && x >= -2147483648.0 && x <= 2147483647.0 && !(x == 0.0 && std::signbit(x)))
		{
			out.push_back(INT);
			const i32 i = static_cast<i32>(x);
			Put(out, &i, 4);
		}
		else
		{
			out.push_back(NUMBER);
			Put(out, &x, 8);
		}
		return true;
	}
	case NetValue::Type::String:
		if (value.text.size() > 0xFFFF)
			return false;
		out.push_back(STRING);
		PutU16(out, static_cast<u16>(value.text.size()));
		Put(out, value.text.data(), static_cast<u32>(value.text.size()));
		return true;
	case NetValue::Type::List:
	case NetValue::Type::Map:
	{
		const bool map = value.type == NetValue::Type::Map;
		const size_t count = map ? value.items.size() / 2 : value.items.size();
		if (depth >= MaxDepth || count > 0xFFFF || (map && value.items.size() % 2 != 0))
			return false;
		out.push_back(map ? MAP : LIST);
		PutU16(out, static_cast<u16>(count));
		for (const auto& item : value.items)
			if (!WriteValue(out, item, depth + 1))
				return false;
		return true;
	}
	case NetValue::Type::Object:
		out.push_back(OBJECT);
		Put(out, &value.object, 4);
		return true;
	case NetValue::Type::Vec2: out.push_back(VEC2); Put(out, value.v, 8); return true;
	case NetValue::Type::Vec3: out.push_back(VEC3); Put(out, value.v, 12); return true;
	case NetValue::Type::Vec4: out.push_back(VEC4); Put(out, value.v, 16); return true;
	case NetValue::Type::Quat: out.push_back(QUAT); Put(out, value.v, 16); return true;
	}
	return false;
}

bool NetCodec::ReadValue(const u8* data, u32 size, u32& pos, NetValue& out, int depth)
{
	In in { data, size, pos };
	u8 tag = 0;
	if (!in.Get(&tag, 1))
		return false;
	out = NetValue{};
	switch (tag)
	{
	case NUL: return true;
	case FALSE_: out.type = NetValue::Type::Bool; out.boolean = false; return true;
	case TRUE_: out.type = NetValue::Type::Bool; out.boolean = true; return true;
	case INT:
	{
		i32 i = 0;
		if (!in.Get(&i, 4))
			return false;
		out.type = NetValue::Type::Number;
		out.number = i;
		return true;
	}
	case NUMBER:
		out.type = NetValue::Type::Number;
		return in.Get(&out.number, 8);
	case STRING:
	{
		u16 n = 0;
		if (!in.Get(&n, 2) || n > size - pos)
			return false;
		out.type = NetValue::Type::String;
		out.text.assign(reinterpret_cast<const char*>(data + pos), n);
		pos += n;
		return true;
	}
	case LIST:
	case MAP:
	{
		u16 count = 0;
		if (depth >= MaxDepth || !in.Get(&count, 2))
			return false;
		const u32 items = tag == MAP ? 2u * count : count;
		if (items > size - pos) // every value is at least a byte: no huge allocations from a short message
			return false;
		out.type = tag == MAP ? NetValue::Type::Map : NetValue::Type::List;
		out.items.resize(items);
		for (auto& item : out.items)
			if (!ReadValue(data, size, pos, item, depth + 1))
				return false;
		return true;
	}
	case OBJECT:
		out.type = NetValue::Type::Object;
		return in.Get(&out.object, 4);
	case VEC2: out.type = NetValue::Type::Vec2; return in.Get(out.v, 8);
	case VEC3: out.type = NetValue::Type::Vec3; return in.Get(out.v, 12);
	case VEC4: out.type = NetValue::Type::Vec4; return in.Get(out.v, 16);
	case QUAT: out.type = NetValue::Type::Quat; return in.Get(out.v, 16);
	default: return false;
	}
}

bool NetCodec::WriteValues(List<u8>& out, const List<NetValue>& values)
{
	if (values.size() > 255)
		return false;
	out.push_back(static_cast<u8>(values.size()));
	for (const auto& v : values)
		if (!WriteValue(out, v))
			return false;
	return true;
}

bool NetCodec::ReadValues(const u8* data, u32 size, u32& pos, List<NetValue>& out)
{
	if (pos >= size)
		return false;
	const u8 count = data[pos++];
	out.clear();
	out.resize(count);
	for (auto& v : out)
		if (!ReadValue(data, size, pos, v))
			return false;
	return true;
}
