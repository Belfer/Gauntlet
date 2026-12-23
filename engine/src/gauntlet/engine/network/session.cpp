#include "gauntlet/engine/network/session.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>

// Session messages: [kind u8][payload], little-endian, on the control channel (reliable, ordered).
//
//   JOIN     client -> host   engine str, game str, rpc hash u32, input hash u32, n u8, n x device i8
//   WELCOME  host -> client   the client's peer id u32
//   REFUSE   host -> client   reason str (the host closes the connection a moment later)
//   ROSTER   host -> clients  max players u8, n u8, n x peer u32, m u8, m x (slot u8, peer u32, device i8)
//   ADD      client -> host   device i8: one more player of the client's
//   REMOVE   client -> host   slot u8: one of the client's players leaves
//
// A str is a u16 length and its bytes. Game messages are [kind >= FirstGameKind][bytes].
//
// A game message too big for one transport message goes as pieces, reliable and ordered on its
// channel: [PIECE][more u8: 1, or 0 for the last][part of [kind][bytes]]. Nothing else can come
// between them on that channel, so the receiver joins them up and handles the whole.

namespace
{
	enum Kind : u8
	{
		JOIN = 1,
		WELCOME = 2,
		REFUSE = 3,
		ROSTER = 4,
		ADD = 5,
		REMOVE = 6,
		PIECE = 7,
	};

	constexpr u32 PIECE_HEADER = 2;

	// A joiner that connected but never said who it is is dropped after this long.
	constexpr u64 JOIN_WAIT_MS = 5000;
	// A refused joiner gets this long to read why before the connection closes.
	constexpr u64 REFUSE_LINGER_MS = 1000;

	u64 NowMs()
	{
		using namespace std::chrono;
		return static_cast<u64>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
	}

	struct Writer
	{
		List<u8> bytes;

		explicit Writer(u8 kind) { bytes.push_back(kind); }
		void U8(u8 v) { bytes.push_back(v); }
		void I8(i32 v) { U8(static_cast<u8>(static_cast<i8>(v))); }
		void U16(u16 v) { U8(static_cast<u8>(v)); U8(static_cast<u8>(v >> 8)); }
		void U32(u32 v) { U16(static_cast<u16>(v)); U16(static_cast<u16>(v >> 16)); }
		void Str(const String& s)
		{
			const u16 n = static_cast<u16>(std::min<size_t>(s.size(), 512));
			U16(n);
			bytes.insert(bytes.end(), s.begin(), s.begin() + n);
		}
	};

	struct Reader
	{
		const List<u8>& data;
		u32 pos = 1; // past the kind
		bool ok = true;

		explicit Reader(const List<u8>& d) : data(d) {}
		bool Has(u32 n) { if (pos + n > data.size()) ok = false; return ok; }
		u8 U8() { return Has(1) ? data[pos++] : 0; }
		i32 I8() { return static_cast<i8>(U8()); }
		u16 U16() { const u16 lo = U8(); const u16 hi = U8(); return static_cast<u16>(lo | (hi << 8)); }
		u32 U32() { const u32 lo = U16(); const u32 hi = U16(); return lo | (hi << 16); }
		String Str()
		{
			const u16 n = U16();
			if (!Has(n))
				return "";
			String s(reinterpret_cast<const char*>(data.data()) + pos, n);
			pos += n;
			return s;
		}
	};

	// Transport reasons, as a joiner should read them.
	String DescribeJoinFailure(const String& reason)
	{
		if (reason == "no answer")
			return "no game answered at that address";
		if (reason == "full")
			return "the game is full";
		if (reason == "closed by the other side" || reason == "refused" || reason == "closed")
			return "the host closed the connection";
		return reason;
	}

	String DescribeDisconnect(const String& reason)
	{
		if (reason == "closed by the other side" || reason == "refused" || reason == "closed")
			return "the host ended the game";
		if (reason == "timed out")
			return "lost the connection to the host";
		return reason;
	}
}

Session::Session(std::unique_ptr<Transport> transport) : m_transport(std::move(transport)) {}

Session::~Session()
{
	Leave();
}

bool Session::Host(const TransportConfig& config, const SessionInfo& info, int maxPlayers)
{
	Leave();
	m_lastError.clear();
	if (!m_transport->Start(config))
	{
		m_lastError = "couldn't open the port";
		return false;
	}
	m_info = info;
	m_state = State::Host;
	m_localPeer = HOST_PEER;
	m_maxPlayers = std::clamp(maxPlayers, 1, MaxSlots);
	m_peers = { HOST_PEER };
	Changed();
	return true;
}

