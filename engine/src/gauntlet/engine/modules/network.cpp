#include "gauntlet/engine/modules/network.hpp"

#include "gauntlet/engine/network/lan_transport.hpp"
#include "gauntlet/engine/network/input_stream.hpp"
#include "gauntlet/engine/core/data.hpp"
#include "gauntlet/engine/core/input_map.hpp"
#include "gauntlet/engine/core/log.hpp"
#include "gauntlet/engine/core/version.hpp"

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <unordered_map>

namespace
{
	std::unordered_map<String, Network::TransportFactory> s_factories;
	std::unique_ptr<Session> s_session;
	String s_sessionTransport;
	List<SessionEvent> s_events;
	String s_lastError;
	u32 s_appliedRoster = ~0u;

	// Players' input, client to host: game message kind 16 on channel 1, unreliable.
	constexpr u8 INPUT_KIND = Session::FirstGameKind;
	constexpr u8 INPUT_CHANNEL = 1;
	InputStreamWriter s_inputOut;
	InputStreamReader s_inputIn;

	f32 s_simLoss = 0.0f, s_simLatency = 0.0f, s_simJitter = 0.0f;
	bool s_overlay = false;

	// The command line's request, carried out by Initialize.
	bool s_argHost = false;
	u16 s_argPort = 0;
	String s_argJoin;

	// Traffic per second for the overlay.
	u64 s_rateStart = 0, s_rateSent = 0, s_rateReceived = 0;
	f32 s_sentPerSecond = 0.0f, s_receivedPerSecond = 0.0f;

	constexpr int DEFAULT_PORT = 7777;

	u64 NowMs()
	{
		using namespace std::chrono;
		return static_cast<u64>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
	}

	u32 Fnv1a(u32 hash, const String& text)
	{
		for (char c : text)
		{
			hash ^= static_cast<u8>(c);
			hash *= 16777619u;
		}
		return hash;
	}

	// Joiners must have the same actions: their inputs are read by name on the host.
	// (Each player's own bindings don't matter.)
	u32 InputHash()
	{
		List<String> names;
		for (const auto& action : InputMap::GetActions())
			names.push_back(action.name);
		std::sort(names.begin(), names.end());
		u32 hash = 2166136261u;
		for (const auto& name : names)
			hash = Fnv1a(Fnv1a(hash, name), "\n");
		return hash;
	}

	SessionInfo Info()
	{
		SessionInfo info;
		info.engineVersion = GAUNTLET_VERSION_STR;
		info.gameVersion = Data::GetString("Game Version", "", DataTarget::GAME);
		info.rpcHash = 0; // no #!rpc yet
		info.inputHash = InputHash();
		return info;
	}

	TransportConfig Config(u16 port)
	{
		TransportConfig config;
		config.port = port;
		config.simLossPercent = s_simLoss;
		config.simLatencyMs = s_simLatency;
		config.simJitterMs = s_simJitter;
		return config;
	}

	u16 SettingPort()
	{
		const int port = Data::GetInt("Network Port", DEFAULT_PORT, DataTarget::GAME);
		return static_cast<u16>(port > 0 && port <= 65535 ? port : DEFAULT_PORT);
	}

	// A session on the transport the settings name (made again if the setting changed).
	bool EnsureSession()
	{
		const String name = Data::GetString("Network Transport", "lan", DataTarget::GAME);
		if (s_session && s_sessionTransport == name)
			return true;
		auto it = s_factories.find(name);
		if (it == s_factories.end())
		{
			s_lastError = "no network transport called \"" + name + "\"";
			GAUNTLET_LOGE("Network: {}", s_lastError);
			return false;
		}
		s_session = std::make_unique<Session>(it->second());
		s_sessionTransport = name;
		return true;
	}

	bool IsClient()
	{
		return s_session && (s_session->GetState() == Session::State::Client || s_session->GetState() == Session::State::Joining);
	}

	// The input map's actions sorted by name: the order input is sent in (the session checked
	// both sides have the same names).
	List<int> ActionOrder()
	{
		const auto& actions = InputMap::GetActions();
		List<int> order(actions.size());
		for (size_t i = 0; i < order.size(); ++i)
			order[i] = static_cast<int>(i);
		std::sort(order.begin(), order.end(), [&](int a, int b) { return actions[a].name < actions[b].name; });
		return order;
	}

