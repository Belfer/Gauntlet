// The key an executable opens encrypted packs with (Pack::PlayerKey). Compiled into each executable
// rather than the engine library, so a hardened player can have its own.
//
// Standard player (and the editor): a key slot the packager writes the project's key into, masked.
// Every standard player has the same slot, so a tool that reads it works on every game.
//
// Hardened player (GAUNTLET_HARDENED_KEY, a project's generated key code; see hardened_key.cpp in the
// editor): there is no slot. The key is recovered by code generated for that game alone, from
// pieces spread through it and a sequence of operations no other game shares, so a tool written for
// one game doesn't open the next.
#include <gauntlet/engine/core/pack.hpp>

#include <monocypher.h>

#if defined(GAUNTLET_HARDENED_KEY)

extern "C" bool GauntletHardenedKey(unsigned char out[32]);

Pack::Key Pack::PlayerKey()
{
	Key key;
	key.valid = GauntletHardenedKey(key.bytes);
	return key;
}

bool Pack::IsHardenedPlayer()
{
	return true;
}

#else

// Volatile, so the compiler reads the bytes the packager wrote instead of the zeros it built.
extern "C" volatile u8 g_gauntletKeySlot[Pack::SLOT_SIZE] = {
	0xC7, 0x3A, 'G', 'K', 'e', 'y', 'S', 'l', 'o', 't', 0x91, 0x5E, 0x02, 0xD4, 0x6B, 0xA8 };

Pack::Key Pack::PlayerKey()
{
	u8 slot[Pack::SLOT_SIZE];
	for (size_t i = 0; i < Pack::SLOT_SIZE; i++)
		slot[i] = g_gauntletKeySlot[i];
	Key key = KeyFromSlotBytes(slot);
	crypto_wipe(slot, sizeof(slot));
	return key;
}

bool Pack::IsHardenedPlayer()
{
	return false;
}

#endif
