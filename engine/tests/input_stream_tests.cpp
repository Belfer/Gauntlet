// InputStreamWriter and InputStreamReader: the round trip, taps between the host's frames, lost,
// repeated and late messages, slots a sender doesn't own, the size limit and broken messages.
// Returns non-zero (and says which check) on failure.

#include <gauntlet/engine/network/input_stream.hpp>

#include <cmath>
#include <cstdio>

namespace
{
	int g_failures = 0;

	void Check(bool ok, const char* what)
	{
		std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
		if (!ok)
			++g_failures;
	}

	bool Near(f32 a, f32 b) { return std::fabs(a - b) < 0.003f; }

	PlayerInputFrame Frame(u8 slot, List<f32> strengths, List<PlayerVector> vectors = {})
	{
		PlayerInputFrame p;
		p.slot = slot;
		p.strengths = std::move(strengths);
		p.vectors = std::move(vectors);
		return p;
	}

	const PlayerVector* Find(const RemoteInputState& s, const char* name)
	{
		for (const auto& v : s.vectors)
			if (v.name == name)
				return &v;
		return nullptr;
	}

	bool Read(InputStreamReader& r, const List<u8>& m, u32 sender = 2)
	{
		return r.Read(sender, m.data(), static_cast<u32>(m.size()), [](int) { return true; });
	}

	void TestRoundTrip()
	{
		std::printf("round trip\n");
		InputStreamWriter w;
		InputStreamReader r;
		const auto m = w.Write({ Frame(1, { 0.0f, 1.0f, 0.5f }, { { "aim", 0.25f, 1.0f, -2.5f } }), Frame(3, { 0.2f, 0.0f, 0.004f }) }, 1170);
		Check(Read(r, m), "the message reads");
		const auto& a = r.Get(1);
		const auto& b = r.Get(3);
		Check(a.known && b.known && !r.Get(0).known, "the two players' slots are known, others not");
		Check(Near(a.strengths[0], 0.0f) && Near(a.strengths[1], 1.0f) && Near(a.strengths[2], 0.5f), "strengths arrive (to a 255th)");
		const PlayerVector* aim = Find(a, "aim");
		Check(aim && aim->x == 0.25f && aim->y == 1.0f && aim->z == -2.5f, "a named vector arrives exactly");
		Check(b.vectors.empty(), "a player who set none has none");
		Check(b.strengths[2] > 0.0f, "a slight press stays pressed");
		Check(a.pressedSince[1] == 1 && a.pressedSince[2] == 1 && a.pressedSince[0] == 0, "new presses are marked");
	}

	void TestTapBetweenFrames()
	{
		std::printf("a tap between the host's frames\n");
		InputStreamWriter w;
		InputStreamReader r;
		Read(r, w.Write({ Frame(0, { 0.0f }) }, 1170));
		w.Write({ Frame(0, { 1.0f }) }, 1170);       // pressed: this message is lost
		const auto m = w.Write({ Frame(0, { 0.0f }) }, 1170); // released
		Check(Read(r, m), "the next message reads");
		Check(r.Get(0).strengths[0] == 0.0f, "the action is up now");
		Check(r.Get(0).pressedSince[0] == 1, "but the press in between is remembered");
	}

	void TestLossAndOrder()
	{
		std::printf("lost, repeated and late messages\n");
		InputStreamWriter w;
		InputStreamReader r;
		List<List<u8>> sent;
		for (int i = 0; i < 10; ++i)
			sent.push_back(w.Write({ Frame(2, { i / 10.0f }) }, 1170));
		Check(Read(r, sent[5]), "a message reads after five lost");
		Check(Near(r.Get(2).strengths[0], 0.5f), "it has the newest state");
		Check(Read(r, sent[3]) && Near(r.Get(2).strengths[0], 0.5f), "a late message changes nothing");
		Check(Read(r, sent[5]) && Near(r.Get(2).strengths[0], 0.5f), "a repeated one neither");
		Check(Read(r, sent[9]) && Near(r.Get(2).strengths[0], 0.9f), "the next newest is taken");
		r.ForgetSender(2);
		InputStreamWriter restarted;
		Check(Read(r, restarted.Write({ Frame(2, { 0.1f }) }, 1170)) && Near(r.Get(2).strengths[0], 0.1f), "a forgotten sender starts over");
	}

