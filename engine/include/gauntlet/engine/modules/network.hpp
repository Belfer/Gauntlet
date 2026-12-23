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

	// Testing aids for this machine's sends (the command line's --net-sim).
	static void SetSimulation(f32 lossPercent, f32 latencyMs, f32 jitterMs);

	static bool IsOverlayVisible();
	static void SetOverlayVisible(bool visible);
	// An ImGui window with the session, its peers and players, and traffic. Between ImGui frames.
	static void DrawOverlay();
};
