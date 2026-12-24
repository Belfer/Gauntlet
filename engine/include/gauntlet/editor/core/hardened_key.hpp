#pragma once

#include <gauntlet/engine/core/pack.hpp>

// Generates a project's key code for a hardened player (runtime/player_key.cpp, CMake
// GAUNTLET_HARDENED_KEY): a C source that recovers the pack key with a program made for that game.
//
// The key is never stored. What's stored is the result of running a random program backwards over
// it: 24 to 40 steps drawn from xor, add, multiply (odd constants), rotate, permute, and mixing
// bytes into each other, each over a random set of bytes with its own constants. The stored bytes
// are split into pieces of random sizes under random names, in random order; the steps are spread
// over a random number of functions as straight-line code with their constants inline, so there's
// no table to find and no shape two games share. The pieces are volatile, so the compiler can't
// work the key out at build time and leave it in the binary. The recovered key is wiped from the
// stack once copied out.
//
// It stops a tool written against one Gauntlet game from opening the next; each game needs its own
// reverse engineering. It doesn't hide the key from someone who runs the game under a debugger.
namespace HardenedKey
{
	// The marker before the key check in a hardened player, so the packager can tell which key a
	// player was built with (the check is in the pack header anyway; it isn't secret).
	constexpr size_t INFO_MARKER_SIZE = 16;

	struct Step
	{
		enum Kind : u8 { XOR_CONST, ADD_CONST, MUL_ODD, ROTATE, PERMUTE, XOR_BYTE, ADD_BYTE };
		Kind kind = XOR_CONST;
		u8 bytes[32] = {};	// constants, rotations (1..7) or the permutation
		bool on[32] = {};	// which bytes the step touches (the const, mul and rotate kinds)
		u8 to = 0, from = 0;	// the byte kinds
	};

	struct Program
	{
		u8 stored[32] = {};	// what the code holds: the key run backwards through the steps
		List<Step> steps;	// run forwards over stored, they give the key
	};

	// A new random program for a key.
	Program Make(const Pack::Key& key);
	// Runs a program forwards: what the generated code computes. For the self-test.
	Pack::Key Run(const Program& program);
	// The C source for a program.
	String Emit(const Program& program, const Pack::Key& key);

	// Writes the project's key code to a file: its pack key (made, and saved for this user, if it
	// has none yet). False with the reason in error.
	bool Write(const String& path, String& error);

	// The key check a hardened player was built with, read from its bytes. False if it isn't one.
	bool ReadPlayerCheck(const List<char>& executable, u32& check);
}