	void TestOwnership()
	{
		std::printf("ownership\n");
		InputStreamWriter w;
		InputStreamReader r;
		const auto m = w.Write({ Frame(0, { 1.0f }), Frame(1, { 1.0f }) }, 1170);
		r.Read(5, m.data(), static_cast<u32>(m.size()), [](int slot) { return slot == 1; });
		Check(!r.Get(0).known && r.Get(1).known, "only the sender's own slots are taken");
		r.ForgetSlot(1);
		Check(!r.Get(1).known, "a forgotten slot is unknown again");
	}

	void TestVectors()
	{
		std::printf("named vectors\n");
		InputStreamWriter w;
		InputStreamReader r;
		Read(r, w.Write({ Frame(0, { 0.0f }, { { "aim", 1, 2, 3 }, { "look", 0.5f, -0.25f, 0 } }), Frame(1, { 0.0f }, { { "look", 9, 9, 9 } }) }, 1170));
		const PlayerVector* aim = Find(r.Get(0), "aim");
		const PlayerVector* look = Find(r.Get(0), "look");
		Check(aim && look && aim->z == 3.0f && look->y == -0.25f, "two names for one player, sharing the table with another");
		Check(Find(r.Get(1), "look") && Find(r.Get(1), "look")->x == 9.0f && !Find(r.Get(1), "aim"), "each player keeps their own");

		// A frame that sends only one of them updates it and keeps the other.
		Read(r, w.Write({ Frame(0, { 0.0f }, { { "aim", 4, 5, 6 } }) }, 1170));
		Check(Find(r.Get(0), "aim")->x == 4.0f && Find(r.Get(0), "look") && Find(r.Get(0), "look")->x == 0.5f, "a vector not sent keeps its last value");

		InputStreamWriter many;
		List<PlayerVector> lots;
		for (int i = 0; i < 40; ++i)
			lots.push_back({ "v" + std::to_string(i), (f32)i, 0, 0 });
		const auto m = many.Write({ Frame(2, { 0.0f }, lots) }, 1170);
		InputStreamReader r2;
		Check(Read(r2, m) && (int)r2.Get(2).vectors.size() == InputStreamWriter::MaxVectors, "a player sends at most MaxVectors");

		// A vector pointing past the name table is a broken message.
		InputStreamWriter fresh;
		List<u8> bad = fresh.Write({ Frame(0, { 0.0f }, { { "aim", 1, 1, 1 } }) }, 1170);
		const SizeType table = 7 + 1 + 3;          // header, then "aim"
		bad[table + 1 + 1 + 1] = 7;                // the first vector's name index (player count, slot, vector count)
		InputStreamReader r3;
		Check(!Read(r3, bad) && !r3.Get(0).known, "a vector naming no table entry is refused");
	}

	void TestLimits()
	{
		std::printf("limits\n");
		InputStreamWriter w;
		List<f32> many(60, 1.0f);
		List<PlayerInputFrame> four = { Frame(0, many), Frame(1, many), Frame(2, many), Frame(3, many) };
		List<u8> m;
		for (int i = 0; i < 6; ++i)
			m = w.Write(four, 1170);
		Check(m.size() <= 1170, "four players with 60 actions fit the limit");
		Check(m[4] >= 2 && m[4] <= InputStreamWriter::History, "with as many frames as fit");
		const auto small = w.Write(four, 300);
		Check(small.size() <= 300 && small[4] == 1, "a small limit keeps just the newest frame");
		InputStreamWriter wv;
		List<PlayerInputFrame> aiming = { Frame(0, many, { { "aim", 1, 2, 3 } }), Frame(1, many, { { "aim", 1, 2, 3 } }), Frame(2, many, { { "aim", 1, 2, 3 } }), Frame(3, many, { { "aim", 1, 2, 3 } }) };
		List<u8> mv;
		for (int i = 0; i < 6; ++i)
			mv = wv.Write(aiming, 1170);
		Check(mv.size() <= 1170 && mv[4] >= 2, "with a vector each they still fit, with frames to spare");

		InputStreamReader r;
		List<u8> broken(m.begin(), m.begin() + 40);
		Check(!Read(r, broken), "a cut message is refused");
		Check(!r.Get(0).known, "and changes nothing");
		const u8 empty[3] = { 1, 2, 3 };
		Check(!r.Read(2, empty, 3, [](int) { return true; }), "a too-short message is refused");
	}
}

int main()
{
	TestRoundTrip();
	TestTapBetweenFrames();
	TestLossAndOrder();
	TestOwnership();
	TestVectors();
	TestLimits();

	if (g_failures > 0)
		std::printf("%d check(s) failed\n", g_failures);
	else
		std::printf("all passed\n");
	return g_failures > 0 ? 1 : 0;
}
