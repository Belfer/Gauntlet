#include "gauntlet/engine/modules/network.hpp"

#include "gauntlet/engine/network/lan_transport.hpp"
#ifdef GAUNTLET_STEAM
#include "gauntlet/engine/network/steam_transport.hpp"
#endif
#include "gauntlet/engine/network/input_stream.hpp"
#include "gauntlet/engine/core/data.hpp"
#include "gauntlet/engine/core/input_map.hpp"
#include "gauntlet/engine/core/log.hpp"
#include "gauntlet/engine/core/version.hpp"
#include "gauntlet/engine/core/time.hpp"
#include "gauntlet/framework/gameobject.hpp"
#include "gauntlet/framework/components/transform.hpp"

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <unordered_map>

namespace
{
	std::unordered_map<String, Network::TransportFactory> s_factories;
	std::unique_ptr<Session> s_session;
	String s_sessionTransport;
	String s_chosenTransport; // the game's pick (Network::SetTransport); empty: the setting

	// Finding games
	bool s_searching = false;
	String s_advertDetail;
	GameAdvert s_advert;
	u32 s_advertId = 0;
	List<SessionEvent> s_events;
	String s_lastError;
	u32 s_appliedRoster = ~0u;

	// Players' input, client to host: game message kind 16 on channel 1, unreliable.
	constexpr u8 INPUT_KIND = Session::FirstGameKind;
	constexpr u8 INPUT_CHANNEL = 1;
	InputStreamWriter s_inputOut;
	InputStreamReader s_inputIn;

	// RPCs (the script layer reads and runs them) and the transform stream.
	Network::RpcHandler s_rpcHandler;
	Network::EventHandler s_eventHandler;
	NetPeer s_remoteSender = NO_PEER;
	String s_lastRejected;
	u32 s_nextReserved = 0;

	// What the host keeps to send a late client (Network::KeepForReplay), for one scene load.
	struct KeptRpc
	{
		u8 kind;
		u8 channel;
		u8 delivery;
		u32 netId;
		List<u8> payload;
	};
	List<KeptRpc> s_kept;
	u32 s_keptLoad = 0;
	constexpr size_t MAX_KEPT = 8192;

	// Drops what was kept for an earlier scene load.
	void TrimKept()
	{
		const u32 load = Scene::GetCurrent().GetLoadSerial();
		if (s_keptLoad != load)
		{
			s_kept.clear();
			s_keptLoad = load;
		}
	}
	constexpr u32 RESERVED_IDS = 0x10000000; // ids the host hands out start here; scene files' are below
	constexpr u8 RPC_CHANNEL_BASE = 2;       // an RPC's channel c goes on transport channel 2 + c

	constexpr u8 TRANSFORM_KIND = Session::FirstGameKind + 3;
	constexpr u8 TRANSFORM_CHANNEL = 1;
	constexpr u64 TRANSFORM_INTERVAL_MS = 33; // about 30 a second
	u64 s_lastTransformSend = 0;
	u32 s_transformTick = 0;
	struct TransformTarget
	{
		Vec3 position;
		Quat rotation;
		u32 tick = 0;
	};
	std::unordered_map<u32, TransformTarget> s_transformTargets;
	u16 s_transformScene = 0;

	// What the command line asked for, done on the first Poll, once the scripts are compiled
	// (the join check includes their RPCs).
	bool s_argPending = false;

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
		info.rpcHash = Network::GetRpcHash();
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

	// A session on the chosen transport (made again if the choice changed).
	bool EnsureSession()
	{
		const String name = Network::GetTransport();
		if (s_session && s_sessionTransport == name)
			return true;
		auto it = s_factories.find(name);
		if (it == s_factories.end())
		{
			s_lastError = "no network transport called \"" + name + "\"";
			GAUNTLET_LOGE("Network: {}", s_lastError);
			return false;
		}
#ifdef GAUNTLET_STEAM
		if (name == "steam")
		{
			String why;
			const int appId = Data::GetInt("Steam App ID", 480, DataTarget::GAME);
			if (!SteamTransport::InitSteam(static_cast<u32>(std::max(appId, 0)), why))
			{
				s_lastError = "Steam: " + why;
				GAUNTLET_LOGE("Network: {}", s_lastError);
				return false;
			}
			GAUNTLET_LOGI("Network: Steam is ready (app {})", appId);
		}
#endif
		s_session = std::make_unique<Session>(it->second());
		s_sessionTransport = name;
		return true;
	}

