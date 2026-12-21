#pragma once

#include "gauntlet/engine/core/byte_types.hpp"

// A frame profiler: nested scopes, rolled up into a call tree per frame, and time per category.
//
//   void Physics::Step()
//   {
//       PROFILE_SCOPE("Physics Step", ProfileCategory::PHYSICS);
//       ...
//       { PROFILE_SECTION("Broadphase"); ... }   // nested, counts towards its parent's category
//   }
//
// The hot path doesn't allocate: every scope site is a static, a scope writes one event to a
// fixed per-frame buffer, and Profiler::NewFrame folds the last frame into a fixed-size history.
// Only the main thread (the one calling NewFrame) records; scopes on other threads cost a check.

enum class ProfileCategory : u8
{
	INHERIT = 0, // the category of the enclosing scope
	ENGINE,      // the frame loop itself, and time no scope covers
	INPUT,
	SCRIPTS,
	PHYSICS,
	ANIMATION,
	PARTICLES,
	RENDER,
	UI,
	AUDIO,
	EDITOR,
	PRESENT,     // swapping buffers, waiting for vsync and the GPU
	COUNT
};

struct ProfileSite
{
	const char* name;
	ProfileCategory category;
};

class ProfileScope
{
public:
	explicit ProfileScope(const ProfileSite* pSite);
	~ProfileScope();
	ProfileScope(const ProfileScope&) = delete;
	ProfileScope& operator=(const ProfileScope&) = delete;
private:
	u32 m_event;
};

#define GAUNTLET_PROFILE_CAT2(a, b) a##b
#define GAUNTLET_PROFILE_CAT(a, b) GAUNTLET_PROFILE_CAT2(a, b)
#define PROFILE_SCOPE(name, category) \
	static const ProfileSite GAUNTLET_PROFILE_CAT(s_profileSite, __LINE__){ name, category }; \
	ProfileScope GAUNTLET_PROFILE_CAT(s_profileScope, __LINE__)(&GAUNTLET_PROFILE_CAT(s_profileSite, __LINE__))
#define PROFILE_FUNCTION_IN(category) PROFILE_SCOPE(__FUNCTION__, category)
#define PROFILE_FUNCTION() PROFILE_SCOPE(__FUNCTION__, ProfileCategory::INHERIT)
#define PROFILE_SECTION(name) PROFILE_SCOPE(name, ProfileCategory::INHERIT)

// One node of a frame's call tree: every call of the same scope under the same parent, merged.
struct ProfileNode
{
	const ProfileSite* site = nullptr;
	ProfileCategory category = ProfileCategory::ENGINE; // resolved: never INHERIT
	u16 depth = 0;
	u32 parent = 0;        // index in the frame's nodes; the root (0) is its own parent
	u32 firstChild = 0;    // 0: none
	u32 nextSibling = 0;   // 0: none
	u32 calls = 0;
	f32 totalMs = 0;
	f32 selfMs = 0;        // total minus the children
};

struct ProfileFrame
{
	u64 number = 0;
	f32 frameMs = 0;
	f32 categoryMs[(int)ProfileCategory::COUNT] = {}; // self time per category; adds up to frameMs
	bool overflow = false; // more scopes than the buffer holds: the tree is cut short
};

class Profiler
{
public:
	// Once a frame, at the top of the main loop: closes the last frame and starts a new one.
	static void NewFrame();

	static void Begin(const ProfileSite* pSite, u32& outEvent);
	static void End(u32 event);

	// History: frames 0 (oldest) to GetFrameCount() - 1 (the last finished frame).
	static constexpr u32 HISTORY = 300;
	static u32 GetFrameCount();
	static const ProfileFrame& GetFrame(u32 index);
	// The frame's call tree, root first (a "Frame" node covering the whole frame), or nullptr when
	// newer frames have since reused its space. outCount gets the number of nodes.
	static const ProfileNode* GetTree(u32 index, u32& outCount);

	static const char* GetCategoryName(ProfileCategory category);
	static u32 GetCategoryColor(ProfileCategory category); // ImU32, ABGR

	// Stop recording new frames, so the history holds still for inspection.
	static void SetPaused(bool paused);
	static bool IsPaused();
};
