#include <gauntlet/engine/network/steam_transport.hpp>

#include <steam/steam_api.h>
#include <steam/isteamnetworkingmessages.h>
#include <steam/isteamnetworkingutils.h>
#include <steam/isteammatchmaking.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <unordered_map>
#include <vector>

// The handshake, on its own Steam channel (the game's are 0..MaxChannels-1), [type u8] ...:
//   HELLO     client -> host   asks to connect (again after REQUEST_RESEND_MS until answered)
//   WELCOME   host -> client   accepted
//   REFUSE    host -> client   reason str (u8 length, bytes)
//   BYE       either side      closing
//   KEEPALIVE either side      sent when nothing else went for KEEPALIVE_MS
// Lobby data keys: gauntlet_game, name, version, detail, players, max, host (SteamID64), id.

namespace
{
	constexpr int HANDSHAKE_CHANNEL = 100;
	constexpr u8 HELLO = 1;
	constexpr u8 WELCOME = 2;
	constexpr u8 REFUSE = 3;
	constexpr u8 BYE = 4;
	constexpr u8 KEEPALIVE = 5;
	constexpr u32 REQUEST_RESEND_MS = 500;
	constexpr u32 KEEPALIVE_MS = 500;
	constexpr u32 CONNECT_TIMEOUT_MS = 15000; // finding a route through the relays takes a while
	constexpr u32 SEARCH_EVERY_MS = 3000;
	constexpr const char* GAME_KEY = "gauntlet_game";

	constexpr u32 FAREWELL_WAIT_MS = 500;

	bool s_steamReady = false;
	// Players told goodbye by Stop: ShutdownSteam waits a moment for those messages to arrive,
	// since Steam sends them in the background and shutting Steam down drops what's still queued.
	std::vector<u64> s_farewells;

	u64 NowMs()
	{
		using namespace std::chrono;
		return static_cast<u64>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
	}

	u64 Since(u64 now, u64 then)
	{
		return now > then ? now - then : 0;
	}

	SteamNetworkingIdentity Identity(u64 steamId)
	{
		SteamNetworkingIdentity identity;
		identity.SetSteamID64(steamId);
		return identity;
	}

	// "steam:<id>" or just the id.
	u64 ParseAddress(const String& address)
	{
		String digits = address;
		if (digits.rfind("steam:", 0) == 0)
			digits = digits.substr(6);
		if (digits.empty() || digits.find_first_not_of("0123456789") != String::npos)
			return 0;
		return std::strtoull(digits.c_str(), nullptr, 10);
	}

	String LobbyData(CSteamID lobby, const char* key)
	{
		const char* value = SteamMatchmaking()->GetLobbyData(lobby, key);
		return value != nullptr ? value : "";
	}
}

bool SteamTransport::InitSteam(u32 appId, String& why)
{
	if (s_steamReady)
		return true;
	// Started outside Steam (the editor, a test build): tell it which game this is.
	if (appId != 0 && std::getenv("SteamAppId") == nullptr)
	{
		const String id = std::to_string(appId);
#ifdef _WIN32
		_putenv_s("SteamAppId", id.c_str());
		_putenv_s("SteamGameId", id.c_str());
#else
		setenv("SteamAppId", id.c_str(), 0);
		setenv("SteamGameId", id.c_str(), 0);
#endif
	}
	SteamErrMsg error = {};
	if (SteamAPI_InitEx(&error) != k_ESteamAPIInitResult_OK)
	{
		why = error[0] != '\0' ? String(error) : String("Steam isn't running");
		return false;
	}
	SteamNetworkingUtils()->InitRelayNetworkAccess();
	s_steamReady = true;
	return true;
}

bool SteamTransport::IsSteamReady()
{
	return s_steamReady;
}

