#include <gauntlet/engine/network/lan_transport.hpp>

#include <SDL_net.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <random>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// The wire format, little-endian:
//   packet:  magic u16 | protocol u8 | type u8 | salt u32 | ...
//   REQUEST: (nothing more)                 a client asking to connect; salt is its own, random
//   ACCEPT:  (nothing more)                 the host's yes, echoing the salt
//   REJECT:  reason (u8 length, bytes)      the host's no
//   DISCONNECT: (nothing more)              either side closing
//   DATA:    seq u16 | ack u16 | ackBits u32 | messages...
//            (type has ACK_VALID set once this side has received a DATA packet to acknowledge)
//   message: channel u8 | reliability u8 | id u16 | order u16 | size u16 | bytes
// Every packet after the request carries the client's salt; packets from a known address with
// another salt are ignored, so a stale connection's packets can't leak into a new one.
//
// Finding games, outside connections:
//   search packet: magic u16 ("GD") | protocol u8 | type u8 | ...
//   QUERY:  game str                         a searcher asking who hosts that game
//   ADVERT: game str | name str | version str | detail str | players u8 | max u8 | id u32
// A str here is a u8 length and its bytes. Hosts answer from their game socket, so the address an
// advert comes from is the one to join.

namespace
{
	constexpr u16 MAGIC = 0x4E47; // "GN"
	constexpr u16 SEARCH_MAGIC = 0x4447; // "GD"
	constexpr u8 QUERY = 1;
	constexpr u8 ADVERT = 2;
	constexpr u32 QUERY_EVERY_MS = 1000;
	constexpr u32 FOUND_FOR_MS = 3500; // a game not heard from this long is gone
	constexpr u16 SEARCH_PORTS = 4;
	constexpr u8 PROTOCOL = 1;
	constexpr u32 MTU = 1200;
	constexpr u32 PACKET_HEADER = 8;   // magic, protocol, type, salt
	constexpr u32 DATA_HEADER = 8;     // seq, ack, ackBits
	constexpr u32 MESSAGE_HEADER = 8;  // channel, reliability, id, order, size
	constexpr u32 KEEPALIVE_MS = 250;
	constexpr u32 REQUEST_RESEND_MS = 250;
	constexpr u32 MIN_RESEND_MS = 100;
	constexpr u32 SENT_HISTORY = 256;  // packets remembered for acknowledgement

	static_assert(PACKET_HEADER + DATA_HEADER + MESSAGE_HEADER + Transport::MaxMessageSize <= MTU, "a full message must fit in one packet");

	enum PacketType : u8
	{
		REQUEST = 1,
		ACCEPT = 2,
		REJECT = 3,
		DISCONNECT = 4,
		DATA = 5,
		ACK_VALID = 0x80,
	};

	u64 NowMs()
	{
		using namespace std::chrono;
		return static_cast<u64>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
	}

	// Milliseconds from then to now. A frame reads the clock once, and a stamp taken later in it
	// can be a tick ahead: that counts as no time, not as an unsigned wrap.
	u64 Since(u64 now, u64 then)
	{
		return now > then ? now - then : 0;
	}

	// Whether sequence number a comes after b, across the wrap at 65536.
	bool SeqNewer(u16 a, u16 b)
	{
		return a != b && static_cast<u16>(a - b) < 32768;
	}

	u64 AddressKey(const IPaddress& a)
	{
		return (static_cast<u64>(a.host) << 16) | a.port;
	}

	struct Writer
	{
		u8* data;
		u32 size = 0;

		void U8(u8 v) { data[size++] = v; }
		void U16(u16 v) { U8(static_cast<u8>(v)); U8(static_cast<u8>(v >> 8)); }
		void U32(u32 v) { U16(static_cast<u16>(v)); U16(static_cast<u16>(v >> 16)); }
		void Bytes(const u8* p, u32 n) { if (n > 0) std::memcpy(data + size, p, n); size += n; }
	};

	struct Reader
	{
		const u8* data;
		u32 size;
		u32 pos = 0;
		bool ok = true;

		bool Has(u32 n) { if (pos + n > size) ok = false; return ok; }
		u8 U8() { return Has(1) ? data[pos++] : 0; }
		u16 U16() { const u16 lo = U8(); const u16 hi = U8(); return static_cast<u16>(lo | (hi << 8)); }
		u32 U32() { const u32 lo = U16(); const u32 hi = U16(); return lo | (hi << 16); }
	};
}

