// LanTransport between two transports on 127.0.0.1: the handshake, refusal, each kind of
// delivery under simulated loss, latency and jitter, closing, timeouts and the size limit.
// Returns non-zero (and says which check) on failure.

#include <gauntlet/engine/network/lan_transport.hpp>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <set>
#include <thread>
#include <vector>

namespace
{
	int g_failures = 0;

	void Check(bool ok, const char* what)
	{
		std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
		if (!ok)
			++g_failures;
	}

	struct Side
	{
		LanTransport transport;
		std::vector<TransportEvent> events;

		void Pump()
		{
			List<TransportEvent> got;
			transport.Poll(got);
			for (auto& e : got)
				events.push_back(std::move(e));
			transport.Flush();
		}

		const TransportEvent* Find(TransportEvent::Type type) const
		{
			for (const auto& e : events)
				if (e.type == type)
					return &e;
			return nullptr;
		}

		std::vector<const TransportEvent*> Messages(u8 channel) const
		{
			std::vector<const TransportEvent*> out;
			for (const auto& e : events)
				if (e.type == TransportEvent::Type::Message && e.channel == channel)
					out.push_back(&e);
			return out;
		}
	};

	// Pumps both sides until done() or the time runs out; true when done.
	bool PumpUntil(Side& a, Side& b, u32 ms, const std::function<bool()>& done)
	{
		const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
		while (std::chrono::steady_clock::now() < end)
		{
			a.Pump();
			b.Pump();
			if (done())
				return true;
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		return false;
	}

	void PumpFor(Side& a, Side& b, u32 ms)
	{
		PumpUntil(a, b, ms, [] { return false; });
	}

	TransportConfig Config(u32 timeoutMs = 5000)
	{
		TransportConfig c;
		c.timeoutMs = timeoutMs;
		return c;
	}

	// host listens, client connects and the host accepts. The peer ids each side uses.
	bool Connect(Side& host, Side& client, PeerId& atHost, PeerId& atClient, u32 timeoutMs = 5000)
	{
		if (!host.transport.Start(Config(timeoutMs)) || !client.transport.Start(Config(timeoutMs)))
			return false;
		const String address = "127.0.0.1:" + std::to_string(host.transport.GetLocalPort());
		atClient = client.transport.Connect(address);
		if (atClient == INVALID_PEER)
			return false;
		const bool asked = PumpUntil(host, client, 2000, [&] { return host.Find(TransportEvent::Type::IncomingRequest) != nullptr; });
		if (!asked)
		{
			std::printf("    (no request reached the host on port %u; client port %u; host got %llu packets, client sent %llu",
				host.transport.GetLocalPort(), client.transport.GetLocalPort(),
				static_cast<unsigned long long>(host.transport.GetStats().packetsReceived), static_cast<unsigned long long>(client.transport.GetStats().packetsSent));
			for (const auto& e : client.events)
				std::printf("; client event %d %s", static_cast<int>(e.type), e.reason.c_str());
			std::printf(")\n");
			return false;
		}
		atHost = host.Find(TransportEvent::Type::IncomingRequest)->peer;
		host.transport.Accept(atHost);
		const bool open = PumpUntil(host, client, 2000, [&] { return client.Find(TransportEvent::Type::Connected) != nullptr; });
		if (!open)
			std::printf("    (the client never heard the accept; client got %llu packets; client port %u)\n", static_cast<unsigned long long>(client.transport.GetStats().packetsReceived), client.transport.GetLocalPort());
		if (!open) std::printf("    (host sends to %s, host sent %llu, host got %llu)\n", host.transport.GetAddress(atHost).c_str(), static_cast<unsigned long long>(host.transport.GetStats().packetsSent), static_cast<unsigned long long>(host.transport.GetStats().packetsReceived));
		host.events.clear();
		client.events.clear();
		return open;
	}

	u32 Index(const TransportEvent& e)
	{
		u32 v = 0;
		if (e.data.size() >= 4)
			std::memcpy(&v, e.data.data(), 4);
		return v;
	}

	void SendIndexed(LanTransport& t, PeerId peer, u8 channel, Reliability r, u32 i, u32 size = 16)
	{
		std::vector<u8> bytes(size, static_cast<u8>(i));
		std::memcpy(bytes.data(), &i, 4);
		t.Send(peer, channel, r, bytes.data(), size);
	}

	void TestHandshake()
	{
		std::printf("handshake\n");
		Side host, client;
		PeerId atHost = INVALID_PEER, atClient = INVALID_PEER;
		Check(Connect(host, client, atHost, atClient), "client connects and the host accepts");
		Check(host.transport.GetAddress(atHost).rfind("127.0.0.1:", 0) == 0, "the host sees the client's address");
		PumpFor(host, client, 300);
		Check(host.transport.GetPing(atHost) >= 0.0f && client.transport.GetPing(atClient) >= 0.0f, "ping is known");
		Check(host.Find(TransportEvent::Type::Disconnected) == nullptr && client.Find(TransportEvent::Type::Disconnected) == nullptr, "keepalives hold a quiet connection open");
	}

	// A search finds a host with an advert for its game, at the address to join, and only once;
	// it forgets the host once the advert stops.
	void TestSearch()
	{
		std::printf("finding games\n");
		Side host, other;
		LanTransport searcher;
		Check(host.transport.Start(Config()) && other.transport.Start(Config()), "two hosts start");
		const u16 port = host.transport.GetLocalPort();
		GameAdvert advert;
		advert.game = "Test Game";
		advert.name = "Hosty";
		advert.version = "0.9";
		advert.detail = "Level 2";
		advert.players = 2;
		advert.maxPlayers = 4;
		host.transport.SetAdvert(advert);
		advert.game = "Another Game";
		other.transport.SetAdvert(advert);

		SearchConfig search;
		search.game = "Test Game";
		search.port = port;
		searcher.StartSearch(search);
		auto pump = [&] { host.Pump(); other.Pump(); searcher.UpdateSearch(); };
		const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(2500);
		while (std::chrono::steady_clock::now() < end && searcher.GetFoundGames().empty())
		{
			pump();
			std::this_thread::sleep_for(std::chrono::milliseconds(2));
		}
		for (int i = 0; i < 300; ++i) // anything else that would answer
		{
			pump();
			std::this_thread::sleep_for(std::chrono::milliseconds(2));
		}
		const List<FoundGame> found = searcher.GetFoundGames();
		Check(found.size() == 1, "the host is found once");
		if (!found.empty())
		{
			const FoundGame& g = found[0];
			Check(g.advert.name == "Hosty" && g.advert.detail == "Level 2" && g.advert.version == "0.9" && g.advert.players == 2 && g.advert.maxPlayers == 4, "with its advert");
			Check(g.address.size() > 6 && g.address.substr(g.address.rfind(':') + 1) == std::to_string(port), "at its game port");
		}

		host.transport.SetAdvert(GameAdvert{});
		const auto gone = std::chrono::steady_clock::now() + std::chrono::milliseconds(6000);
		while (std::chrono::steady_clock::now() < gone && !searcher.GetFoundGames().empty())
		{
			pump();
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}
		Check(searcher.GetFoundGames().empty(), "a host that stops advertising is forgotten");
		searcher.StopSearch();
	}

	void TestRefused()
	{
		std::printf("refused\n");
		Side host, client;
		host.transport.Start(Config());
		client.transport.Start(Config());
		client.transport.Connect("127.0.0.1:" + std::to_string(host.transport.GetLocalPort()));
		PumpUntil(host, client, 2000, [&] { return host.Find(TransportEvent::Type::IncomingRequest) != nullptr; });
		const TransportEvent* request = host.Find(TransportEvent::Type::IncomingRequest);
		Check(request != nullptr, "the host is asked");
		if (request == nullptr)
			return;
		host.transport.Close(request->peer);
		const bool told = PumpUntil(host, client, 2000, [&] { return client.Find(TransportEvent::Type::Disconnected) != nullptr; });
		Check(told, "the client hears it was refused");
		Check(client.Find(TransportEvent::Type::Connected) == nullptr, "and never connected");
	}

	void TestFull()
	{
		std::printf("full\n");
		Side host, client;
		TransportConfig c = Config();
		c.maxPeers = 0;
		host.transport.Start(c);
		client.transport.Start(Config());
		client.transport.Connect("127.0.0.1:" + std::to_string(host.transport.GetLocalPort()));
		PumpUntil(host, client, 2000, [&] { return client.Find(TransportEvent::Type::Disconnected) != nullptr; });
		const TransportEvent* gone = client.Find(TransportEvent::Type::Disconnected);
		Check(gone != nullptr && gone->reason == "full", "a full host refuses with the reason \"full\"");
		Check(host.Find(TransportEvent::Type::IncomingRequest) == nullptr, "without asking the game");
	}

	void TestNoAnswer()
	{
		std::printf("no answer\n");
		Side client, nobody;
		client.transport.Start(Config(400));
		nobody.transport.Start(Config());
		const u16 port = nobody.transport.GetLocalPort();
		nobody.transport.Stop(); // nothing listens there now
		client.transport.Connect("127.0.0.1:" + std::to_string(port));
		const bool failed = PumpUntil(client, nobody, 2000, [&] { return client.Find(TransportEvent::Type::Disconnected) != nullptr; });
		Check(failed && client.Find(TransportEvent::Type::Disconnected)->reason == "no answer", "a request nobody answers fails");
		Check(client.transport.Connect("not an address") == INVALID_PEER, "a bad address is refused at once");
	}

	void TestReliableOrdered(f32 loss, f32 latency, f32 jitter)
	{
		std::printf("reliable ordered (loss %.0f%%, latency %.0f ms, jitter %.0f ms)\n", loss, latency, jitter);
		Side host, client;
		PeerId atHost, atClient;
		if (!Connect(host, client, atHost, atClient))
			return Check(false, "connect");
		host.transport.SetSimulation(loss, latency, jitter);
		client.transport.SetSimulation(loss, latency, jitter);

		const u32 count = 600;
		for (u32 i = 0; i < count; ++i)
		{
			SendIndexed(client.transport, atClient, 0, Reliability::ReliableOrdered, i, 8 + (i * 37) % 900);
			SendIndexed(client.transport, atClient, 3, Reliability::ReliableOrdered, i);
			if (i % 50 == 0)
				client.Pump();
		}
		const bool all = PumpUntil(host, client, 15000, [&] { return host.Messages(0).size() >= count && host.Messages(3).size() >= count; });
		Check(all, "every message arrives");

		for (u8 channel : { u8(0), u8(3) })
		{
			const auto got = host.Messages(channel);
			bool inOrder = got.size() == count;
			for (u32 i = 0; inOrder && i < count; ++i)
				inOrder = Index(*got[i]) == i;
			Check(inOrder, channel == 0 ? "channel 0: exactly once, in order, sizes kept" : "channel 3: in its own order");
		}
		bool sizes = true;
		const auto got = host.Messages(0);
		for (u32 i = 0; i < got.size(); ++i)
			sizes = sizes && got[i]->data.size() == 8 + (Index(*got[i]) * 37) % 900;
		Check(sizes, "message sizes survive");
		if (loss > 0.0f)
			Check(client.transport.GetStats().resends > 0, "lost messages were resent");
		if (latency > 0.0f)
			Check(client.transport.GetPing(atClient) >= latency, "ping includes the simulated latency");
	}

	void TestReliableUnordered()
	{
		std::printf("reliable unordered (loss 25%%, jitter 40 ms)\n");
		Side host, client;
		PeerId atHost, atClient;
		if (!Connect(host, client, atHost, atClient))
			return Check(false, "connect");
		host.transport.SetSimulation(25, 10, 40);
		client.transport.SetSimulation(25, 10, 40);
		const u32 count = 400;
		for (u32 i = 0; i < count; ++i)
			SendIndexed(host.transport, atHost, 1, Reliability::ReliableUnordered, i);
		PumpUntil(host, client, 15000, [&] { return client.Messages(1).size() >= count; });
		std::set<u32> seen;
		bool once = true;
		for (const auto* e : client.Messages(1))
			once = seen.insert(Index(*e)).second && once;
		Check(seen.size() == count, "every message arrives");
		Check(once, "none twice");
	}

	void TestUnreliable()
	{
		std::printf("unreliable (loss 30%%)\n");
		Side host, client;
		PeerId atHost, atClient;
		if (!Connect(host, client, atHost, atClient))
			return Check(false, "connect");
		client.transport.SetSimulation(30, 0, 0);
		const u32 count = 300;
		for (u32 i = 0; i < count; ++i)
		{
			SendIndexed(client.transport, atClient, 2, Reliability::UnreliableUnordered, i);
			client.Pump(); // one per packet, so the loss shows
			host.Pump();
		}
		PumpFor(host, client, 300);
		std::set<u32> seen;
		bool once = true;
		for (const auto* e : host.Messages(2))
			once = seen.insert(Index(*e)).second && once;
		Check(seen.size() > count / 3 && seen.size() < count, "some arrive, some are lost");
		Check(once, "none twice");
	}

	void TestLimits()
	{
		std::printf("limits\n");
		Side host, client;
		PeerId atHost, atClient;
		if (!Connect(host, client, atHost, atClient))
			return Check(false, "connect");
		std::vector<u8> big(Transport::MaxMessageSize + 1, 7);
		Check(!client.transport.Send(atClient, 0, Reliability::ReliableOrdered, big.data(), static_cast<u32>(big.size())), "a message over the limit is refused");
		Check(client.transport.Send(atClient, 0, Reliability::ReliableOrdered, big.data(), Transport::MaxMessageSize), "one at the limit is taken");
		Check(!client.transport.Send(atClient, Transport::MaxChannels, Reliability::ReliableOrdered, big.data(), 4), "a channel out of range is refused");
		Check(!client.transport.Send(atClient + 99, 0, Reliability::ReliableOrdered, big.data(), 4), "an unknown peer is refused");
		Check(client.transport.Send(atClient, 0, Reliability::ReliableOrdered, nullptr, 0), "an empty message is fine");
		PumpUntil(host, client, 2000, [&] { return host.Messages(0).size() >= 2; });
		const auto got = host.Messages(0);
		Check(got.size() == 2 && got[0]->data.size() == Transport::MaxMessageSize && got[1]->data.empty(), "both arrive whole");
	}

	void TestClose()
	{
		std::printf("close and timeout\n");
		{
			Side host, client;
			PeerId atHost, atClient;
			if (!Connect(host, client, atHost, atClient))
				return Check(false, "connect");
			client.transport.Close(atClient);
			const bool told = PumpUntil(host, client, 2000, [&] { return host.Find(TransportEvent::Type::Disconnected) != nullptr; });
			Check(told && host.Find(TransportEvent::Type::Disconnected)->peer == atHost, "closing tells the other side");
			Check(!client.transport.Send(atClient, 0, Reliability::ReliableOrdered, nullptr, 0), "a closed peer takes no more messages");
		}
		{
			Side host, client;
			PeerId atHost, atClient;
			if (!Connect(host, client, atHost, atClient, 500))
				return Check(false, "connect");
			client.transport.Stop();
			const bool told = PumpUntil(host, client, 2000, [&] { return host.Find(TransportEvent::Type::Disconnected) != nullptr; });
			Check(told, "stopping tells connected peers");
		}
		{
			Side host, client;
			PeerId atHost, atClient;
			if (!Connect(host, client, atHost, atClient, 500))
				return Check(false, "connect");
			client.transport.SetSimulation(100, 0, 0); // the client goes silent
			const bool gone = PumpUntil(host, client, 3000, [&] { return host.Find(TransportEvent::Type::Disconnected) != nullptr; });
			Check(gone && host.Find(TransportEvent::Type::Disconnected)->reason == "timed out", "a silent peer times out");
		}
	}

	void TestReconnect()
	{
		std::printf("reconnect\n");
		Side host, client;
		PeerId atHost, atClient;
		if (!Connect(host, client, atHost, atClient))
			return Check(false, "connect");
		const u16 clientPort = client.transport.GetLocalPort();
		// The client's game restarts on the same port, without saying goodbye.
		client.transport.SetSimulation(100, 0, 0);
		client.transport.Stop();
		TransportConfig c = Config();
		c.port = clientPort;
		Check(client.transport.Start(c), "the client starts again on its port");
		client.events.clear();
		client.transport.Connect("127.0.0.1:" + std::to_string(host.transport.GetLocalPort()));
		PumpUntil(host, client, 2000, [&] { return host.Find(TransportEvent::Type::IncomingRequest) != nullptr; });
		const TransportEvent* old = host.Find(TransportEvent::Type::Disconnected);
		const TransportEvent* request = host.Find(TransportEvent::Type::IncomingRequest);
		Check(old != nullptr && old->peer == atHost, "the host drops the old connection");
		Check(request != nullptr && request->peer != atHost, "and is asked again, as a new peer");
	}
}

int main()
{
	TestHandshake();
	TestRefused();
	TestFull();
	TestNoAnswer();
	TestReliableOrdered(0, 0, 0);
	TestReliableOrdered(20, 40, 30);
	TestReliableUnordered();
	TestUnreliable();
	TestLimits();
	TestClose();
	TestReconnect();
	TestSearch();

	if (g_failures > 0)
		std::printf("%d check(s) failed\n", g_failures);
	else
		std::printf("all checks passed\n");
	return g_failures > 0 ? 1 : 0;
}
