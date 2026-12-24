#pragma once

#include <gauntlet/engine/core/byte_types.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/string.hpp>

#include <deque>
#include <functional>

// Players' input from a client to the host (see MULTIPLAYER_PLAN.md): every frame, each action's
// strength and the named vectors the game set for each of the client's players (Players::SetVector:
// where the mouse points, a camera's yaw and pitch, whatever the game needs to send). Sent unreliable, each message repeating
// the last few frames, so a lost packet costs nothing; the host keeps the newest state and
// remembers presses that began in frames it only saw afterwards, so a tap between two of its
// frames still counts.
//
// Actions are sent by position in a list both sides agree on (the input map's action names,
// sorted: the session checks they match), as a byte each. Vector names go once per message, in a
// table the vectors refer to by position.

struct PlayerVector
{
	String name;
	f32 x = 0.0f, y = 0.0f, z = 0.0f;
};

struct PlayerInputFrame
{
	u8 slot = 0;
	List<PlayerVector> vectors;
	List<f32> strengths; // 0..1 per action
};

class InputStreamWriter
{
public:
	static constexpr int History = 4;
	// What one message carries at most: names in its table (longer names are cut), and vectors
	// per player (more are left out).
	static constexpr int MaxNames = 32;
	static constexpr int MaxNameLength = 63;
	static constexpr int MaxVectors = 16;

	// Adds this frame's input of every local player and returns the message: this frame and up
	// to History - 1 before it, as many as fit in maxSize bytes.
	List<u8> Write(const List<PlayerInputFrame>& players, u32 maxSize);
	void Reset();

private:
	u32 m_frame = 0;
	std::deque<std::pair<u32, List<PlayerInputFrame>>> m_history; // newest first
};

// One remote player's input as the host has it.
struct RemoteInputState
{
	bool known = false;
	List<PlayerVector> vectors; // the newest value of each name the sender has set
	List<f32> strengths;
	List<u8> pressedSince; // per action: went from 0 to pressed in a frame not yet shown
};

class InputStreamReader
{
public:
	static constexpr int MaxSlots = 8;

	// Reads a message from one sender; frames it already had are skipped, and only slots
	// owns(slot) allows are taken. False when the message is broken.
	bool Read(u32 sender, const u8* data, u32 size, const std::function<bool(int slot)>& owns);
	RemoteInputState& Get(int slot) { return m_slots[slot]; }
	void ForgetSlot(int slot);
	void ForgetSender(u32 sender);
	void Reset();

private:
	struct Sender
	{
		u32 id = 0;
		u32 lastFrame = 0;
		bool any = false;
	};

	Sender& SenderOf(u32 id);

	RemoteInputState m_slots[MaxSlots];
	List<Sender> m_senders;
};