void SteamTransport::ShutdownSteam()
{
	if (!s_steamReady)
		return;
	// Wait (briefly) until every goodbye is sent and acknowledged, so the other players hear
	// "the host ended the game" rather than timing out.
	const u64 start = NowMs();
	while (!s_farewells.empty() && Since(NowMs(), start) < FAREWELL_WAIT_MS)
	{
		SteamAPI_RunCallbacks();
		s_farewells.erase(std::remove_if(s_farewells.begin(), s_farewells.end(), [](u64 steamId) {
			SteamNetConnectionRealTimeStatus_t status{};
			const ESteamNetworkingConnectionState state = SteamNetworkingMessages()->GetSessionConnectionInfo(Identity(steamId), nullptr, &status);
			const bool open = state == k_ESteamNetworkingConnectionState_Connecting || state == k_ESteamNetworkingConnectionState_FindingRoute || state == k_ESteamNetworkingConnectionState_Connected;
			return !open || status.m_cbPendingReliable + status.m_cbSentUnackedReliable == 0;
		}), s_farewells.end());
		if (!s_farewells.empty())
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	s_farewells.clear();
	SteamAPI_Shutdown();
	s_steamReady = false;
}

struct SteamTransport::Impl
{
	struct Peer
	{
		enum class State : u8 { Connecting, Pending, Connected };
		PeerId id = INVALID_PEER;
		u64 steamId = 0;
		State state = State::Connecting;
		u64 started = 0;
		u64 lastHeard = 0;
		u64 lastSent = 0;
	};

	TransportConfig config;
	bool started = false;
	std::unordered_map<PeerId, Peer> peers;
	std::unordered_map<u64, PeerId> bySteamId;
	PeerId nextPeer = 1;
	List<TransportEvent> events;

	// Advert: our lobby
	GameAdvert advert;
	bool advertising = false;
	CSteamID lobby;
	bool creatingLobby = false;
	CCallResult<Impl, LobbyCreated_t> lobbyCreated;

	// Search
	bool searching = false;
	SearchConfig search;
	u64 lastSearch = 0;
	bool listing = false;
	List<FoundGame> found;
	CCallResult<Impl, LobbyMatchList_t> lobbyList;

	CCallbackManual<Impl, SteamNetworkingMessagesSessionRequest_t> sessionRequest;
	CCallbackManual<Impl, SteamNetworkingMessagesSessionFailed_t> sessionFailed;
	bool registered = false;

	~Impl()
	{
		if (registered)
		{
			sessionRequest.Unregister();
			sessionFailed.Unregister();
		}
	}

	void Register()
	{
		if (registered || !s_steamReady)
			return;
		sessionRequest.Register(this, &Impl::OnSessionRequest);
		sessionFailed.Register(this, &Impl::OnSessionFailed);
		registered = true;
	}

	u64 Self() const
	{
		return SteamUser()->GetSteamID().ConvertToUint64();
	}

	void Emit(TransportEvent::Type type, PeerId peer, const String& reason = "")
	{
		TransportEvent e;
		e.type = type;
		e.peer = peer;
		e.reason = reason;
		events.push_back(std::move(e));
	}

	Peer& AddPeer(u64 steamId, Peer::State state)
	{
		const PeerId id = nextPeer++;
		Peer& peer = peers[id];
		peer.id = id;
		peer.steamId = steamId;
		peer.state = state;
		peer.started = peer.lastHeard = NowMs();
		bySteamId[steamId] = id;
		return peer;
	}

	void Remove(PeerId id)
	{
		auto it = peers.find(id);
		if (it == peers.end())
			return;
		bySteamId.erase(it->second.steamId);
		peers.erase(it);
	}

	bool SendTo(u64 steamId, int channel, bool reliable, const u8* data, u32 size)
	{
		const int flags = (reliable ? k_nSteamNetworkingSend_Reliable : k_nSteamNetworkingSend_Unreliable) | k_nSteamNetworkingSend_AutoRestartBrokenSession;
		return SteamNetworkingMessages()->SendMessageToUser(Identity(steamId), data, size, flags, channel) == k_EResultOK;
	}

	void SendHandshake(Peer& peer, u8 type, const String& reason = "")
	{
		List<u8> bytes = { type };
		if (type == REFUSE)
		{
			const u8 n = static_cast<u8>(std::min<SizeType>(reason.size(), 200));
			bytes.push_back(n);
			bytes.insert(bytes.end(), reason.begin(), reason.begin() + n);
		}
		SendTo(peer.steamId, HANDSHAKE_CHANNEL, type != KEEPALIVE, bytes.data(), static_cast<u32>(bytes.size()));
		peer.lastSent = NowMs();
	}

	void OnSessionRequest(SteamNetworkingMessagesSessionRequest_t* request)
	{
		// Anyone may open a session; the hello decides (and a host that isn't started ignores it).
		if (started)
			SteamNetworkingMessages()->AcceptSessionWithUser(request->m_identityRemote);
	}

	void OnSessionFailed(SteamNetworkingMessagesSessionFailed_t* failed)
	{
		auto it = bySteamId.find(failed->m_info.m_identityRemote.GetSteamID64());
		if (it == bySteamId.end())
			return;
		const PeerId id = it->second;
		const bool connecting = peers[id].state == Peer::State::Connecting;
		Remove(id);
		Emit(TransportEvent::Type::Disconnected, id, connecting ? "no answer" : "timed out");
	}

	void OnHandshake(u64 from, const u8* data, u32 size, u64 now)
	{
		if (size < 1)
			return;
		const u8 type = data[0];
		auto known = bySteamId.find(from);
		if (type == HELLO)
		{
			if (known != bySteamId.end())
			{
				Peer& peer = peers[known->second];
				if (peer.state != Peer::State::Connected)
					return; // asked already
				// Connected, and asking again: it started over. The old connection is gone.
				const PeerId old = peer.id;
				Remove(old);
				Emit(TransportEvent::Type::Disconnected, old, "timed out");
			}
			if (peers.size() >= config.maxPeers)
			{
				Peer refused;
				refused.steamId = from;
				SendHandshake(refused, REFUSE, "full");
				return;
			}
			Peer& peer = AddPeer(from, Peer::State::Pending);
			Emit(TransportEvent::Type::IncomingRequest, peer.id);
			return;
		}
		if (known == bySteamId.end())
			return;
		Peer& peer = peers[known->second];
		peer.lastHeard = now;
		switch (type)
		{
		case WELCOME:
			if (peer.state == Peer::State::Connecting)
			{
				peer.state = Peer::State::Connected;
				Emit(TransportEvent::Type::Connected, peer.id);
			}
			break;
		case REFUSE:
		case BYE:
		{
			String reason = type == BYE ? "closed by the other side" : "refused";
			if (type == REFUSE && size >= 2 && size >= 2u + data[1] && data[1] > 0)
				reason.assign(reinterpret_cast<const char*>(data + 2), data[1]);
			const PeerId id = peer.id;
			Remove(id);
			Emit(TransportEvent::Type::Disconnected, id, reason);
			break;
		}
		default:
			break;
		}
	}

	void Receive(u64 now)
	{
		SteamNetworkingMessage_t* messages[64];
		auto drain = [&](int channel)
		{
			for (;;)
			{
				const int n = SteamNetworkingMessages()->ReceiveMessagesOnChannel(channel, messages, 64);
				for (int i = 0; i < n; ++i)
				{
					SteamNetworkingMessage_t* msg = messages[i];
					const u64 from = msg->m_identityPeer.GetSteamID64();
					const u8* data = static_cast<const u8*>(msg->m_pData);
					const u32 size = static_cast<u32>(msg->m_cbSize);
					if (channel == HANDSHAKE_CHANNEL)
					{
						OnHandshake(from, data, size, now);
					}
					else if (auto it = bySteamId.find(from); it != bySteamId.end())
					{
						Peer& peer = peers[it->second];
						peer.lastHeard = now;
						// Game messages before the welcome: the welcome was late, but we're in.
						if (peer.state == Peer::State::Connecting)
						{
							peer.state = Peer::State::Connected;
							Emit(TransportEvent::Type::Connected, peer.id);
						}
						if (peer.state == Peer::State::Connected)
						{
							TransportEvent e;
							e.type = TransportEvent::Type::Message;
							e.peer = peer.id;
							e.channel = static_cast<u8>(channel);
							e.data.assign(data, data + size);
							events.push_back(std::move(e));
						}
					}
					msg->Release();
				}
				if (n < 64)
					break;
			}
		};
		drain(HANDSHAKE_CHANNEL);
		for (int c = 0; c < Transport::MaxChannels; ++c)
			drain(c);
	}

	void CheckTimeouts(u64 now)
	{
		std::vector<std::pair<PeerId, String>> gone;
		for (auto& [id, peer] : peers)
		{
			if (peer.state == Peer::State::Connecting)
			{
				if (Since(now, peer.started) > std::max<u32>(config.timeoutMs, CONNECT_TIMEOUT_MS))
					gone.emplace_back(id, "no answer");
			}
			else if (Since(now, peer.lastHeard) > config.timeoutMs)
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

	// --- Lobbies ---

	void WriteLobby()
	{
		if (!lobby.IsValid())
			return;
		ISteamMatchmaking* mm = SteamMatchmaking();
		mm->SetLobbyData(lobby, GAME_KEY, advert.game.c_str());
		mm->SetLobbyData(lobby, "name", advert.name.c_str());
		mm->SetLobbyData(lobby, "version", advert.version.c_str());
		mm->SetLobbyData(lobby, "detail", advert.detail.c_str());
		mm->SetLobbyData(lobby, "players", std::to_string(advert.players).c_str());
		mm->SetLobbyData(lobby, "max", std::to_string(advert.maxPlayers).c_str());
		mm->SetLobbyData(lobby, "host", std::to_string(Self()).c_str());
		mm->SetLobbyData(lobby, "id", std::to_string(advert.id).c_str());
	}

	void LeaveLobby()
	{
		if (lobby.IsValid() && s_steamReady)
			SteamMatchmaking()->LeaveLobby(lobby);
		lobby = CSteamID();
	}

	void OnLobbyCreated(LobbyCreated_t* result, bool ioFailure)
	{
		creatingLobby = false;
		if (ioFailure || result->m_eResult != k_EResultOK)
		{
			std::printf("Steam: couldn't make the game's lobby (result %d)\n", ioFailure ? -1 : static_cast<int>(result->m_eResult));
			return;
		}
		lobby = CSteamID(result->m_ulSteamIDLobby);
		std::printf("Steam: the game's lobby is %llu\n", static_cast<unsigned long long>(lobby.ConvertToUint64()));
		std::fflush(stdout);
		if (!advertising)
			return LeaveLobby(); // stopped meanwhile
		WriteLobby();
	}

	void OnLobbyList(LobbyMatchList_t* result, bool ioFailure)
	{
		listing = false;
		if (ioFailure || !searching)
			return;
		found.clear();
		const u64 self = Self();
		for (u32 i = 0; i < result->m_nLobbiesMatching; ++i)
		{
			const CSteamID id = SteamMatchmaking()->GetLobbyByIndex(static_cast<int>(i));
			const u64 host = std::strtoull(LobbyData(id, "host").c_str(), nullptr, 10);
			if (host == 0 || host == self || LobbyData(id, GAME_KEY) != search.game)
				continue;
			FoundGame g;
			g.address = "steam:" + std::to_string(host);
			g.advert.game = search.game;
			g.advert.name = LobbyData(id, "name");
			g.advert.version = LobbyData(id, "version");
			g.advert.detail = LobbyData(id, "detail");
			g.advert.players = static_cast<u8>(std::atoi(LobbyData(id, "players").c_str()));
			g.advert.maxPlayers = static_cast<u8>(std::atoi(LobbyData(id, "max").c_str()));
			g.advert.id = static_cast<u32>(std::strtoul(LobbyData(id, "id").c_str(), nullptr, 10));
			found.push_back(std::move(g));
		}
		if (found.size() != lastReported)
		{
			lastReported = found.size();
			std::printf("Steam: %u lobbies of this game, %zu games to join\n", result->m_nLobbiesMatching, found.size());
			std::fflush(stdout);
		}
	}
	size_t lastReported = ~size_t(0);

	void RequestList()
	{
		ISteamMatchmaking* mm = SteamMatchmaking();
		mm->AddRequestLobbyListStringFilter(GAME_KEY, search.game.c_str(), k_ELobbyComparisonEqual);
		mm->AddRequestLobbyListDistanceFilter(k_ELobbyDistanceFilterWorldwide);
		mm->AddRequestLobbyListResultCountFilter(50);
		lobbyList.Set(mm->RequestLobbyList(), this, &Impl::OnLobbyList);
		listing = true;
	}
};

SteamTransport::SteamTransport() : m(std::make_unique<Impl>()) {}

SteamTransport::~SteamTransport()
{
	Stop();
	StopSearch();
}

bool SteamTransport::Start(const TransportConfig& config)
{
	Stop();
	if (!s_steamReady)
		return false;
	m->config = config;
	m->Register();
	m->started = true;
	return true;
}

void SteamTransport::Stop()
{
	if (m->started && s_steamReady)
	{
		for (auto& [id, peer] : m->peers)
		{
			m->SendHandshake(peer, peer.state == Impl::Peer::State::Pending ? REFUSE : BYE, "closed");
			s_farewells.push_back(peer.steamId);
		}
		// Not CloseSessionWithUser: that would drop the goodbyes. Steam closes idle sessions itself.
	}
	m->started = false;
	m->peers.clear();
	m->bySteamId.clear();
	m->events.clear();
	m->advertising = false;
	m->LeaveLobby();
}

PeerId SteamTransport::Connect(const String& address)
{
	if (!m->started)
		return INVALID_PEER;
	const u64 steamId = ParseAddress(address);
	if (steamId == 0 || !CSteamID(static_cast<uint64>(steamId)).IsValid() || steamId == m->Self())
		return INVALID_PEER;
	if (auto known = m->bySteamId.find(steamId); known != m->bySteamId.end())
		return known->second;
	Impl::Peer& peer = m->AddPeer(steamId, Impl::Peer::State::Connecting);
	m->SendHandshake(peer, HELLO);
	return peer.id;
}

void SteamTransport::Accept(PeerId id)
{
	auto it = m->peers.find(id);
	if (it == m->peers.end() || it->second.state != Impl::Peer::State::Pending)
		return;
	Impl::Peer& peer = it->second;
	peer.state = Impl::Peer::State::Connected;
	peer.lastHeard = NowMs();
	m->SendHandshake(peer, WELCOME);
	m->Emit(TransportEvent::Type::Connected, id);
}

void SteamTransport::Close(PeerId id)
{
	auto it = m->peers.find(id);
	if (it == m->peers.end())
		return;
	m->SendHandshake(it->second, it->second.state == Impl::Peer::State::Pending ? REFUSE : BYE, "refused");
	s_farewells.push_back(it->second.steamId);
	m->Remove(id);
}

bool SteamTransport::Send(PeerId id, u8 channel, Reliability reliability, const u8* data, u32 size)
{
	auto it = m->peers.find(id);
	if (it == m->peers.end() || it->second.state != Impl::Peer::State::Connected)
		return false;
	if (channel >= MaxChannels || size > MaxMessageSize || (size > 0 && data == nullptr))
		return false;
	// Steam's reliable messages are ordered on their channel: both reliable kinds map to it.
	if (!m->SendTo(it->second.steamId, channel, reliability != Reliability::UnreliableUnordered, data, size))
		return false;
	it->second.lastSent = NowMs();
	return true;
}

void SteamTransport::Poll(List<TransportEvent>& events)
{
	if (m->started && s_steamReady)
	{
		SteamAPI_RunCallbacks();
		const u64 now = NowMs();
		m->Receive(now);
		m->CheckTimeouts(now);
	}
	for (auto& e : m->events)
		events.push_back(std::move(e));
	m->events.clear();
}

void SteamTransport::Flush()
{
	if (!m->started)
		return;
	const u64 now = NowMs();
	for (auto& [id, peer] : m->peers)
	{
		if (peer.state == Impl::Peer::State::Connecting)
		{
			if (Since(now, peer.lastSent) >= REQUEST_RESEND_MS)
				m->SendHandshake(peer, HELLO);
		}
		else if (peer.state == Impl::Peer::State::Connected && Since(now, peer.lastSent) >= KEEPALIVE_MS)
		{
			m->SendHandshake(peer, KEEPALIVE);
		}
	}
}

String SteamTransport::GetAddress(PeerId id) const
{
	auto it = m->peers.find(id);
	if (it == m->peers.end())
		return "";
	const u64 steamId = it->second.steamId;
	if (s_steamReady)
	{
		const char* name = SteamFriends()->GetFriendPersonaName(CSteamID(static_cast<uint64>(steamId)));
		if (name != nullptr && name[0] != '\0' && std::strcmp(name, "[unknown]") != 0)
			return String(name) + " (steam:" + std::to_string(steamId) + ")";
	}
	return "steam:" + std::to_string(steamId);
}

f32 SteamTransport::GetPing(PeerId id) const
{
	auto it = m->peers.find(id);
	if (it == m->peers.end() || !s_steamReady)
		return 0.0f;
	SteamNetConnectionRealTimeStatus_t status = {};
	SteamNetworkingMessages()->GetSessionConnectionInfo(Identity(it->second.steamId), nullptr, &status);
	return status.m_nPing > 0 ? static_cast<f32>(status.m_nPing) : 0.0f;
}

void SteamTransport::SetAdvert(const GameAdvert& advert)
{
	if (!s_steamReady)
		return;
	m->advert = advert;
	m->advertising = m->started && !advert.game.empty();
	if (!m->advertising)
		return m->LeaveLobby();
	if (m->lobby.IsValid())
		return m->WriteLobby();
	if (!m->creatingLobby)
	{
		m->creatingLobby = true;
		m->lobbyCreated.Set(SteamMatchmaking()->CreateLobby(k_ELobbyTypePublic, std::max<int>(advert.maxPlayers, 1)), m.get(), &Impl::OnLobbyCreated);
	}
}

void SteamTransport::StartSearch(const SearchConfig& config)
{
	if (!s_steamReady)
		return;
	if (m->searching && config.game == m->search.game)
		return;
	m->searching = true;
	m->search = config;
	m->lastSearch = 0;
	m->found.clear();
}

void SteamTransport::StopSearch()
{
	m->searching = false;
	m->found.clear();
}

void SteamTransport::UpdateSearch()
{
	if (!m->searching || !s_steamReady)
		return;
	SteamAPI_RunCallbacks();
	const u64 now = NowMs();
	if (!m->listing && (m->lastSearch == 0 || Since(now, m->lastSearch) >= SEARCH_EVERY_MS))
	{
		m->lastSearch = now;
		m->RequestList();
	}
}

List<FoundGame> SteamTransport::GetFoundGames() const
{
	return m->found;
}

String SteamTransport::GetLocalName() const
{
	if (!s_steamReady)
		return "";
	const char* name = SteamFriends()->GetPersonaName();
	return name != nullptr ? name : "";
}
