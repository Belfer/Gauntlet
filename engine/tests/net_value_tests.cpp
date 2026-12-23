// NetValue and NetCodec: every kind of value round trips, numbers keep their exact value,
// nesting is limited, and short, cut or garbled messages are refused without crashing.
// Returns non-zero (and says which check) on failure.

#include <gauntlet/engine/network/net_value.hpp>

#include <cmath>
#include <cstdio>
#include <limits>
#include <random>

namespace
{
	int g_failures = 0;

	void Check(bool ok, const char* what)
	{
		std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
		if (!ok)
			++g_failures;
	}

	NetValue Vec(NetValue::Type t, f32 a, f32 b, f32 c = 0.0f, f32 d = 0.0f)
	{
		NetValue v;
		v.type = t;
		v.v[0] = a; v.v[1] = b; v.v[2] = c; v.v[3] = d;
		return v;
	}

	NetValue ListOf(List<NetValue> items)
	{
		NetValue v;
		v.type = NetValue::Type::List;
		v.items = std::move(items);
		return v;
	}

	NetValue MapOf(List<NetValue> keysAndValues)
	{
		NetValue v;
		v.type = NetValue::Type::Map;
		v.items = std::move(keysAndValues);
		return v;
	}

	bool RoundTrip(const List<NetValue>& values, List<NetValue>* got = nullptr, u32* bytes = nullptr)
	{
		List<u8> out;
		if (!NetCodec::WriteValues(out, values))
			return false;
		u32 pos = 0;
		List<NetValue> back;
		const bool ok = NetCodec::ReadValues(out.data(), static_cast<u32>(out.size()), pos, back);
		if (got) *got = back;
		if (bytes) *bytes = static_cast<u32>(out.size());
		return ok && pos == out.size() && back == values;
	}

	void TestKinds()
	{
		std::printf("kinds\n");
		Check(RoundTrip({}), "no values");
		Check(RoundTrip({ NetValue::Null(), NetValue::Bool(true), NetValue::Bool(false) }), "null and bools");
		Check(RoundTrip({ NetValue::Number(0), NetValue::Number(-7), NetValue::Number(2147483647.0), NetValue::Number(-2147483648.0) }), "whole numbers");
		Check(RoundTrip({ NetValue::Number(0.1), NetValue::Number(1e300), NetValue::Number(4294967296.0), NetValue::Number(-0.0) }), "other numbers, exactly");
		Check(RoundTrip({ NetValue::Number(std::numeric_limits<f64>::infinity()), NetValue::Number(std::nan("")) }), "infinity and nan");
		Check(RoundTrip({ NetValue::Text(""), NetValue::Text("hello"), NetValue::Text(String("a\0b", 3)) }), "strings, with zero bytes too");
		Check(RoundTrip({ Vec(NetValue::Type::Vec2, 1, 2), Vec(NetValue::Type::Vec3, 1.5f, -2, 3), Vec(NetValue::Type::Vec4, 1, 2, 3, 4), Vec(NetValue::Type::Quat, 0, 0.7071f, 0, 0.7071f) }), "vectors and a quaternion");
		Check(RoundTrip({ NetValue::Object(42), NetValue::Object(0x10000001) }), "objects by network id");
		Check(RoundTrip({ ListOf({ NetValue::Number(1), NetValue::Text("x"), ListOf({}) }), MapOf({ NetValue::Text("hp"), NetValue::Number(30), NetValue::Number(2), NetValue::Object(5) }) }), "lists and maps, nested");

		u32 bytes = 0;
		RoundTrip({ NetValue::Number(12) }, nullptr, &bytes);
		Check(bytes == 1 + 1 + 4, "a whole number takes 5 bytes");
		RoundTrip({ NetValue::Number(0.5) }, nullptr, &bytes);
		Check(bytes == 1 + 1 + 8, "a fraction takes 9");
	}

	void TestLimits()
	{
		std::printf("limits\n");
		NetValue deep = NetValue::Number(1);
		for (int i = 0; i < NetCodec::MaxDepth; ++i)
			deep = ListOf({ deep });
		Check(RoundTrip({ deep }), "nesting up to the limit");
		List<u8> out;
		Check(!NetCodec::WriteValues(out, { ListOf({ deep }) }), "one deeper is refused");
		Check(!NetCodec::WriteValues(out, List<NetValue>(256)), "more than 255 values are refused");
		out.clear();
		Check(!NetCodec::WriteValues(out, { NetValue::Text(String(70000, 'x')) }), "a string over 65535 bytes is refused");
		NetValue odd;
		odd.type = NetValue::Type::Map;
		odd.items = { NetValue::Number(1) };
		out.clear();
		Check(!NetCodec::WriteValues(out, { odd }), "a map with a key and no value is refused");
	}

	void TestMalformed()
	{
		std::printf("malformed\n");
		List<u8> out;
		NetCodec::WriteValues(out, { MapOf({ NetValue::Text("a"), ListOf({ NetValue::Number(0.25), Vec(NetValue::Type::Vec3, 1, 2, 3) }) }), NetValue::Text("tail") });
		bool allRefused = true;
		for (u32 cut = 0; cut < out.size(); ++cut)
		{
			u32 pos = 0;
			List<NetValue> back;
			allRefused &= !NetCodec::ReadValues(out.data(), cut, pos, back);
		}
		Check(allRefused, "every cut-short message is refused");

		const u8 hugeList[] = { 1, 6, 0xFF, 0xFF };
		u32 pos = 0;
		List<NetValue> back;
		Check(!NetCodec::ReadValues(hugeList, sizeof(hugeList), pos, back), "a list claiming 65535 items in 4 bytes is refused");
		const u8 badTag[] = { 1, 99 };
		pos = 0;
		Check(!NetCodec::ReadValues(badTag, sizeof(badTag), pos, back), "an unknown tag is refused");
		List<u8> tooDeep = { 1 };
		for (int i = 0; i < 100; ++i)
		{
			tooDeep.push_back(6);
			tooDeep.push_back(1);
			tooDeep.push_back(0);
		}
		tooDeep.push_back(0);
		pos = 0;
		Check(!NetCodec::ReadValues(tooDeep.data(), static_cast<u32>(tooDeep.size()), pos, back), "nesting past the limit is refused");

		std::mt19937 rng(1234);
		for (int i = 0; i < 20000; ++i)
		{
			List<u8> noise(rng() % 64);
			for (auto& b : noise)
				b = static_cast<u8>(rng() % 14);
			pos = 0;
			NetCodec::ReadValues(noise.data(), static_cast<u32>(noise.size()), pos, back);
		}
		Check(true, "20000 random messages read without crashing");
	}
}

int main()
{
	TestKinds();
	TestLimits();
	TestMalformed();

	if (g_failures > 0)
		std::printf("%d check(s) failed\n", g_failures);
	else
		std::printf("all passed\n");
	return g_failures > 0 ? 1 : 0;
}
