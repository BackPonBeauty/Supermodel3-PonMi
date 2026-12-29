// ---------------------------------------------------------------------------------------------------------------------
// SoloLink (2026-12-27, the owner): a link of 2-8 inside this one program. P1 is the player at this cabinet, P2-P8 are bots
// that join by themselves; no other program and no network. ini: SoloLink = 2-8 (0 = off), SoloChar2 .. SoloChar8 = the
// character of each bot (spike ... clay; empty = picked at random), SoloContinue = 1 / 0 (a beaten bot continues or not).
//
// Every linked cabinet works out the whole game by itself; the cabinets only send each other one block of data a frame
// (0xC00 bytes: the link record's head, the last four frames' records). So P2-P8 need no machine of their own: their
// blocks are made here, from our own block of the same frame, with what belongs to that player put in its place, and
// the bot AI runs once for every bot with the work RAM made to look like that node's.
//   head  +4 link state (1 title, 2 select / joining, 4 in a game), +6 sub-state (bit 4 = down), +8 flags (0x200 wants to
//         join, 0x100 / 0x400 a join goes on), +0x24.. the character, +0x28 the players of the game (MSB = node 1),
//         +0x2C the answer to the data sent to a joiner, +0x3C the game's number, +0x58 the block's number
//   record +0x104 the inputs, +0x108.. the player's and the camera's direction, +0x110 the player's flags, +0x1A4.. where to
//         come back in, +0x1DC the frame's number, +0x200 bit 8 = put this player away, 2 = back in (a continue),
//         4 = leaves the game, 0x10 = is out of the game
// ---------------------------------------------------------------------------------------------------------------------
#define SPK_AI_COPY
#define SPK_BOT_RUN(ram) g_spikeoutCrom = ::g_spikeoutCrom; g_spikeoutCromBank = ::g_spikeoutCromBank; g_spikeoutRam = ram; return SpkBcjGuard(SpikeoutAIOnce(ram));
namespace SpkBot2 {
#include "Model3/SpikeoutAI.inl"
static UINT8 Run(const UINT8 *ram) { SPK_BOT_RUN(ram) }
}
namespace SpkBot3 {
#include "Model3/SpikeoutAI.inl"
static UINT8 Run(const UINT8 *ram) { SPK_BOT_RUN(ram) }
}
namespace SpkBot4 {
#include "Model3/SpikeoutAI.inl"
static UINT8 Run(const UINT8 *ram) { SPK_BOT_RUN(ram) }
}
namespace SpkBot5 {
#include "Model3/SpikeoutAI.inl"
static UINT8 Run(const UINT8 *ram) { SPK_BOT_RUN(ram) }
}
namespace SpkBot6 {
#include "Model3/SpikeoutAI.inl"
static UINT8 Run(const UINT8 *ram) { SPK_BOT_RUN(ram) }
}
namespace SpkBot7 {
#include "Model3/SpikeoutAI.inl"
static UINT8 Run(const UINT8 *ram) { SPK_BOT_RUN(ram) }
}
namespace SpkBot8 {
#include "Model3/SpikeoutAI.inl"
static UINT8 Run(const UINT8 *ram) { SPK_BOT_RUN(ram) }
}
#undef SPK_AI_COPY

int g_soloLink = 0;				// 2-8, 0 = off
static bool g_soloJoin = true;	// SoloJoin = 0: the other places stay empty (a NETLINK player alone: its client needs a link)
static int g_commWant = -1;		// CommId = 0 SINGLE / 1 MASTER / 2 SLAVE for this run (the host screen), -1 = as the memory has it
static bool g_soloContinue = true;
extern volatile bool g_sel8Have;	// the Spikers Battle characters are there (sbchars pack)

enum { SOLO_TITLE, SOLO_WANT, SOLO_JOIN, SOLO_GAME, SOLO_LEAVE, SOLO_OUT, SOLO_UNKNOWN };
struct SoloBot
{
	int st = SOLO_TITLE;
	int want = -1;				// the character of the ini (set * 4 + body), -1 = at random
	int chr = 0;				// ... and the one it plays
	bool dead = false; unsigned deadN = 0, lieN = 0;	// beaten: frames since, frames lying there
	int ph = 0; unsigned phN = 0;	// the steps of a continue (1, 2) or of leaving (1 - 3)
	UINT32 back = 0;			// +0x1A4 of a continue
	UINT32 key[4] = { ~0u, ~0u, ~0u, ~0u };
	UINT8 rec[4][0x200] = {};	// the four records as sent (the game's byte order)
};
static SoloBot s_solo[9];		// 2 .. 8
static UINT8 s_soloTitle[0x100] = {};	// our own head of the title, for the bots that are not in the game