struct LanTransport::Impl
{
	struct Message
	{
		u8 channel = 0;
		Reliability reliability = Reliability::UnreliableUnordered;
		u16 id = 0;
		u16 order = 0;
		List<u8> data;
		u64 lastSent = 0;
		u32 sends = 0;
	};

	struct SentPacket
	{
		bool used = false;
		u16 seq = 0;
		u64 time = 0;
		List<u16> ids; // the reliable messages it carried
	};

	struct Peer
	{
		enum class State : u8 { Connecting, Pending, Connected };

		PeerId id = INVALID_PEER;
		IPaddress address = {};
		u32 salt = 0;
		State state = State::Connecting;
		u64 started = 0;
		u64 lastReceived = 0;
		u64 lastSent = 0;

		// Our packets
		u16 nextSeq = 0;
		SentPacket sent[SENT_HISTORY];
		// Theirs: the newest sequence number and which of the 32 before it arrived.
		bool anyReceived = false;
		u16 remoteSeq = 0;
		u32 remoteBits = 0;
		bool ackDue = false;

		// Reliable messages: ours until acknowledged, theirs seen (by id, a ring of bits).
		u16 nextReliableId = 0;
		std::vector<Message> unacked;
		std::vector<u64> seenIds = std::vector<u64>(65536 / 64, 0);
		u16 nextOrder[Transport::MaxChannels] = {};
		u16 expectOrder[Transport::MaxChannels] = {};
		std::unordered_map<u16, List<u8>> heldBack[Transport::MaxChannels];

		std::vector<Message> unreliable;

		f32 rtt = 0.0f;
	};

	struct Delayed
	{
		u64 release;
		IPaddress address;
		List<u8> bytes;
	};

	TransportConfig config;
	UDPsocket socket = nullptr;
	UDPpacket* receive = nullptr;
	bool netInit = false;
	std::unordered_map<PeerId, Peer> peers;
	std::unordered_map<u64, PeerId> byAddress;
	PeerId nextPeer = 1;
	List<TransportEvent> events;
	std::vector<Delayed> delayed;
	std::mt19937 rng { std::random_device {}() };
	Stats stats;

	// Finding games
	GameAdvert advert;
	u32 advertId = 0;
	UDPsocket searchSocket = nullptr;
	bool searchNetInit = false;
	SearchConfig search;
	u64 lastQuery = 0;
	struct Heard
	{
		FoundGame game;
		u64 lastHeard = 0;
		bool loopback = false;
	};
	std::vector<Heard> found;

	static void WriteStr(Writer& w, const String& s)
	{
		const u32 n = static_cast<u32>(std::min<SizeType>(s.size(), 255));
		w.U8(static_cast<u8>(n));
		w.Bytes(reinterpret_cast<const u8*>(s.data()), n);
	}

	static String ReadStr(Reader& r)
	{
		const u8 n = r.U8();
		if (!r.Has(n))
			return "";
		String s(reinterpret_cast<const char*>(r.data + r.pos), n);
		r.pos += n;
		return s;
	}

	static void BeginSearchPacket(Writer& w, u8 type)
	{
		w.U16(SEARCH_MAGIC);
		w.U8(PROTOCOL);
		w.U8(type);
	}

	// A host answers a searcher that asks for its game.
	void OnQuery(const IPaddress& from, Reader& r)
	{
		const String game = ReadStr(r);
		if (!r.ok || advert.game.empty() || game != advert.game || socket == nullptr)
			return;
		u8 buffer[MTU];
		Writer w { buffer };
		BeginSearchPacket(w, ADVERT);
		WriteStr(w, advert.game);
		WriteStr(w, advert.name);
		WriteStr(w, advert.version);
		WriteStr(w, advert.detail);
		w.U8(advert.players);
		w.U8(advert.maxPlayers);
		w.U32(advertId);
		SendNow(from, buffer, w.size);
	}

