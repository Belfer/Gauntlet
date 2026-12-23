#pragma once

#include <gauntlet/engine/network/transport.hpp>

#include <memory>

// The Transport over Steam (built with GAUNTLET_STEAM): ISteamNetworkingMessages carries the
// messages, through Valve's relays, so players need no open ports; Steam lobbies are how games
// are found. Addresses are "steam:<SteamID64>".
//
// Steam has no connection request of its own here, so a small handshake on a channel of its own
// does what the LAN transport's does: hello -> IncomingRequest -> welcome or refuse, keepalives,
// a timeout and a goodbye.
//
// Steam must be running with a user signed in. The app id is the "Steam App ID" setting (480,
// Valve's Spacewar, for testing), passed to Steam through the SteamAppId environment variable
// unless the game was started by Steam.
class SteamTransport final : public Transport
{
public:
	// Starts the Steam API once (false, with why, when Steam isn't running or refuses).
	static bool InitSteam(u32 appId, String& why);
	static bool IsSteamReady();
	static void ShutdownSteam();

	SteamTransport();
	~SteamTransport() override;

	bool Start(const TransportConfig& config) override;
	void Stop() override;

	PeerId Connect(const String& address) override;
	void Accept(PeerId peer) override;
	void Close(PeerId peer) override;

	bool Send(PeerId peer, u8 channel, Reliability reliability, const u8* data, u32 size) override;
	void Poll(List<TransportEvent>& events) override;
	void Flush() override;

	String GetAddress(PeerId peer) const override;
	f32 GetPing(PeerId peer) const override;

	// A host's advert is a public lobby with the advert in its data; a search lists the lobbies
	// of the same game, worldwide.
	void SetAdvert(const GameAdvert& advert) override;
	void StartSearch(const SearchConfig& config) override;
	void StopSearch() override;
	void UpdateSearch() override;
	List<FoundGame> GetFoundGames() const override;
	String GetLocalName() const override;

private:
	struct Impl;
	std::unique_ptr<Impl> m;
};