static const char *const kSoloNames[20] = { "spike", "white", "linda", "tenshin", "gorn", "alberto", "hikaru", "fengli",
	"rudolf", "raphael", "kitty", "shenlong", "champ", "tsuka", "bullet", "clay",
	"junior", "", "", "akemi" };		// 12/29
static int SoloCharOf(std::string s)
{
	for (char &c : s) c = (char) tolower((unsigned char) c);
	if (s.empty() || s == "17" || s == "18") return -1;
	if (s == "spikejr") return 16;
	if (s == "minfa") return 19;		// her first name, still in the settings
	for (int i = 0; i < 20; i++) if (s == kSoloNames[i] || s == std::to_string(i)) return i;
	return -1;
}
static void SoloPick(int n)		// for its next game
{
	SoloBot &b = s_solo[n];
	static UINT32 x = 0;
	if (!x) x = (UINT32) time(NULL) * 2654435761u | 1u;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	b.chr = b.want >= 0 ? b.want : (int) ((x >> 8) % (g_sbChars && g_sel8Have ? 18 : 4));
	if (b.chr == 17) b.chr = 19;		// (Junior is 16, Akemi 19)
	if (!(g_sbChars && g_sel8Have)) b.chr &= 3;		// no data of the new characters here: the body's own player
}
static UINT8 SoloRunAI(UINT8 *ram, int n)
{
	// the work RAM as node n has it: its number and its own link state
	const UINT8 node = ram[0x10065B ^ 3], st = ram[0x140104 ^ 3];
	ram[0x10065B ^ 3] = (UINT8) n; ram[0x140104 ^ 3] = 4;
	UINT8 bits = 0;
	switch (n)
	{
	case 2: bits = SpkBot2::Run(ram); break;
	case 3: bits = SpkBot3::Run(ram); break;
	case 4: bits = SpkBot4::Run(ram); break;
	case 5: bits = SpkBot5::Run(ram); break;
	case 6: bits = SpkBot6::Run(ram); break;
	case 7: bits = SpkBot7::Run(ram); break;
	case 8: bits = SpkBot8::Run(ram); break;
	}
	ram[0x10065B ^ 3] = node; ram[0x140104 ^ 3] = st;
	return bits;
}
static UINT32 SoloLure(int n)
{
	switch (n)
	{
	case 2: return SpkBot2::g_lureMark; case 3: return SpkBot3::g_lureMark; case 4: return SpkBot4::g_lureMark;
	case 5: return SpkBot5::g_lureMark; case 6: return SpkBot6::g_lureMark; case 7: return SpkBot7::g_lureMark;
	case 8: return SpkBot8::g_lureMark;
	}
	return 0;
}

// A state was loaded: which bots are in the game comes from it, and who they are
static void SpikeoutSoloLoaded(const UINT8 *ram)
{
	if (g_soloLink < 2) return;
	for (int n = 2; n <= g_soloLink; n++)
	{
		SoloBot &b = s_solo[n];
		b.st = SOLO_UNKNOWN; b.dead = false; b.ph = 0;
		const UINT32 rob = 0x1A0000 + (n - 1) * 0x4000;
		if ((*(const UINT32 *) &ram[rob] & 1) && (*(const UINT32 *) &ram[0x140128] & (0x80000000u >> (n - 1))))
			b.chr = (g_sbSlot[n - 1] & 7) * 4 + (ram[(rob + 0x3F00) ^ 3] & 3);
	}
}