	void OnAdvert(const IPaddress& from, Reader& r, u64 now)
	{
		FoundGame g;
		g.advert.game = ReadStr(r);
		g.advert.name = ReadStr(r);
		g.advert.version = ReadStr(r);
		g.advert.detail = ReadStr(r);
		g.advert.players = r.U8();
		g.advert.maxPlayers = r.U8();
		g.advert.id = r.U32();
		if (!r.ok || g.advert.game != search.game)
			return;
		g.address = AddressText(from);
		const bool loopback = (SDLNet_Read32(&from.host) >> 24) == 127;
		for (Heard& h : found)
			if (h.game.advert.id == g.advert.id && h.game.address.substr(h.game.address.rfind(':')) == g.address.substr(g.address.rfind(':')))
			{
				// The same host: keep its LAN address over 127.0.0.1, which only works on this PC.
				if (h.loopback && !loopback)
				{
					h.game.address = g.address;
					h.loopback = false;
				}
				h.game.advert = g.advert;
				h.lastHeard = now;
				return;
			}
		found.push_back({ std::move(g), now, loopback });
	}

	static String AddressText(const IPaddress& a)
	{
		const u32 host = SDLNet_Read32(&a.host);
		const u16 port = SDLNet_Read16(&a.port);
		return std::to_string((host >> 24) & 0xFF) + "." + std::to_string((host >> 16) & 0xFF) + "." +
			std::to_string((host >> 8) & 0xFF) + "." + std::to_string(host & 0xFF) + ":" + std::to_string(port);
	}

	void SendQueries()
	{
		u8 buffer[MTU];
		Writer w { buffer };
		BeginSearchPacket(w, QUERY);
		WriteStr(w, search.game);
		for (u16 i = 0; i < SEARCH_PORTS; ++i)
		{
			const u16 port = static_cast<u16>(search.port + i);
			IPaddress to = {};
			to.host = INADDR_BROADCAST_VALUE;
			SDLNet_Write16(port, &to.port);
			SendSearch(to, buffer, w.size);
			SDLNet_ResolveHost(&to, "127.0.0.1", port);
			SendSearch(to, buffer, w.size);
		}
	}

	static constexpr u32 INADDR_BROADCAST_VALUE = 0xFFFFFFFFu;

	void SendSearch(const IPaddress& to, const u8* bytes, u32 size)
	{
		UDPpacket packet = {};
		packet.channel = -1;
		packet.data = const_cast<u8*>(bytes);
		packet.len = static_cast<int>(size);
		packet.maxlen = static_cast<int>(size);
		packet.address = to;
		SDLNet_UDP_Send(searchSocket, -1, &packet);
	}

	// --- Sending ---

	void SendNow(const IPaddress& address, const u8* bytes, u32 size)
	{
		if (socket == nullptr)
			return;
		UDPpacket packet = {};
		packet.channel = -1;
		packet.data = const_cast<u8*>(bytes);
		packet.len = static_cast<int>(size);
		packet.maxlen = static_cast<int>(size);
		packet.address = address;
		SDLNet_UDP_Send(socket, -1, &packet);
		stats.packetsSent++;
		stats.bytesSent += size;
	}

	// Through the simulation: maybe lost, maybe late.
	void SendRaw(const IPaddress& address, const u8* bytes, u32 size)
	{
		if (config.simLossPercent > 0.0f && std::uniform_real_distribution<f32>(0.0f, 100.0f)(rng) < config.simLossPercent)
		{
			stats.simDropped++;
			return;
		}
		f32 delay = config.simLatencyMs;
		if (config.simJitterMs > 0.0f)
			delay += std::uniform_real_distribution<f32>(0.0f, config.simJitterMs)(rng);
		if (delay < 0.5f)
			return SendNow(address, bytes, size);
		delayed.push_back({ NowMs() + static_cast<u64>(delay), address, List<u8>(bytes, bytes + size) });
	}

	void PumpDelayed()
	{
		if (delayed.empty())
			return;
		const u64 now = NowMs();
		for (const Delayed& d : delayed)
			if (d.release <= now)
				SendNow(d.address, d.bytes.data(), static_cast<u32>(d.bytes.size()));
		delayed.erase(std::remove_if(delayed.begin(), delayed.end(), [now](const Delayed& d) { return d.release <= now; }), delayed.end());
	}

	void SendControl(const Peer& peer, u8 type, const String& reason = "")
	{
		u8 buffer[MTU];
		Writer w { buffer };
		w.U16(MAGIC);
		w.U8(PROTOCOL);
		w.U8(type);
		w.U32(peer.salt);
		if (type == REJECT)
		{
			const u32 n = static_cast<u32>(std::min<SizeType>(reason.size(), 200));
			w.U8(static_cast<u8>(n));
			w.Bytes(reinterpret_cast<const u8*>(reason.data()), n);
		}
		SendRaw(peer.address, buffer, w.size);
	}