	String GameName()
	{
		return Data::GetString("Title", "Gauntlet", DataTarget::GAME);
	}

	// Host: what searches find, sent on when it changes.
	void UpdateAdvert()
	{
		GameAdvert advert;
		advert.game = GameName();
		advert.name = s_session->GetTransport().GetLocalName();
		advert.version = Data::GetString("Game Version", "", DataTarget::GAME);
		advert.detail = s_advertDetail;
		int players = 0;
		for (int i = 0; i < Session::MaxSlots; ++i)
			players += s_session->GetSlot(i).active;
		advert.players = static_cast<u8>(players);
		advert.maxPlayers = static_cast<u8>(s_session->GetMaxPlayers());
		while (s_advertId == 0)
			s_advertId = static_cast<u32>(std::rand()) * 65599u + static_cast<u32>(NowMs());
		advert.id = s_advertId;
		if (advert.game == s_advert.game && advert.name == s_advert.name && advert.version == s_advert.version &&
			advert.detail == s_advert.detail && advert.players == s_advert.players && advert.maxPlayers == s_advert.maxPlayers)
			return;
		s_advert = advert;
		s_session->GetTransport().SetAdvert(advert);
	}

	void UpdateSearch()
	{
		if (!s_searching)
			return;
		// Offline, the search follows the chosen transport; in a game, the game's.
		if (!(s_session && s_session->IsActive()) && !EnsureSession())
			return;
		SearchConfig config;
		config.game = GameName();
		config.port = SettingPort();
		Transport& transport = s_session->GetTransport();
		transport.StartSearch(config); // nothing new when already searching for it
		transport.UpdateSearch();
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
			for (const auto& v : in.vectors)
				Players::SetVector(i, v.name, Vec3(v.x, v.y, v.z));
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
			for (const auto& [name, value] : Players::GetVectors(i))
				f.vectors.push_back(PlayerVector { name, value.x, value.y, value.z });
			frames.push_back(std::move(f));
		}
		if (frames.empty())
			return;
		const List<u8> bytes = s_inputOut.Write(frames, Transport::MaxMessageSize - 1);
		s_session->Send(HOST_PEER, INPUT_KIND, INPUT_CHANNEL, Reliability::UnreliableUnordered, bytes.data(), static_cast<u32>(bytes.size()));
	}

	Reliability ToReliability(u8 delivery)
	{
		switch (delivery)
		{
		case 1: return Reliability::ReliableUnordered;
		case 2: return Reliability::UnreliableUnordered;
		default: return Reliability::ReliableOrdered;
		}
	}

	void Reject(NetPeer sender, const String& why)
	{
		s_lastRejected = "from peer " + std::to_string(sender) + ": " + why;
	}

	bool RunRpc(NetPeer sender, u8 kind, const u8* data, u32 size, bool run)
	{
		if (!s_rpcHandler)
			return false;
		const NetPeer previous = s_remoteSender;
		s_remoteSender = sender;
		const bool ok = s_rpcHandler(sender, kind, data, size, run);
		s_remoteSender = previous;
		return ok;
	}

	// An RPC message. From a client to the host: [target u32][delivery u8][payload]; the host
	// checks it, runs it if it is for the host or everyone, and passes it on as [sender u32][payload].
	// From the host: [sender u32][payload].
	void OnRpcMessage(const SessionEvent& e)
	{
		const u8* data = e.data.data();
		const u32 size = static_cast<u32>(e.data.size());
		if (!s_session->IsHost())
		{
			if (size < 4)
				return;
			u32 sender;
			std::memcpy(&sender, data, 4);
			RunRpc(sender, e.kind, data + 4, size - 4, true);
			return;
		}
		if (size < 5)
			return;
		u32 target;
		std::memcpy(&target, data, 4);
		const u8 delivery = data[4];
		const u8* payload = data + 5;
		const u32 payloadSize = size - 5;
		if (!RunRpc(e.peer, e.kind, payload, payloadSize, false))
			return; // the handler noted why
		if (target == NO_PEER || target == HOST_PEER)
			RunRpc(e.peer, e.kind, payload, payloadSize, true);
		if (target == HOST_PEER)
			return;

		List<u8> relay(4 + payloadSize);
		std::memcpy(relay.data(), &e.peer, 4);
		std::memcpy(relay.data() + 4, payload, payloadSize);
		for (NetPeer peer : s_session->GetPeers())
			if (peer != HOST_PEER && peer != e.peer && (target == NO_PEER || target == peer))
				s_session->Send(peer, e.kind, e.channel, ToReliability(delivery), relay.data(), static_cast<u32>(relay.size()));
	}

	// The transform stream: [sender u32][scene hash u16][tick u32][count u16], then per object
	// [network id u32][position 3 x f32][rotation 4 x f32].
	constexpr u32 TRANSFORM_HEADER = 12;
	constexpr u32 TRANSFORM_ENTRY = 4 + 12 + 16;

	void ReadTransforms(const SessionEvent& e)
	{
		const u8* data = e.data.data();
		const u32 size = static_cast<u32>(e.data.size());
		if (size < TRANSFORM_HEADER)
			return;
		u32 sender, tick;
		u16 hash, count;
		std::memcpy(&sender, data, 4);
		std::memcpy(&hash, data + 4, 2);
		std::memcpy(&tick, data + 6, 4);
		std::memcpy(&count, data + 10, 2);
		if (s_session->IsHost())
			sender = e.peer; // a client speaks for itself
		Scene& scene = Scene::GetCurrent();
		if (hash != scene.GetNetHash() || size < TRANSFORM_HEADER + count * TRANSFORM_ENTRY)
			return;

		bool any = false;
		for (u32 i = 0; i < count; ++i)
		{
			const u8* p = data + TRANSFORM_HEADER + i * TRANSFORM_ENTRY;
			u32 id;
			f32 v[7];
			std::memcpy(&id, p, 4);
			std::memcpy(v, p + 4, 28);
			GameObjectBase* obj = scene.FindByNetId(id);
			if (obj == nullptr || obj->GetAuthority() != sender || sender == s_session->GetLocalPeer())
				continue;
			any = true;
			TransformTarget& t = s_transformTargets[id];
			if (t.tick != 0 && static_cast<i32>(tick - t.tick) <= 0)
				continue; // an older one, late
			t.tick = tick;
			t.position = Vec3(v[0], v[1], v[2]);
			t.rotation = Quat(v[3], v[4], v[5], v[6]);
		}

		// The host passes clients' objects on to the other clients.
		if (any && s_session->IsHost() && e.peer != HOST_PEER)
		{
			List<u8> relay(e.data);
			std::memcpy(relay.data(), &e.peer, 4);
			for (NetPeer peer : s_session->GetPeers())
				if (peer != HOST_PEER && peer != e.peer)
					s_session->Send(peer, TRANSFORM_KIND, TRANSFORM_CHANNEL, Reliability::UnreliableUnordered, relay.data(), static_cast<u32>(relay.size()));
		}
	}

	// Objects others own move towards where their owner last said: quickly, so they follow
	// closely, but without jumps between the stream's ticks. Far off (a teleport): straight there.
	void FollowTransforms()
	{
		Scene& scene = Scene::GetCurrent();
		if (scene.GetNetHash() != s_transformScene)
		{
			s_transformTargets.clear();
			s_transformScene = scene.GetNetHash();
		}
		const f32 dt = Time::GetUnscaledDeltaTime();
		const f32 follow = 1.0f - std::exp(-dt * 20.0f);
		for (auto it = s_transformTargets.begin(); it != s_transformTargets.end();)
		{
			GameObjectBase* obj = scene.FindByNetId(it->first);
			if (obj == nullptr || !obj->GetEntity().IsValid() || !obj->GetEntity().HasComponent<Transform>())
			{
				it = s_transformTargets.erase(it);
				continue;
			}
			Transform& t = obj->GetEntity().GetComponent<Transform>();
			const Vec3 position = t.GetPosition();
			const Vec3 d = it->second.position - position;
			if (d.x * d.x + d.y * d.y + d.z * d.z > 25.0f)
				t.SetPosition(it->second.position);
			else
				t.SetPosition(Vec3::Lerp(position, it->second.position, follow));
			t.SetRotation(Quat::Slerp(t.GetRotation(), it->second.rotation, follow));
			++it;
		}
	}

	void SendTransforms()
	{
		const u64 now = NowMs();
		if (now - s_lastTransformSend < TRANSFORM_INTERVAL_MS)
			return;
		s_lastTransformSend = now;
		++s_transformTick;

		Scene& scene = Scene::GetCurrent();
		const NetPeer local = s_session->GetLocalPeer();
		const u32 perMessage = (Transport::MaxMessageSize - 1 - TRANSFORM_HEADER) / TRANSFORM_ENTRY;
		List<u8> message;
		u16 count = 0;
		auto send = [&]()
		{
			if (count == 0)
				return;
			std::memcpy(message.data() + 10, &count, 2);
			if (s_session->IsHost())
				s_session->Send(NO_PEER, TRANSFORM_KIND, TRANSFORM_CHANNEL, Reliability::UnreliableUnordered, message.data(), static_cast<u32>(message.size()));
			else
				s_session->Send(HOST_PEER, TRANSFORM_KIND, TRANSFORM_CHANNEL, Reliability::UnreliableUnordered, message.data(), static_cast<u32>(message.size()));
			count = 0;
		};
		for (GameObjectBase* obj : scene.GetSyncedObjects())
		{
			if (obj->GetNetId() == 0 || obj->GetAuthority() != local || !obj->GetEntity().IsValid() || !obj->GetEntity().HasComponent<Transform>())
				continue;
			if (count == 0)
			{
				message.assign(TRANSFORM_HEADER, 0);
				const u16 hash = scene.GetNetHash();
				std::memcpy(message.data(), &local, 4);
				std::memcpy(message.data() + 4, &hash, 2);
				std::memcpy(message.data() + 6, &s_transformTick, 4);
			}
			const Transform& t = obj->GetEntity().GetComponent<Transform>();
			const u32 id = obj->GetNetId();
			const Vec3& p = t.GetPosition();
			const Quat& q = t.GetRotation();
			const f32 v[7] = { p.x, p.y, p.z, q.x, q.y, q.z, q.w };
			const size_t at = message.size();
			message.resize(at + TRANSFORM_ENTRY);
			std::memcpy(message.data() + at, &id, 4);
			std::memcpy(message.data() + at + 4, v, 28);
			if (++count == perMessage)
				send();
		}
		send();
	}

	void GoOffline()
	{
		s_inputOut.Reset();
		s_inputIn.Reset();
		s_transformTargets.clear();
		s_kept.clear();
		s_remoteSender = NO_PEER;
		s_advert = GameAdvert{};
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

void Network::StartWith(bool host, const String& joinAddress)
{
	s_argHost = host;
	s_argJoin = host ? String() : joinAddress;
	s_argPending = host || !joinAddress.empty();
}

void Network::Initialize()
{
	Data::Declare<String>("Network Transport", "lan", DataTarget::GAME, "How machines talk in a network game: \"lan\" (UDP on the local network), or \"steam\" (Steam's relays, in a build with GAUNTLET_STEAM). A game can pick another while running.");
#ifdef GAUNTLET_STEAM
	Data::Declare<int>("Steam App ID", 480, DataTarget::GAME, "The game's Steam app id, for the steam transport when the game isn't started by Steam (480 is Valve's Spacewar, for testing).");
	if (s_factories.count("steam") == 0)
		RegisterTransport("steam", [] { return std::make_unique<SteamTransport>(); });
#endif
	Data::Declare<int>("Network Port", DEFAULT_PORT, DataTarget::GAME, "The UDP port a host listens on, and joiners connect to when the address has none.");
	Data::Declare<String>("Game Version", "", DataTarget::GAME, "Players can only play online together with the same game version (and the same engine version, scripts and input actions).");

	if (s_factories.count("lan") == 0)
		RegisterTransport("lan", [] { return std::make_unique<LanTransport>(); });

	s_argPending = s_argHost || !s_argJoin.empty();
}

void Network::Shutdown()
{
	Leave();
	s_searching = false;
	s_session.reset();
	s_sessionTransport.clear();
#ifdef GAUNTLET_STEAM
	SteamTransport::ShutdownSteam();
#endif
}

List<String> Network::GetTransports()
{
	List<String> names;
	for (const auto& [name, factory] : s_factories)
		names.push_back(name);
	std::sort(names.begin(), names.end());
	return names;
}

String Network::GetTransport()
{
	if (!s_chosenTransport.empty())
		return s_chosenTransport;
	return Data::GetString("Network Transport", "lan", DataTarget::GAME);
}

void Network::SetTransport(const String& name)
{
	s_chosenTransport = name;
}

void Network::SetAdvertDetail(const String& detail)
{
	s_advertDetail = detail;
}

void Network::StartSearch()
{
	s_searching = true;
}

void Network::StopSearch()
{
	s_searching = false;
	if (s_session)
		s_session->GetTransport().StopSearch();
}

bool Network::IsSearching()
{
	return s_searching;
}

List<FoundGame> Network::GetFoundGames()
{
	if (!s_searching || !s_session)
		return {};
	return s_session->GetTransport().GetFoundGames();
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
	if (s_sessionTransport == "lan")
		GAUNTLET_LOGI("Network: hosting on port {}", port);
	else
		GAUNTLET_LOGI("Network: hosting over {}", s_sessionTransport);
	return true;
}

bool Network::Join(const String& address)
{
	Leave();
	if (!EnsureSession())
		return false;
	String full = address;
	if (s_sessionTransport == "lan" && full.find(':') == String::npos)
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
	if (s_argPending)
	{
		s_argPending = false;
		if (s_argHost)
			Host(s_argPort);
		else
			Join(s_argJoin);
	}
	UpdateSearch();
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
	// The handlers run scripts, which may leave the game or host again: work on this frame's copy.
	const List<SessionEvent> events = s_events;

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
	}
	else
	{
		// A client waits for its first roster before touching its players.
		const bool hasRoster = s_session->IsHost() || (s_session->GetState() == Session::State::Client && !s_session->GetPeers().empty());
		if (hasRoster && s_session->GetRosterVersion() != s_appliedRoster)
			ApplyRoster();
		if (s_session->IsHost())
			FeedRemoteInput();
	}

	for (const auto& e : events)
	{
		if (!s_session->IsActive())
			break; // a handler left the game
		if (e.type == SessionEvent::Type::Message)
		{
			if (e.kind == RPC_OBJECT_KIND || e.kind == RPC_STATIC_KIND)
				OnRpcMessage(e);
			else if (e.kind == TRANSFORM_KIND)
				ReadTransforms(e);
		}
		else if (s_eventHandler)
		{
			s_eventHandler(e);
		}
	}
	// Join failures and disconnects arrive once the session is over.
	if (!s_session->IsActive() && s_eventHandler)
		for (const auto& e : events)
			if (e.type == SessionEvent::Type::JoinFailed || e.type == SessionEvent::Type::Disconnected)
				s_eventHandler(e);

	if (s_session->IsActive())
		FollowTransforms();
}

