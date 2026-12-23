#pragma once

#include <gauntlet/engine/network/transport.hpp>

#include <memory>
#include <unordered_map>

// A game session over any Transport (see MULTIPLAYER_PLAN.md): one host and the clients that
// joined it. The host checks each joiner (versions, scripts, input map, room for its players),
// gives it a peer id, and keeps the roster: which player slot belongs to which peer. Every client
// keeps a copy, so a player has the same slot number on every machine.
//
// Peer ids are the game's, like Godot's: the host is 1, clients get 2, 3... in the order they
// join; 0 is nobody. They aren't the transport's PeerIds.
//
// No engine dependencies, so the tests drive it with real transports on 127.0.0.1. The engine's
// Network module (modules/network.hpp) connects it to Players and the frame loop.

using NetPeer = u32;
static constexpr NetPeer NO_PEER = 0;
static constexpr NetPeer HOST_PEER = 1;

// What a joiner must match: the host refuses anyone whose differ.
struct SessionInfo
{
	String engineVersion;
	String gameVersion;
	u32 rpcHash = 0;   // every #!rpc signature (none yet: 0 everywhere)
	u32 inputHash = 0; // the input map's action names
};

// One player slot of the roster.
struct SessionSlot
{
	bool active = false;
	NetPeer peer = NO_PEER;
	i32 device = -3; // the device on the owning peer (InputDevice); only that peer uses it
};

struct SessionEvent
{
	enum class Type : u8
	{
		Joined,       // client: the host let us in (our peer id is known now)
		JoinFailed,   // client: refused, or no answer; reason says why
		Disconnected, // client: the session ended (the host left, or the connection was lost)
		PeerJoined,   // a peer is in the game
		PeerLeft,     // a peer left (reason on the host: "left", "timed out"...)
		Message,      // a game message (kind >= Session::FirstGameKind)
	};

	Type type = Type::Message;
	NetPeer peer = NO_PEER;
	u8 kind = 0;
	u8 channel = 0; // Message: the transport channel it came on
	List<u8> data;
	String reason;
};

class Session
{
public:
	static constexpr int MaxSlots = 8;
	// Message kinds below this are the session's own; the game's (input, RPCs) start here.
	static constexpr u8 FirstGameKind = 16;
	// The channel the session's own messages use (reliable, ordered).
	static constexpr u8 ControlChannel = 0;
	// The biggest game message Send() takes, kind included. One bigger than a transport message
	// goes in pieces, reliable and ordered whatever was asked.
	static constexpr u32 MaxMessageSize = 256 * 1024;

	enum class State : u8 { Offline, Joining, Client, Host };

	explicit Session(std::unique_ptr<Transport> transport);
	~Session();

	// Starts a game here: this machine is peer 1.
	bool Host(const TransportConfig& config, const SessionInfo& info, int maxPlayers);
	// Asks the host at address to join, bringing a player for each device. Joined or JoinFailed
	// follows. False when the address can't be used.
	bool Join(const TransportConfig& config, const String& address, const SessionInfo& info, const List<i32>& devices);
	// Leaves (a client) or ends the game for everyone (the host). No events follow.
	void Leave();

	// Reads what arrived and acts on it. Once a frame, before the game reads players.
	void Update();
	// Sends what is queued (the roster when it changed, game messages). Once a frame, at its end.
	void Flush();
	// Events since the last call, appended.
	void TakeEvents(List<SessionEvent>& out);

	State GetState() const { return m_state; }
	bool IsActive() const { return m_state != State::Offline; }
	bool IsHost() const { return m_state == State::Host; }
	NetPeer GetLocalPeer() const { return m_localPeer; }
	// The reason of the last JoinFailed or Disconnected.
	const String& GetLastError() const { return m_lastError; }

	// --- Roster ---

	int GetMaxPlayers() const { return m_maxPlayers; }
	void SetMaxPlayers(int max); // host
	const SessionSlot& GetSlot(int slot) const;
	// Changes each time a slot or the peer list changes.
	u32 GetRosterVersion() const { return m_rosterVersion; }
	// Every peer in the game, this one and the host included, in id order.
	const List<NetPeer>& GetPeers() const { return m_peers; }

	// Host: a player of this machine took the slot, or left it.
	void SetLocalSlot(int slot, i32 device);
	// Host: frees a slot, whoever's it is.
	void ClearSlot(int slot);
	// Client: asks the host for a slot for one more player of ours, or to free one of ours.
	void RequestPlayer(i32 device);
	void RequestLeave(int slot);

	// --- Game messages ---

	// kind >= FirstGameKind. A client sends to the host; the host sends to one peer, or to every
	// client with NO_PEER. channel 1..MaxChannels-1. Up to MaxMessageSize - 1 bytes.
	bool Send(NetPeer to, u8 kind, u8 channel, Reliability reliability, const u8* data, u32 size);

	// --- Diagnostics ---

	f32 GetPing(NetPeer peer) const;      // ms; the host knows every client's, a client the host's
	String GetAddress(NetPeer peer) const;
	Transport& GetTransport() { return *m_transport; }

private:
	struct Client
	{
		PeerId transport = INVALID_PEER;
		NetPeer peer = NO_PEER;
	};

	void Reset();
	void Emit(SessionEvent::Type type, NetPeer peer, String reason = "");
	void Fail(const String& reason);
	void HostEvent(TransportEvent& e, u64 now);
	void ClientEvent(TransportEvent& e);
	void OnJoin(PeerId from, const List<u8>& data);
	void Refuse(PeerId to, const String& reason, u64 now);
	void RemovePeer(NetPeer peer, const String& reason);
	void ApplyRoster(const List<u8>& data);
	int FreeSlot() const;
	void Changed();
	bool SendControl(PeerId to, const List<u8>& bytes);
	bool SendTo(PeerId to, u8 channel, Reliability reliability, const List<u8>& bytes);
	PeerId TransportOf(NetPeer peer) const;

	std::unique_ptr<Transport> m_transport;
	State m_state = State::Offline;
	SessionInfo m_info;
	NetPeer m_localPeer = NO_PEER;
	int m_maxPlayers = 4;
	SessionSlot m_slots[MaxSlots];
	List<NetPeer> m_peers;
	u32 m_rosterVersion = 0;
	bool m_rosterDirty = false;
	List<SessionEvent> m_events;
	String m_lastError;
	// Big messages being put together, by transport peer and channel ((peer << 8) | channel).
	std::unordered_map<u64, List<u8>> m_pieces;

	// Host
	NetPeer m_nextPeer = 2;
	std::unordered_map<PeerId, Client> m_clients;     // joined
	std::unordered_map<PeerId, u64> m_pending;        // accepted by the transport, waiting for their join message
	std::unordered_map<PeerId, u64> m_refusing;       // told why they can't join; closed after a moment

	// Client
	PeerId m_host = INVALID_PEER;
	List<i32> m_joinDevices;
	String m_refusal;
};