	u32 ResendMs(const Peer& peer) const
	{
		return std::max<u32>(MIN_RESEND_MS, static_cast<u32>(peer.rtt * 1.5f));
	}

	// One DATA packet's header; the caller appends messages.
	void BeginData(Peer& peer, Writer& w, u64 now)
	{
		w.U16(MAGIC);
		w.U8(PROTOCOL);
		w.U8(static_cast<u8>(DATA | (peer.anyReceived ? ACK_VALID : 0)));
		w.U32(peer.salt);
		const u16 seq = peer.nextSeq++;
		w.U16(seq);
		w.U16(peer.remoteSeq);
		w.U32(peer.remoteBits);

		SentPacket& record = peer.sent[seq % SENT_HISTORY];
		record.used = true;
		record.seq = seq;
		record.time = now;
		record.ids.clear();
	}

	void EndData(Peer& peer, Writer& w, u64 now)
	{
		SendRaw(peer.address, w.data, w.size);
		peer.lastSent = now;
		peer.ackDue = false;
	}

	void FlushPeer(Peer& peer, u64 now)
	{
		if (peer.state == Peer::State::Connecting)
		{
			if (peer.lastSent == 0 || Since(now, peer.lastSent) >= REQUEST_RESEND_MS)
			{
				SendControl(peer, REQUEST);
				peer.lastSent = now;
			}
			return;
		}
		if (peer.state != Peer::State::Connected)
			return;

		// What goes out: reliable messages not yet sent or due again, then unreliable ones.
		std::vector<Message*> out;
		const u32 resend = ResendMs(peer);
		for (Message& m : peer.unacked)
			if (m.sends == 0 || Since(now, m.lastSent) >= resend)
				out.push_back(&m);
		for (Message& m : peer.unreliable)
			out.push_back(&m);

		if (out.empty() && !peer.ackDue && Since(now, peer.lastSent) < KEEPALIVE_MS)
			return;

		u8 buffer[MTU];
		Writer w { buffer };
		BeginData(peer, w, now);
		for (Message* m : out)
		{
			const u32 size = static_cast<u32>(m->data.size());
			if (w.size + MESSAGE_HEADER + size > MTU)
			{
				EndData(peer, w, now);
				w = Writer { buffer };
				BeginData(peer, w, now);
			}
			w.U8(m->channel);
			w.U8(static_cast<u8>(m->reliability));
			w.U16(m->id);
			w.U16(m->order);
			w.U16(static_cast<u16>(size));
			w.Bytes(m->data.data(), size);

			if (m->reliability != Reliability::UnreliableUnordered)
			{
				if (m->sends > 0)
					stats.resends++;
				m->sends++;
				m->lastSent = now;
				peer.sent[static_cast<u16>(peer.nextSeq - 1) % SENT_HISTORY].ids.push_back(m->id);
			}
		}
		EndData(peer, w, now);
		peer.unreliable.clear();
	}

	// --- Receiving ---

	void Emit(TransportEvent::Type type, PeerId peer, const String& reason = "")
	{
		TransportEvent e;
		e.type = type;
		e.peer = peer;
		e.reason = reason;
		events.push_back(std::move(e));
	}

	void Deliver(PeerId peer, u8 channel, List<u8>&& data)
	{
		TransportEvent e;
		e.type = TransportEvent::Type::Message;
		e.peer = peer;
		e.channel = channel;
		e.data = std::move(data);
		events.push_back(std::move(e));
	}

	void Remove(PeerId id)
	{
		auto it = peers.find(id);
		if (it == peers.end())
			return;
		byAddress.erase(AddressKey(it->second.address));
		peers.erase(it);
	}

	Peer& AddPeer(const IPaddress& address, u32 salt, Peer::State state)
	{
		const PeerId id = nextPeer++;
		Peer& peer = peers[id];
		peer.id = id;
		peer.address = address;
		peer.salt = salt;
		peer.state = state;
		peer.started = NowMs();
		peer.lastReceived = peer.started;
		byAddress[AddressKey(address)] = id;
		return peer;
	}

