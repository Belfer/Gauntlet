#pragma once

#include <gauntlet/engine/network/transport.hpp>

#include <memory>

// The Transport for players on one network (or one PC): UDP through SDL_net, with what EOS and
// Steam would otherwise do for us on top:
// - a handshake: request (protocol version, a random salt) -> IncomingRequest -> accept or refuse,
//   keepalives every 250 ms, a timeout, and a disconnect message;
// - packets with a sequence number and the last 33 packets received acknowledged in each;
// - reliable messages kept until acknowledged and resent after about 1.5 round trips;
// - ordered channels that hold back messages until the gap before them is filled;
// - simulated loss, latency and jitter for testing on one machine.
// Addresses are "ip:port", IPv4.
class LanTransport final : public Transport
{
public:
	struct Stats
	{
		u64 packetsSent = 0;
		u64 packetsReceived = 0;
		u64 bytesSent = 0;
		u64 bytesReceived = 0;
		u64 resends = 0;      // reliable messages sent again
		u64 simDropped = 0;   // packets the loss simulation threw away
	};

	LanTransport();
	~LanTransport() override;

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

	// Finding games: a search broadcasts a question on the local network (and asks 127.0.0.1)
	// once a second, to the port and the three after it; hosts with an advert answer.
	void SetAdvert(const GameAdvert& advert) override;
	void StartSearch(const SearchConfig& config) override;
	void StopSearch() override;
	void UpdateSearch() override;
	List<FoundGame> GetFoundGames() const override;
	String GetLocalName() const override;

	// The UDP port it listens on (the one picked when started with port 0); 0 when stopped.
	u16 GetLocalPort() const;
	const Stats& GetStats() const;
	// Changes the simulated loss, latency and jitter while running.
	void SetSimulation(f32 lossPercent, f32 latencyMs, f32 jitterMs);

private:
	struct Impl;
	std::unique_ptr<Impl> m;
};