bool Session::Join(const TransportConfig& config, const String& address, const SessionInfo& info, const List<i32>& devices)
{
	Leave();
	m_lastError.clear();
	if (!m_transport->Start(config))
	{
		m_lastError = "couldn't open a port";
		return false;
	}
	m_host = m_transport->Connect(address);
	if (m_host == INVALID_PEER)
	{
		m_transport->Stop();
		m_lastError = "not an address: " + address;
		return false;
	}
	m_info = info;
	m_state = State::Joining;
	m_joinDevices = devices;
	return true;
}

void Session::Leave()
{
	Reset();
}

void Session::Reset()
{
	if (m_state != State::Offline)
		m_transport->Stop();
	m_state = State::Offline;
	m_localPeer = NO_PEER;
	for (auto& s : m_slots)
		s = SessionSlot{};
	m_peers.clear();
	m_rosterDirty = false;
	m_nextPeer = 2;
	m_clients.clear();
	m_pending.clear();
	m_refusing.clear();
	m_host = INVALID_PEER;
	m_joinDevices.clear();
	m_refusal.clear();
	m_pieces.clear();
	++m_rosterVersion;
}

void Session::Emit(SessionEvent::Type type, NetPeer peer, String reason)
{
	SessionEvent e;
	e.type = type;
	e.peer = peer;
	e.reason = std::move(reason);
	m_events.push_back(std::move(e));
}

void Session::Fail(const String& reason)
{
	m_lastError = reason;
	Emit(SessionEvent::Type::JoinFailed, NO_PEER, reason);
	Reset();
}

void Session::Changed()
{
	++m_rosterVersion;
	m_rosterDirty = true;
}

void Session::Update()
{
	if (m_state == State::Offline)
		return;

	List<TransportEvent> events;
	m_transport->Poll(events);
	const u64 now = NowMs();
	for (auto& e : events)
	{
		if (e.type == TransportEvent::Type::Disconnected)
			for (u8 c = 0; c < Transport::MaxChannels; ++c)
				m_pieces.erase((static_cast<u64>(e.peer) << 8) | c);
		if (e.type == TransportEvent::Type::Message && !e.data.empty() && e.data[0] == PIECE)
		{
			// A piece of a big message: kept until the last one, which brings the whole.
			if (e.data.size() < PIECE_HEADER + 1 || e.channel == ControlChannel)
				continue;
			List<u8>& whole = m_pieces[(static_cast<u64>(e.peer) << 8) | e.channel];
			whole.insert(whole.end(), e.data.begin() + PIECE_HEADER, e.data.end());
			if (whole.size() > MaxMessageSize)
			{
				whole.clear(); // not one of ours
				continue;
			}
			if (e.data[1] != 0)
				continue;
			e.data = std::move(whole);
			m_pieces.erase((static_cast<u64>(e.peer) << 8) | e.channel);
			if (e.data[0] < FirstGameKind)
				continue;
		}
		if (m_state == State::Host)
			HostEvent(e, now);
		else
			ClientEvent(e);
		if (m_state == State::Offline)
			return; // the session ended: the rest belonged to it
	}

	if (m_state == State::Host)
	{
		List<PeerId> drop;
		for (const auto& [peer, since] : m_pending)
			if (now > since + JOIN_WAIT_MS)
				drop.push_back(peer);
		for (const auto& [peer, until] : m_refusing)
			if (now >= until)
				drop.push_back(peer);
		for (PeerId peer : drop)
		{
			m_transport->Close(peer);
			m_pending.erase(peer);
			m_refusing.erase(peer);
		}
	}
}

