# Multiplayer plan

Working plan for the `networking` branch (cut from c6f874d, where `main` and `release/1.0` meet).

- **Phase 0 — local multiplayer:** a Godot-style input map, several gamepads, one player per input
  device, and Dungeon playable by several people on one screen.
- **Phase 1 — networking:** swappable transports shaped like EOS P2P and Steam, a LAN transport on
  SDL_net, Godot-style RPCs in Wren, and online players that work like local ones.
- **Later:** EOS and Steam transports, lobbies, state sync, replicated spawning, prediction.

A game can mix both: two people on one PC plus one online player is three players, and the game
code doesn't care which is which.

## The model: devices, players, peers

| | What it is | Example |
|---|---|---|
| **Device** | One input peripheral. Keyboard and mouse together are one device; each gamepad is one device. | keyboard+mouse, pad 0, pad 1 |
| **Player** | One person in the game, bound to exactly one device. A second player needs a gamepad. | player 1 = keyboard+mouse, player 2 = pad 0 |
| **Peer** | One running copy of the game. Owns its local players. In phase 0 there is only the local peer. | host with 2 players, online peer with 1 |

Game code reads a player's *actions* (move, aim, attack), never devices. On a local player the
actions come from its device. In phase 1, a remote player's actions arrive over the network
instead, so heroes, enemies and the director don't change between local and online play.

# Phase 0: local multiplayer

## 1. Gamepads (engine, `input.cpp`)

Today `Input` opens only the first gamepad, and Dungeon reads only the keyboard and mouse.

- **Several gamepads:** up to 8, each in a stable slot that keeps its number while connected and is
  freed when unplugged; a pad plugged back in returns to its old slot when SDL reports the same
  device. Hot-plug events go to scripts.
- **Per-pad reads:** `Input.getAxis(axis, pad)`, `getButton(button, pad)`, `getButtonOnce(button, pad)`,
  `gamepadCount`, `isGamepadConnected(pad)`, `gamepadName(pad)`, `gamepadType(pad)` (Xbox,
  PlayStation, Switch… for button prompts; `SDL_GameControllerGetType` exists in 2.0.20). The current
  calls without a pad keep working and mean "any pad".
- **Rumble:** `Input.rumble(pad, low, high, seconds)` (`SDL_GameControllerRumble`).
- **Controller database:** devl's `gamecontrollerdb.txt` (SDL_GameControllerDB, 2.0.16 format, about
  600 KB) is in `engine/extern/SDL_GameControllerDB/` and is **compiled into the engine**: a build
  step (`engine/cmake/GamepadDb.cmake`) keeps the lines for the platform being built (about a third
  of the file) and writes them into a generated source file as a byte array, which `Input` loads
  with `SDL_GameControllerAddMappingsFromRW` before opening any pad. A byte array, not a string literal,
  because MSVC caps string literals at 64 KB. Packaged games get it with no file to ship. A
  `gamecontrollerdb.txt` next to the executable, and SDL's own `SDL_GAMECONTROLLERCONFIG`
  environment variable, still add or override mappings for pads the database doesn't know.

A stuck-keys fix in `input.cpp` is being worked on separately; it should land first so the two
don't collide.

## 2. Input map (engine): Godot's InputMap, kept in an asset

Like Godot: named **actions**, each with a list of **events** that trigger it, and a deadzone.
Unlike Godot, the map is an asset file, and the project settings only point at it:

