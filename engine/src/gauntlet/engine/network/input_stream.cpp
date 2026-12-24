#include "gauntlet/engine/network/input_stream.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

// [newest frame u32][frame count u8][action count u8][name count u8][each name: length u8, bytes],
// then each frame from the newest back: [player count u8], each [slot u8][vector count u8]
// [each vector: name index u8, x f32, y f32, z f32][a strength byte per action].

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

	int IndexOf(const List<String>& names, const String& name)
	{
		for (SizeType i = 0; i < names.size(); ++i)
			if (names[i] == name)
				return static_cast<int>(i);
		return -1;
	}

	String TableName(const String& name)
	{
		return name.substr(0, InputStreamWriter::MaxNameLength);
	}

	// The vectors of a player that go in a message with this name table, by their index in it.
	List<std::pair<u8, const PlayerVector*>> VectorsToSend(const PlayerInputFrame& p, const List<String>& names)
	{
		List<std::pair<u8, const PlayerVector*>> out;
		for (const auto& v : p.vectors)
		{
			if (static_cast<int>(out.size()) >= InputStreamWriter::MaxVectors)
				break;
			const int index = IndexOf(names, TableName(v.name));
			if (index >= 0)
				out.emplace_back(static_cast<u8>(index), &v);
		}
		return out;
	}

	u32 FrameSize(const List<PlayerInputFrame>& players, u32 actions, const List<String>& names)
	{
		u32 size = 1;
		for (const auto& p : players)
			size += 2 + actions + 13 * static_cast<u32>(VectorsToSend(p, names).size());
		return size;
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

	// The vector names of every frame that may go, newest first.
	List<String> names;
	for (const auto& [frame, ps] : m_history)
		for (const auto& p : ps)
			for (const auto& v : p.vectors)
			{
				const String name = TableName(v.name);
				if (static_cast<int>(names.size()) < MaxNames && IndexOf(names, name) < 0)
					names.push_back(name);
			}

	// As many frames as fit, newest first; older frames with another action count are left out.
	u32 size = 7;
	for (const auto& name : names)
		size += 1 + static_cast<u32>(name.size());
	u8 count = 0;
	for (const auto& [frame, ps] : m_history)
	{
		bool sameActions = true;
		for (const auto& p : ps)
			sameActions &= p.strengths.size() == actions || p.strengths.empty();
		const u32 frameSize = FrameSize(ps, actions, names);
		if (!sameActions || size + frameSize > maxSize)
			break;
		size += frameSize;
		++count;
	}

	List<u8> out;
	out.reserve(size);
	PutU32(out, m_frame);
	out.push_back(count);
	out.push_back(static_cast<u8>(actions));
	out.push_back(static_cast<u8>(names.size()));
	for (const auto& name : names)
	{
		out.push_back(static_cast<u8>(name.size()));
		out.insert(out.end(), name.begin(), name.end());
	}
	for (u8 i = 0; i < count; ++i)
	{
		const auto& ps = m_history[i].second;
		out.push_back(static_cast<u8>(ps.size()));
		for (const auto& p : ps)
		{
			out.push_back(p.slot);
			const auto vectors = VectorsToSend(p, names);
			out.push_back(static_cast<u8>(vectors.size()));
			for (const auto& [index, v] : vectors)
			{
				out.push_back(index);
				PutF32(out, v->x);
				PutF32(out, v->y);
				PutF32(out, v->z);
			}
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
	const u8 nameCount = r.U8();
	List<String> names(nameCount);
	for (u8 i = 0; i < nameCount && r.ok; ++i)
	{
		const u8 length = r.U8();
		if (!r.Has(length))
			break;
		names[i].assign(reinterpret_cast<const char*>(data + r.pos), length);
		r.pos += length;
	}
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
			const u8 vectors = r.U8();
			for (u8 k = 0; k < vectors && r.ok; ++k)
			{
				const u8 index = r.U8();
				PlayerVector v;
				v.x = r.F32();
				v.y = r.F32();
				v.z = r.F32();
				if (index >= names.size())
				{
					r.ok = false; // names a vector the table doesn't have
					break;
				}
				v.name = names[index];
				p.vectors.push_back(std::move(v));
			}
			if (!r.ok || !r.Has(actions))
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
			for (const auto& v : p.vectors)
			{
				auto it = std::find_if(s.vectors.begin(), s.vectors.end(), [&](const PlayerVector& have) { return have.name == v.name; });
				if (it != s.vectors.end())
					*it = v;
				else if (static_cast<int>(s.vectors.size()) < InputStreamWriter::MaxNames)
					s.vectors.push_back(v);
			}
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
