#pragma once

#include <gauntlet/engine/core/byte_types.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/string.hpp>

// A way to send messages to other machines, shaped like EOS P2P and Steam's
// ISteamNetworkingMessages (see MULTIPLAYER_PLAN.md): peers ask to connect and are accepted,
// messages go on small numbered channels, unreliable or reliable, and everything that arrives is
// polled once a frame on the main thread. The LAN transport (lan_transport.hpp) imitates that on
// plain UDP; EOS and Steam transports wrap their SDKs behind the same interface.

using PeerId = u32;
static constexpr PeerId INVALID_PEER = 0;

enum class Reliability : u8
{
	UnreliableUnordered, // sent once, may be lost or arrive out of order
	ReliableUnordered,   // arrives exactly once, in any order
	ReliableOrdered,     // arrives exactly once, in the order sent on its channel
};

struct TransportEvent
{
	enum class Type : u8
	{
		IncomingRequest, // a peer asks to connect: Accept() or Close() it
		Connected,       // a connection (ours or one we accepted) is open
		Disconnected,    // closed by the other side, refused, timed out or never answered
		Message,
	};

	Type type = Type::Message;
	PeerId peer = INVALID_PEER;
	u8 channel = 0;
	List<u8> data; // Message only
	String reason; // Disconnected only
};

struct TransportConfig
{
	u16 port = 0;          // LAN: the UDP port to listen on (0: any free one, for a client)
	u32 maxPeers = 32;     // connection requests beyond this are refused ("full")
	u32 timeoutMs = 5000;  // a connected peer silent this long is dropped; a request unanswered this long fails

	// Testing aids: applied to what this transport sends.
	f32 simLossPercent = 0.0f; // 0..100
	f32 simLatencyMs = 0.0f;
	f32 simJitterMs = 0.0f;    // each packet waits latency + 0..jitter, so jitter also reorders
};

// What a host tells players looking for a game (LAN: answers to a broadcast; Steam: a lobby).
struct GameAdvert
{
	String game;       // which game it is (the "Title" setting): searches only find their own
	String name;       // who hosts it (the computer's or the Steam player's name)
	String version;    // the "Game Version" setting
	String detail;     // what the game says it is doing ("Picking heroes", "Level 2")
	u8 players = 0;
	u8 maxPlayers = 0;
	u32 id = 0;        // the same host found two ways (LAN: 127.0.0.1 and its LAN address) shows once
};

struct FoundGame
{
	String address;    // what Connect() takes
	GameAdvert advert;
};

struct SearchConfig
{
	String game;       // only adverts with this game
	u16 port = 0;      // LAN: the port hosts listen on (and the next three, for copies on one PC)
};

class Transport
{
public:
	// The biggest message Send() takes: what EOS allows in one packet, the smallest of the
	// transports. Bigger messages are split by the network layer.
	static constexpr u32 MaxMessageSize = 1170;
	static constexpr u8 MaxChannels = 8;

	virtual ~Transport() = default;

	virtual bool Start(const TransportConfig& config) = 0;
	// Tells connected peers it is closing, then closes everything.
	virtual void Stop() = 0;

	// Asks a peer to connect (LAN: "ip:port"); Connected or Disconnected follows. INVALID_PEER
	// when the address can't be used.
	virtual PeerId Connect(const String& address) = 0;
	virtual void Accept(PeerId peer) = 0;
	// Refuses a request or closes a connection; the other side gets Disconnected.
	virtual void Close(PeerId peer) = 0;

	// Queues a message for the next Flush(). False when the peer isn't connected, the channel
	// is out of range or the message is too big.
	virtual bool Send(PeerId peer, u8 channel, Reliability reliability, const u8* data, u32 size) = 0;
	// What arrived since the last call, appended to events.
	virtual void Poll(List<TransportEvent>& events) = 0;
	// Sends what was queued, resends what wasn't acknowledged, keeps quiet connections alive.
	virtual void Flush() = 0;

	virtual String GetAddress(PeerId peer) const = 0;
	// Round trip in milliseconds, smoothed; 0 until known.
	virtual f32 GetPing(PeerId peer) const = 0;

	// --- Finding games: transports that can't find games leave these be ---

	// Host, while started: what searches find (an empty game: nothing). Called when it changes.
	virtual void SetAdvert(const GameAdvert& advert) { (void)advert; }
	// Looks for games, started or not, until stopped. UpdateSearch() once a frame meanwhile.
	virtual void StartSearch(const SearchConfig& config) { (void)config; }
	virtual void StopSearch() {}
	virtual void UpdateSearch() {}
	// The games heard from lately, in the order first found.
	virtual List<FoundGame> GetFoundGames() const { return {}; }
	// This machine's name, as a host's advert gives it.
	virtual String GetLocalName() const { return ""; }
};