	// Host: what each client sent, into its players' remote devices.
	void FeedRemoteInput()
	{
		const List<int> order = ActionOrder();
		const size_t count = order.size();
		for (int i = 0; i < Players::MAX_PLAYERS; ++i)
		{
			if (!Players::IsActive(i) || Players::IsLocal(i))
			{
				if (i < InputStreamReader::MaxSlots)
					s_inputIn.ForgetSlot(i);
				continue;
			}
			RemoteInputState& in = s_inputIn.Get(i);
			if (!in.known)
				continue;
			List<f32> strengths(count, 0.0f);
			List<u8> pressed(count, 0);
			for (size_t k = 0; k < count && k < in.strengths.size(); ++k)
			{
				strengths[order[k]] = in.strengths[k];
				pressed[order[k]] = in.pressedSince[k];
				in.pressedSince[k] = 0;
			}
			InputMap::SetRemoteInput(i, strengths, pressed);
			Players::SetAim(i, Vec2(in.aimX, in.aimY));
		}
		InputMap::UpdateRemote();
	}

	// Client: this frame's input of our players, to the host.
	void SendLocalInput()
	{
		const auto& actions = InputMap::GetActions();
		const List<int> order = ActionOrder();
		const NetPeer local = s_session->GetLocalPeer();
		List<PlayerInputFrame> frames;
		for (int i = 0; i < Players::MAX_PLAYERS; ++i)
		{
			const SessionSlot& slot = s_session->GetSlot(i);
			if (!Players::IsLocal(i) || !slot.active || slot.peer != local)
				continue;
			PlayerInputFrame f;
			f.slot = static_cast<u8>(i);
			const int device = Players::GetDevice(i);
			f.strengths.resize(order.size(), 0.0f);
			if (device != InputDevice::NONE)
				for (size_t k = 0; k < order.size(); ++k)
					f.strengths[k] = InputMap::GetActionStrength(actions[order[k]].name, device);
			const Vec2 aim = Players::GetAim(i);
			f.aimX = aim.x;
			f.aimY = aim.y;
			frames.push_back(std::move(f));
		}
		if (frames.empty())
			return;
		const List<u8> bytes = s_inputOut.Write(frames, Transport::MaxMessageSize - 1);
		s_session->Send(HOST_PEER, INPUT_KIND, INPUT_CHANNEL, Reliability::UnreliableUnordered, bytes.data(), static_cast<u32>(bytes.size()));
	}

	void GoOffline()
	{
		s_inputOut.Reset();
		s_inputIn.Reset();
		Players::SetNetworkHooks(nullptr, nullptr);
		for (int i = 0; i < Players::MAX_PLAYERS; ++i)
			if (Players::IsActive(i) && !Players::IsLocal(i))
				Players::Remove(i);
		Players::SetLocalPeer(HOST_PEER);
		s_appliedRoster = ~0u;
	}

	void InstallHooks()
	{
		Players::SetNetworkHooks(
			[](int device)
			{
				// A client's new player waits for the host to give it a slot.
				if (!IsClient())
					return false;
				s_session->RequestPlayer(device);
				return true;
			},
			[](int player)
			{
				if (s_session && s_session->IsHost())
				{
					if (!Players::IsLocal(player))
						s_session->ClearSlot(player); // the host sends a remote player away
					return false;
				}
				if (s_session && s_session->GetState() == Session::State::Client)
				{
					if (Players::IsLocal(player))
						s_session->RequestLeave(player);
					return true; // the roster says when they're gone; other machines' players aren't ours to remove
				}
				return false;
			});
	}

	// Players as the roster says: removals first, so a player moving slots frees their device.
	void ApplyRoster()
	{
		const NetPeer local = s_session->GetLocalPeer();
		for (int i = 0; i < Players::MAX_PLAYERS; ++i)
		{
			const SessionSlot& slot = s_session->GetSlot(i);
			if (!Players::IsActive(i))
				continue;
			const bool keep = slot.active && (slot.peer == local) == Players::IsLocal(i) && slot.peer == Players::GetPeer(i);
			// The host's own players are this machine's to add and remove.
			if (!keep && !(s_session->IsHost() && Players::IsLocal(i)))
				Players::Remove(i);
		}
		for (int i = 0; i < Players::MAX_PLAYERS; ++i)
		{
			const SessionSlot& slot = s_session->GetSlot(i);
			if (!slot.active || (s_session->IsHost() && slot.peer == local))
				continue;
			if (slot.peer == local)
			{
				// A device another of our players holds (they moved slots) is free once removed above.
				const int device = Players::FindByDevice(slot.device) >= 0 ? InputDevice::NONE : slot.device;
				const int own = Players::IsLocal(i) ? Players::GetDevice(i) : device;
				Players::Assign(i, own, local, own);
			}
			else
			{
				Players::Assign(i, InputDevice::Remote(i), slot.peer, slot.device);
			}
		}
		s_appliedRoster = s_session->GetRosterVersion();
	}