	void OnRequest(const IPaddress& from, u32 salt)
	{
		auto known = byAddress.find(AddressKey(from));
		if (known != byAddress.end())
		{
			Peer& peer = peers[known->second];
			if (peer.salt == salt)
			{
				// Still waiting for the game's answer, or our accept was lost: say it again.
				peer.lastReceived = NowMs();
				if (peer.state == Peer::State::Connected)
					SendControl(peer, ACCEPT);
				return;
			}
			// The same address starting over: the old connection is gone.
			const PeerId old = peer.id;
			const bool wasOpen = peer.state != Peer::State::Connecting;
			Remove(old);
			if (wasOpen)
				Emit(TransportEvent::Type::Disconnected, old, "reconnected");
		}

		if (peers.size() >= config.maxPeers)
		{
			Peer refused;
			refused.address = from;
			refused.salt = salt;
			SendControl(refused, REJECT, "full");
			return;
		}
		Peer& peer = AddPeer(from, salt, Peer::State::Pending);
		Emit(TransportEvent::Type::IncomingRequest, peer.id);
	}

	void OnAcks(Peer& peer, u16 ack, u32 bits, u64 now)
	{
		std::unordered_set<u16> acked;
		for (u32 i = 0; i <= 32; ++i)
		{
			if (i > 0 && (bits & (1u << (i - 1))) == 0)
				continue;
			const u16 seq = static_cast<u16>(ack - i);
			SentPacket& record = peer.sent[seq % SENT_HISTORY];
			if (!record.used || record.seq != seq)
				continue;
			const f32 sample = static_cast<f32>(Since(now, record.time));
			peer.rtt = peer.rtt <= 0.0f ? sample : peer.rtt * 0.9f + sample * 0.1f;
			for (u16 id : record.ids)
				acked.insert(id);
			record.used = false;
		}
		if (!acked.empty())
			peer.unacked.erase(std::remove_if(peer.unacked.begin(), peer.unacked.end(), [&](const Message& m) { return acked.count(m.id) > 0; }), peer.unacked.end());
	}

	// Whether a reliable id is new; marks it seen (and forgets the one half the ring away).
	bool FirstTime(Peer& peer, u16 id)
	{
		u64& word = peer.seenIds[id / 64];
		const u64 bit = 1ull << (id % 64);
		if (word & bit)
			return false;
		word |= bit;
		const u16 far = static_cast<u16>(id + 32768);
		peer.seenIds[far / 64] &= ~(1ull << (far % 64));
		return true;
	}

	void OnData(Peer& peer, Reader& r, bool ackValid, u64 now)
	{
		const u16 seq = r.U16();
		const u16 ack = r.U16();
		const u32 bits = r.U32();
		if (!r.ok)
			return;

		// Duplicates and packets too old to acknowledge are dropped (reliable ones come again).
		if (!peer.anyReceived)
		{
			peer.anyReceived = true;
			peer.remoteSeq = seq;
			peer.remoteBits = 0;
		}
		else if (SeqNewer(seq, peer.remoteSeq))
		{
			const u32 shift = static_cast<u16>(seq - peer.remoteSeq);
			peer.remoteBits = shift < 32 ? (peer.remoteBits << shift) | (1u << (shift - 1)) : (shift == 32 ? 0x80000000u : 0u);
			peer.remoteSeq = seq;
		}
		else
		{
			const u32 back = static_cast<u16>(peer.remoteSeq - seq);
			if (back == 0 || back > 32)
				return;
			const u32 bit = 1u << (back - 1);
			if (peer.remoteBits & bit)
				return;
			peer.remoteBits |= bit;
		}
		peer.ackDue = true;

		if (ackValid)
			OnAcks(peer, ack, bits, now);

		while (r.pos < r.size)
		{
			const u8 channel = r.U8();
			const u8 reliability = r.U8();
			const u16 id = r.U16();
			const u16 order = r.U16();
			const u16 size = r.U16();
			if (!r.ok || !r.Has(size) || channel >= Transport::MaxChannels || reliability > static_cast<u8>(Reliability::ReliableOrdered))
				return;
			List<u8> data(r.data + r.pos, r.data + r.pos + size);
			r.pos += size;

			switch (static_cast<Reliability>(reliability))
			{
			case Reliability::UnreliableUnordered:
				Deliver(peer.id, channel, std::move(data));
				break;
			case Reliability::ReliableUnordered:
				if (FirstTime(peer, id))
					Deliver(peer.id, channel, std::move(data));
				break;
			case Reliability::ReliableOrdered:
			{
				if (!FirstTime(peer, id))
					break;
				u16& expect = peer.expectOrder[channel];
				auto& held = peer.heldBack[channel];
				if (order == expect)
				{
					Deliver(peer.id, channel, std::move(data));
					++expect;
					for (auto it = held.find(expect); it != held.end(); it = held.find(expect))
					{
						Deliver(peer.id, channel, std::move(it->second));
						held.erase(it);
						++expect;
					}
				}
				else if (SeqNewer(order, expect))
				{
					held[order] = std::move(data);
				}
				break;
			}
			}
		}
	}