void Session::HostEvent(TransportEvent& e, u64 now)
{
	switch (e.type)
	{
	case TransportEvent::Type::IncomingRequest:
		// Everyone gets a connection; the join message decides whether they stay.
		m_transport->Accept(e.peer);
		m_pending[e.peer] = now;
		break;
	case TransportEvent::Type::Connected:
		break;
	case TransportEvent::Type::Disconnected:
	{
		m_pending.erase(e.peer);
		m_refusing.erase(e.peer);
		auto it = m_clients.find(e.peer);
		if (it != m_clients.end())
		{
			const NetPeer peer = it->second.peer;
			m_clients.erase(it);
			RemovePeer(peer, e.reason == "closed by the other side" ? "left" : e.reason);
		}
		break;
	}
	case TransportEvent::Type::Message:
	{
		if (e.data.empty() || (e.channel != ControlChannel && e.data[0] < FirstGameKind))
			break;
		const u8 kind = e.data[0];
		if (m_pending.count(e.peer) > 0)
		{
			if (kind == JOIN)
				OnJoin(e.peer, e.data);
			break;
		}
		auto it = m_clients.find(e.peer);
		if (it == m_clients.end())
			break;
		const NetPeer peer = it->second.peer;
		Reader r(e.data);
		if (kind == ADD)
		{
			const i32 device = r.I8();
			if (!r.ok)
				break;
			for (const auto& s : m_slots)
				if (s.active && s.peer == peer && s.device == device)
					return;
			const int slot = FreeSlot();
			if (slot >= 0)
			{
				m_slots[slot] = { true, peer, device };
				Changed();
			}
		}
		else if (kind == REMOVE)
		{
			const int slot = r.U8();
			if (r.ok && slot < MaxSlots && m_slots[slot].active && m_slots[slot].peer == peer)
			{
				m_slots[slot] = SessionSlot{};
				Changed();
			}
		}
		else if (kind >= FirstGameKind)
		{
			SessionEvent out;
			out.type = SessionEvent::Type::Message;
			out.peer = peer;
			out.kind = kind;
			out.channel = e.channel;
			out.data.assign(e.data.begin() + 1, e.data.end());
			m_events.push_back(std::move(out));
		}
		break;
	}
	}
}

void Session::OnJoin(PeerId from, const List<u8>& data)
{
	const u64 now = NowMs();
	Reader r(data);
	const String engine = r.Str();
	const String game = r.Str();
	const u32 rpcHash = r.U32();
	const u32 inputHash = r.U32();
	const u8 count = r.U8();
	List<i32> devices;
	for (u8 i = 0; i < count && r.ok; ++i)
		devices.push_back(r.I8());
	if (!r.ok)
		return Refuse(from, "a broken join message", now);

	if (engine != m_info.engineVersion)
		return Refuse(from, "a different version of the engine (the host has " + m_info.engineVersion + ", you have " + engine + ")", now);
	if (game != m_info.gameVersion)
		return Refuse(from, "a different version of the game (the host has " + m_info.gameVersion + ", you have " + game + ")", now);
	if (rpcHash != m_info.rpcHash)
		return Refuse(from, "different game scripts", now);
	if (inputHash != m_info.inputHash)
		return Refuse(from, "a different input map", now);

	int free = 0;
	for (int i = 0; i < m_maxPlayers; ++i)
		free += !m_slots[i].active;
	if (free == 0 || free < static_cast<int>(devices.size()))
		return Refuse(from, free == 0 ? "the game is full" : "not enough room for your players", now);

	const NetPeer peer = m_nextPeer++;
	m_pending.erase(from);
	m_clients[from] = { from, peer };
	m_peers.push_back(peer);
	for (i32 device : devices)
		m_slots[FreeSlot()] = { true, peer, device };

	Writer w(WELCOME);
	w.U32(peer);
	SendControl(from, w.bytes);
	Emit(SessionEvent::Type::PeerJoined, peer);
	Changed();
}

void Session::Refuse(PeerId to, const String& reason, u64 now)
{
	Writer w(REFUSE);
	w.Str(reason);
	SendControl(to, w.bytes);
	m_pending.erase(to);
	m_refusing[to] = now + REFUSE_LINGER_MS;
}

void Session::RemovePeer(NetPeer peer, const String& reason)
{
	for (auto& s : m_slots)
		if (s.active && s.peer == peer)
			s = SessionSlot{};
	m_peers.erase(std::remove(m_peers.begin(), m_peers.end(), peer), m_peers.end());
	Emit(SessionEvent::Type::PeerLeft, peer, reason);
	Changed();
}

