// Session over LanTransports on 127.0.0.1: joining and the peer ids, the roster on every machine,
// each reason to refuse a joiner, players added and removed after joining, leaving, timeouts and
// game messages. Returns non-zero (and says which check) on failure.

#include <gauntlet/engine/network/lan_transport.hpp>
#include <gauntlet/engine/network/session.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <initializer_list>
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

	struct Node
	{
		LanTransport* lan = new LanTransport();
		Session session { std::unique_ptr<Transport>(lan) };
		std::vector<SessionEvent> events;

		void Pump()
		{
			session.Update();
			List<SessionEvent> got;
			session.TakeEvents(got);
			for (auto& e : got)
				events.push_back(std::move(e));
			session.Flush();
		}

		const SessionEvent* Find(SessionEvent::Type type, NetPeer peer = NO_PEER) const
		{
			for (const auto& e : events)
				if (e.type == type && (peer == NO_PEER || e.peer == peer))
					return &e;
			return nullptr;
		}

		int Count(SessionEvent::Type type) const
		{
			int n = 0;
			for (const auto& e : events)
				n += e.type == type;
			return n;
		}
	};

	bool PumpUntil(std::initializer_list<Node*> nodes, u32 ms, const std::function<bool()>& done)
	{
		const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
		while (std::chrono::steady_clock::now() < end)
		{
			for (Node* n : nodes)
				n->Pump();
			if (done())
				return true;
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		return false;
	}

	void PumpFor(std::initializer_list<Node*> nodes, u32 ms)
	{
		PumpUntil(nodes, ms, [] { return false; });
	}

	SessionInfo Info()
	{
		SessionInfo info;
		info.engineVersion = "1.2.3";
		info.gameVersion = "0.9";
		info.rpcHash = 0;
		info.inputHash = 0xC0FFEE;
		return info;
	}

	TransportConfig Config(u32 timeoutMs = 5000)
	{
		TransportConfig c;
		c.timeoutMs = timeoutMs;
		return c;
	}

	String AddressOf(Node& host)
	{
		return "127.0.0.1:" + std::to_string(host.lan->GetLocalPort());
	}

	bool Joined(Node& host, Node& client, std::initializer_list<Node*> others, const List<i32>& devices, const SessionInfo& info = Info())
	{
		if (!client.session.Join(Config(), AddressOf(host), info, devices))
			return false;
		std::vector<Node*> all = { &host, &client };
		all.insert(all.end(), others.begin(), others.end());
		const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(3000);
		while (std::chrono::steady_clock::now() < end)
		{
			for (Node* n : all)
				n->Pump();
			if (client.Find(SessionEvent::Type::Joined) || client.Find(SessionEvent::Type::JoinFailed))
				break;
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		return client.Find(SessionEvent::Type::Joined) != nullptr;
	}

	// True when every node's roster matches the host's.
	bool SameRoster(Node& host, std::initializer_list<Node*> clients)
	{
		for (Node* c : clients)
		{
			if (c->session.GetPeers() != host.session.GetPeers() || c->session.GetMaxPlayers() != host.session.GetMaxPlayers())
				return false;
			for (int i = 0; i < Session::MaxSlots; ++i)
			{
				const SessionSlot& a = host.session.GetSlot(i);
				const SessionSlot& b = c->session.GetSlot(i);
				if (a.active != b.active || (a.active && (a.peer != b.peer || a.device != b.device)))
					return false;
			}
		}
		return true;
	}

	void TestJoinAndRoster()
	{
		std::printf("join and roster\n");
		Node host, a, b;
		Check(host.session.Host(Config(), Info(), 4), "the host starts");
		Check(host.session.GetLocalPeer() == HOST_PEER && host.session.IsHost(), "the host is peer 1");
		host.session.SetLocalSlot(0, -1);

		Check(Joined(host, a, {}, { 0 }), "the first client joins");
		Check(a.session.GetLocalPeer() == 2 && a.session.GetState() == Session::State::Client, "it is peer 2");
		Check(host.Find(SessionEvent::Type::PeerJoined, 2) != nullptr, "the host hears peer 2 joined");

		Check(Joined(host, b, { &a }, { -1, 1 }), "the second client joins with two players");
		Check(b.session.GetLocalPeer() == 3, "it is peer 3");
		Check(PumpUntil({ &host, &a, &b }, 2000, [&] { return SameRoster(host, { &a, &b }) && a.Find(SessionEvent::Type::PeerJoined, 3); }), "every machine has the same roster");

		const SessionSlot& s0 = b.session.GetSlot(0);
		const SessionSlot& s1 = b.session.GetSlot(1);
		const SessionSlot& s2 = b.session.GetSlot(2);
		const SessionSlot& s3 = b.session.GetSlot(3);
		Check(s0.active && s0.peer == 1 && s0.device == -1, "slot 1 is the host's keyboard player");
		Check(s1.active && s1.peer == 2 && s1.device == 0, "slot 2 is peer 2's pad");
		Check(s2.active && s2.peer == 3 && s2.device == -1 && s3.active && s3.peer == 3 && s3.device == 1, "slots 3 and 4 are peer 3's");
		Check(b.session.GetPeers() == List<NetPeer>({ 1, 2, 3 }), "the peers are 1, 2 and 3");
		Check(b.Find(SessionEvent::Type::PeerJoined, 1) && b.Find(SessionEvent::Type::PeerJoined, 2), "a late joiner hears of the peers already in");
	}

	void TestPlayersAfterJoining()
	{
		std::printf("players after joining\n");
		Node host, a;
		host.session.Host(Config(), Info(), 3);
		host.session.SetLocalSlot(0, -1);
		Check(Joined(host, a, {}, {}), "a client joins with no players");
		Check(PumpUntil({ &host, &a }, 2000, [&] { return SameRoster(host, { &a }); }), "it gets the roster");
		Check(!a.session.GetSlot(1).active, "it has no slot yet");

		a.session.RequestPlayer(2);
		Check(PumpUntil({ &host, &a }, 2000, [&] { return a.session.GetSlot(1).active; }), "asking for a player gives it a slot");
		Check(a.session.GetSlot(1).peer == 2 && a.session.GetSlot(1).device == 2, "the slot is the client's, on its pad");
		a.session.RequestPlayer(2);
		PumpFor({ &host, &a }, 150);
		Check(!host.session.GetSlot(2).active, "asking twice for the same device changes nothing");

		host.session.SetLocalSlot(2, 0);
		a.session.RequestPlayer(3);
		PumpFor({ &host, &a }, 200);
		Check(SameRoster(host, { &a }) && host.session.GetSlot(2).peer == 1, "the host's own player takes the last slot");
		Check(!host.session.GetSlot(3).active, "no slot past the maximum");

		a.session.RequestLeave(0);
		PumpFor({ &host, &a }, 150);
		Check(host.session.GetSlot(0).active, "a client can't remove someone else's player");
		a.session.RequestLeave(1);
		Check(PumpUntil({ &host, &a }, 2000, [&] { return !a.session.GetSlot(1).active; }), "a client removes its own player");

		host.session.ClearSlot(2);
		Check(PumpUntil({ &host, &a }, 2000, [&] { return !a.session.GetSlot(2).active; }), "the host frees a slot and the client sees it");
	}

	void TestRefusals()
	{
		std::printf("refusals\n");
		Node host;
		host.session.Host(Config(), Info(), 2);
		host.session.SetLocalSlot(0, -1);

		auto refused = [&](SessionInfo info, const List<i32>& devices, const char* reasonPart, const char* what)
		{
			Node c;
			const bool joined = Joined(host, c, {}, devices, info);
			const SessionEvent* failed = c.Find(SessionEvent::Type::JoinFailed);
			const bool ok = !joined && failed != nullptr && failed->reason.find(reasonPart) != String::npos && !c.session.IsActive();
			if (!ok && failed != nullptr)
				std::printf("    (reason: %s)\n", failed->reason.c_str());
			Check(ok, what);
		};

		SessionInfo info = Info();
		info.engineVersion = "1.2.4";
		refused(info, { 0 }, "version of the engine", "another engine version is refused");
		info = Info();
		info.gameVersion = "1.0";
		refused(info, { 0 }, "version of the game", "another game version is refused");
		info = Info();
		info.rpcHash = 7;
		refused(info, { 0 }, "scripts", "other scripts are refused");
		info = Info();
		info.inputHash = 1;
		refused(info, { 0 }, "input map", "another input map is refused");
		refused(Info(), { 0, 1 }, "not enough room", "more players than free slots are refused");

		Node c;
		Check(Joined(host, c, {}, { 0 }), "a matching joiner fills the last slot");
		refused(Info(), {}, "full", "a full game refuses even a joiner with no players");
		Check(host.Count(SessionEvent::Type::PeerJoined) == 1, "refused joiners never count as peers");
		PumpFor({ &host, &c }, 1200);
		Check(host.session.GetPeers().size() == 2, "the host is left with itself and the one client");

		Node lost;
		TransportConfig quick = Config(500);
		Check(lost.session.Join(quick, "127.0.0.1:1", Info(), {}), "joining a port with nothing on it starts");
		Check(PumpUntil({ &lost }, 3000, [&] { return lost.Find(SessionEvent::Type::JoinFailed) != nullptr; }), "and fails");
		const SessionEvent* failed = lost.Find(SessionEvent::Type::JoinFailed);
		Check(failed != nullptr && failed->reason == "no game answered at that address", "because no game answered");
		Check(!lost.session.Join(Config(), "nowhere", Info(), {}) && !lost.session.GetLastError().empty(), "a bad address fails at once");
	}

	void TestLeaving()
	{
		std::printf("leaving\n");
		Node host, a, b;
		host.session.Host(Config(), Info(), 4);
		Joined(host, a, {}, { 0 });
		Joined(host, b, { &a }, { 1 });
		PumpUntil({ &host, &a, &b }, 2000, [&] { return SameRoster(host, { &a, &b }); });

		a.session.Leave();
		Check(!a.session.IsActive(), "a client leaves");
		Check(PumpUntil({ &host, &b }, 2000, [&] { return host.Find(SessionEvent::Type::PeerLeft, 2) != nullptr; }), "the host hears it left");
		Check(host.Find(SessionEvent::Type::PeerLeft, 2)->reason == "left", "because it left");
		Check(!host.session.GetSlot(0).active, "its player's slot is free");
		Check(PumpUntil({ &host, &b }, 2000, [&] { return b.Find(SessionEvent::Type::PeerLeft, 2) != nullptr && SameRoster(host, { &b }); }), "the other client hears too");

		host.session.Leave();
		Check(PumpUntil({ &b }, 2000, [&] { return b.Find(SessionEvent::Type::Disconnected) != nullptr; }), "the host ending the game disconnects the client");
		Check(b.Find(SessionEvent::Type::Disconnected)->reason == "the host ended the game", "with a reason");
		Check(!b.session.IsActive() && b.session.GetPeers().empty() && !b.session.GetSlot(1).active, "and the client is offline with an empty roster");
	}

	void TestTimeout()
	{
		std::printf("timeouts\n");
		Node host, a;
		host.session.Host(Config(600), Info(), 4);
		a.session.Join(Config(600), AddressOf(host), Info(), { 0 });
		Check(PumpUntil({ &host, &a }, 3000, [&] { return a.Find(SessionEvent::Type::Joined) != nullptr; }), "a client joins");
		a.lan->SetSimulation(100.0f, 0.0f, 0.0f);
		Check(PumpUntil({ &host, &a }, 3000, [&] { return host.Find(SessionEvent::Type::PeerLeft, 2) != nullptr; }), "a silent client times out on the host");
		Check(host.Find(SessionEvent::Type::PeerLeft, 2)->reason == "timed out", "as timed out");
		Check(PumpUntil({ &host, &a }, 3000, [&] { return a.Find(SessionEvent::Type::Disconnected) != nullptr; }), "and the client loses the host");
		Check(a.Find(SessionEvent::Type::Disconnected)->reason == "lost the connection to the host", "as a lost connection");
	}

	void TestMessages(f32 loss, f32 latency, f32 jitter)
	{
		std::printf("game messages (loss %.0f%%, latency %.0f ms, jitter %.0f ms)\n", loss, latency, jitter);
		Node host, a, b;
		host.session.Host(Config(), Info(), 4);
		Check(Joined(host, a, {}, { 0 }) && Joined(host, b, { &a }, { 0 }), "two clients join");
		for (Node* n : { &host, &a, &b })
			n->lan->SetSimulation(loss, latency, jitter);

		const u8 hello[] = { 1, 2, 3 };
		Check(!a.session.Send(HOST_PEER, 3, 1, Reliability::ReliableOrdered, hello, 3), "kinds below the game's are refused");
		Check(!a.session.Send(HOST_PEER, 20, Session::ControlChannel, Reliability::ReliableOrdered, hello, 3), "the control channel is refused");
		Check(!a.session.Send(3, 20, 1, Reliability::ReliableOrdered, hello, 3), "a client can only send to the host");

		const int count = 50;
		for (int i = 0; i < count; ++i)
		{
			const u8 m[] = { static_cast<u8>(i) };
			a.session.Send(HOST_PEER, 20, 1, Reliability::ReliableOrdered, m, 1);
			host.session.Send(NO_PEER, 21, 2, Reliability::ReliableOrdered, m, 1);
			host.session.Send(3, 22, 2, Reliability::ReliableOrdered, m, 1);
		}
		auto kinds = [](const Node& n, u8 kind, NetPeer from)
		{
			std::vector<int> got;
			for (const auto& e : n.events)
				if (e.type == SessionEvent::Type::Message && e.kind == kind && e.peer == from && e.data.size() == 1)
					got.push_back(e.data[0]);
			return got;
		};
		auto inOrder = [count](const std::vector<int>& got)
		{
			if (static_cast<int>(got.size()) != count)
				return false;
			for (int i = 0; i < count; ++i)
				if (got[i] != i)
					return false;
			return true;
		};
		Check(PumpUntil({ &host, &a, &b }, 15000, [&] {
			return kinds(host, 20, 2).size() == count && kinds(a, 21, 1).size() == count && kinds(b, 21, 1).size() == count && kinds(b, 22, 1).size() == count;
		}), "everything arrives");
		Check(inOrder(kinds(host, 20, 2)), "client to host, in order, from peer 2");
		Check(inOrder(kinds(a, 21, 1)) && inOrder(kinds(b, 21, 1)), "host to every client, in order, from peer 1");
		Check(inOrder(kinds(b, 22, 1)) && kinds(a, 22, 1).empty(), "host to one client reaches only it");
	}

	// Messages bigger than one transport message go in pieces and arrive whole, with small ones
	// between them on other channels and the same one.
	void TestBigMessages(f32 loss)
	{
		std::printf("big messages (loss %.0f%%)\n", loss);
		Node host, a, b;
		host.session.Host(Config(), Info(), 4);
		Check(Joined(host, a, {}, { 0 }) && Joined(host, b, { &a }, { 0 }), "two clients join");
		for (Node* n : { &host, &a, &b })
			n->lan->SetSimulation(loss, 10.0f, 10.0f);

		auto big = [](size_t size, u8 seed)
		{
			std::vector<u8> v(size);
			for (size_t i = 0; i < size; ++i)
				v[i] = static_cast<u8>(seed + i * 7);
			return v;
		};
		const std::vector<u8> up = big(5000, 1), down = big(20000, 2), exact = big(Transport::MaxMessageSize - 1, 3);
		const u8 small[] = { 9 };
		Check(a.session.Send(HOST_PEER, 20, 2, Reliability::ReliableOrdered, up.data(), static_cast<u32>(up.size())), "a client sends 5000 bytes");
		a.session.Send(HOST_PEER, 21, 2, Reliability::ReliableOrdered, small, 1);
		Check(host.session.Send(NO_PEER, 22, 3, Reliability::UnreliableUnordered, down.data(), static_cast<u32>(down.size())), "the host sends 20000 bytes to everyone, asked unreliable");
		host.session.Send(NO_PEER, 23, 4, Reliability::ReliableOrdered, exact.data(), static_cast<u32>(exact.size()));
		std::vector<u8> tooBig(Session::MaxMessageSize, 0);
		Check(!host.session.Send(NO_PEER, 24, 3, Reliability::ReliableOrdered, tooBig.data(), static_cast<u32>(tooBig.size())), "one over the limit is refused");

		auto got = [](const Node& n, u8 kind) -> const SessionEvent*
		{
			for (const auto& e : n.events)
				if (e.type == SessionEvent::Type::Message && e.kind == kind)
					return &e;
			return nullptr;
		};
		auto same = [](const SessionEvent* e, const std::vector<u8>& v)
		{
			return e != nullptr && e->data.size() == v.size() && std::equal(v.begin(), v.end(), e->data.begin());
		};
		Check(PumpUntil({ &host, &a, &b }, 15000, [&] {
			return got(host, 20) && got(host, 21) && got(a, 22) && got(b, 22) && got(a, 23) && got(b, 23);
		}), "everything arrives");
		Check(same(got(host, 20), up), "the client's arrives whole");
		Check(same(got(a, 22), down) && same(got(b, 22), down), "the host's arrives whole on both");
		Check(same(got(a, 23), exact), "one exactly at the transport's limit arrives as it is");
		int order20 = -1, order21 = -1;
		for (size_t i = 0; i < host.events.size(); ++i)
		{
			if (host.events[i].kind == 20) order20 = static_cast<int>(i);
			if (host.events[i].kind == 21) order21 = static_cast<int>(i);
		}
		Check(order20 >= 0 && order20 < order21, "the small one after it on the same channel comes after it");
	}

	void TestPlayersWhileJoining()
	{
		std::printf("players added while joining\n");
		Node host, a;
		host.session.Host(Config(), Info(), 4);
		a.session.Join(Config(), AddressOf(host), Info(), { 0 });
		a.session.RequestPlayer(1);
		a.session.RequestPlayer(1);
		Check(PumpUntil({ &host, &a }, 3000, [&] { return a.session.GetSlot(0).active && a.session.GetSlot(1).active; }), "a player added before the welcome comes along");
		PumpFor({ &host, &a }, 150);
		Check(!host.session.GetSlot(2).active, "once");
		// After the join message went out: the request waits for the welcome.
		Node b;
		b.session.Join(Config(), AddressOf(host), Info(), {});
		Check(PumpUntil({ &host, &b }, 3000, [&] { return host.Count(SessionEvent::Type::PeerJoined) == 2 || b.Find(SessionEvent::Type::Joined); }), "another joins");
		b.session.RequestPlayer(5);
		Check(PumpUntil({ &host, &a, &b }, 3000, [&] { return b.session.GetSlot(2).active && b.session.GetSlot(2).peer == 3; }), "and adds a player right after");
	}
}

int main()
{
	TestJoinAndRoster();
	TestPlayersAfterJoining();
	TestRefusals();
	TestLeaving();
	TestTimeout();
	TestMessages(0.0f, 0.0f, 0.0f);
	TestMessages(20.0f, 30.0f, 30.0f);
	TestPlayersWhileJoining();
	TestBigMessages(0.0f);
	TestBigMessages(15.0f);

	if (g_failures > 0)
		std::printf("%d check(s) failed\n", g_failures);
	else
		std::printf("all passed\n");
	return g_failures > 0 ? 1 : 0;
}
