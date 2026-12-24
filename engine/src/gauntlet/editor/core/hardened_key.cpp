#include "gauntlet/editor/core/hardened_key.hpp"
#include "gauntlet/editor/core/packager.hpp"

#include <gauntlet/engine/core/secrets.hpp>

#include <monocypher.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <set>

namespace fs = std::filesystem;

namespace
{
	// The hardened player's info marker, xor 0x5A (see ReadPlayerCheck).
	constexpr u8 INFO_MARKER_X[HardenedKey::INFO_MARKER_SIZE] = {
		0x4E ^ 0x5A, 0xB2 ^ 0x5A, 'G' ^ 0x5A, 'H' ^ 0x5A, 'a' ^ 0x5A, 'r' ^ 0x5A, 'd' ^ 0x5A, 'e' ^ 0x5A,
		'n' ^ 0x5A, 'e' ^ 0x5A, 'd' ^ 0x5A, 0x17 ^ 0x5A, 0xE9 ^ 0x5A, 0x33 ^ 0x5A, 0x8C ^ 0x5A, 0x05 ^ 0x5A };

	u8 Rotl(u8 v, int r) { return static_cast<u8>((v << r) | (v >> (8 - r))); }
	u8 Rotr(u8 v, int r) { return static_cast<u8>((v >> r) | (v << (8 - r))); }

	// The inverse of an odd number mod 256.
	u8 InverseOdd(u8 a)
	{
		u8 x = a;	// Newton's iteration: each step doubles the correct low bits
		for (int i = 0; i < 4; i++)
			x = static_cast<u8>(x * (2 - a * x));
		return x;
	}

	struct Rng
	{
		std::mt19937_64 engine;
		Rng()
		{
			u64 seed[4];
			Pack::RandomBytes(seed, sizeof(seed));
			std::seed_seq seq{ u32(seed[0]), u32(seed[0] >> 32), u32(seed[1]), u32(seed[1] >> 32), u32(seed[2]), u32(seed[2] >> 32), u32(seed[3]), u32(seed[3] >> 32) };
			engine.seed(seq);
		}
		int Int(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(engine); }
		u8 Byte() { return static_cast<u8>(Int(0, 255)); }
	};

	void Forward(const HardenedKey::Step& step, u8 s[32])
	{
		using Step = HardenedKey::Step;
		switch (step.kind)
		{
		case Step::XOR_CONST: for (int i = 0; i < 32; i++) if (step.on[i]) s[i] ^= step.bytes[i]; break;
		case Step::ADD_CONST: for (int i = 0; i < 32; i++) if (step.on[i]) s[i] = static_cast<u8>(s[i] + step.bytes[i]); break;
		case Step::MUL_ODD: for (int i = 0; i < 32; i++) if (step.on[i]) s[i] = static_cast<u8>(s[i] * step.bytes[i]); break;
		case Step::ROTATE: for (int i = 0; i < 32; i++) if (step.on[i]) s[i] = Rotl(s[i], step.bytes[i]); break;
		case Step::PERMUTE: { u8 t[32]; for (int i = 0; i < 32; i++) t[i] = s[step.bytes[i]]; std::memcpy(s, t, 32); break; }
		case Step::XOR_BYTE: s[step.to] ^= s[step.from]; break;
		case Step::ADD_BYTE: s[step.to] = static_cast<u8>(s[step.to] + s[step.from]); break;
		}
	}

	void Backward(const HardenedKey::Step& step, u8 s[32])
	{
		using Step = HardenedKey::Step;
		switch (step.kind)
		{
		case Step::XOR_CONST: for (int i = 0; i < 32; i++) if (step.on[i]) s[i] ^= step.bytes[i]; break;
		case Step::ADD_CONST: for (int i = 0; i < 32; i++) if (step.on[i]) s[i] = static_cast<u8>(s[i] - step.bytes[i]); break;
		case Step::MUL_ODD: for (int i = 0; i < 32; i++) if (step.on[i]) s[i] = static_cast<u8>(s[i] * InverseOdd(step.bytes[i])); break;
		case Step::ROTATE: for (int i = 0; i < 32; i++) if (step.on[i]) s[i] = Rotr(s[i], step.bytes[i]); break;
		case Step::PERMUTE: { u8 t[32]; for (int i = 0; i < 32; i++) t[step.bytes[i]] = s[i]; std::memcpy(s, t, 32); break; }
		case Step::XOR_BYTE: s[step.to] ^= s[step.from]; break;
		case Step::ADD_BYTE: s[step.to] = static_cast<u8>(s[step.to] - s[step.from]); break;
		}
	}

	String Hex2(u8 v)
	{
		char buffer[8];
		std::snprintf(buffer, sizeof(buffer), "0x%02X", v);
		return buffer;
	}