void Session::ClientEvent(TransportEvent& e)
{
	if (e.peer != m_host)
		return;
	switch (e.type)
	{
	case TransportEvent::Type::IncomingRequest:
		m_transport->Close(e.peer);
		break;
	case TransportEvent::Type::Connected:
	{
		Writer w(JOIN);
		w.Str(m_info.engineVersion);
		w.Str(m_info.gameVersion);
		w.U32(m_info.rpcHash);
		w.U32(m_info.inputHash);
		w.U8(static_cast<u8>(std::min<size_t>(m_joinDevices.size(), MaxSlots)));
		for (size_t i = 0; i < m_joinDevices.size() && i < MaxSlots; ++i)
			w.I8(m_joinDevices[i]);
		m_joinDevices.clear();
		SendControl(m_host, w.bytes);
		break;
	}
	case TransportEvent::Type::Disconnected:
		if (m_state == State::Joining)
			return Fail(m_refusal.empty() ? DescribeJoinFailure(e.reason) : m_refusal);
		m_lastError = DescribeDisconnect(e.reason);
		Emit(SessionEvent::Type::Disconnected, NO_PEER, m_lastError);
		Reset();
		break;
	case TransportEvent::Type::Message:
	{
		if (e.data.empty())
			break;
		const u8 kind = e.data[0];
		Reader r(e.data);
		if (kind == WELCOME && m_state == State::Joining)
		{
			const NetPeer peer = r.U32();
			if (!r.ok || peer <= HOST_PEER)
				return Fail("a broken welcome message");
			m_localPeer = peer;
			m_state = State::Client;
			Emit(SessionEvent::Type::Joined, peer);
			// Players who joined here while the host was answering.
			for (i32 device : m_joinDevices)
				RequestPlayer(device);
			m_joinDevices.clear();
		}
		else if (kind == REFUSE && m_state == State::Joining)
		{
			m_refusal = r.Str();
			return Fail(m_refusal.empty() ? "refused" : m_refusal);
		}
		else if (kind == ROSTER && m_state == State::Client)
		{
			ApplyRoster(e.data);
		}
		else if (kind >= FirstGameKind && m_state == State::Client)
		{
			SessionEvent out;
			out.type = SessionEvent::Type::Message;
			out.peer = HOST_PEER;
			out.kind = kind;
			out.channel = e.channel;
			out.data.assign(e.data.begin() + 1, e.data.end());
			m_events.push_back(std::move(out));
		}
		break;
	}
	}
}

void Session::ApplyRoster(const List<u8>& data)
{
	Reader r(data);
	const int max = r.U8();
	const u8 peerCount = r.U8();
	List<NetPeer> peers;
	for (u8 i = 0; i < peerCount && r.ok; ++i)
		peers.push_back(r.U32());
	SessionSlot slots[MaxSlots];
	const u8 slotCount = r.U8();
	for (u8 i = 0; i < slotCount && r.ok; ++i)
	{
		const u8 slot = r.U8();
		const NetPeer peer = r.U32();
		const i32 device = r.I8();
		if (slot < MaxSlots)
			slots[slot] = { true, peer, device };
	}
	if (!r.ok)
		return;

	std::sort(peers.begin(), peers.end());
	for (NetPeer p : peers)
		if (p != m_localPeer && std::find(m_peers.begin(), m_peers.end(), p) == m_peers.end())
			Emit(SessionEvent::Type::PeerJoined, p);
	for (NetPeer p : m_peers)
		if (p != m_localPeer && std::find(peers.begin(), peers.end(), p) == peers.end())
			Emit(SessionEvent::Type::PeerLeft, p, "left");

	m_maxPlayers = std::clamp(max, 1, MaxSlots);
	m_peers = std::move(peers);
	std::copy(std::begin(slots), std::end(slots), std::begin(m_slots));
	Changed();
}

void Session::Flush()
{
	if (m_state == State::Offline)
		return;
	if (m_state == State::Host && m_rosterDirty)
	{
		m_rosterDirty = false;
		std::sort(m_peers.begin(), m_peers.end());
		Writer w(ROSTER);
		w.U8(static_cast<u8>(m_maxPlayers));
		w.U8(static_cast<u8>(m_peers.size()));
		for (NetPeer p : m_peers)
			w.U32(p);
		u8 active = 0;
		for (const auto& s : m_slots)
			active += s.active;
		w.U8(active);
		for (int i = 0; i < MaxSlots; ++i)
			if (m_slots[i].active)
			{
				w.U8(static_cast<u8>(i));
				w.U32(m_slots[i].peer);
				w.I8(m_slots[i].device);
			}
		for (const auto& [transport, client] : m_clients)
			SendControl(transport, w.bytes);
	}
	m_transport->Flush();
}

void Session::TakeEvents(List<SessionEvent>& out)
{
	for (auto& e : m_events)
		out.push_back(std::move(e));
	m_events.clear();
}

void Session::SetMaxPlayers(int max)
{
	max = std::clamp(max, 1, MaxSlots);
	if (m_state != State::Host || max == m_maxPlayers)
		return;
	m_maxPlayers = max;
	Changed();
}