	void OnPacket(const IPaddress& from, const u8* bytes, u32 size, u64 now)
	{
		Reader r { bytes, size };
		const u16 magic = r.U16();
		const u8 protocol = r.U8();
		const u8 typeByte = r.U8();
		if (r.ok && magic == SEARCH_MAGIC && protocol == PROTOCOL && typeByte == QUERY)
			return OnQuery(from, r);
		const u32 salt = r.U32();
		if (!r.ok || magic != MAGIC)
			return;
		const u8 type = typeByte & 0x7F;

		if (type == REQUEST)
		{
			if (protocol != PROTOCOL)
			{
				Peer refused;
				refused.address = from;
				refused.salt = salt;
				SendControl(refused, REJECT, "a different version of the game");
				return;
			}
			return OnRequest(from, salt);
		}

		auto known = byAddress.find(AddressKey(from));
		if (known == byAddress.end() || protocol != PROTOCOL)
			return;
		Peer& peer = peers[known->second];
		if (peer.salt != salt)
			return;
		peer.lastReceived = now;

		switch (type)
		{
		case ACCEPT:
			if (peer.state == Peer::State::Connecting)
			{
				peer.state = Peer::State::Connected;
				peer.lastSent = 0;
				Emit(TransportEvent::Type::Connected, peer.id);
			}
			break;
		case REJECT:
		{
			const u8 n = r.U8();
			String reason = "refused";
			if (r.ok && r.Has(n) && n > 0)
				reason.assign(reinterpret_cast<const char*>(r.data + r.pos), n);
			const PeerId id = peer.id;
			Remove(id);
			Emit(TransportEvent::Type::Disconnected, id, reason);
			break;
		}
		case DISCONNECT:
		{
			const PeerId id = peer.id;
			Remove(id);
			Emit(TransportEvent::Type::Disconnected, id, "closed by the other side");
			break;
		}
		case DATA:
			// Data before the accept: the accept was lost, but the host took us.
			if (peer.state == Peer::State::Connecting)
			{
				peer.state = Peer::State::Connected;
				Emit(TransportEvent::Type::Connected, peer.id);
			}
			if (peer.state == Peer::State::Connected)
				OnData(peer, r, (typeByte & ACK_VALID) != 0, now);
			break;
		default:
			break;
		}
	}

	void CheckTimeouts(u64 now)
	{
		std::vector<std::pair<PeerId, String>> gone;
		for (auto& [id, peer] : peers)
		{
			if (peer.state == Peer::State::Connecting)
			{
				if (Since(now, peer.started) > config.timeoutMs)
					gone.emplace_back(id, "no answer");
			}
			else if (Since(now, peer.lastReceived) > config.timeoutMs)
			{
				gone.emplace_back(id, "timed out");
			}
		}
		for (auto& [id, reason] : gone)
		{
			Remove(id);
			Emit(TransportEvent::Type::Disconnected, id, reason);
		}
	}
};

LanTransport::LanTransport() : m(std::make_unique<Impl>()) {}

LanTransport::~LanTransport()
{
	Stop();
	StopSearch();
}

bool LanTransport::Start(const TransportConfig& config)
{
	Stop();
	m->config = config;
	if (SDLNet_Init() != 0)
		return false;
	m->netInit = true;
	m->socket = SDLNet_UDP_Open(config.port);
	if (m->socket == nullptr)
	{
		Stop();
		return false;
	}
	m->receive = SDLNet_AllocPacket(MTU + 64);
	return m->receive != nullptr;
}

