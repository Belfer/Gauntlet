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

	PlayerInputFrame Frame(u8 slot, List<f32> strengths, f32 aimX = 0.0f, f32 aimY = 0.0f)
	{
		PlayerInputFrame p;
		p.slot = slot;
		p.strengths = std::move(strengths);
		p.aimX = aimX;
		p.aimY = aimY;
		return p;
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
		const auto m = w.Write({ Frame(1, { 0.0f, 1.0f, 0.5f }, 0.25f, -2.5f), Frame(3, { 0.2f, 0.0f, 0.004f }) }, 1170);
		Check(Read(r, m), "the message reads");
		const auto& a = r.Get(1);
		const auto& b = r.Get(3);
		Check(a.known && b.known && !r.Get(0).known, "the two players' slots are known, others not");
		Check(Near(a.strengths[0], 0.0f) && Near(a.strengths[1], 1.0f) && Near(a.strengths[2], 0.5f), "strengths arrive (to a 255th)");
		Check(a.aimX == 0.25f && a.aimY == -2.5f, "aim arrives exactly");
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
	TestLimits();

	if (g_failures > 0)
		std::printf("%d check(s) failed\n", g_failures);
	else
		std::printf("all passed\n");
	return g_failures > 0 ? 1 : 0;
}