	// A fresh identifier: a letter and six hex digits.
	String Name(Rng& rng, std::set<String>& used)
	{
		static const char* LETTERS = "abcdefghjkmnpqrstuvwxyz";
		for (;;)
		{
			char buffer[16];
			std::snprintf(buffer, sizeof(buffer), "%c%06x", LETTERS[rng.Int(0, 22)], static_cast<unsigned>(rng.Int(0, 0xFFFFFF)));
			if (used.insert(buffer).second)
				return buffer;
		}
	}
}

HardenedKey::Program HardenedKey::Make(const Pack::Key& key)
{
	Rng rng;
	Program program;
	const int count = rng.Int(24, 40);
	for (int n = 0; n < count; n++)
	{
		Step step;
		step.kind = static_cast<Step::Kind>(rng.Int(0, 6));
		switch (step.kind)
		{
		case Step::PERMUTE:
		{
			for (int i = 0; i < 32; i++) step.bytes[i] = static_cast<u8>(i);
			std::shuffle(step.bytes, step.bytes + 32, rng.engine);
			break;
		}
		case Step::XOR_BYTE:
		case Step::ADD_BYTE:
			step.to = static_cast<u8>(rng.Int(0, 31));
			do step.from = static_cast<u8>(rng.Int(0, 31)); while (step.from == step.to);
			break;
		default:
		{
			// A random set of bytes, never empty.
			const int density = rng.Int(30, 90);
			bool any = false;
			for (int i = 0; i < 32; i++)
			{
				step.on[i] = rng.Int(0, 99) < density;
				any = any || step.on[i];
				if (step.kind == Step::MUL_ODD) step.bytes[i] = static_cast<u8>(rng.Byte() | 1);
				else if (step.kind == Step::ROTATE) step.bytes[i] = static_cast<u8>(rng.Int(1, 7));
				else step.bytes[i] = static_cast<u8>(rng.Int(1, 255));
			}
			if (!any)
				step.on[rng.Int(0, 31)] = true;
			break;
		}
		}
		program.steps.push_back(step);
	}

	u8 s[32];
	std::memcpy(s, key.bytes, 32);
	for (auto it = program.steps.rbegin(); it != program.steps.rend(); ++it)
		Backward(*it, s);
	std::memcpy(program.stored, s, 32);
	crypto_wipe(s, sizeof(s));
	return program;
}

Pack::Key HardenedKey::Run(const Program& program)
{
	Pack::Key key;
	std::memcpy(key.bytes, program.stored, 32);
	for (const auto& step : program.steps)
		Forward(step, key.bytes);
	key.valid = true;
	return key;
}

