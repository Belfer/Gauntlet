# Networking — phase 1 plan

Working plan for the `networking` branch (cut from c6f874d, where `main` and `release/1.0` meet).
Goal: multiplayer whose transports are swappable, with Epic Online Services (EOS) P2P and Steam as
the ones that matter for the final game, and a LAN UDP transport built on SDL_net for development
and local play. Scripts use Godot-style RPCs declared with Wren attributes.

## Design rule: the transport looks like EOS and Steam

EOS P2P (`EOS_P2P_SendPacket` / `ReceivePacket`) and Steam (`ISteamNetworkingMessages`) work the
same way, so the engine's transport interface copies that model and the LAN transport imitates it:

| | EOS P2P | Steam Networking Messages | Gauntlet `Transport` |
|---|---|---|---|
| Who | `EOS_ProductUserId` | `SteamNetworkingIdentity` | `PeerAddress` (opaque string: user id, or `ip:port` on LAN) mapped to a small `PeerId` |
| Session | connection request → `AcceptConnection` | session request → `AcceptSessionWithUser` | `IncomingRequest` event → `Accept` / `Reject` |
| Delivery | UnreliableUnordered, ReliableUnordered, ReliableOrdered | Unreliable, Reliable (ordered) | `UnreliableUnordered`, `ReliableUnordered`, `ReliableOrdered` (Steam maps both reliable kinds to Reliable) |
| Channels | `u8` channel | `int` channel | `u8` channel |
| Size | 1170 bytes per packet | ~1200 unreliable, 512 KB reliable | 1170 bytes per message (the smallest); the Network layer splits bigger reliable messages |
| Receive | poll per frame | poll per channel per frame | `Poll()` once per frame, main thread |
| Topology | any peer to any peer, relays through NAT | same | peer to peer; the game layer picks the topology |
| Finding games | Lobbies / Sessions | Steam lobbies | separate `Matchmaking` interface (LAN: broadcast discovery), not part of `Transport` |

```cpp
using PeerId = u32;                       // 0 = none/broadcast, assigned per transport connection
enum class Reliability : u8 { UnreliableUnordered, ReliableUnordered, ReliableOrdered };

struct TransportEvent
{
	enum class Type : u8 { IncomingRequest, Connected, Disconnected, Message };
	Type type;
	PeerId peer;
	u8 channel = 0;
	List<u8> data;           // Message only
	String reason;           // Disconnected only
};

class Transport
{
public:
	static constexpr u32 MaxMessageSize = 1170;

	virtual ~Transport() = default;
	virtual bool Start(const TransportConfig& config) = 0;   // bind / sign in; LAN: port
	virtual void Stop() = 0;

	virtual PeerId Connect(const String& address) = 0;      // sends a connection request
	virtual void Accept(PeerId peer) = 0;
	virtual void Close(PeerId peer) = 0;

	virtual bool Send(PeerId peer, u8 channel, Reliability reliability, const u8* data, u32 size) = 0;
	virtual void Poll(List<TransportEvent>& events) = 0;
	virtual void Flush() = 0;

	virtual String GetAddress(PeerId peer) const = 0;
	virtual f32 GetPing(PeerId peer) const = 0;
};
```

Transports register by name (`Network::RegisterTransport("lan", ...)`), the project setting
`"Network Transport"` picks one, and EOS and Steam sit behind CMake options
(`GAUNTLET_NETWORK_EOS`, `GAUNTLET_NETWORK_STEAM`) so builds without those SDKs still work.

## LAN transport: SDL_net + a small reliability layer

SDL_net 2 is a thin portable wrapper over sockets (`SDLNet_UDP_Open/Send/Recv`, `SDLNet_ResolveHost`,
IPv4). It has no connections, acks, ordering or resends, so the LAN transport adds what EOS and Steam
do for us:

- **Connection handshake:** request (with protocol version and a random salt) → the `IncomingRequest`
  event → accept/reject reply → connected. Keepalives every 250 ms, timeout after 5 s, explicit
  disconnect message.
- **Packet header:** salt, sequence number, latest ack + 32-bit ack bitfield (each packet acks the
  last 33 received), then one or more messages `[channel][reliability][message id][size][bytes]`.
- **Reliable:** kept until acked, resent after ~1.5 × round-trip time; round-trip time and ping come
  from the acks.
- **Ordered:** per channel, out-of-order reliable messages wait until the gap is filled.
- **Unreliable:** sent once, dropped if late.
- **Testing aids:** optional simulated loss, latency and jitter on the LAN transport (settings and
  command line), so reliability gets exercised on one PC.

