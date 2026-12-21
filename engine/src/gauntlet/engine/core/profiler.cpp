#include "gauntlet/engine/core/profiler.hpp"

#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>

// Recording: Begin and End append to a fixed event buffer (no allocation, no lookups). NewFrame
// then folds the events into a call tree, merging repeated calls of a scope under the same parent,
// and copies the tree into a fixed ring of nodes that the history's frames point into.

namespace
{
	using Clock = std::chrono::steady_clock;
	constexpr double TICK_MS = 1000.0 * (double)Clock::period::num / (double)Clock::period::den;

	constexpr u32 EVENT_BITS = 14;
	constexpr u32 MAX_EVENTS = 1u << EVENT_BITS;     // scopes per frame
	constexpr u32 EVENT_MASK = MAX_EVENTS - 1;
	constexpr u32 MAX_DEPTH = 64;
	constexpr u32 MAX_FRAME_NODES = 4096;            // distinct (scope, parent) pairs per frame
	constexpr u32 NODE_RING = 1u << 16;              // nodes kept for the history's trees
	constexpr u32 NO_EVENT = ~0u;
	constexpr u32 NO_NODE = ~0u;

	struct Event
	{
		const ProfileSite* site;
		i64 start;
		i64 end;     // 0 while open
		u32 parent;  // event index, or NO_EVENT at the top
	};

	Event s_events[MAX_EVENTS];
	u32 s_eventCount = 0;
	bool s_overflow = false;
	u32 s_stack[MAX_DEPTH];
	u32 s_depth = 0;
	u32 s_generation = 0; // which frame's events a scope token refers to

	i64 s_frameStart = 0;
	bool s_started = false;
	bool s_paused = false;
	u64 s_frameNumber = 0;

	std::atomic<bool> s_mainSet{ false };
	std::thread::id s_mainThread;
	thread_local int t_isMain = -1;

	// Folding scratch
	ProfileNode s_scratch[MAX_FRAME_NODES];
	i64 s_ticks[MAX_FRAME_NODES];
	i64 s_childTicks[MAX_FRAME_NODES];
	u32 s_eventNode[MAX_EVENTS];

	// History
	ProfileNode s_ring[NODE_RING];
	u64 s_ringWrite = 0; // nodes ever written; position in the ring modulo NODE_RING

	struct FrameSlot
	{
		ProfileFrame frame;
		u64 firstNode = 0;
		u32 nodeCount = 0;
	};
	FrameSlot s_frames[Profiler::HISTORY];
	u32 s_frameHead = 0;  // the next slot to write
	u32 s_frameCount = 0;

	const ProfileSite s_frameSite{ "Frame", ProfileCategory::ENGINE };

	inline i64 Now()
	{
		return (i64)Clock::now().time_since_epoch().count();
	}

	inline bool OnMainThread()
	{
		if (t_isMain < 0)
		{
			if (!s_mainSet.load(std::memory_order_acquire))
				return false;
			t_isMain = std::this_thread::get_id() == s_mainThread ? 1 : 0;
		}
		return t_isMain == 1;
	}

	void Finalize(i64 now)
	{
		bool overflow = s_overflow;

		u32 count = 1;
		s_scratch[0] = ProfileNode();
		s_scratch[0].site = &s_frameSite;
		s_scratch[0].category = ProfileCategory::ENGINE;
		s_scratch[0].calls = 1;
		s_ticks[0] = now - s_frameStart;
		s_childTicks[0] = 0;

		for (u32 i = 0; i < s_eventCount; i++)
		{
			const Event& e = s_events[i];
			const u32 parentNode = e.parent == NO_EVENT ? 0 : s_eventNode[e.parent];
			if (parentNode == NO_NODE)
			{
				s_eventNode[i] = NO_NODE;
				continue;
			}

			// The same scope already called under this parent this frame?
			u32 node = s_scratch[parentNode].firstChild;
			u32 last = 0;
			while (node != 0 && s_scratch[node].site != e.site)
			{
				last = node;
				node = s_scratch[node].nextSibling;
			}
			if (node == 0)
			{
				if (count >= MAX_FRAME_NODES)
				{
					overflow = true;
					s_eventNode[i] = NO_NODE;
					continue;
				}
				node = count++;
				ProfileNode& n = s_scratch[node];
				const ProfileNode& p = s_scratch[parentNode];
				n = ProfileNode();
				n.site = e.site;
				n.category = e.site->category == ProfileCategory::INHERIT ? p.category : e.site->category;
				n.depth = (u16)(p.depth + 1);
				n.parent = parentNode;
				if (last != 0) s_scratch[last].nextSibling = node;
				else s_scratch[parentNode].firstChild = node;
				s_ticks[node] = 0;
				s_childTicks[node] = 0;
			}

			s_eventNode[i] = node;
			s_scratch[node].calls++;
			s_ticks[node] += (e.end != 0 ? e.end : now) - e.start;
		}

		// Children come after their parent: sum them up from the back.
		for (u32 n = count - 1; n > 0; n--)
			s_childTicks[s_scratch[n].parent] += s_ticks[n];

		FrameSlot& slot = s_frames[s_frameHead];
		slot.frame = ProfileFrame();
		slot.frame.number = s_frameNumber;
		slot.frame.overflow = overflow;
		slot.frame.frameMs = (f32)(s_ticks[0] * TICK_MS);
		for (u32 n = 0; n < count; n++)
		{
			ProfileNode& node = s_scratch[n];
			const i64 self = s_ticks[n] - s_childTicks[n];
			node.totalMs = (f32)(s_ticks[n] * TICK_MS);
			node.selfMs = (f32)((self > 0 ? self : 0) * TICK_MS);
			slot.frame.categoryMs[(int)node.category] += node.selfMs;
		}

		// Keep a frame's nodes in one piece: skip to the start of the ring rather than wrap.
		const u32 offset = (u32)(s_ringWrite % NODE_RING);
		if (offset + count > NODE_RING)
			s_ringWrite += NODE_RING - offset;
		std::memcpy(&s_ring[s_ringWrite % NODE_RING], s_scratch, sizeof(ProfileNode) * count);
		slot.firstNode = s_ringWrite;
		slot.nodeCount = count;
		s_ringWrite += count;

		s_frameHead = (s_frameHead + 1) % Profiler::HISTORY;
		if (s_frameCount < Profiler::HISTORY)
			s_frameCount++;
	}
}