	void LogEvent(const SessionEvent& e)
	{
		switch (e.type)
		{
		case SessionEvent::Type::Joined: GAUNTLET_LOGI("Network: joined as peer {}", e.peer); break;
		case SessionEvent::Type::JoinFailed: GAUNTLET_LOGW("Network: couldn't join: {}", e.reason); break;
		case SessionEvent::Type::Disconnected: GAUNTLET_LOGW("Network: disconnected: {}", e.reason); break;
		case SessionEvent::Type::PeerJoined: GAUNTLET_LOGI("Network: peer {} joined", e.peer); break;
		case SessionEvent::Type::PeerLeft: GAUNTLET_LOGI("Network: peer {} left{}{}", e.peer, e.reason.empty() ? "" : ": ", e.reason); break;
		case SessionEvent::Type::Message: break;
		}
	}

	String DeviceName(int device)
	{
		if (device == InputDevice::KEYBOARD_MOUSE) return "keyboard";
		if (InputDevice::IsRemote(device)) return "remote";
		if (device == InputDevice::NONE) return "none";
		if (device >= 0) return "pad " + std::to_string(device);
		return "?";
	}

	void ParseSimulation(const String& text)
	{
		// loss=5,latency=80,jitter=20
		size_t start = 0;
		while (start < text.size())
		{
			size_t end = text.find(',', start);
			if (end == String::npos)
				end = text.size();
			const String part = text.substr(start, end - start);
			const size_t eq = part.find('=');
			if (eq != String::npos)
			{
				const String key = part.substr(0, eq);
				const f32 value = static_cast<f32>(std::atof(part.c_str() + eq + 1));
				if (key == "loss") s_simLoss = std::clamp(value, 0.0f, 100.0f);
				else if (key == "latency") s_simLatency = std::max(value, 0.0f);
				else if (key == "jitter") s_simJitter = std::max(value, 0.0f);
			}
			start = end + 1;
		}
	}
}

void Network::RegisterTransport(const String& name, TransportFactory factory)
{
	s_factories[name] = std::move(factory);
}

void Network::Configure(int argc, char** argv)
{
	for (int i = 1; i < argc; ++i)
	{
		const String arg = argv[i];
		const bool hasValue = i + 1 < argc && argv[i + 1][0] != '-';
		if (arg == "--host")
			s_argHost = true;
		else if (arg == "--port" && hasValue)
			s_argPort = static_cast<u16>(std::atoi(argv[++i]));
		else if (arg == "--join" && hasValue)
			s_argJoin = argv[++i];
		else if (arg == "--net-sim" && hasValue)
			ParseSimulation(argv[++i]);
		else if (arg == "--net-overlay")
			s_overlay = true;
	}
}

void Network::Initialize()
{
	Data::Declare<String>("Network Transport", "lan", DataTarget::GAME, "How machines talk in a network game: \"lan\" (UDP on the local network).");
	Data::Declare<int>("Network Port", DEFAULT_PORT, DataTarget::GAME, "The UDP port a host listens on, and joiners connect to when the address has none.");
	Data::Declare<String>("Game Version", "", DataTarget::GAME, "Players can only play online together with the same game version (and the same engine version, scripts and input actions).");

	if (s_factories.count("lan") == 0)
		RegisterTransport("lan", [] { return std::make_unique<LanTransport>(); });

	if (s_argHost)
		Host(s_argPort);
	else if (!s_argJoin.empty())
		Join(s_argJoin);
}

void Network::Shutdown()
{
	Leave();
	s_session.reset();
	s_sessionTransport.clear();
}