SDL_net is vendored as source in `engine/extern/SDL2_net` (2.2.0, zlib licence, four C files built
against our SDL2) instead of the system package, so Windows and Linux build the same code without a
new install step in CI.

## Network module

- `Network::Host(maxPeers)`, `Join(address)`, `Leave()`, `IsActive`, `IsServer`, `LocalPeer`, `Peers`.
- **Frame loop** (`game_runtime.cpp`, `editor_runtime.cpp`): `Network::Poll()` after `Input::Poll()`,
  `Network::Flush()` after `Script::Update()`; leave on editor stop-play, script reload and shutdown.
- **Command line:** `--host`, `--join <address>`, `--net-sim loss=5,latency=80` for two copies on one PC.
- **Joining:** the joiner sends the engine version, project version, a hash of every RPC signature
  and the scene hash; the host rejects mismatches with a reason, then assigns game peer ids
  (host = 1, like Godot) and tells everyone who is in.
- **Topology for phase 1:** host-authoritative star. Clients connect only to the host; RPCs between
  clients go through it. The transports stay peer to peer so a mesh is possible later.
- **Messages:** `[kind][netId][rpc index][args]`, kinds: join, peer list, rpc (later spawn, sync).
- **RPC arguments:** null, bool, number, string, list, map, Vec2/3/4, Quat, GameObject and Entity
  (as their netId). Anything else is a script error at the call.

## Network ids and authority

- `netId` on every GameObject. Scene objects: from their order in the scene file (same file
  everywhere, checked by the scene hash). Objects spawned during play: phase 1 has
  `Network.reserveId()` on the host, sent in an RPC; automatic spawn replication is phase 2.
- `authority` peer on each object, the host by default.
- Static methods marked `#!rpc` give game-wide messages (start game, chat) with no GameObject.

## Script API

```wren
import "network" for Network

class Hero is GameObject {
  #!rpc(mode = "authority", reliability = "unreliable")
  syncAim(x, z) { ... }

  #!rpc(mode = "any", reliability = "reliable", callLocal = true, channel = 1)
  pickUp(item) { ... }            // item is a GameObject, sent as its netId

  update() {
    if (isAuthority) rpc("syncAim", [_aim.x, _aim.z])
  }
}

Network.host()   Network.join("192.168.1.20:7777")   Network.leave()
Network.isServer  Network.localPeer  Network.peers  Network.remoteSender   // inside an rpc
Network.onPeerJoined = Fn.new {|peer| ... }   onPeerLeft   onJoinFailed
GameObject: rpc(name, args)  rpcId(peer, name, args)  isAuthority  authority  authority=(peer)  netId
```

- `mode`: `authority` (only the object's authority may call it; the default) or `any`. The receiver
  rejects calls that break it and logs them.
- `reliability`: `unreliable`, `reliable` (ordered, the default) or `reliable_unordered`.
- `callLocal`: also run it on the caller.
- Read like `#!property` (`ReadPropertyDecls` in `script.cpp`) into `GameObjectMetaData::rpcs`.
  Wren methods differ by arity, so the attribute marks one signature and `rpc("name", args)` picks
  it by argument count. Each RPC's index is its place in the sorted signature list, the same on
  every peer.

## Tests and tools

- The repository's first ctest tests (`engine/tests`): argument encoding round trip, reliability
  layer under simulated loss and reordering, join rejected on a hash mismatch, RPC delivery and mode
  rejection between two LAN transports on 127.0.0.1. CI's Test step runs them on both platforms.
- Network overlay: peers, ping, packet loss, bytes per second, last rejected RPC.
- A small test scene: two peers each move a capsule the other sees, plus a chat line.

## Not in phase 1

Automatic state sync (`#!sync` properties), replicated spawning, interpolation and prediction,
EOS and Steam transports, lobbies, LAN discovery, Dungeon co-op.

## Milestones (one person, rough)

1. `Transport` interface, vendored SDL_net, LAN transport with handshake and reliability, simulated
   loss, tests — 5–6 days
2. Network module, frame-loop hooks, command line, join checks, peer list, argument encoding — 3–4 days
3. `#!rpc` attributes, netId and authority, the Wren `network` module — 3–4 days
4. Test scene, overlay, docs page — 2–3 days

About 3 weeks; the hand-written reliability layer costs 2–3 days more than ENet would have.