void LanTransport::Stop()
{
	if (m->socket != nullptr)
	{
		// Goodbyes go out now, past the simulation, so the other side doesn't wait for a timeout.
		const f32 loss = m->config.simLossPercent, latency = m->config.simLatencyMs, jitter = m->config.simJitterMs;
		SetSimulation(0.0f, 0.0f, 0.0f);
		for (auto& [id, peer] : m->peers)
			for (int i = 0; i < 3; ++i)
				m->SendControl(peer, peer.state == Impl::Peer::State::Pending ? REJECT : DISCONNECT, "closed");
		SetSimulation(loss, latency, jitter);
		SDLNet_UDP_Close(m->socket);
		m->socket = nullptr;
	}
	if (m->receive != nullptr)
	{
		SDLNet_FreePacket(m->receive);
		m->receive = nullptr;
	}
	if (m->netInit)
	{
		SDLNet_Quit();
		m->netInit = false;
	}
	m->peers.clear();
	m->byAddress.clear();
	m->delayed.clear();
	m->events.clear();
	m->advert = GameAdvert{};
}

PeerId LanTransport::Connect(const String& address)
{
	if (m->socket == nullptr)
		return INVALID_PEER;
	const SizeType colon = address.rfind(':');
	if (colon == String::npos)
		return INVALID_PEER;
	const String host = address.substr(0, colon);
	const int port = std::atoi(address.c_str() + colon + 1);
	if (port <= 0 || port > 65535)
		return INVALID_PEER;

	IPaddress ip = {};
	if (SDLNet_ResolveHost(&ip, host.c_str(), static_cast<u16>(port)) != 0)
		return INVALID_PEER;

	auto known = m->byAddress.find(AddressKey(ip));
	if (known != m->byAddress.end())
		return known->second;

	u32 salt = 0;
	while (salt == 0)
		salt = m->rng();
	Impl::Peer& peer = m->AddPeer(ip, salt, Impl::Peer::State::Connecting);
	m->FlushPeer(peer, NowMs());
	return peer.id;
}

void LanTransport::Accept(PeerId id)
{
	auto it = m->peers.find(id);
	if (it == m->peers.end() || it->second.state != Impl::Peer::State::Pending)
		return;
	Impl::Peer& peer = it->second;
	peer.state = Impl::Peer::State::Connected;
	peer.lastReceived = NowMs();
	m->SendControl(peer, ACCEPT);
	m->Emit(TransportEvent::Type::Connected, id);
}

void LanTransport::Close(PeerId id)
{
	auto it = m->peers.find(id);
	if (it == m->peers.end())
		return;
	const Impl::Peer& peer = it->second;
	for (int i = 0; i < 3; ++i)
		m->SendControl(peer, peer.state == Impl::Peer::State::Pending ? REJECT : DISCONNECT, "refused");
	m->Remove(id);
}

bool LanTransport::Send(PeerId id, u8 channel, Reliability reliability, const u8* data, u32 size)
{
	auto it = m->peers.find(id);
	if (it == m->peers.end() || it->second.state != Impl::Peer::State::Connected)
		return false;
	if (channel >= MaxChannels || size > MaxMessageSize || (size > 0 && data == nullptr))
		return false;

	Impl::Peer& peer = it->second;
	Impl::Message msg;
	msg.channel = channel;
	msg.reliability = reliability;
	msg.data.assign(data, data + size);
	if (reliability == Reliability::UnreliableUnordered)
	{
		peer.unreliable.push_back(std::move(msg));
		return true;
	}
	msg.id = peer.nextReliableId++;
	if (reliability == Reliability::ReliableOrdered)
		msg.order = peer.nextOrder[channel]++;
	peer.unacked.push_back(std::move(msg));
	return true;
}

void LanTransport::Poll(List<TransportEvent>& events)
{
	if (m->socket != nullptr)
	{
		m->PumpDelayed();
		const u64 now = NowMs();
		for (int i = 0; i < 4096; ++i)
		{
			const int got = SDLNet_UDP_Recv(m->socket, m->receive);
			if (got <= 0)
				break;
			m->stats.packetsReceived++;
			m->stats.bytesReceived += static_cast<u64>(m->receive->len);
			m->OnPacket(m->receive->address, m->receive->data, static_cast<u32>(m->receive->len), now);
		}
		m->CheckTimeouts(now);
	}
	for (auto& e : m->events)
		events.push_back(std::move(e));
	m->events.clear();
}