bool Network::Host(u16 port)
{
	Leave();
	if (!EnsureSession())
		return false;
	if (port == 0)
		port = SettingPort();
	if (!s_session->Host(Config(port), Info(), Players::GetMax()))
	{
		s_lastError = s_session->GetLastError() + " " + std::to_string(port);
		GAUNTLET_LOGE("Network: couldn't host: {}", s_lastError);
		return false;
	}
	s_lastError.clear();
	Players::SetLocalPeer(HOST_PEER);
	InstallHooks();
	GAUNTLET_LOGI("Network: hosting on port {}", port);
	return true;
}

bool Network::Join(const String& address)
{
	Leave();
	if (!EnsureSession())
		return false;
	String full = address;
	if (full.find(':') == String::npos)
		full += ":" + std::to_string(SettingPort());

	List<i32> devices;
	for (int i = 0; i < Players::MAX_PLAYERS; ++i)
		if (Players::IsLocal(i))
			devices.push_back(Players::GetDevice(i));

	if (!s_session->Join(Config(0), full, Info(), devices))
	{
		s_lastError = s_session->GetLastError();
		GAUNTLET_LOGE("Network: couldn't join {}: {}", full, s_lastError);
		return false;
	}
	s_lastError.clear();
	InstallHooks();
	GAUNTLET_LOGI("Network: joining {}", full);
	return true;
}

void Network::Leave()
{
	if (s_session && s_session->IsActive())
	{
		GAUNTLET_LOGI("Network: {}", s_session->IsHost() ? "stopped hosting" : "left the game");
		s_session->Leave();
	}
	if (s_session)
		GoOffline();
	s_events.clear();
}

bool Network::IsActive()
{
	return s_session && (s_session->IsHost() || s_session->GetState() == Session::State::Client);
}

bool Network::IsServer()
{
	return s_session && s_session->IsHost();
}

bool Network::IsJoining()
{
	return s_session && s_session->GetState() == Session::State::Joining;
}

NetPeer Network::GetLocalPeer()
{
	return IsActive() ? s_session->GetLocalPeer() : HOST_PEER;
}

List<NetPeer> Network::GetPeers()
{
	return IsActive() ? s_session->GetPeers() : List<NetPeer>{ HOST_PEER };
}

f32 Network::GetPing(NetPeer peer)
{
	return s_session ? s_session->GetPing(peer) : 0.0f;
}

String Network::GetAddress(NetPeer peer)
{
	return s_session ? s_session->GetAddress(peer) : "";
}

const String& Network::GetLastError()
{
	return s_lastError;
}

const List<SessionEvent>& Network::GetEvents()
{
	return s_events;
}

Session* Network::GetSession()
{
	return s_session.get();
}

void Network::Poll()
{
	s_events.clear();
	if (!s_session || !s_session->IsActive())
		return;

	// The host's own players into the roster: they joined and left through Players this frame.
	if (s_session->IsHost())
	{
		s_session->SetMaxPlayers(Players::GetMax());
		for (int i = 0; i < Players::MAX_PLAYERS; ++i)
		{
			const SessionSlot& slot = s_session->GetSlot(i);
			if (Players::IsLocal(i))
				s_session->SetLocalSlot(i, Players::GetDevice(i));
			else if (!Players::IsActive(i) && slot.active && slot.peer == HOST_PEER)
				s_session->ClearSlot(i);
		}
	}

	s_session->Update();
	s_session->TakeEvents(s_events);

	for (const auto& e : s_events)
	{
		LogEvent(e);
		if (e.type == SessionEvent::Type::Message && e.kind == INPUT_KIND && s_session->IsHost())
		{
			const NetPeer from = e.peer;
			s_inputIn.Read(from, e.data.data(), static_cast<u32>(e.data.size()),
				[from](int slot) { const SessionSlot& s = s_session->GetSlot(slot); return s.active && s.peer == from; });
		}
		else if (e.type == SessionEvent::Type::PeerLeft)
			s_inputIn.ForgetSender(e.peer);
		else if (e.type == SessionEvent::Type::Joined)
			Players::SetLocalPeer(e.peer);
		else if (e.type == SessionEvent::Type::JoinFailed || e.type == SessionEvent::Type::Disconnected)
			s_lastError = e.reason;
	}

	if (!s_session->IsActive())
	{
		GoOffline();
		return;
	}
	// A client waits for its first roster before touching its players.
	const bool hasRoster = s_session->IsHost() || (s_session->GetState() == Session::State::Client && !s_session->GetPeers().empty());
	if (hasRoster && s_session->GetRosterVersion() != s_appliedRoster)
		ApplyRoster();
	if (s_session->IsHost())
		FeedRemoteInput();
}