// Our own block of this frame is ready at slot 0: makes the blocks of nodes first .. N (first = 2: we are the only real one; more:
// real[n] = the block of the real nodes 2 .. first - 1) in the places where the ring would have put
// them (slot N + 1 - n), and our own one come round in slot N. Called by the net board, once a frame.
void SpikeoutSoloFill(uint8_t *own, int N, unsigned size, int first, const uint8_t *const *real)
{
	if (!g_spikeoutRam || first < 2 || N < 2 || N > 8 || size < 0xC00) return;
	UINT8 *ram = const_cast<UINT8 *>(g_spikeoutRam);
	memcpy(own + N * size, own, size);
	auto R = [&](unsigned o) -> UINT32 { return (UINT32) own[o ^ 2] << 24 | (UINT32) own[(o + 1) ^ 2] << 16 | (UINT32) own[(o + 2) ^ 2] << 8 | own[(o + 3) ^ 2]; };
	auto P = [](UINT8 *p, unsigned o, UINT32 v) { p[o] = (UINT8) (v >> 24); p[o + 1] = (UINT8) (v >> 16); p[o + 2] = (UINT8) (v >> 8); p[o + 3] = (UINT8) v; };

	// The game changes between two halves of the board's memory; while it loads, one of them can hold an old block. The same
	// block is answered with the same blocks.
	struct Kept { bool ok; UINT32 seq, sync, st; UINT8 seg[9][0xC00]; };
	static Kept s_kept[2] = {}; static int s_half = 0; s_half ^= 1;
	Kept &kept = s_kept[s_half];
	const UINT32 seq = R(0x58), sync = R(0x1C), w4 = R(4);
	const bool same = kept.ok && kept.seq == seq && kept.sync == sync && kept.st == w4;
	if (!same)
	{
		kept.ok = true; kept.seq = seq; kept.sync = sync; kept.st = w4;
		const unsigned st = w4 >> 24, sub = w4 & 0xFFFF;
		const UINT32 mask = R(0x28);
		UINT32 f8 = R(8), c2c = R(0x2C), adr = R(0x30);
		// the cabinet that began the game lets the others in; when that is not us, the joiners answer to its block
		if (real && st == 4 && !(c2c & 3))
			for (int m = 2; m < first; m++)
				if (real[m] && (mask & (0x80000000u >> (m - 1))))
				{
					const UINT8 *q = real[m];
					auto Q = [&](unsigned o) -> UINT32 { return (UINT32) q[o ^ 2] << 24 | (UINT32) q[(o + 1) ^ 2] << 16 | (UINT32) q[(o + 2) ^ 2] << 8 | q[(o + 3) ^ 2]; };
					if ((Q(4) >> 24) == 4 && (Q(0x2C) & 3)) { f8 |= Q(8) & 0x500; c2c = Q(0x2C); adr = Q(0x30); break; }
				}
		const UINT32 ack = (c2c & 2) ? 0x20000u : (c2c & 1) ? 0x10000u : 0;
		static unsigned s_lastSt = 0;
		if (st == 2 && s_lastSt != 2) for (int n = first; n <= N; n++) SoloPick(n);		// a new game: who comes this time
		s_lastSt = st;
		if (st <= 1) for (unsigned i = 0; i < 0x100; i++) s_soloTitle[i] = own[i ^ 2];
		for (int n = first; n <= N; n++)
		{
			SoloBot &b = s_solo[n];
			const UINT32 bit = 0x80000000u >> (n - 1);
			const UINT32 rob = 0x1A0000 + (n - 1) * 0x4000;
			const UINT32 rf = *(const UINT32 *) &ram[rob];
			const int was = b.st;
			if (st <= 2)
			{
				b.st = SOLO_TITLE; b.dead = false; b.ph = 0;
			}
			else switch (b.st)
			{
			case SOLO_UNKNOWN: b.st = !(mask & bit) ? SOLO_TITLE : (f8 & 0x400) ? SOLO_JOIN : SOLO_GAME; break;
			case SOLO_TITLE:
				if (mask & bit) b.st = SOLO_GAME;
				else if (g_soloJoin && st == 4 && (sub & 1) && !(sub & 0xC) && !(f8 & 0x500)) b.st = SOLO_WANT;	// the stage has begun (and nobody else is just joining)
				break;
			case SOLO_WANT: if ((mask & bit) && (c2c & 1)) b.st = SOLO_JOIN; break;
			case SOLO_JOIN: if (((c2c & 2) && adr == 0xFFFFFFFFu) || !(f8 & 0x400)) { b.st = SOLO_GAME; b.dead = false; b.ph = 0; } break;
			case SOLO_GAME: if (!(mask & bit) && !(f8 & 0x500)) { b.st = SOLO_TITLE; b.dead = false; b.ph = 0; } break;
			}
			if (b.st != was) InfoLog("SoloLink: P%d %s -> %s (%s), frame %u, sync %u.", n, was == SOLO_TITLE ? "title" : was == SOLO_WANT ? "wants to join" : was == SOLO_JOIN ? "joining" : was == SOLO_GAME ? "in game" : was == SOLO_UNKNOWN ? "state loaded" : "out",
				b.st == SOLO_TITLE ? "title" : b.st == SOLO_WANT ? "wants to join" : b.st == SOLO_JOIN ? "joining" : "in game", kSoloNames[b.chr], g_ppcTraceFrame, sync);

			// beaten: down for 3 seconds, then a continue (or out of this game)
			UINT32 fl = 0;
			if (b.st == SOLO_GAME)
			{
				const int hp = (INT16) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2];
				if (!b.ph)
				{
					if ((rf & 1) && hp <= 0) { if (!b.dead) { b.dead = true; b.deadN = b.lieN = 0; } }
					else if ((rf & 1) && hp > 0) b.dead = false;
					if (b.dead)
					{
						b.deadN++;
						if ((rf & 0x05C00000u) == 0x05C00000u) b.lieN++;
						if ((b.lieN >= 180 || b.deadN >= 900) && st == 4 && !(f8 & 0x500))
						{
							b.ph = 1; b.phN = 0;
							if (g_soloContinue)
							{	// what the game sends for our own player (0x4B960)
								const UINT32 q = *(const UINT32 *) &ram[rob + 0x44], tp = *(const UINT32 *) &ram[rob + 0x54];
								const unsigned o = !(q & 0x00020000u) ? 0x44 : !(q & 0x00100000u) ? 0x46 : 0x48;
								const UINT8 *t = SpikeoutMapPtr(tp, 0x4C);
								b.back = 0x07000000u | (t ? *(const UINT16 *) &t[o ^ 2] : 0x1A1u);
							}
							else b.st = SOLO_LEAVE;
							InfoLog("SoloLink: P%d %s, frame %u.", n, g_soloContinue ? "continues" : "leaves the game", g_ppcTraceFrame);
						}
					}
				}
			}
			if (b.st == SOLO_GAME && b.ph)		// a continue: 3 frames "put away + back in", 3 frames "back in"
			{
				fl = b.ph == 1 ? 0xBu : 2u;
				if (++b.phN >= 3) { b.phN = 0; if (++b.ph > 2) { b.ph = 0; b.dead = false; } }
			}
			else if (b.st == SOLO_LEAVE)		// put away, a little later out of the game
			{
				b.phN++;
				if (b.ph == 1) { fl = b.phN <= 3 ? 8u : 0; if (b.phN >= 39) { b.ph = 2; b.phN = 0; } }
				else if (b.ph == 2) { fl = 4; if (!(mask & bit) && b.phN >= 3) { b.ph = 3; b.phN = 0; } }
				else { fl = 0x10; if (b.phN >= 4) { b.st = SOLO_OUT; b.ph = 0; } }
			}
			const bool inGame = b.st == SOLO_GAME || b.st == SOLO_LEAVE;
			UINT8 bits = 0;
			if (inGame && (rf & 1) && !b.dead && b.st == SOLO_GAME) bits = SoloRunAI(ram, n);

			// --- the head
			UINT8 out[0xC00] = {};
			if (b.st == SOLO_TITLE || b.st == SOLO_OUT || b.st == SOLO_UNKNOWN)
			{
				memcpy(out, s_soloTitle, 0x100);
				for (unsigned o : { 0x00u, 0x1Cu, 0x58u }) P(out, o, R(o));
				if (st > 1) { out[4] = 1; if (real) out[5] = 0; for (unsigned o : { 0x08u, 0x18u, 0x28u, 0x48u }) P(out, o, 0); out[6] = out[7] = 0; }
				P(out, 0x2C, st <= 1 ? ack : 0);
			}
			else
			{
				for (unsigned i = 0; i < 0x100; i++) out[i] = own[i ^ 2];
				if (inGame) P(out, 4, (w4 & ~4u) | (b.dead || b.ph ? 4u : 0));
				else
				{
					P(out, 4, 0x02000006u); P(out, 8, b.st == SOLO_WANT ? 0x200u : 0x400u);
					P(out, 0x18, 0); P(out, 0x28, b.st == SOLO_WANT ? 0 : mask); P(out, 0x48, 0);
				}
				P(out, 0x2C, b.st == SOLO_JOIN || (inGame && !(c2c & 2 && adr == 0xFFFFFFFFu)) ? ack : 0);
				P(out, 0x30, 0); P(out, 0x34, 0);
				P(out, 0x40, 0); P(out, 0x44, 0xFFFFFFFFu); P(out, 0x4C, R(0x4C) + 0x400u + (UINT32) n);
				out[0x25] = (UINT8) (b.chr & 3); out[0x26] = 0;
			}

			// --- the four records: one is new every frame, the others are sent again as they were
			for (unsigned e = 0; e < 4; e++)
			{
				const unsigned at = 0x100 + e * 0x200;
				const UINT32 k = R(at + 0xDC);
				UINT8 *r = b.rec[e];		// (record offset - 0x100)
				if (k != b.key[e])
				{
					b.key[e] = k;
					const bool now = e == (sync & 3);
					for (unsigned i = 0; i < 0x200; i++) r[i] = own[(at + i) ^ 2];
					P(r, 0x04, 0x20000000u | (now ? (UINT32) bits << 8 : 0));
					if (inGame)
					{	// the player's own direction and the camera its lever goes by: ours (as at 0x55104)
						auto H = [&](UINT32 a) -> UINT32 { return *(const UINT16 *) &ram[a ^ 2]; };
						const UINT32 cam = *(const UINT32 *) &ram[0x104150] & 0x7FFFFF;
						const bool own2 = (rf & 2) ? !(rf & 4) : ram[0x104008 ^ 3] == 3;
						P(r, 0x08, H(rob + 0x2A) << 16 | H(rob + ((*(const UINT32 *) &ram[rob + 0x44] & 0x80000000u) ? 0x76 : 0x74)));
						P(r, 0x0C, (own2 ? H(rob + 0x3336) : H(cam + 0x2A)) << 16);
						P(r, 0x10, rf);
					}
					memset(r + 0xA4, 0, 0x20);
					if (inGame && (fl & 2))
					{
						const UINT32 hp0 = *(const UINT16 *) &ram[0x106284 ^ 2];
						P(r, 0xA4, b.back); P(r, 0xB4, hp0 ? hp0 : 500u); r[0xB8] = (UINT8) (b.chr & 3);
					}
					// 12/27 with real cabinets in the game: when we leave it, our bots leave with us (their world is ours)
					UINT32 own8 = real && inGame ? R(at + 0x100) & 0x1Fu : 0;
					own8 = (own8 & 3) ? 0 : own8 & 0x1Cu;		// (a continue has 8 too, with 1 or 2)
					P(r, 0x100, (inGame ? R(at + 0x100) & 0x20u : 0) | (now ? fl | own8 : 0));
					// what this program adds: the name (none), the bot mark, the character
					P(r, 0x13C, 0x4E414D31u); memset(r + 0x140, 0, 128);
					P(r, 0x1D8, SoloLure(n)); memset(r + 0x1DC, 0, 0x1C);
					P(r, 0x1F8, 0x53420000u | (UINT32) ((b.chr & 3) + 1) << 8 | (UINT32) (b.chr >> 2));
					P(r, 0x1FC, SPIKEOUT_BOT_MARK);
				}
				memcpy(out + at, r, 0x200);
			}
			memset(out + 0x8E0, 0, 0x18);		// (no input record, no save / load request)
			for (unsigned i = 0; i < 0xC00; i++) kept.seg[n][i ^ 2] = out[i];
		}
	}
	for (int n = first; n <= N; n++) memcpy(own + (N + 1 - n) * size, kept.seg[n], 0xC00);

	if (!real) return;

	// With real cabinets. The game keeps cabinets in step in a group (*0x14002C): those of one game, and those at the title, whose demo runs
	// in step too. Each waits for the records of the others; one that goes says so with 0x10 in its last record (+0x200 of the block,
	// 0x6ED38), else the others stop with "communication error" (0x741A8). A bot that is not in a game goes with a cabinet at the title:
	// its block is a copy of that one's. One in a game goes with ours.
	struct With { int from = 1; bool tied = false; int left = 0; bool bye = false; UINT32 byeAt = 0; UINT32 src = 0, made = 0; int madeFrom = 0; };
	static With s_w[9];
	auto Seg = [&](int m) -> const UINT8 * { return m == 1 ? own : real[m]; };
	auto At = [&](int m, unsigned o) { const UINT8 *q = Seg(m); return (UINT32) q[o ^ 2] << 24 | (UINT32) q[(o + 1) ^ 2] << 16 | (UINT32) q[(o + 2) ^ 2] << 8 | q[(o + 3) ^ 2]; };
	auto Title = [&](int m) { return m >= 1 && m < first && Seg(m) && Seg(m)[4 ^ 2] <= 1; };
	auto Left = [&](int m) { for (unsigned e = 0; e < 4; e++) if (At(m, 0x200 + e * 0x200) & 0x10u) return true; return false; };
	for (int n = first; n <= N; n++)
	{
		With &w = s_w[n];
		const int st = s_solo[n].st;
		const bool title = st == SOLO_TITLE || st == SOLO_OUT || st == SOLO_UNKNOWN;
		UINT8 *d = own + (N + 1 - n) * size;
		if (st == SOLO_JOIN || st == SOLO_GAME || st == SOLO_LEAVE) { w.tied = true; w.left = 0; }
		else if (st == SOLO_OUT) w.tied = false;		// (has said it itself)
		else if (title && w.tied)
		{	// out of the game with us: in the group until we go, then a few frames more for the others to see it
			if (Left(1)) { if (!w.left) w.left = 1; }
			else if (!w.left && At(1, 4) == 0x01000000u) w.left = 1;
			if (w.left && ++w.left > 8) w.tied = false;
		}

		int want = 1;
		if (title && !w.tied)
		{
			want = w.from;
			if (!Title(want) || Left(want))		// that one starts a game (or its demo changes): another one of the same group
			{
				int best = 0; UINT32 off = 0;
				for (int m = 1; m < first; m++)
				{
					if (m == w.from || !Title(m) || Left(m)) continue;
					const INT32 df = (INT32) (At(m, 0x1C) - At(w.from, 0x1C)); const UINT32 ad = (UINT32) (df < 0 ? -df : df);
					if (!best || ad < off) { best = m; off = ad; }
				}
				if (best) want = best; else if (!Title(want)) want = 1;
			}
		}
		if (want == w.from) w.bye = false;
		else if (title || !Title(w.from)) { w.from = want; w.bye = false; }
		else if (At(w.from, 0x48)) w.bye = false;		// from the title into our game: not while that one makes up its group ..
		else if (!w.bye) { w.bye = true; w.byeAt = At(w.from, 0x1C) + 1; }		// .. says that it goes ..
		else if ((INT32) (At(w.from, 0x1C) - w.byeAt) >= 4) { w.from = want; w.bye = false; }		// .. and goes

		if (w.from != 1)
		{
			memcpy(d, real[w.from], size);
			auto D = [&](unsigned o, UINT32 v) { d[o ^ 2] = (UINT8) (v >> 24); d[(o + 1) ^ 2] = (UINT8) (v >> 16); d[(o + 2) ^ 2] = (UINT8) (v >> 8); d[(o + 3) ^ 2] = (UINT8) v; };
			const UINT32 ask = d[0x2F ^ 2];		// what it asks the others at the title for (as ack above)
			D(0x2C, (ask & 2) ? 0x20000u : (ask & 1) ? 0x10000u : 0); D(0x30, 0); D(0x34, 0);
			D(0x40, 0);
			for (unsigned e = 0; e < 4; e++)
			{
				const unsigned at = 0x100 + e * 0x200;
				const UINT32 key = At(w.from, at + 0xDC);
				D(at + 0x04, 0x20000000u);
				for (unsigned o = 0; o < 0x20; o += 4) D(at + 0xA4 + o, 0);
				D(at + 0x100, w.bye && (INT32) (key - w.byeAt) >= 0 ? 0x10u : 0);
				D(at + 0x13C, 0x4E414D31u); for (unsigned o = 0; o < 128; o += 4) D(at + 0x140 + o, 0);
				for (unsigned o = 0x1D8; o < 0x1F8; o += 4) D(at + o, 0);
				D(at + 0x1F8, 0x53420000u | (UINT32) ((s_solo[n].chr & 3) + 1) << 8 | (UINT32) (s_solo[n].chr >> 2));
				D(at + 0x1FC, SPIKEOUT_BOT_MARK);
			}
			for (unsigned o = 0x8E0; o < 0x8F8; o += 4) D(o, 0);
			for (unsigned o = 0x900; o < 0xC00; o += 4) D(o, 0);
		}
		else if (title && w.tied)
			for (unsigned e = 0; e < 4; e++)		// it goes with us
			{
				const UINT32 f = At(1, 0x200 + e * 0x200);
				d[(0x203 + e * 0x200) ^ 2] |= (UINT8) ((f & 3) ? 0 : f & 0x1Cu);
			}

		// +0x58 counts the blocks a cabinet has made; the others leave out one that is not newer (0x6EF00). A bot's block follows now this
		// cabinet, now that one, so it has a count of its own.
		const UINT32 c = At(w.from, 0x58);
		if (c != w.src || w.from != w.madeFrom) { w.src = c; w.madeFrom = w.from; w.made++; if ((INT32) (c - w.made) > 0) w.made = c; }
		for (unsigned i = 0; i < 4; i++) d[(0x58 + i) ^ 2] = (UINT8) (w.made >> (24 - 8 * i));
	}
}