void LanTransport::Flush()
{
	if (m->socket == nullptr)
		return;
	const u64 now = NowMs();
	for (auto& [id, peer] : m->peers)
		m->FlushPeer(peer, now);
	m->PumpDelayed();
}

String LanTransport::GetAddress(PeerId id) const
{
	auto it = m->peers.find(id);
	if (it == m->peers.end())
		return "";
	const u32 host = SDLNet_Read32(&it->second.address.host);
	const u16 port = SDLNet_Read16(&it->second.address.port);
	return std::to_string((host >> 24) & 0xFF) + "." + std::to_string((host >> 16) & 0xFF) + "." +
		std::to_string((host >> 8) & 0xFF) + "." + std::to_string(host & 0xFF) + ":" + std::to_string(port);
}

f32 LanTransport::GetPing(PeerId id) const
{
	auto it = m->peers.find(id);
	return it == m->peers.end() ? 0.0f : it->second.rtt;
}

u16 LanTransport::GetLocalPort() const
{
	if (m->socket == nullptr)
		return 0;
	IPaddress* local = SDLNet_UDP_GetPeerAddress(m->socket, -1);
	return local != nullptr ? SDLNet_Read16(&local->port) : 0;
}

void LanTransport::SetAdvert(const GameAdvert& advert)
{
	m->advert = advert;
	while (m->advertId == 0)
		m->advertId = m->rng();
}

void LanTransport::StartSearch(const SearchConfig& config)
{
	if (m->searchSocket != nullptr && config.game == m->search.game && config.port == m->search.port)
		return;
	StopSearch();
	if (SDLNet_Init() != 0)
		return;
	m->searchNetInit = true;
	m->searchSocket = SDLNet_UDP_Open(0);
	if (m->searchSocket == nullptr)
	{
		StopSearch();
		return;
	}
	m->search = config;
	m->lastQuery = 0;
}

void LanTransport::StopSearch()
{
	if (m->searchSocket != nullptr)
	{
		SDLNet_UDP_Close(m->searchSocket);
		m->searchSocket = nullptr;
	}
	if (m->searchNetInit)
	{
		SDLNet_Quit();
		m->searchNetInit = false;
	}
	m->found.clear();
}

void LanTransport::UpdateSearch()
{
	if (m->searchSocket == nullptr)
		return;
	const u64 now = NowMs();
	if (m->lastQuery == 0 || Since(now, m->lastQuery) >= QUERY_EVERY_MS)
	{
		m->lastQuery = now;
		m->SendQueries();
	}
	UDPpacket* packet = SDLNet_AllocPacket(MTU + 64);
	if (packet == nullptr)
		return;
	for (int i = 0; i < 256; ++i)
	{
		if (SDLNet_UDP_Recv(m->searchSocket, packet) <= 0)
			break;
		Reader r { packet->data, static_cast<u32>(packet->len) };
		const u16 magic = r.U16();
		const u8 protocol = r.U8();
		const u8 type = r.U8();
		if (r.ok && magic == SEARCH_MAGIC && protocol == PROTOCOL && type == ADVERT)
			m->OnAdvert(packet->address, r, now);
	}
	SDLNet_FreePacket(packet);
	m->found.erase(std::remove_if(m->found.begin(), m->found.end(),
		[now](const Impl::Heard& h) { return Since(now, h.lastHeard) > FOUND_FOR_MS; }), m->found.end());
}

List<FoundGame> LanTransport::GetFoundGames() const
{
	List<FoundGame> out;
	for (const auto& h : m->found)
		out.push_back(h.game);
	return out;
}

String LanTransport::GetLocalName() const
{
	for (const char* name : { "COMPUTERNAME", "HOSTNAME", "USERNAME", "USER" })
		if (const char* value = std::getenv(name); value != nullptr && value[0] != '\0')
			return value;
	return "a computer";
}

const LanTransport::Stats& LanTransport::GetStats() const
{
	return m->stats;
}

void LanTransport::SetSimulation(f32 lossPercent, f32 latencyMs, f32 jitterMs)
{
	m->config.simLossPercent = lossPercent;
	m->config.simLatencyMs = latencyMs;
	m->config.simJitterMs = jitterMs;
}
