#include "gauntlet/engine/network/input_stream.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

// [newest frame u32][frame count u8][action count u8], then each frame from the newest back:
// [player count u8], each [slot u8][aim x f32][aim y f32][a strength byte per action].

namespace
{
	void PutU32(List<u8>& out, u32 v)
	{
		for (int i = 0; i < 4; ++i)
			out.push_back(static_cast<u8>(v >> (8 * i)));
	}

	void PutF32(List<u8>& out, f32 v)
	{
		u32 bits;
		std::memcpy(&bits, &v, 4);
		PutU32(out, bits);
	}

	u8 ToByte(f32 strength)
	{
		const f32 s = std::clamp(strength, 0.0f, 1.0f);
		// Anything pressed stays pressed: at least 1.
		return s > 0.0f ? static_cast<u8>(std::max(1.0f, std::round(s * 255.0f))) : 0;
	}

	u32 FrameSize(const List<PlayerInputFrame>& players, u32 actions)
	{
		return 1 + static_cast<u32>(players.size()) * (9 + actions);
	}

	struct Reader
	{
		const u8* data;
		u32 size;
		u32 pos = 0;
		bool ok = true;

		bool Has(u32 n) { if (pos + n > size) ok = false; return ok; }
		u8 U8() { return Has(1) ? data[pos++] : 0; }
		u32 U32()
		{
			if (!Has(4))
				return 0;
			u32 v = 0;
			for (int i = 0; i < 4; ++i)
				v |= static_cast<u32>(data[pos + i]) << (8 * i);
			pos += 4;
			return v;
		}
		f32 F32()
		{
			const u32 bits = U32();
			f32 v;
			std::memcpy(&v, &bits, 4);
			return std::isfinite(v) ? v : 0.0f;
		}
	};
}

List<u8> InputStreamWriter::Write(const List<PlayerInputFrame>& players, u32 maxSize)
{
	m_history.emplace_front(++m_frame, players);
	while (m_history.size() > History)
		m_history.pop_back();

	u32 actions = 0;
	for (const auto& p : players)
		actions = std::max<u32>(actions, static_cast<u32>(p.strengths.size()));
	actions = std::min<u32>(actions, 255);

	// As many frames as fit, newest first; older frames with another action count are left out.
	u32 size = 6;
	u8 count = 0;
	for (const auto& [frame, ps] : m_history)
	{
		bool sameActions = true;
		for (const auto& p : ps)
			sameActions &= p.strengths.size() == actions || p.strengths.empty();
		if (!sameActions || size + FrameSize(ps, actions) > maxSize)
			break;
		size += FrameSize(ps, actions);
		++count;
	}

	List<u8> out;
	out.reserve(size);
	PutU32(out, m_frame);
	out.push_back(count);
	out.push_back(static_cast<u8>(actions));
	for (u8 i = 0; i < count; ++i)
	{
		const auto& ps = m_history[i].second;
		out.push_back(static_cast<u8>(ps.size()));
		for (const auto& p : ps)
		{
			out.push_back(p.slot);
			PutF32(out, p.aimX);
			PutF32(out, p.aimY);
			for (u32 a = 0; a < actions; ++a)
				out.push_back(a < p.strengths.size() ? ToByte(p.strengths[a]) : 0);
		}
	}
	return out;
}

void InputStreamWriter::Reset()
{
	m_frame = 0;
	m_history.clear();
}

InputStreamReader::Sender& InputStreamReader::SenderOf(u32 id)
{
	for (auto& s : m_senders)
		if (s.id == id)
			return s;
	m_senders.push_back({ id, 0, false });
	return m_senders.back();
}

bool InputStreamReader::Read(u32 sender, const u8* data, u32 size, const std::function<bool(int slot)>& owns)
{
	Reader r { data, size };
	const u32 newest = r.U32();
	const u8 count = r.U8();
	const u8 actions = r.U8();
	if (!r.ok || count == 0)
		return r.ok;

	// Parse every frame first (newest first in the message), then apply the new ones oldest first.
	struct Frame
	{
		u32 number;
		List<PlayerInputFrame> players;
	};
	List<Frame> frames(count);
	for (u8 i = 0; i < count; ++i)
	{
		frames[i].number = newest - i;
		const u8 n = r.U8();
		for (u8 j = 0; j < n && r.ok; ++j)
		{
			PlayerInputFrame p;
			p.slot = r.U8();
			p.aimX = r.F32();
			p.aimY = r.F32();
			if (!r.Has(actions))
				break;
			p.strengths.resize(actions);
			for (u8 a = 0; a < actions; ++a)
				p.strengths[a] = data[r.pos + a] / 255.0f;
			r.pos += actions;
			frames[i].players.push_back(std::move(p));
		}
		if (!r.ok)
			return false;
	}

	Sender& from = SenderOf(sender);
	for (int i = count - 1; i >= 0; --i)
	{
		const Frame& f = frames[i];
		// Frame numbers only go up; a gap of more than half the range means a restarted sender.
		if (from.any && static_cast<i32>(f.number - from.lastFrame) <= 0)
			continue;
		from.any = true;
		from.lastFrame = f.number;
		for (const auto& p : f.players)
		{
			if (p.slot >= MaxSlots || !owns(p.slot))
				continue;
			RemoteInputState& s = m_slots[p.slot];
			if (s.strengths.size() != p.strengths.size())
			{
				s.strengths.assign(p.strengths.size(), 0.0f);
				s.pressedSince.assign(p.strengths.size(), 0);
			}
			for (size_t a = 0; a < p.strengths.size(); ++a)
			{
				if (s.strengths[a] <= 0.0f && p.strengths[a] > 0.0f)
					s.pressedSince[a] = 1;
				s.strengths[a] = p.strengths[a];
			}
			s.aimX = p.aimX;
			s.aimY = p.aimY;
			s.known = true;
		}
	}
	return true;
}

void InputStreamReader::ForgetSlot(int slot)
{
	if (slot >= 0 && slot < MaxSlots)
		m_slots[slot] = RemoteInputState{};
}

void InputStreamReader::ForgetSender(u32 sender)
{
	m_senders.erase(std::remove_if(m_senders.begin(), m_senders.end(), [&](const Sender& s) { return s.id == sender; }), m_senders.end());
}

void InputStreamReader::Reset()
{
	for (auto& s : m_slots)
		s = RemoteInputState{};
	m_senders.clear();
}