static void SpikeoutSoloInit(const Util::Config::Node &cfg, bool spikeofe)
{
	g_commWant = spikeofe ? cfg["CommId"].ValueAsDefault<int>(-1) : -1;
	g_soloLink = spikeofe ? cfg["SoloLink"].ValueAsDefault<int>(0) : 0;
	if (g_soloLink < 2 || g_soloLink > 8) { g_soloLink = 0; return; }
	if (g_commWant < 0) g_commWant = 1;
	g_soloJoin = cfg["SoloJoin"].ValueAsDefault<bool>(true);
	g_soloContinue = cfg["SoloContinue"].ValueAsDefault<bool>(true);
	for (int n = 2; n <= 8; n++)
	{
		s_solo[n] = SoloBot();
		s_solo[n].want = SoloCharOf(cfg["SoloChar" + std::to_string(n)].ValueAsDefault<std::string>(""));
		SoloPick(n);
	}
	const int nodes = std::max(1, cfg["SoloNodes"].ValueAsDefault<int>(0));
	printf("SoloLink: %d players, P%d-P%d are bots in this program, a beaten bot %s.\n", g_soloLink, nodes + 1, g_soloLink, g_soloContinue ? "continues" : "leaves");
}

// The game's own setting COMM ID (0 SINGLE, 1 MASTER, 2 SLAVE; see the launcher's NvramFile): MASTER while SoloLink is on. The
// file on the disk keeps what it had.
static int SoloCommId(UINT16 *eep, UINT8 *backup, int id)		// returns the old one, -1 = the game has not set the memory up yet
{
	UINT8 b[128];
	for (int k = 0; k < 128; k++) b[k] = (UINT8) (eep[k / 2] >> ((k & 1) ? 0 : 8));
	if (memcmp(b, "M3SEGA", 6)) return -1;
	const int old = b[0x1E];
	if (old == id) return old;
	b[0x1E] = (UINT8) id;
	memcpy(b + 0x46, b + 0x0C, 0x3A);
	UINT32 c = 0;
	for (int i = 0x0C; i < 0x46; i++) { c ^= (UINT32) b[i] << 8; for (int j = 0; j < 8; j++) c = (c & 0x8000u) ? ((c << 1) ^ 0x1021u) & 0xFFFFu : (c << 1) & 0xFFFFu; }
	b[6] = (UINT8) (c >> 8); b[7] = (UINT8) c;
	for (int k = 0; k < 64; k++) eep[k] = (UINT16) (b[2 * k] << 8 | b[2 * k + 1]);
	UINT8 *q = backup + 0x1E020;
	if (q[2] == 'M' && q[3] == '3') for (int k = 0; k < 128; k++) q[(k / 2) * 4 + 2 + (k & 1)] = b[k];
	return old;
}
static int s_soloCommOld = -1;