void Network::Flush()
{
	if (!s_session || !s_session->IsActive())
		return;
	if (s_session->GetState() == Session::State::Client)
		SendLocalInput();
	if (s_session->GetState() != Session::State::Joining)
		SendTransforms();
	if (s_session->IsHost())
		UpdateAdvert();
	s_session->Flush();
}

void Network::SetRpcHandler(RpcHandler handler)
{
	s_rpcHandler = std::move(handler);
}

void Network::SetEventHandler(EventHandler handler)
{
	s_eventHandler = std::move(handler);
}

bool Network::SendRpc(NetPeer target, u8 kind, u8 channel, u8 delivery, const List<u8>& payload)
{
	if (!IsActive() || channel > Transport::MaxChannels - 1 - RPC_CHANNEL_BASE)
		return false;
	const NetPeer local = s_session->GetLocalPeer();
	List<u8> message;
	if (s_session->IsHost())
	{
		message.resize(4);
		std::memcpy(message.data(), &local, 4);
	}
	else
	{
		message.resize(5);
		std::memcpy(message.data(), &target, 4);
		message[4] = delivery;
	}
	message.insert(message.end(), payload.begin(), payload.end());
	// Bigger than one transport message: the session sends it in pieces, reliably.
	if (message.size() + 1 > Session::MaxMessageSize)
	{
		GAUNTLET_LOGE("Network: an RPC of {} bytes is too big (at most {})", message.size(), Session::MaxMessageSize - 1);
		return false;
	}
	const u8 transportChannel = RPC_CHANNEL_BASE + channel;
	const Reliability reliability = ToReliability(delivery);
	if (!s_session->IsHost())
		return s_session->Send(HOST_PEER, kind, transportChannel, reliability, message.data(), static_cast<u32>(message.size()));
	if (target != NO_PEER)
		return s_session->Send(target, kind, transportChannel, reliability, message.data(), static_cast<u32>(message.size()));
	return s_session->Send(NO_PEER, kind, transportChannel, reliability, message.data(), static_cast<u32>(message.size()));
}

