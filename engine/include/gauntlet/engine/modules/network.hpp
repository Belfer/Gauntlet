#pragma once

#include "gauntlet/engine/network/session.hpp"

#include <functional>
#include <memory>

// The game's network session (see MULTIPLAYER_PLAN.md): host a game or join one, and keep
// Players in step with the host's roster, so every machine has the same player slots. A player
// of another machine has a remote device (InputDevice::Remote(slot)); Players::IsLocal tells
// them apart. Clients send their players' input and aim every frame; on the host a remote
// player's device reads it, so the same per-player queries work for everyone. (Any-device
// queries read only this machine's devices.)
//
// Frame loop: Poll() after Input::Poll(), Flush() after the scripts' update. The game leaves on
// shutdown and script reload, the editor also when play stops.
//
// Project settings: "Network Transport" (which registered transport: "lan"), "Network Port"
// (7777), "Game Version" (joiners must match the host's).
//
// Command line (the game, not the editor), for two copies on one PC:
//   --host                      host on the Network Port (--port N for another)
//   --join 127.0.0.1[:7777]     join a host
//   --net-sim loss=5,latency=80,jitter=20   lose and delay what this copy sends
//   --net-overlay               show peers, players, ping and traffic
class Network
{
public:
	using TransportFactory = std::function<std::unique_ptr<Transport>()>;
	// "lan" is registered at start-up; EOS and Steam transports register here too.
	static void RegisterTransport(const String& name, TransportFactory factory);

	static void Configure(int argc, char** argv);
	// Hosts (host) or joins joinAddress at the next Poll, as --host and --join do: for the
	// editor's Play, which has no command line of its own.
	static void StartWith(bool host, const String& joinAddress);
	// Declares the settings, then hosts or joins as the command line asked.
	static void Initialize();
	static void Shutdown();

	// port 0: the "Network Port" setting.
	static bool Host(u16 port = 0);
	// "ip" or "ip:port". Joining is under way when this returns true: IsJoining() until the host
	// answers, then IsActive(), or offline again with GetLastError().
	static bool Join(const String& address);
	static void Leave();

	static bool IsActive();   // hosting, or joined
	static bool IsServer();   // hosting
	static bool IsJoining();
	static NetPeer GetLocalPeer(); // 1 when hosting or offline
	static List<NetPeer> GetPeers(); // everyone in the game, this machine included
	static f32 GetPing(NetPeer peer);
	static String GetAddress(NetPeer peer);
	static const String& GetLastError();
	// What happened this frame (joined, peers in and out, game messages), after Poll().
	static const List<SessionEvent>& GetEvents();
	static Session* GetSession(); // nullptr until the first Host or Join

	static void Poll();
	static void Flush();

	// --- RPCs: the script layer (network_script.cpp) writes and runs them; this routes them ---
	// A client's RPC goes to the host, which checks it, runs it if it is for the host or for
	// everyone, and passes it on to the other clients it is for.
	static constexpr u8 RPC_OBJECT_KIND = Session::FirstGameKind + 1;
	static constexpr u8 RPC_STATIC_KIND = Session::FirstGameKind + 2;
	// Checks (run false) or runs (run true) an RPC from sender; false when refused.
	using RpcHandler = std::function<bool(NetPeer sender, u8 kind, const u8* data, u32 size, bool run)>;
	static void SetRpcHandler(RpcHandler handler);
	// To target, or everyone else with NO_PEER. delivery: GameObjectRpcDecl::Delivery (0 reliable,
	// 1 reliable unordered, 2 unreliable); channel 0..5. False offline or too big.
	static bool SendRpc(NetPeer target, u8 kind, u8 channel, u8 delivery, const List<u8>& payload);
	// Host: keeps an RPC just sent to everyone (one marked replay), for this scene load; netId is
	// its object's (0 for a class's). Replay sends them all again, in order, to a peer that has
	// loaded the scene late; Forget drops an object's when it goes.
	static void KeepForReplay(u8 kind, u8 channel, u8 delivery, u32 netId, const List<u8>& payload);
	static void Replay(NetPeer peer);
	static void Forget(u32 netId);
	// The peer whose RPC is running (0 outside one).
	static NetPeer GetRemoteSender();
	static void NoteRejected(NetPeer sender, const String& why);
	// A network id for an object made during play: the host hands them out (0 elsewhere).
	static u32 ReserveId();
	// Every GameObject class's #!rpc methods, hashed: joiners must have the same.
	static u32 GetRpcHash();
	// Session events (joined, peers in and out...) as they happen, for the scripts.
	using EventHandler = std::function<void(const SessionEvent&)>;
	static void SetEventHandler(EventHandler handler);

	// --- Transports ---
	// Every transport that can be used here ("lan", and "steam" in a Steam build).
	static List<String> GetTransports();
	// The one Host and Join use: the "Network Transport" setting unless the game picked one.
	static String GetTransport();
	// Takes effect at the next Host, Join or search (not in a game under way).
	static void SetTransport(const String& name);

	// --- Finding games ---
	// While hosting, what a search shows besides the host's name and players ("Level 2").
	static void SetAdvertDetail(const String& detail);
	// Looks for games of this game (the "Title" setting) until stopped: on the local network,
	// or Steam lobbies. A game under way keeps its transport; otherwise the current one.
	static void StartSearch();
	static void StopSearch();
	static bool IsSearching();
	static List<FoundGame> GetFoundGames();

	// Testing aids for this machine's sends (the command line's --net-sim).
	static void SetSimulation(f32 lossPercent, f32 latencyMs, f32 jitterMs);

	static bool IsOverlayVisible();
	static void SetOverlayVisible(bool visible);
	// An ImGui window with the session, its peers and players, and traffic. Between ImGui frames.
	static void DrawOverlay();
};