String HardenedKey::Emit(const Program& program, const Pack::Key& key)
{
	Rng rng;
	std::set<String> used;
	String out;
	out += "// A hardened player's key code, generated by GauntletEditor --harden. It holds the project's pack\n";
	out += "// key, obfuscated: keep it out of version control. Build with -DGAUNTLET_HARDENED_KEY=<this file>.\n";
	out += "// Generate it again (a new program each time) after the pack key changes.\n\n";

	// The stored bytes, in pieces of random sizes, declared in random order.
	struct Piece { String name; int first; int size; };
	List<Piece> pieces;
	for (int i = 0; i < 32;)
	{
		const int size = std::min(32 - i, rng.Int(2, 7));
		pieces.push_back({ Name(rng, used), i, size });
		i += size;
	}
	List<Piece> declared = pieces;
	std::shuffle(declared.begin(), declared.end(), rng.engine);
	for (const auto& piece : declared)
	{
		out += "static volatile const unsigned char " + piece.name + "[" + std::to_string(piece.size) + "] = { ";
		for (int j = 0; j < piece.size; j++)
			out += Hex2(program.stored[piece.first + j]) + (j + 1 < piece.size ? ", " : " ");
		out += "};\n";
	}

	// Which key this player has: the check the pack header carries too.
	const u32 check = key.Check();
	out += "\nextern \"C\" volatile const unsigned char g_gauntletHardenedInfo[24] = { ";
	for (size_t i = 0; i < INFO_MARKER_SIZE; i++)
		out += Hex2(INFO_MARKER_X[i] ^ 0x5A) + ", ";
	for (int i = 0; i < 4; i++)
		out += Hex2(static_cast<u8>(check >> (8 * i))) + ", ";
	out += "0, 0, 0, 0 };\n\n";

	// The steps, spread over functions.
	const int groups = std::min<int>(static_cast<int>(program.steps.size()), rng.Int(2, 6));
	List<String> functions;
	size_t next = 0;
	for (int g = 0; g < groups; g++)
	{
		const size_t end = g + 1 == groups ? program.steps.size() : next + (program.steps.size() - next) / static_cast<size_t>(groups - g);
		const String name = Name(rng, used);
		functions.push_back(name);
		out += "static void " + name + "(unsigned char* s)\n{\n";
		for (; next < end; next++)
		{
			const Step& step = program.steps[next];
			switch (step.kind)
			{
			case Step::XOR_CONST:
				for (int i = 0; i < 32; i++)
					if (step.on[i]) out += "\ts[" + std::to_string(i) + "] = (unsigned char)(s[" + std::to_string(i) + "] ^ " + Hex2(step.bytes[i]) + "u);\n";
				break;
			case Step::ADD_CONST:
				for (int i = 0; i < 32; i++)
					if (step.on[i]) out += "\ts[" + std::to_string(i) + "] = (unsigned char)(s[" + std::to_string(i) + "] + " + Hex2(step.bytes[i]) + "u);\n";
				break;
			case Step::MUL_ODD:
				for (int i = 0; i < 32; i++)
					if (step.on[i]) out += "\ts[" + std::to_string(i) + "] = (unsigned char)(s[" + std::to_string(i) + "] * " + Hex2(step.bytes[i]) + "u);\n";
				break;
			case Step::ROTATE:
				for (int i = 0; i < 32; i++)
					if (step.on[i])
					{
						const String b = "s[" + std::to_string(i) + "]";
						const int r = step.bytes[i];
						out += "\t" + b + " = (unsigned char)((" + b + " << " + std::to_string(r) + ") | (" + b + " >> " + std::to_string(8 - r) + "));\n";
					}
				break;
			case Step::PERMUTE:
			{
				const String t = Name(rng, used);
				out += "\t{\n\t\tunsigned char " + t + "[32];\n";
				for (int i = 0; i < 32; i++)
					out += "\t\t" + t + "[" + std::to_string(i) + "] = s[" + std::to_string(step.bytes[i]) + "];\n";
				out += "\t\tfor (int i = 0; i < 32; ++i) s[i] = " + t + "[i];\n\t}\n";
				break;
			}
			case Step::XOR_BYTE:
				out += "\ts[" + std::to_string(step.to) + "] = (unsigned char)(s[" + std::to_string(step.to) + "] ^ s[" + std::to_string(step.from) + "]);\n";
				break;
			case Step::ADD_BYTE:
				out += "\ts[" + std::to_string(step.to) + "] = (unsigned char)(s[" + std::to_string(step.to) + "] + s[" + std::to_string(step.from) + "]);\n";
				break;
			}
		}
		out += "}\n\n";
	}

	// Gather the pieces (in random order), run the steps, copy out, wipe.
	out += "extern \"C\" bool GauntletHardenedKey(unsigned char out[32])\n{\n";
	out += "\tif (g_gauntletHardenedInfo[0] != " + Hex2(INFO_MARKER_X[0] ^ 0x5A) + ")\n\t\treturn false;\n";
	out += "\tunsigned char s[32];\n";
	List<std::pair<int, String>> loads;
	for (const auto& piece : pieces)
		for (int j = 0; j < piece.size; j++)
			loads.emplace_back(piece.first + j, piece.name + "[" + std::to_string(j) + "]");
	std::shuffle(loads.begin(), loads.end(), rng.engine);
	for (const auto& [index, source] : loads)
		out += "\ts[" + std::to_string(index) + "] = " + source + ";\n";
	for (const auto& name : functions)
		out += "\t" + name + "(s);\n";
	out += "\tfor (int i = 0; i < 32; ++i) out[i] = s[i];\n";
	out += "\tvolatile unsigned char* wipe = s;\n\tfor (int i = 0; i < 32; ++i) wipe[i] = 0;\n";
	out += "\treturn true;\n}\n";
	return out;
}

bool HardenedKey::Write(const String& path, String& error)
{
	Pack::Key key;
	if (!Packager::ProjectKey(key, error))
		return false;
	const Program program = Make(key);
	const Pack::Key back = Run(program);
	if (std::memcmp(back.bytes, key.bytes, 32) != 0)
	{
		error = "the generated program doesn't give the key back (a generator bug)";
		return false;
	}
	const String source = Emit(program, key);
	std::error_code ec;
	const fs::path target = fs::u8path(path);
	if (target.has_parent_path())
		fs::create_directories(target.parent_path(), ec);
	std::ofstream out(target, std::ios::binary | std::ios::trunc);
	if (!out || !(out << source))
	{
		error = "can't write " + path;
		return false;
	}
	return true;
}

bool HardenedKey::ReadPlayerCheck(const List<char>& exe, u32& check)
{
	u8 marker[INFO_MARKER_SIZE];
	for (size_t i = 0; i < INFO_MARKER_SIZE; i++)
		marker[i] = INFO_MARKER_X[i] ^ 0x5A;
	for (size_t i = 0; i + INFO_MARKER_SIZE + 4 <= exe.size(); i++)
	{
		if (static_cast<u8>(exe[i]) == marker[0] && std::memcmp(exe.data() + i, marker, INFO_MARKER_SIZE) == 0)
		{
			const char* p = exe.data() + i + INFO_MARKER_SIZE;
			check = Pack::GetU32(p);
			return true;
		}
	}
	return false;
}