void Network::KeepForReplay(u8 kind, u8 channel, u8 delivery, u32 netId, const List<u8>& payload)
{
	if (!IsServer() || delivery == static_cast<u8>(GameObjectRpcDecl::Delivery::UNRELIABLE))
		return;
	TrimKept();
	if (s_kept.size() >= MAX_KEPT)
	{
		if (s_kept.size() == MAX_KEPT)
			GAUNTLET_LOGW("Network: {} RPCs kept for late joiners; no more are kept for this scene", MAX_KEPT);
		return;
	}
	s_kept.push_back({ kind, channel, delivery, netId, payload });
}

void Network::Replay(NetPeer peer)
{
	if (!IsServer() || peer == NO_PEER || peer == GetLocalPeer())
		return;
	TrimKept();
	for (const KeptRpc& k : s_kept)
		SendRpc(peer, k.kind, k.channel, k.delivery, k.payload);
	GAUNTLET_LOGI("Network: sent peer {} the {} RPCs it missed", peer, s_kept.size());
}

void Network::Forget(u32 netId)
{
	if (netId == 0)
		return;
	s_kept.erase(std::remove_if(s_kept.begin(), s_kept.end(), [netId](const KeptRpc& k) { return k.netId == netId; }), s_kept.end());
}

NetPeer Network::GetRemoteSender()
{
	return s_remoteSender;
}

void Network::NoteRejected(NetPeer sender, const String& why)
{
	Reject(sender, why);
	GAUNTLET_LOGW("Network: RPC {}", s_lastRejected);
}

u32 Network::ReserveId()
{
	if (!IsServer())
		return 0;
	return RESERVED_IDS + (++s_nextReserved);
}

u32 Network::GetRpcHash()
{
	List<String> classes = GameObject::GetClasses();
	std::sort(classes.begin(), classes.end());
	u32 hash = 2166136261u;
	for (const auto& name : classes)
	{
		const auto& rpcs = GameObject::GetClassMetaData(name).rpcs;
		if (rpcs.empty())
			continue;
		hash = Fnv1a(hash, name + ":");
		for (const auto& rpc : rpcs)
			hash = Fnv1a(hash, rpc.signature + "/" + std::to_string(static_cast<int>(rpc.mode)) + std::to_string(static_cast<int>(rpc.delivery)) + ";");
	}
	return hash;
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
	if (!s_lastRejected.empty())
		ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.4f, 1.0f), "Last refused RPC %s", s_lastRejected.c_str());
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