void Network::Flush()
{
	if (!s_session || !s_session->IsActive())
		return;
	if (s_session->GetState() == Session::State::Client)
		SendLocalInput();
	s_session->Flush();
}

void Network::SetSimulation(f32 lossPercent, f32 latencyMs, f32 jitterMs)
{
	s_simLoss = lossPercent;
	s_simLatency = latencyMs;
	s_simJitter = jitterMs;
	if (s_session)
		if (auto* lan = dynamic_cast<LanTransport*>(&s_session->GetTransport()))
			lan->SetSimulation(lossPercent, latencyMs, jitterMs);
}

bool Network::IsOverlayVisible()
{
	return s_overlay;
}

void Network::SetOverlayVisible(bool visible)
{
	s_overlay = visible;
}

void Network::DrawOverlay()
{
	if (!s_overlay)
		return;

	ImGui::SetNextWindowPos(ImVec2(8, 8), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowBgAlpha(0.75f);
	if (!ImGui::Begin("Network", &s_overlay, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing))
	{
		ImGui::End();
		return;
	}

	if (IsServer())
		ImGui::Text("Hosting (peer 1)");
	else if (IsActive())
		ImGui::Text("Joined as peer %u", s_session->GetLocalPeer());
	else if (IsJoining())
		ImGui::Text("Joining...");
	else
		ImGui::Text("Offline");
	if (!s_lastError.empty())
		ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s", s_lastError.c_str());
	if (s_simLoss > 0.0f || s_simLatency > 0.0f || s_simJitter > 0.0f)
		ImGui::Text("Simulating: %.0f%% loss, %.0f ms + 0..%.0f ms", s_simLoss, s_simLatency, s_simJitter);

	if (IsActive())
	{
		ImGui::Separator();
		ImGui::Text("Peers");
		for (NetPeer peer : s_session->GetPeers())
		{
			if (peer == s_session->GetLocalPeer())
				ImGui::BulletText("%u  (this machine)", peer);
			else
			{
				const String address = s_session->GetAddress(peer);
				const f32 ping = s_session->GetPing(peer);
				if (address.empty())
					ImGui::BulletText("%u", peer);
				else
					ImGui::BulletText("%u  %s  %.0f ms", peer, address.c_str(), ping);
			}
		}
	}

	ImGui::Separator();
	ImGui::Text("Players (max %d)", Players::GetMax());
	for (int i = 0; i < Players::MAX_PLAYERS; ++i)
		if (Players::IsActive(i))
			ImGui::BulletText("%d  peer %u  %s%s", i + 1, Players::GetPeer(i), DeviceName(Players::GetDevice(i)).c_str(), Players::IsLocal(i) ? "" : "  (remote)");

	if (s_session)
		if (auto* lan = dynamic_cast<LanTransport*>(&s_session->GetTransport()))
		{
			const auto& stats = lan->GetStats();
			const u64 now = NowMs();
			if (s_rateStart == 0 || now < s_rateStart || stats.bytesSent < s_rateSent || stats.bytesReceived < s_rateReceived)
			{
				s_rateStart = now;
				s_rateSent = stats.bytesSent;
				s_rateReceived = stats.bytesReceived;
			}
			else if (now - s_rateStart >= 1000)
			{
				const f32 seconds = static_cast<f32>(now - s_rateStart) / 1000.0f;
				s_sentPerSecond = static_cast<f32>(stats.bytesSent - s_rateSent) / seconds;
				s_receivedPerSecond = static_cast<f32>(stats.bytesReceived - s_rateReceived) / seconds;
				s_rateStart = now;
				s_rateSent = stats.bytesSent;
				s_rateReceived = stats.bytesReceived;
			}
			ImGui::Separator();
			ImGui::Text("Sent %.1f KB/s, received %.1f KB/s", s_sentPerSecond / 1024.0f, s_receivedPerSecond / 1024.0f);
			ImGui::Text("Packets %llu out, %llu in, %llu resent, %llu dropped (simulated)",
				static_cast<unsigned long long>(stats.packetsSent), static_cast<unsigned long long>(stats.packetsReceived),
				static_cast<unsigned long long>(stats.resends), static_cast<unsigned long long>(stats.simDropped));
		}

	ImGui::End();
}