```json
// demo/assets/Input/dungeon.inputmap  (project settings: "Input Map": "[assets]/Input/dungeon.inputmap")
{
  "actions": {
    "move_left":  { "deadzone": 0.2, "events": [ { "key": "A" }, { "key": "LEFT" }, { "axis": "STICK_LEFT_X", "direction": -1 } ] },
    "move_right": { "deadzone": 0.2, "events": [ { "key": "D" }, { "key": "RIGHT" }, { "axis": "STICK_LEFT_X", "direction": 1 } ] },
    "move_up":    { "deadzone": 0.2, "events": [ { "key": "W" }, { "axis": "STICK_LEFT_Y", "direction": 1 } ] },
    "move_down":  { "deadzone": 0.2, "events": [ { "key": "S" }, { "axis": "STICK_LEFT_Y", "direction": -1 } ] },
    "attack":     { "events": [ { "mouse": "LEFT" }, { "axis": "TRIGGER_RIGHT", "direction": 1 } ] },
    "ability":    { "events": [ { "mouse": "RIGHT" }, { "axis": "TRIGGER_LEFT", "direction": 1 } ] },
    "interact":   { "events": [ { "key": "E" }, { "button": "BUTTON_SOUTH" } ] },
    "potion":     { "events": [ { "key": "Q" }, { "button": "BUTTON_WEST" } ] },
    "pause":      { "events": [ { "key": "ESCAPE" }, { "button": "BUTTON_START" } ] },
    "ui_accept":  { "events": [ { "key": "ENTER" }, { "key": "SPACE" }, { "button": "BUTTON_SOUTH" } ] },
    "ui_cancel":  { "events": [ { "key": "ESCAPE" }, { "button": "BUTTON_EAST" } ] }
  }
}
```

- **Event kinds:** key, mouse button, gamepad button, gamepad axis with a direction (so a stick half
  or a trigger acts like a button with a strength). That covers Godot's set except mouse motion,
  which stays a direct read (see aim below).
- **Queries, as in Godot:** `isActionPressed(action)`, `isActionJustPressed`, `isActionJustReleased`,
  `getActionStrength` (0..1), `getAxis(negative, positive)` (-1..1) and `getVector(left, right, up,
  down)` (a 2D vector with a circular deadzone, like `Input.get_vector`).
- **Who is asking:** `player.input.isActionPressed("attack")` reads only that player's device.
  `Input.isActionPressed("ui_accept")` reads every device, for menus before anyone has joined.
- **Aim** isn't an action: the keyboard+mouse player aims at the mouse's ground point, a gamepad
  player aims with the right stick. `player.input.aim` gives a world-space direction either way, so
  Dungeon's hero doesn't need to know which.
- **Rebinding:** the asset holds the defaults; a player's changes are stored with the save data
  (`DataTarget.player`) as overrides on top of it, and reset to defaults by clearing them.
- **Editor:** opening a `.inputmap` asset shows an Input Map view: actions, their events, "press a
  key or button to add it", deadzone. The project settings view gets an asset field for it.
- **Phase 1 hook:** a player's action state each frame is a few bytes (a bit per button action, a
  byte per strength, two for aim), which is what clients send to the host.

## 3. Players (engine, Wren)

- `Players.list`, `Players.count`, `Players.max` (project setting, 4 for Dungeon).
- **Joining:** the first player gets keyboard+mouse or whichever device is used first. While the
  game allows joining (`Players.joining = true`, e.g. on the hero select screen), pressing
  `ui_accept` on an unused device adds a player bound to it. `Players.onJoined`, `onLeft`.