ProfileScope::ProfileScope(const ProfileSite* pSite)
{
	Profiler::Begin(pSite, m_event);
}

ProfileScope::~ProfileScope()
{
	Profiler::End(m_event);
}

void Profiler::Begin(const ProfileSite* pSite, u32& outEvent)
{
	outEvent = NO_EVENT;
	if (!s_started || !OnMainThread())
		return;
	if (s_eventCount >= MAX_EVENTS || s_depth >= MAX_DEPTH)
	{
		s_overflow = true;
		return;
	}

	const u32 index = s_eventCount++;
	Event& e = s_events[index];
	e.site = pSite;
	e.parent = s_depth > 0 ? s_stack[s_depth - 1] : NO_EVENT;
	e.end = 0;
	s_stack[s_depth++] = index;
	outEvent = (s_generation << EVENT_BITS) | index;
	e.start = Now();
}

void Profiler::End(u32 event)
{
	if (event == NO_EVENT)
		return;
	const i64 now = Now();
	// A scope opened before the last NewFrame: its event is gone.
	if ((event >> EVENT_BITS) != (s_generation & (0xFFFFFFFFu >> EVENT_BITS)))
		return;

	const u32 index = event & EVENT_MASK;
	s_events[index].end = now;
	while (s_depth > 0)
		if (s_stack[--s_depth] == index)
			break;
}

void Profiler::NewFrame()
{
	const i64 now = Now();
	if (!s_mainSet.load(std::memory_order_relaxed))
	{
		s_mainThread = std::this_thread::get_id();
		s_mainSet.store(true, std::memory_order_release);
	}

	if (s_started && !s_paused)
	{
		Finalize(now);
		s_frameNumber++;
	}

	s_eventCount = 0;
	s_depth = 0;
	s_overflow = false;
	s_generation++;
	s_frameStart = now;
	s_started = true;
}

u32 Profiler::GetFrameCount()
{
	return s_frameCount;
}

static const FrameSlot& Slot(u32 index)
{
	return s_frames[(s_frameHead + Profiler::HISTORY - s_frameCount + index) % Profiler::HISTORY];
}

const ProfileFrame& Profiler::GetFrame(u32 index)
{
	return Slot(index).frame;
}

const ProfileNode* Profiler::GetTree(u32 index, u32& outCount)
{
	const FrameSlot& slot = Slot(index);
	outCount = 0;
	if (slot.nodeCount == 0 || s_ringWrite - slot.firstNode > NODE_RING)
		return nullptr;
	outCount = slot.nodeCount;
	return &s_ring[slot.firstNode % NODE_RING];
}

const char* Profiler::GetCategoryName(ProfileCategory category)
{
	switch (category)
	{
	case ProfileCategory::INHERIT: return "Inherit";
	case ProfileCategory::ENGINE: return "Engine";
	case ProfileCategory::INPUT: return "Input";
	case ProfileCategory::SCRIPTS: return "Scripts";
	case ProfileCategory::PHYSICS: return "Physics";
	case ProfileCategory::ANIMATION: return "Animation";
	case ProfileCategory::PARTICLES: return "Particles";
	case ProfileCategory::RENDER: return "Render";
	case ProfileCategory::UI: return "UI";
	case ProfileCategory::AUDIO: return "Audio";
	case ProfileCategory::EDITOR: return "Editor";
	case ProfileCategory::PRESENT: return "Present";
	default: return "?";
	}
}

u32 Profiler::GetCategoryColor(ProfileCategory category)
{
	// ABGR, as ImGui's IM_COL32 packs it
	constexpr auto rgb = [](u32 r, u32 g, u32 b) { return 0xFF000000u | (b << 16) | (g << 8) | r; };
	switch (category)
	{
	case ProfileCategory::ENGINE: return rgb(140, 140, 150);
	case ProfileCategory::INPUT: return rgb(230, 200, 90);
	case ProfileCategory::SCRIPTS: return rgb(170, 120, 230);
	case ProfileCategory::PHYSICS: return rgb(90, 190, 120);
	case ProfileCategory::ANIMATION: return rgb(240, 140, 70);
	case ProfileCategory::PARTICLES: return rgb(240, 100, 140);
	case ProfileCategory::RENDER: return rgb(80, 150, 240);
	case ProfileCategory::UI: return rgb(80, 210, 210);
	case ProfileCategory::AUDIO: return rgb(200, 220, 100);
	case ProfileCategory::EDITOR: return rgb(110, 110, 200);
	case ProfileCategory::PRESENT: return rgb(90, 90, 100);
	default: return rgb(255, 255, 255);
	}
}

void Profiler::SetPaused(bool paused)
{
	s_paused = paused;
}

bool Profiler::IsPaused()
{
	return s_paused;
}