const SessionSlot& Session::GetSlot(int slot) const
{
	static const SessionSlot none;
	return slot >= 0 && slot < MaxSlots ? m_slots[slot] : none;
}

void Session::SetLocalSlot(int slot, i32 device)
{
	if (m_state != State::Host || slot < 0 || slot >= MaxSlots)
		return;
	SessionSlot& s = m_slots[slot];
	if (s.active && s.peer == m_localPeer && s.device == device)
		return;
	s = { true, m_localPeer, device };
	Changed();
}

void Session::ClearSlot(int slot)
{
	if (m_state != State::Host || slot < 0 || slot >= MaxSlots || !m_slots[slot].active)
		return;
	m_slots[slot] = SessionSlot{};
	Changed();
}

void Session::RequestPlayer(i32 device)
{
	if (m_state == State::Joining)
	{
		if (std::find(m_joinDevices.begin(), m_joinDevices.end(), device) == m_joinDevices.end())
			m_joinDevices.push_back(device);
		return;
	}
	if (m_state != State::Client)
		return;
	Writer w(ADD);
	w.I8(device);
	SendControl(m_host, w.bytes);
}

void Session::RequestLeave(int slot)
{
	if (m_state != State::Client || slot < 0 || slot >= MaxSlots)
		return;
	Writer w(REMOVE);
	w.U8(static_cast<u8>(slot));
	SendControl(m_host, w.bytes);
}

int Session::FreeSlot() const
{
	for (int i = 0; i < m_maxPlayers; ++i)
		if (!m_slots[i].active)
			return i;
	return -1;
}

bool Session::SendControl(PeerId to, const List<u8>& bytes)
{
	return m_transport->Send(to, ControlChannel, Reliability::ReliableOrdered, bytes.data(), static_cast<u32>(bytes.size()));
}

PeerId Session::TransportOf(NetPeer peer) const
{
	if (m_state == State::Client || m_state == State::Joining)
		return peer == HOST_PEER ? m_host : INVALID_PEER;
	for (const auto& [transport, client] : m_clients)
		if (client.peer == peer)
			return transport;
	return INVALID_PEER;
}

bool Session::Send(NetPeer to, u8 kind, u8 channel, Reliability reliability, const u8* data, u32 size)
{
	if (kind < FirstGameKind || channel == ControlChannel || channel >= Transport::MaxChannels || size + 1 > MaxMessageSize)
		return false;
	List<u8> bytes;
	bytes.reserve(size + 1);
	bytes.push_back(kind);
	if (size > 0)
		bytes.insert(bytes.end(), data, data + size);

	if (m_state == State::Client)
	{
		if (to != NO_PEER && to != HOST_PEER)
			return false;
		return SendTo(m_host, channel, reliability, bytes);
	}
	if (m_state != State::Host)
		return false;
	if (to == NO_PEER)
	{
		bool ok = true;
		for (const auto& [transport, client] : m_clients)
			ok &= SendTo(transport, channel, reliability, bytes);
		return ok;
	}
	const PeerId transport = TransportOf(to);
	return transport != INVALID_PEER && SendTo(transport, channel, reliability, bytes);
}

bool Session::SendTo(PeerId to, u8 channel, Reliability reliability, const List<u8>& bytes)
{
	if (bytes.size() <= Transport::MaxMessageSize)
		return m_transport->Send(to, channel, reliability, bytes.data(), static_cast<u32>(bytes.size()));
	// Too big for one: in pieces, which must all arrive, in order.
	const u32 step = Transport::MaxMessageSize - PIECE_HEADER;
	List<u8> piece;
	for (size_t at = 0; at < bytes.size(); at += step)
	{
		const size_t n = std::min<size_t>(step, bytes.size() - at);
		piece.assign({ PIECE, static_cast<u8>(at + n < bytes.size() ? 1 : 0) });
		piece.insert(piece.end(), bytes.begin() + at, bytes.begin() + at + n);
		if (!m_transport->Send(to, channel, Reliability::ReliableOrdered, piece.data(), static_cast<u32>(piece.size())))
			return false;
	}
	return true;
}

f32 Session::GetPing(NetPeer peer) const
{
	const PeerId transport = TransportOf(peer);
	return transport != INVALID_PEER ? m_transport->GetPing(transport) : 0.0f;
}

String Session::GetAddress(NetPeer peer) const
{
	const PeerId transport = TransportOf(peer);
	return transport != INVALID_PEER ? m_transport->GetAddress(transport) : "";
}