- **Leaving and unplugging:** a player whose pad is unplugged keeps their slot; the game gets
  `Players.onDeviceLost(player)` (Dungeon pauses and shows "reconnect pad or press to continue with
  another device"). The next unused device that presses `ui_accept` takes it over.
- Each player has `index`, `device`, `input`, `color`, and (phase 1) `peer` and `isLocal`.

## 4. Dungeon local co-op

Dungeon assumes one player today: `GameState.player`, `GameState.hero`, global health, potions and
gold, a camera with one target, `player.wren` reading the keyboard and mouse directly.

- **Input:** `player.wren` reads its player's actions and `input.aim` instead of keys and the mouse;
  all of Dungeon's controls go into `dungeon.inputmap`.
- **Players:** `GameState.players` replaces `GameState.player`; each player picks a hero on the select
  screen ("press A to join"), up to 4. Health, potions, gold and every other inventory item are each
  player's own.
- **Camera:** one shared screen. It frames every living hero, zooms out up to a limit, and heroes
  can't walk off it (a leash that holds them at the edge).
- **Aiming with a stick:** right stick aims, with light aim assist towards the nearest enemy in the
  cone; each player's reticle in their colour.
- **Enemies:** pick the nearest or most threatening hero instead of the one player; waves and boss
  health scale with the player count.
- **Death:** a downed hero can be revived by another standing next to them for a few seconds; the
  run ends when everyone is down.
- **Shop:** each player buys with their own gold; the shop serves whoever opened it.
- **HUD and menus:** a small health and potion panel per player in their corner; menus driven by
  `ui_*` actions so any pad can work them; pause from any player.

## Phase 0 milestones (one person, rough)

1. Several gamepads, embedded controller database, rumble, script API — 2–3 days
2. Input map: the asset, queries, per-player and any-device reads, aim, rebinding overrides — 3–4 days
3. Input Map editor view and the project setting — 2–3 days
4. Players: joining, device loss, script API — 2 days
5. Dungeon co-op: input map, players, hero select, camera, stick aim, enemy targeting, revive, HUD,
   menus — 2–3 weeks

About 4–5 weeks.

# Phase 1: networking

## Topology and how players travel

- **Host-authoritative.** The host runs the game. Each peer joins with its list of local players;
  the host assigns them player slots (the max counts players across all peers, not peers).
- **Input forwarding:** every frame, each client sends the action state of its local players to the
  host (unreliable, with the last few frames repeated so one lost packet costs nothing). On the
  host, a remote player's `input` is fed from those messages instead of a device: the same
  `isActionPressed` / `getVector` / `aim` calls work.
- **State back:** the host sends what clients need to draw the game (phase 1: RPCs for events and a
  simple transform stream for moving objects; proper state sync and smoothing are a later phase).
- **Mixed games:** a host with keyboard+mouse and a pad plus one online peer with a pad is three
  players. Peer ids: host = 1, like Godot.

## Transports shaped like EOS and Steam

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
using PeerId = u32;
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

SDL_net is **2.2.0, the copy devl uses**, in `engine/extern/SDL2_net` (already added on this
branch): the official Windows development package (`SDL2_net.dll` ships next to `SDL2.dll`), and its
source, which Linux builds into the executables so players need no extra package. SDL_net only
wraps sockets (`SDLNet_UDP_Open/Send/Recv`, `SDLNet_ResolveHost`, IPv4), so the LAN transport adds
what EOS and Steam do for us:

- **Connection handshake:** request (with protocol version and a random salt) → the `IncomingRequest`
  event → accept/reject reply → connected. Keepalives every 250 ms, timeout after 5 s, explicit
  disconnect message.
- **Packet header:** salt, sequence number, latest ack + 32-bit ack bitfield (each packet acks the
  last 33 received), then one or more messages `[channel][reliability][message id][size][bytes]`.
- **Reliable:** kept until acked, resent after ~1.5 × round-trip time; ping comes from the acks.
- **Ordered:** per channel, out-of-order reliable messages wait until the gap is filled.
- **Unreliable:** sent once, dropped if late.
- **Testing aids:** optional simulated loss, latency and jitter (settings and command line), so the
  reliability layer gets exercised on one PC.

## Network module

- `Network::Host(maxPlayers)`, `Join(address)`, `Leave()`, `IsActive`, `IsServer`, `LocalPeer`, `Peers`.
- **Frame loop** (`game_runtime.cpp`, `editor_runtime.cpp`): `Network::Poll()` after `Input::Poll()`,
  `Network::Flush()` after `Script::Update()`; leave on editor stop-play, script reload and shutdown.
- **Command line:** `--host`, `--join <address>`, `--net-sim loss=5,latency=80` for two copies on one PC.
- **Joining:** the joiner sends the engine version, project version, a hash of every RPC signature,
  the input map's action list and its local players; the host rejects mismatches with a reason or
  when there are no free player slots, then tells everyone who is in.
- **Messages:** `[kind][...]`, kinds: join, peer and player list, player input, rpc (later spawn, sync).
- **RPC arguments:** null, bool, number, string, list, map, Vec2/3/4, Quat, GameObject and Entity
  (as their netId). Anything else is a script error at the call.

## Network ids and authority

- `netId` on every GameObject. Scene objects: from their order in the scene file (same file
  everywhere, checked by a scene hash). Objects spawned during play: phase 1 has
  `Network.reserveId()` on the host, sent in an RPC; automatic spawn replication is later.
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
Player: peer  isLocal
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

- The repository's first ctest tests (`engine/tests`): input map loading and queries, argument
  encoding round trip, reliability layer under simulated loss and reordering, join rejected on a
  mismatch, RPC delivery and mode rejection between two LAN transports on 127.0.0.1. CI's Test step
  runs them on both platforms.
- Network overlay: peers, players, ping, packet loss, bytes per second, last rejected RPC.

## Phase 1 milestones (one person, rough)

1. `Transport` interface, LAN transport with handshake and reliability, simulated loss, tests — 5–6 days
2. Network module, frame-loop hooks, command line, join checks, peer and player lists — 3–4 days
3. Input forwarding for remote players — 3–4 days
4. `#!rpc` attributes, netId and authority, the transform stream, the Wren `network` module — 3–4 days
   (the transform stream moved here from step 3: it needs objects with the same id everywhere)
5. Dungeon online: host/join menu, remote heroes, events as RPCs, overlay — 1–2 weeks

About 4–5 weeks.

## Decisions

- Phase 0 first, then phase 1 (decided 2026-12-22).
- One player per device: keyboard and mouse is one player; each further player needs a gamepad.
- Input map: Godot's model, stored as an asset that the project settings point at.
- Dungeon co-op: gold and all inventory per player, revive, at most 4 players.
- SDL_net and the controller database: the copies devl uses.

## Progress

- [x] Several gamepads, embedded controller database, rumble, light bar, script API (phase 0, step 1)
- [x] Input map: `.inputmap` assets (events as text: `key:W`, `button:SOUTH`, `axis:LEFT_X-`), the
      "Input Map" project setting, Godot-style queries per device or any device, `getVector` with a
      round deadzone, rebinding with saved overrides, `Input.pressedEvent` for rebinding screens
      (phase 0, step 2). Aim stays in the game: `Player.usesKeyboardMouse` says whether to aim
      with the mouse or a stick.
- [x] Players: one per device, join by pressing `ui_accept` while joining is on, unplugged pads
      keep the player's slot and come back, another free device can take over, "Max Players"
      setting (phase 0, step 4). Dungeon has its input map asset; its scripts don't use it yet.
- [x] Input Map editor view and an asset field for the setting (phase 0, step 3): the Inspector edits a
      selected `.inputmap` (actions, deadzones, press-to-bind events), "New Input Map" in the Assets panel
- [x] Dungeon local co-op (phase 0, step 5), first pass: the scripts read the input map (one player:
      any device); players join on the hero picker and ready up; per-player health, potions, gold and
      upgrades (`PartyMember`); camera frames the party with a leash; right-stick aim with assist and
      per-player reticles; monsters target the nearest standing hero; downed heroes are revived by
      standing beside them, the run ends when all are down; shop serves whoever opened it; co-op HUD
      panels; menus on `ui_*` actions; pause on an unplugged pad; waves and boss health scale.
- [x] Dungeon co-op: joining mid-run (Start / Enter on a free device, the `join` action), a lantern
      per hero in the Deep, button prompts per pad type (`prompts.wren`: keys, A/B/X/Y, PlayStation shapes)
- [x] Dungeon co-op: no two players ready with the same hero (unless the open heroes run out), "Leave the run" in the pause menu
- [x] Button prompt icons: `UI.iconFont` / `UI.icon` bake glyphs of TrueType icon fonts into the UI atlas; the Dungeon uses Kenney's Input Prompts fonts (CC0, `demo/assets/Fonts/Input`) for keyboard and mouse, Xbox, PlayStation and Switch
- [ ] Dungeon co-op, still to do: playtesting with real pads
- [x] Phase 1, step 1: `Transport` interface (`network/transport.hpp`) and `LanTransport` on SDL_net UDP:
      request/accept/reject handshake with a salt, keepalives and timeouts, acks with a 32-bit window,
      reliable ordered and unordered messages on 8 channels with resends from the measured ping,
      unreliable messages, simulated loss, latency and jitter. Library `gauntlet_net`; tests in
      `engine/tests` (`gauntlet_net_tests`, run by CTest and CI's Test step)
- [x] Phase 1, step 2: `Session` (`network/session.hpp`, in `gauntlet_net`): join checks (engine and
      game version, RPC hash, input map actions, room for the joiner's players) with a reason on
      refusal, peer ids (host 1, clients 2, 3...), the roster of player slots kept the same on every
      machine, players added and removed after joining, game messages (kinds from 16) for the next
      steps; tested by `gauntlet_session_tests`. The `Network` module (`modules/network.hpp`) runs it
      in the frame loop (Poll after Input, Flush after the scripts; leaves on stop-play, reload and
      shutdown), keeps `Players` in step with the roster (`InputDevice::REMOTE`, `Players.peer`,
      `isLocal`, `localPeer`; a client's joins and leaves go to the host), the "Network Transport",
      "Network Port" and "Game Version" settings, `--host`, `--port`, `--join`, `--net-sim`, and an
      ImGui overlay with `--net-overlay` (peers, ping, players, traffic)
- [x] Phase 1, step 3: input forwarding. Clients send their players' action strengths (a byte each,
      in action-name order) and aim every frame, unreliable, repeating the last 4 frames
      (`network/input_stream.hpp`, tested by `gauntlet_input_stream_tests`); the host keeps the
      newest and remembers presses between its frames, so taps aren't lost. A remote player's device
      is `InputDevice::Remote(slot)` (-16 - slot): the per-player queries read what their machine sent.
      `Player.aim` (a Vec2 the game sets on the player's machine; since replaced by named vectors,
      `Player.setVector(name, v)` / `Player.vector(name)`), `Player.ownerDevice` (their device
      at home: `usesKeyboardMouse` / `usesGamepad` use it), `Input.isRemote(device)`
- [x] Phase 1, step 4: RPCs, network ids, authority, the transform stream and the Wren `network`
      module. A scene file's objects get netIds 1..N when it loads, with a hash of the scene so RPCs
      for another scene are refused; objects made during play take one from `Network.reserveId()`
      on the host (from 0x10000000), which the game passes on. `GameObject.netId`, `authority` (peer,
      host by default), `isAuthority`, `syncTransform`. `#!rpc(mode, reliability, callLocal, channel)`
      on GameObject methods (`rpc(name, args)`, `rpcId(peer, name, args)`) and on static methods of
      any class (`Network.rpc(cls, name, args)`); "authority" mode (the default) is for the object's
      authority, or the host for statics. Arguments: null, bools, numbers, strings, lists, maps,
      vectors, quaternions and GameObjects by netId (`network/net_value.hpp`, tested by
      `gauntlet_net_value_tests`). A client's RPC goes to the host, which checks it, runs it if it is
      for the host or everyone, and passes it on; the rpc hash is one of the join checks.
      `Network.remoteSender` inside one. syncTransform objects send position and rotation from their
      authority at about 30 Hz (the host relays clients'), and the others ease towards them.
      `Network.onJoined`, `onJoinFailed`, `onDisconnected`, `onPeerJoined`, `onPeerLeft`, `off`.
      Entity arguments are left out on purpose: entity ids are this machine's own, which is why
      entities live inside GameObjects, and GameObjects are what has the same id everywhere.
      (RPCs bigger than one message came later, below.)
- [x] Phase 1, step 5, first part: Dungeon online (`demo/assets/Scripts/online.wren`). Title > Online
      hosts or joins by address (typed with the number keys and `.`; kept in the "Join Address"
      setting). The host runs the game with its clients' input; clients follow its screens (hero
      picker, loading, play, death, victory) and wait for nothing: the host starts a level once every
      client has loaded it. Clients' characters are puppets: heroes (same netId on every machine,
      from their party slot) and monsters follow the host's transforms, state, animation and health
      (15 a second); the host's effects, sounds and toasts play on clients; purses and belts follow
      5 times a second. Monsters, crossbow bolts and spells made during play are spawned on clients
      by file (`Online.spawned`, `Online.shot`) and removed with the host's. A mouse player's aim goes
      with their input (now the player's `"aim"` vector). The host ending the game, or losing it, sends clients to the
      title. Engine: `Key.period`, and a bare `#!rpc` (no parentheses) now counts.
- [x] Phase 1, step 5, second part: the world on clients. Coins, potions and keys are thrown on
      clients as on the host and go when a hero takes them there. Chests (and their curse), levers,
      gates, seals and secret walls are object RPCs from the host (`netOpen_`, `netPull_`,
      `netGate_`, `netLight_`); clients run none of their game logic. Breakables, set dressing
      included, are smashed on clients by where they stood (`Online.smashed`: dressing follows each
      machine's Detail setting, so it has no network id). The gold chest is spawned and its
      key-bearer marked (`netKey_`). The level's own monsters now stream their transforms too. The
      Bone Pit's wave counter, countdown and wave cards follow the host (`Horde.sync_`). The Warden
      follows the host's acts for its boss bar and burns away with its axe and shield; the
      Unchained gets its flying pose 15 times a second (`netPose_`).
- [x] Phase 1, step 5: the merchant's shop online. The host runs it and the world stands still
      while anyone trades, as in local co-op. The shop shows on the shopper's own screen (the host
      sends who and which row with the screens it shares); everyone else sees "P2 is trading with
      Vesper". A remote shopper's keys and pad reach the host with their input; their mouse picks
      and clicks go as `Director.shopInput_`, and they hear their sales there. Vesper's greeting
      and cheer play on every machine. Engine: a class RPC now carries its scene, and GameObjects
      in it from another scene arrive as null (a level change raced the character stream onto the
      wrong objects). Console: `goto <name> [player]` and `gold [amount] [player]`.
- [x] Phase 1, step 5: the archer's ammo and the wizard's field on clients. The host sends the
      Archer's bolts and reload when it fires (`netAmmo_`), so the client's ammo meter matches,
      and the reload click plays only where the hero is simulated. The Wizard raises the field on
      the host; clients get it with `netShield_` and its flare when it turns a blow or a spell
      with `netPulse_`. Only the host deflects spells.
- [x] Phase 1, step 5: the bounty and the captive's rising on clients. The host keeps Vesper's
      board and sends each change (`Bounty.sync_`): the HUD and shop line, the notices, and the
      coins when it pays (the gold itself comes with the purses). The captive tells clients he is
      rising (`netRise_`); they play the violet light, the shed body and the drake climbing out
      themselves, and the host's clips, toasts, shakes and warp come as for anything else. The
      ascension's silence follows the host too. Console: `bounty [kind | bump]`.
- [x] Phase 1, step 5: main's new foes and traps online. The host's variant swaps, the minions a
      necromancer, a bone pile or a splitting elite raises, the archer's bolts and the bomber's
      smoke are spawned on clients (a cloud thins away on each machine by itself and hides what
      is in it there too). An elite's trait and what is left of its ward come with
      `netElite_`/`netWard_`. A bone pile knits on the host; clients follow its clock
      (`netKnit_`) and its blows (`netBlow_`). Grates open and shut on the host (`netOpen_`);
      clients only rattle them. Console: `elite [trait]` and `variants [count]`.
- [x] Phase 1, step 5: joining mid-run. A client that joins while the host's run is under way
      loads the host's level straight away (the host sends the level being played with its
      screens), and the host gives it a hero beside a standing one, as for a local player joining.
      Once the client has the level, the host catches it up (`Online.catchUp`): the objects made
      during play, where they stand now; the level's objects that are gone (`Online.gone_`); the
      breakables smashed (they go quietly); the bounty; and every call marked
      `#!rpc(replay = true)`: chests and their curse, levers, gates, seals, secret walls, grates,
      bone piles' blows, elites' traits, wards and keys, the Warden's act and the captive's rising.
      Other clients stand the newcomer's hero when the host's screens name it. A player who joins
      while the host is paused or trading gets their hero when play goes on. Engine:
      `#!rpc(replay = true)` (the host keeps those calls to everyone for the scene load, up to 8192),
      `Network.replay(peer)`, `Network.forget(netId)`, `Network.find(netId)`, and `Scene.serial`.
      Coins, potions and keys on the floor are thrown again from where they lie. Not caught up:
      the archer's ammo until the next shot, and a level the host is training in.
- [x] Editor: Play with more than one window, for trying a network game. The button beside
      Play sets how many copies run (1 to 4): the editor's Game view and the rest as the game
      runs, each in its own window placed down the right of the screen (`GAUNTLET_WINDOW`).
      Off by default, every window starts at the title like a normal launch, so the game's own
      menu decides who hosts. With "Start online" ticked the editor's game hosts and the windows
      join it. Extra arguments go to each window (`--net-overlay` by default). Stop, or closing
      the editor, closes them. Editor settings "Play Windows", "Play Online", "Play Window
      Arguments". Engine: `Network::StartWith`. Gilded Sin's title goes straight to a game hosted
      or joined outside its menu (`--host`, `--join`, or the editor). The host waits for any
      device to press accept and plays with that one. A client takes a seat like a local player,
      with accept on its pad or keyboard.
- [x] Gilded Sin's Online menu: Host a game / Address / Join / Back. The address is its own row:
      any typed text goes in it (`Input.text`, the frame's SDL text input), and Backspace there
      erases instead of going back. Engine: `Input.text`. The editor's Game view is drawn without
      blending, so its colours match the game's own window (translucent overlays left alpha
      below 1 in the frame, and the panel showed through).
- [x] Big messages: a game message too big for one transport message (an RPC, a catch-up list)
      goes in pieces, reliable and ordered on its channel, and is put together on the other side
      (`Session`, up to 256 KB). The Archer's bolts reach a player who joins mid-run
      (`Player.catchUp(peer)`). Training can't be reached online, so there is no training level
      to catch anyone up on.
- [x] Finding games: transports can advertise a host and search for hosts (`GameAdvert`,
      `SearchConfig`, `FoundGame` in transport.hpp). On the LAN a search broadcasts a question
      once a second to the Network Port and the three after it (and asks 127.0.0.1), and hosts
      answer from their game socket with their name, players, version and what they are doing.
      Script: `Network.searching`, `Network.games`, `Network.advertise(detail)`. Gilded Sin's
      Online menu lists the games found and joins them with one press; typing an address stays
      for the LAN.
- [x] Steam transport (`GAUNTLET_STEAM`, the SDK from `STEAMWORKS_SDK_DIR`, not in the
      repository): ISteamNetworkingMessages through Valve's relays, with the LAN transport's
      handshake on a channel of its own (hello, welcome or refuse, keepalives, timeout,
      goodbye); addresses are `steam:<SteamID64>`. A host's advert is a public lobby with the
      advert in its data; a search lists that game's lobbies worldwide. "Steam App ID" (480,
      Spacewar, for testing) goes to Steam through SteamAppId when the game wasn't started by
      Steam. Script: `Network.transports`, `Network.transport`; Gilded Sin's Online menu has a
      Local network / Steam row in a Steam build.
- [ ] Phase 1, step 5, still to do: achievements and progress for clients (only the host's save
      counts now).
