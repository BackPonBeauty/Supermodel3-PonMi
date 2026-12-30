// The bot AI of Spikeout Final Edition. Model3.cpp includes it once for this cabinet, and once more for every bot of the
// one-cabinet link (SoloLink, SpikeoutSolo.inl), each time in a namespace of its own: every bot has its own set of the
// statics below. SPK_AI_COPY is defined for those copies; what belongs to the cabinet and not to a bot is left out of them.
#ifdef SPK_AI_COPY
// (these two remember the state of the node they are asked for)
static inline bool SpikeoutInStage(const UINT8 *ram)
{
	static bool inGame = false; static UINT32 lastAlive = 0;
	unsigned m = ram[0x10402C ^ 3];
	if (m == 0) { inGame = false; return false; }
	if (m == 2 || m >= 8) return false;
	if (ram[0x140104 ^ 3] == 1) { inGame = false; return false; }   // own link state 1 = title / attract (11/11): the demo's Robs
	                                                               // look alive and node 1 can share the attract group
	unsigned node = ram[0x10065B ^ 3];
	if (node < 1 || node > 8) return m != 6;
	UINT32 mask = *(const UINT32 *) &ram[0x14002C];
	bool member = (mask & 0x80000000u) && (mask & (0x80000000u >> (node - 1)));
	UINT32 rob = 0x1A0000 + (node - 1) * 0x4000;
	bool alive = (*(const UINT32 *) &ram[rob] & 1) && (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > 0;
	if (alive && (m != 6 || member)) { inGame = true; lastAlive = g_ppcTraceFrame; }
	if (inGame && g_ppcTraceFrame - lastAlive > 2100) inGame = false;
	if (m != 6) return true;
	return member || inGame;
}
static inline bool SpikeoutAttract(const UINT8 *ram) { return ram[0x10402C ^ 3] == 6 && !SpikeoutInStage(ram); }
#endif
#ifndef SPK_AI_COPY
static void SpikeoutItemLog(const UINT8 *ram)
{
	static FILE *f = nullptr;
	const int MAXO = 0x106;
	static UINT32 pFlags[MAXO], pDef[MAXO]; static int pOwner[MAXO]; static float pX[MAXO], pY[MAXO], pZ[MAXO];
	static int pCount = -1; static unsigned pArea = 0xFFFF; static int pHp[8], pSp[8]; static bool init = false;
	auto R32 = [&](UINT32 a) { a &= 0x7FFFFC; return *(const UINT32 *) &ram[a]; };
	auto R16 = [&](UINT32 a) { a &= 0x7FFFFE; return (unsigned) *(const UINT16 *) &ram[a ^ 2]; };
	auto R8  = [&](UINT32 a) { a &= 0x7FFFFF; return (unsigned) ram[a ^ 3]; };
	auto RF  = [&](UINT32 a) { a &= 0x7FFFFC; return *(const float *) &ram[a]; };
	auto B   = [&](UINT32 a) -> int { const UINT8 *q = SpikeoutMapPtr(a & ~3u, 4); return q ? q[(a & 3) ^ 3] : -1; };
	if (!f && !(f = fopen("itemlog.txt", "w"))) return;
	UINT32 mgr = R32(0x10411C) & 0x7FFFFF;
	int count = (mgr >= 0x100000 && mgr < 0x7FF000) ? (int) R16(mgr + 0x10) : 0;
	if (count > MAXO) count = MAXO;
	unsigned area = R8(0x10402D);
	bool any = false;
	if (!init || area != pArea || count != pCount)
	{
		fprintf(f, "f=%u AREA %u stg=%u count=%d (was %d)\n", g_ppcTraceFrame, area, R8(0x10402C), count, pCount);
		if (!init || area != pArea) for (int i = 0; i < MAXO; i++) { pFlags[i] = 0xFFFFFFFF; pDef[i] = 0; pOwner[i] = -2; }
		pArea = area; pCount = count; any = true;
	}
	for (int i = 0; i < count; i++)
	{
		UINT32 o = 0x1F4000 + (UINT32) i * 0xBC;
		UINT32 fl = R32(o), def = R32(o + 4);
		int own = (int) R8(o + 0x57); if (own == 0xFF) own = -1;
		float x = RF(o + 0x2C), y = RF(o + 0x30), z = RF(o + 0x34);
		float dx = x - pX[i], dy = y - pY[i], dz = z - pZ[i];
		bool moved = pFlags[i] != 0xFFFFFFFF && dx * dx + dy * dy + dz * dz > 1.0f;
		if (fl == pFlags[i] && def == pDef[i] && own == pOwner[i] && !moved) continue;
		int type = B(def + 0x21);
		bool pick = (fl & 0x10000000) && !(fl & 0x00020000) && (fl & 0x00400008);
		fprintf(f, "f=%u O%03d fl=%08X (was %08X) def=%08X type=%02X%s owner=%d t52=%d h54=%04X b56=%02X b58=%02X b59=%02X b5B=%02X pos=(%.2f,%.2f,%.2f)%s\n",
		        g_ppcTraceFrame, i, fl, pFlags[i], def, type & 0xFF, type < 0 ? "?" : "", own, (int) (INT16) R16(o + 0x52), R16(o + 0x54),
		        R8(o + 0x56), R8(o + 0x58), R8(o + 0x59), R8(o + 0x5B), x, y, z, pick ? " PICKABLE" : "");
		// 11/17 (owner): a clear TAKE line when something is taken - the "taken" flag 0x00020000 comes on, or a player
		// (slot 0-7) becomes its owner (+0x57). With the def's number in the ROM table 0xFFF6F120 (71 defs, see
		// object_defs.md), the type bits, and the nearest player within 2.0 (who most likely took it).
		const bool nowTaken = (fl & 0x00020000u) && pFlags[i] != 0xFFFFFFFF && !(pFlags[i] & 0x00020000u);
		const bool nowOwned = own >= 0 && own < 8 && own != pOwner[i] && pFlags[i] != 0xFFFFFFFF;
		if (nowTaken || nowOwned)
		{
			int tidx = -1;
			for (int k = 0; k < 96; k++)
			{
				const UINT8 *q = SpikeoutMapPtr(0xFFF6F120u + (UINT32) k * 4, 4);
				if (!q) break;
				UINT32 w = *(const UINT32 *) q;
				if (w < 0xFFF00000u) break;
				if (w == def) { tidx = k; break; }
			}
			int who = -1; float bd = 4.0f;
			for (int p = 0; p < 8; p++)
			{
				UINT32 r = 0x1A0000 + (UINT32) p * 0x4000;
				if (!(R32(r) & 1)) continue;
				float px2 = RF(r + 0x380) - x, pz2 = RF(r + 0x388) - z, d = px2 * px2 + pz2 * pz2;
				if (d < bd) { bd = d; who = p; }
			}
			int type2 = B(def + 0x21);
			fprintf(f, "f=%u TAKE O%03d by=%s%d near=p%d (%.2f) def=%08X table#%d type=%02X%s pos=(%.2f,%.2f,%.2f)\n",
			        g_ppcTraceFrame, i, nowOwned ? "owner p" : "flag ", nowOwned ? own : -1, who, who >= 0 ? sqrtf(bd) : -1.0f,
			        def, tidx, type2 & 0xFF,
			        (type2 & 0xFF) == 0x01 ? " HP1/4" : (type2 & 0xFF) == 0x10 ? " HP1/2" : (type2 & 0xFF) == 0x20 ? " HP1/8" :
			        (type2 & 0xFF) == 0x04 ? " SP" : (type2 & 0xFF) == 0x08 ? " MUTEKI" : (type2 & 0xFF) == 0x02 ? " TIME" : " (no pickup bits)",
			        x, y, z);
		}
		pFlags[i] = fl; pDef[i] = def; pOwner[i] = own; pX[i] = x; pY[i] = y; pZ[i] = z; any = true;
	}
	for (int p = 0; p < 8; p++)
	{
		UINT32 r = 0x1A0000 + (UINT32) p * 0x4000;
		int hp = (INT16) R16(r + 0x3F02), sp = (int) R8(r + 0x3F25);
		if (init && R32(r) & 1)
		{
			if (hp > pHp[p] && pHp[p] > 0) { fprintf(f, "f=%u HP+ p%d %d -> %d pos=(%.2f,%.2f,%.2f)\n", g_ppcTraceFrame, p, pHp[p], hp, RF(r + 0x380), RF(r + 0x384), RF(r + 0x388)); any = true; }
			if (sp > pSp[p]) { fprintf(f, "f=%u SP+ p%d %d -> %d pos=(%.2f,%.2f,%.2f)\n", g_ppcTraceFrame, p, pSp[p], sp, RF(r + 0x380), RF(r + 0x384), RF(r + 0x388)); any = true; }
		}
		pHp[p] = hp; pSp[p] = sp;
	}
	init = true;
	if (any) fflush(f);
}
static void SpikeoutScenarioLog(const UINT8 *ram)
{
	static UINT8 prev[0x3A0];
	static bool have = false;
	static unsigned lines = 0;
	static int prevNact = -1;
	static FILE *f = NULL;
	if (lines > 300000 || SpikeoutAttract(ram)) { have = false; return; }
	UINT32 scn = *(const UINT32 *) &ram[0x10413C] & 0x7FFFFF, cam = *(const UINT32 *) &ram[0x104150] & 0x7FFFFF;
	if (scn < 0x110000 || scn >= 0x120000) return;
	if (!f && !(f = fopen("scenario.txt", "w"))) return;
	unsigned pcnt = ram[0x10065A ^ 3];
	int nact = 0;
	for (unsigned e = pcnt; e < pcnt + 12 && e < 20; e++)
		if (*(const UINT32 *) &ram[0x1A0000 + e * 0x4000] & 1) nact++;
	bool any = false;
	for (unsigned i = 0x14; i < 0x3A0; i++)
	{
		if (i < 0x20 || (i >= 0x28C && i < 0x294)) continue;
		UINT8 v = ram[(scn + i) ^ 3];
		if (have && v != prev[i])
		{
			fprintf(f, "f=%u +%03X %02X->%02X enemies=%d area=%u camar=%u\n", g_ppcTraceFrame, i, prev[i], v, nact, (unsigned) ram[0x10402D ^ 3], (unsigned) ram[(cam + 0xC0) ^ 3]);
			lines++; any = true;
		}
		prev[i] = v;
	}
	if (have && nact != prevNact)
	{
		fprintf(f, "f=%u ENEMIES %d->%d area=%u camar=%u\n", g_ppcTraceFrame, prevNact, nact, (unsigned) ram[0x10402D ^ 3], (unsigned) ram[(cam + 0xC0) ^ 3]);
		lines++; any = true;
	}
	prevNact = nact;
	have = true;
	if (any) fflush(f);
}


// Waypoints: a tool to note positions (e.g. where a gate is broken). WaypointRecord=1 on cabinet 01 appends
// P1's position to the file at each coin press. The bots read it back as jump-kick spots (SpikeoutWpKickLoad). The cabinets run in sibling folders,
// so it lives in their parent. Area = 0x10402D (written on area entry at 0x59C94/0x5A3C4).
#define SPIKEOUT_WAYPOINT_FILE "../waypoints.txt"
static bool g_spikeoutWaypointRecord = false;
static void SpikeoutRecordWaypoint(const UINT8 *ram)
{
	if (ram[0x10065B ^ 3] != 1 || SpikeoutAttract(ram) || !(*(const UINT32 *) &ram[0x1A0000] & 1)) return;   // P1 in play only
	UINT32 cam = *(const UINT32 *) &ram[0x104150] & 0x7FFFFF;
	unsigned area = ram[0x10402D ^ 3];
	float x = *(const float *) &ram[0x1A0380], y = *(const float *) &ram[0x1A0384], z = *(const float *) &ram[0x1A0388];
	FILE *f = fopen(SPIKEOUT_WAYPOINT_FILE, "a");
	if (!f) { printf("[WAYPOINT] can't open %s\n", SPIKEOUT_WAYPOINT_FILE); return; }
	UINT32 scn = *(const UINT32 *) &ram[0x10413C] & 0x7FFFFF;   // fa_scenario: by pointer, the 8-player patch moves it too
	fprintf(f, "area=%u x=%.3f y=%.3f z=%.3f b2f=%u camar=%u camsar=%u cond=%08X alara=%u arflg=%08X stflg=%08X\n", area, x, y, z, (unsigned) ram[0x10402F ^ 3],
	        (unsigned) ram[(cam + 0xC0) ^ 3], (unsigned) ram[(cam + 0xC1) ^ 3], *(const UINT32 *) &ram[0x1A0000 + 0x1B34],
	        (unsigned) ram[(scn + 0x2D5) ^ 3], *(const UINT32 *) &ram[scn + 0x284], *(const UINT32 *) &ram[scn + 0x288]);
	fclose(f);
	printf("[WAYPOINT] area=%u x=%.2f z=%.2f\n", area, x, z);
}
// Diagnostic: dump candidate "area cleared / gate openable" flags to gatelog.txt on change
// (plus a heartbeat), so we can see which value flips when a wave is cleared and the gate opens.
// DF_ARE/DFDARE etc. live in the fixed 0x104000 globals (not moved by the 8-player patch); the
// gate work and fa_scenario are read through their pointers, so they follow the patch's relocation.
static void SpikeoutGateLog(const UINT8 *ram)
{
	if (!SpikeoutInStage(ram)) return;                        // only while in a live stage
	static FILE *f = NULL;
	static UINT32 prevSig = ~0u, lastBeat = 0;
	unsigned stage  = ram[0x10402C ^ 3];
	unsigned area   = ram[0x10402D ^ 3];
	unsigned dfare  = *(const UINT16 *) &ram[0x104048 ^ 2];   // kills in the current area
	unsigned dfstg  = *(const UINT16 *) &ram[0x104046 ^ 2];
	unsigned dfall  = *(const UINT16 *) &ram[0x104044 ^ 2];
	unsigned dfdare = ram[0x104068 ^ 3];                      // "area defeat complete" flag/counter
	UINT32 gwp  = *(const UINT32 *) &ram[0x1044D8] & 0x7FFFFF;   // gate_work_ptr
	UINT32 scen = *(const UINT32 *) &ram[0x10413C] & 0x7FFFFF;   // fa_scenario work (moves with the patch)
	UINT32 arflg = (scen >= 0x10000 && scen < 0x700000) ? *(const UINT32 *) &ram[scen + 0x284] : 0;
	UINT32 stflg = (scen >= 0x10000 && scen < 0x700000) ? *(const UINT32 *) &ram[scen + 0x288] : 0;
	UINT32 sig = (area << 24) ^ (dfare << 8) ^ dfdare ^ (arflg * 2654435761u) ^ (stflg * 40503u);
	bool beat = (g_ppcTraceFrame - lastBeat) >= 120;
	if (sig == prevSig && !beat) return;
	prevSig = sig; lastBeat = g_ppcTraceFrame;
	if (!f) { f = fopen("gatelog.txt", "w"); if (!f) return; }
	fprintf(f, "f=%u stage=%u area=%u DF_ARE=%u DF_STG=%u DF_ALL=%u DFDARE=%u ARflg=%08X STflg=%08X gw=%06X[",
	        g_ppcTraceFrame, stage, area, dfare, dfstg, dfall, dfdare, arflg, stflg, gwp);
	if (gwp >= 0x10000 && gwp < 0x700000) for (int i = 0; i < 48; i++) fprintf(f, "%02X", ram[(gwp + i) ^ 3]);   // dump gate work header to find now_hit/broken/endurance
	fprintf(f, "]\n");
	fflush(f);
}

// gatedump.txt (GateLog=1): the whole gate work area, to read every area's gates (count, x/y/z, endurance,
// broken) straight from memory. In area 75 its first entry is (19.64, 0, 37.24): the ROM's gate object
// 0x20A0 at 0xFFEB29D4 (endurance 100, model 0x2369), next to the gate 01 learned at (19.04, 34.71).
// A dump is written on an area / camar / area-flag / gate-pointer change, when the block's contents change
// (at most every 0.5s - a gate being hit shows its endurance dropping), and every 10s otherwise.
// Line: f stage area camar arflg p1=(x,y,z) ptrs=<0x1044C0..0x1044FF> gw=<ptr> [GATE_DUMP_BYTES bytes from gw]
// Door / shutter work tables (gatework.txt), written when any entry's flags change (checked every 15f):
//  S <count> then per shutter: i flags x y z     D <count> then per door: i flags defptr [x y z camar | def unreadable]
#endif
static const UINT8 *SpikeoutMapPtr(UINT32 ptr, UINT32 len);
#ifndef SPK_AI_COPY
static void SpikeoutGateWorkDump(const UINT8 *ram)
{
	if (g_ppcTraceFrame % 15) return;
	UINT32 sw = *(const UINT32 *) &ram[0x104514] & 0x7FFFFF, dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	unsigned sc = (sw >= 0x10000 && sw < 0x700000) ? ram[(sw + 0x10) ^ 3] : 0; if (sc > 96) sc = 96;
	unsigned dc = (dw >= 0x10000 && dw < 0x700000) ? *(const UINT16 *) &ram[(dw + 0x800) ^ 2] : 0; if (dc > 128) dc = 128;
	UINT32 h = 2166136261u ^ sw ^ (dw << 1) ^ (sc << 8) ^ (dc << 16);
	for (unsigned i = 0; i < sc; i++) h = (h ^ *(const UINT32 *) &ram[sw + 0x18 + i * 0x1C]) * 16777619u;
	for (unsigned i = 1; i <= dc; i++) h = (h ^ *(const UINT32 *) &ram[dw + 0x7EC + i * 0x18]) * 16777619u;
	static UINT32 pH = 0;
	if (h == pH) return;
	pH = h;
	FILE *f = fopen("gatework.txt", "a");
	if (!f) return;
	UINT32 scen = *(const UINT32 *) &ram[0x10413C] & 0x7FFFFF;
	UINT32 arflg = (scen >= 0x10000 && scen < 0x700000) ? *(const UINT32 *) &ram[scen + 0x284] : 0;
	fprintf(f, "f=%u stage=%u area=%u arflg=%08X sw=%06X S=%u dw=%06X D=%u\n", g_ppcTraceFrame, (unsigned) ram[0x10402C ^ 3], (unsigned) ram[0x10402D ^ 3],
	        arflg, sw, sc, dw, dc);
	for (unsigned i = 0; i < sc; i++)
	{
		UINT32 e = sw + 0x18 + i * 0x1C;
		fprintf(f, " S%u %08X (%.2f,%.2f,%.2f) w:", i, *(const UINT32 *) &ram[e], *(const float *) &ram[e + 0x0C], *(const float *) &ram[e + 0x10], *(const float *) &ram[e + 0x14]);
		for (unsigned k = 0; k < 7; k++) fprintf(f, " %08X", *(const UINT32 *) &ram[e + k * 4]);
		fputc('\n', f);
	}
	for (unsigned i = 1; i <= dc; i++)
	{
		UINT32 e = dw + 0x7EC + i * 0x18, dp = *(const UINT32 *) &ram[e + 4];
		fprintf(f, " D%u %08X def=%08X", i, *(const UINT32 *) &ram[e], dp);
		const UINT8 *d = SpikeoutMapPtr(dp, 0x34);
		if (d) fprintf(f, " (%.2f,%.2f,%.2f) camar=%02X", *(const float *) &d[8], *(const float *) &d[12], *(const float *) &d[16], d[0x2E ^ 3]);
		else fprintf(f, " def?");
		fprintf(f, " w:");
		for (unsigned k = 0; k < 6; k++) fprintf(f, " %08X", *(const UINT32 *) &ram[e + k * 4]);
		fputc('\n', f);
	}
	fclose(f);
}

#define GATE_DUMP_BYTES 1024
static void SpikeoutGateDump(const UINT8 *ram)
{
	if (!SpikeoutInStage(ram)) return;
	UINT32 gwp = *(const UINT32 *) &ram[0x1044D8] & 0x7FFFFF;
	if (gwp < 0x10000 || gwp + GATE_DUMP_BYTES > 0x800000) return;
	UINT32 cam = *(const UINT32 *) &ram[0x104150] & 0x7FFFFF;
	UINT32 scen = *(const UINT32 *) &ram[0x10413C] & 0x7FFFFF;
	unsigned stage = ram[0x10402C ^ 3], area = ram[0x10402D ^ 3], camar = ram[(cam + 0xC0) ^ 3];
	UINT32 arflg = (scen >= 0x10000 && scen < 0x700000) ? *(const UINT32 *) &ram[scen + 0x284] : 0;
	UINT32 h = 2166136261u;                      // FNV-1a of the block: did any gate change?
	for (int i = 0; i < GATE_DUMP_BYTES; i++) h = (h ^ ram[(gwp + i) ^ 3]) * 16777619u;
	static UINT32 pKey = ~0u, pArflg = ~0u, pGw = ~0u, pHash = 0, lastF = 0;
	UINT32 key = (area << 8) | camar;
	bool major = key != pKey || arflg != pArflg || gwp != pGw;
	bool minor = h != pHash && g_ppcTraceFrame - lastF >= 30;
	bool beat = g_ppcTraceFrame - lastF >= 600;
	if (!major && !minor && !beat) return;
	pKey = key; pArflg = arflg; pGw = gwp; pHash = h; lastF = g_ppcTraceFrame;
	static FILE *f = NULL;
	if (!f) { f = fopen("gatedump.txt", "w"); if (!f) return; }
	fprintf(f, "f=%u stage=%u area=%u camar=%u arflg=%08X why=%s p1=(%.2f,%.2f,%.2f) ptrs=", g_ppcTraceFrame, stage, area, camar, arflg,
	        major ? "change" : (minor ? "content" : "beat"),
	        *(const float *) &ram[0x1A0380], *(const float *) &ram[0x1A0384], *(const float *) &ram[0x1A0388]);
	for (int i = 0; i < 64; i++) fprintf(f, "%02X", ram[(0x1044C0 + i) ^ 3]);
	fprintf(f, " gw=%06X [", gwp);
	for (int i = 0; i < GATE_DUMP_BYTES; i++) fprintf(f, "%02X", ram[(gwp + i) ^ 3]);
	fprintf(f, "]\n");
	fflush(f);
}

// Area exits from the ROM's own area scripts (prog 0xA1D24 + area*8 -> init / loop scripts; table made by
// 8p\make_area_exits.py from prog.bin + crom.bin + banked_crom.bin): "02 03 0A n" lights Door#n as the exit,
// "02 03 0C n" lights Shutter#n; "02 16 0284 v" sets arflg bits v (fa_scenario +0x284) and "01 0C n 04000000"
// waits for a player to go through Door#n. cond = the arflg bits the script set last before lighting the item
// (the scripts branch, so only that last set is sure to be there); done = the first bits it sets once a player
// went through (0 = none: shutters break into the next area). Rows are in script order per area.
// Positions: the middle of the item's own wall (gate wall list, by the def's wall id) - the def's coordinates
// are off for some (area 77 Shutter#15 by 5.4, area 78 Shutter#23 by 22); without a wall, the ROM def.
// Stage per area from the scripts' area links (02 35 / 02 00 next area, 02 01 stage + area). Verified: area 75
// Door#1 (39.9, 50.0) at 0x200 and Shutter#0/#1 at 0x219, area 86 Door#13/14 (-18.0, -5.3) at 0x209.
// Junk exits in the ROM data: lit by the script but can't be opened or passed. Skipped everywhere a shutter
// is picked as a target. (Shipyard Shutter#46 was here for a while; it is a real gate, now with its position
// from 01's waypoint and the high-gate jump kick.)
#endif
static bool SpikeoutJunkShutter(unsigned stage, unsigned id) { (void) stage; (void) id; return false; }
struct SpikeoutExit { UINT8 area, stage; char kind; UINT8 id; UINT16 cond, done; UINT32 flags; float x, z, y; };
static const SpikeoutExit s_spikeoutExits[] =
{
	// 11/09 bot filter (3D map): only the gates the bots are to open. Shutter rows (= where the players appear in the
	// next area) now point at the gate wall to break at them - Shipyard: B / A+B walls, Diesel Town and Roy's Mall:
	// A+B walls, Opera: none - with picks by hand (area 3 Shutter#2 -> its B wall, area 51 Shutter#36). Doors:
	// openable / normal / special / heavy, and automatic ones with a B or A+B wall. Background doors, big doors,
	// shutter rows with no such wall (area 25, area 50) are out.
	{   1, 3, 'D',   3, 0x0008, 0x0010, 0x00001000u,     1.500f,   -13.574f,   -0.15f },
	{   1, 3, 'D',   4, 0x0008, 0x0010, 0x00001000u,    -1.500f,   -13.978f,   -0.15f },
	{   1, 3, 'D',  15, 0x0040, 0x0080, 0x00109000u,   -24.228f,   -16.266f,    1.14f },
	{   2, 3, 'D',   7, 0x0040, 0x0010, 0x00003000u,   -59.500f,    26.000f,   -1.50f },
	{   2, 3, 'D',   8, 0x0040, 0x0010, 0x00003000u,   -59.500f,    31.000f,   -1.50f },
	{   3, 3, 'S',   2, 0x0040, 0x0000, 0x20100000u,   -73.300f,    27.800f,   -7.50f },   // ゲート壁 B型（指定）
	{   4, 3, 'D',   9, 0x0008, 0x0010, 0x00001000u,   108.077f,    40.162f,   -0.05f },
	{   4, 3, 'D',  10, 0x0008, 0x0010, 0x00001000u,   109.493f,    38.102f,   -0.05f },
	{   4, 3, 'D',  45, 0x0040, 0x0080, 0x00009000u,    54.750f,    11.750f,   -0.07f },   // 11/14 (user): back to the ROM point; treated as a gate (see teShutter)
	{   5, 3, 'D',  43, 0x0040, 0x0080, 0x00109000u,   -70.062f,    28.732f,   -1.50f },   // 11/10: same spot as area 12 (01's waypoint; was -70.748, 29.212)
	{   6, 3, 'D',  16, 0x0008, 0x0040, 0x00009000u,    18.150f,    12.000f,   -1.50f },
	{   6, 3, 'D',  11, 0x0040, 0x0010, 0x00101000u,     9.000f,    22.325f,   -1.50f },
	{   6, 3, 'D',  12, 0x0040, 0x0010, 0x00101000u,     9.000f,    25.275f,   -1.50f },
	{   6, 3, 'D',   5, 0x0040, 0x0020, 0x00101000u,    44.316f,    36.484f,   -1.50f },
	{   6, 3, 'D',   6, 0x0040, 0x0020, 0x00101000u,    42.824f,    36.484f,   -1.50f },
	{  12, 3, 'D',   7, 0x0040, 0x0480, 0x00003000u,   -59.500f,    26.000f,   -1.50f },
	{  12, 3, 'D',   8, 0x0040, 0x0480, 0x00003000u,   -59.500f,    31.000f,   -1.50f },
	{  12, 3, 'D',  43, 0x0040, 0x0880, 0x00109000u,   -70.062f,    28.732f,   -1.50f },   // 11/10: moved to 01's waypoint (was -70.748, 29.212)
	{  14, 3, 'D',  14, 0x0040, 0x0080, 0x00109000u,   -24.600f,    -4.600f,   -1.50f },
	{  15, 3, 'D',   3, 0x0000, 0x0010, 0x00001000u,     1.500f,   -13.574f,   -0.15f },
	{  15, 3, 'D',   4, 0x0000, 0x0010, 0x00001000u,    -1.500f,   -13.978f,   -0.15f },
	{  15, 3, 'D',   1, 0x0040, 0x0400, 0x00001000u,    -6.375f,    -3.450f,    0.00f },   // 11/11: cond 0x0040 (break the gate, comes with the shine); was 0x0010 (set as soon as D#3/4 open) + a 0x0004 copy
	{  15, 3, 'D',  11, 0x0040, 0x0800, 0x00101000u,     9.000f,    22.325f,   -1.50f },
	{  15, 3, 'D',  12, 0x0040, 0x0800, 0x00101000u,     9.000f,    25.275f,   -1.50f },
	{  17, 4, 'S',  15, 0x0009, 0x0000, 0x20200000u,   -10.200f,     1.200f,    8.03f },   // ゲート壁 A+B型
	{  17, 4, 'S',  16, 0x0009, 0x0000, 0x20200000u,   -10.200f,    -1.200f,    8.03f },   // ゲート壁 A+B型
	{  18, 4, 'S',  23, 0x0008, 0x0000, 0x20200000u,   -49.250f,    -3.300f,   -7.97f },   // ゲート壁 A+B型
	{  18, 4, 'S',  24, 0x0008, 0x0000, 0x20200000u,   -46.750f,    -3.300f,   -7.97f },   // ゲート壁 A+B型
	{  19, 4, 'S',   9, 0x0001, 0x0000, 0x20100000u,   -19.000f,   -63.750f,   -8.00f },   // ゲート壁 A+B型
	{  20, 4, 'D',   9, 0x0000, 0x0010, 0x00001040u,   -18.366f,     4.949f,   -8.80f },
	{  20, 4, 'D',  10, 0x0000, 0x0010, 0x00001040u,   -17.649f,     3.865f,   -8.80f },
	{  24, 4, 'S',  13, 0x0009, 0x0000, 0x20200000u,    51.950f,    -2.500f,   -7.98f },   // ゲート壁 A+B型
	{  24, 4, 'S',  14, 0x0009, 0x0000, 0x20200000u,    51.950f,    -4.900f,   -7.97f },   // ゲート壁 A+B型
	{  25, 4, 'S',   7, 0x0000, 0x0000, 0x20880000u,   -34.500f,   -10.100f,    8.45f },   // シャッター#7位置 (手動 11/10、上の階の床)
	{  26, 4, 'S',   8, 0x0008, 0x0000, 0x20100000u,   -19.000f,   -18.000f,   -8.00f },   // ゲート壁 A+B型
	{  27, 4, 'D',   6, 0x0000, 0x0001, 0x00003000u,    -5.000f,   -33.500f,  -13.60f },
	{  27, 4, 'D',  13, 0x0001, 0x0010, 0x00001040u,   -62.150f,   -69.600f,   -8.00f },
	{  27, 4, 'D',  14, 0x0001, 0x0010, 0x00001040u,   -62.150f,   -70.900f,   -8.00f },
	{  29, 5, 'D',   5, 0x0002, 0x0020, 0x00101000u,    78.494f,    15.090f,   -6.00f },
	{  30, 5, 'D',   1, 0x0004, 0x0000, 0x00101000u,    19.800f,   -25.000f,   -0.00f },   // 11/11: done was 0x0010, but 0x10 comes on with the gate (arflg 07 -> 50) -> D#1 was 'done' at once
	{  30, 5, 'D',  42, 0x0004, 0x0020, 0x00101000u,    16.200f,     0.000f,    5.00f },
	{  31, 5, 'D',  44, 0x000A, 0x0010, 0x00101000u,   -55.200f,   -29.750f,    0.00f },
	{  31, 5, 'D',  45, 0x000A, 0x0010, 0x00101000u,   -56.700f,   -29.750f,    0.00f },
	{  32, 4, 'S',  18, 0x0009, 0x0000, 0x20200000u,    72.460f,    -2.500f,    0.01f },   // ゲート壁 A+B型
	{  32, 4, 'S',  20, 0x0009, 0x0000, 0x20200000u,    72.460f,    -4.900f,    0.02f },   // ゲート壁 A+B型
	{  33, 4, 'D',   1, 0x0001, 0x0010, 0x00101000u,     7.500f,     5.250f,   -8.80f },
	{  33, 4, 'D',   2, 0x0001, 0x0010, 0x00101000u,     7.500f,     6.750f,   -8.80f },
	{  34, 4, 'S',  17, 0x0009, 0x0000, 0x20200000u,    10.250f,    -1.200f,    0.03f },   // ゲート壁 A+B型
	{  34, 4, 'S',  19, 0x0009, 0x0000, 0x20200000u,    10.250f,     1.200f,    0.03f },   // ゲート壁 A+B型
	{  35, 4, 'D',   3, 0x0009, 0x0010, 0x00101000u,   -30.500f,     7.000f,    7.95f },
	{  35, 4, 'D',   4, 0x0009, 0x0010, 0x00101000u,   -30.500f,     7.000f,    7.95f },
	{  37, 4, 'S',  29, 0x0009, 0x0000, 0x20200000u,   -52.300f,   -35.500f,    0.03f },   // ゲート壁 A+B型
	{  37, 4, 'S',  31, 0x0009, 0x0000, 0x20200000u,   -52.300f,   -31.500f,    0.03f },   // ゲート壁 A+B型
	{  39, 4, 'S',   8, 0x0009, 0x0000, 0x20100000u,   -19.000f,   -18.000f,   -8.00f },   // ゲート壁 A+B型
	{  39, 4, 'S',  12, 0x0009, 0x0000, 0x20A00000u,   -29.750f,    -3.600f,   -8.00f },   // ゲート壁 A+B型
	{  40, 4, 'D',  13, 0x0001, 0x0010, 0x00001040u,   -62.150f,   -69.600f,   -8.00f },
	{  40, 4, 'D',  14, 0x0001, 0x0010, 0x00001040u,   -62.150f,   -70.900f,   -8.00f },
	{  42, 4, 'D',  15, 0x0001, 0x0010, 0x00103000u,   -48.000f,   -18.800f,    1.40f },   // 11/10: at Door#15's own position (was -54.5, -17.5)
	{  43, 4, 'S',   0, 0x0009, 0x0000, 0x20900000u,   -58.210f,   -56.890f,    8.00f },   // ゲート壁 A+B型
	{  44, 4, 'S',  12, 0x0009, 0x0000, 0x20A00000u,   -29.750f,    -3.600f,   -8.00f },   // ゲート壁 A+B型
	{  44, 4, 'D',   5, 0x0009, 0x0000, 0x00003000u,    -5.000f,    -9.500f,   -8.20f },   // 11/11: done was 0x0008, but that bit comes on with the shine -> D#5 was 'done' at once
	{  46, 5, 'D',  43, 0x0000, 0x0010, 0x00101000u,     8.050f,    32.650f,    0.00f },
	{  46, 5, 'D',  27, 0x0004, 0x0020, 0x00101000u,   -42.850f,    29.100f,   10.50f },
	{  46, 5, 'D',  28, 0x0004, 0x0020, 0x00101000u,   -41.750f,    29.100f,   10.50f },
	{  49, 5, 'D',  72, 0x0001, 0x0020, 0x00101000u,   -15.400f,    -0.000f,   -1.00f },
	{  50, 5, 'S',  41, 0x0000, 0x0000, 0x20400000u,   -9.750f,  -21.570f,    3.50f },   // 11/09: picked by hand (Shutter#41's own position)
	{  50, 5, 'D',  74, 0x0002, 0x0020, 0x00101000u,   -12.725f,     0.005f,    4.00f },
	{  51, 5, 'S',  36, 0x0000, 0x0000, 0x20C00000u,   -52.750f,     0.000f,    0.00f },   // 開けるポイント（S#36の位置・指定）
	// 11/10: area 74's gate depends on the way in, and arflg can't tell (1C01 on both ways until the gate breaks:
	// then 1C50 + Shutter#20 alive = out to 77, or 1C60 + Shutter#21 alive = out to 76). From 91 (01's log, the 1-2-5-9
	// way through Diesel) the lit gate leads to 77; from 93 (02's log, 3-12-9) the one to 76. The area we came from
	// is put into arflg for the table as 0x4000 (from 91) / 0x8000 (from 93) - see the call (both if unknown).
	// done 0x0040 = the gate broke.
	{  74, 6, 'S',  20, 0x4001, 0x0040, 0x20A10000u,   117.250f,     5.800f,  -29.95f },   // ゲート壁 B型 (+z, to 77; came from 91)
	{  74, 6, 'S',  21, 0x8001, 0x0040, 0x20A10000u,   117.250f,    -5.800f,  -29.20f },   // ゲート壁 B型 (-z, to 76; came from 93)
	{  75, 7, 'D',   1, 0x0200, 0x0010, 0x00101000u,    40.450f,    50.000f,  -15.20f },
	{  75, 7, 'S',   0, 0x0009, 0x0000, 0x20A00000u,    17.640f,    34.970f,   -0.73f },   // ゲート壁 A+B型
	{  76, 6, 'S',  47, 0x0200, 0x0000, 0x20100000u,    74.000f,   -19.000f,  -25.00f },   // ゲート壁 B型
	{  76, 6, 'D',   1, 0x0001, 0x0020, 0x00101000u,   -66.500f,   -17.050f,  -21.00f },
	{  77, 6, 'S',  15, 0x0001, 0x0000, 0x20A00000u,   -36.500f,    21.100f,  -21.00f },   // ゲート壁 B型
	{  78, 6, 'S',  46, 0x0200, 0x0010, 0x20200000u,    46.500f,    26.300f,  -11.53f },   // ゲート壁 B型
	{  78, 6, 'S',  23, 0x0001, 0x0000, 0x20A00000u,    84.500f,    22.300f,  -16.95f },   // ゲート壁 B型
	{  79, 6, 'S',  19, 0x0000, 0x0001, 0x20210000u,   -88.700f,    21.250f,    0.05f },   // 11/10: S#19 (A+B) - broken once to reach the boss; at Shutter#19's own position. done 0x0001 = boss beaten: ignored from then on
	{  79, 6, 'S',  29, 0x0001, 0x0000, 0x20100000u,  -109.100f,   -10.250f,    0.00f },   // シャッター#29位置 (手動)
	{  80, 6, 'D',   2, 0x0001, 0x0010, 0x00101000u,    98.500f,   -17.400f,  -12.50f },
	{  86, 7, 'D',  13, 0x0009, 0x0010, 0x00101000u,   -18.005f,    -5.295f,  -15.50f },
};
// The exit the script has lit by now in this area: the latest row (script order) whose cond bits are all in
// arflg and whose group (same cond) isn't done yet - a group is done once any member's done bits are set or
// (doors) a player has gone through it. Parts
// of one exit (double doors, multi-part shutters) are averaged, separate exits of one group (branches) are split
// by node. *shutter: it must be broken.
// A table door a player has already gone through: the door work entry (*(0x10411C) + 0x7EC + id*0x18) gets
// 0x04000000 when a player passes (the bit the scripts' "01 0C n 04000000" waits on) or 0x00000400 held open.
// Some scripts set no arflg bit afterwards, so this is what tells the bots that door is done.
// The door work is per stage, so a bit left from an earlier area doesn't count: only a door whose bit was clear
// when this area began (snapshot on area change) and is set now.
static bool g_doorSetAtEntry[129];
static void SpikeoutDoorPassedTick(const UINT8 *ram, unsigned area)
{
	static unsigned lastArea = ~0u;
	if (area == lastArea) return;
	lastArea = area;
	UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	unsigned cnt = (dw >= 0x10000 && dw < 0x700000) ? *(const UINT16 *) &ram[(dw + 0x800) ^ 2] : 0;
	for (unsigned id = 0; id <= 128; id++)
		g_doorSetAtEntry[id] = id >= 1 && id <= cnt && (*(const UINT32 *) &ram[dw + 0x7EC + id * 0x18] & (0x04000000u | 0x00000400u)) != 0;
}
static bool SpikeoutDoorPassed(const UINT8 *ram, unsigned id)
{
	if (!ram) return false;
	UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	if (dw < 0x10000 || dw >= 0x700000 || id == 0 || id > 128 || g_doorSetAtEntry[id]) return false;
	unsigned cnt = *(const UINT16 *) &ram[(dw + 0x800) ^ 2];
	if (id > cnt) return false;
	UINT32 f = *(const UINT32 *) &ram[dw + 0x7EC + id * 0x18];
	// 11/18: area 6 Door#16 is broken, not gone through: 0x04000000 blinks on it whenever it is bumped (00409000 <->
	// 04409000 before the gate opens) and stays on once broken - neither is "passed". Its pass is the landing spot
	// (passTune) after it is broken (SpikeoutA6D16Broken).
	if (id == 16 && ram[0x10402D ^ 3] == 6) return false;
	return (f & (0x04000000u | 0x00000400u)) != 0;
}
// 11/18 (user, 01-08 gatelog 19:24): area 6 Door#16 opened = broken. Gate open: arflg +0x0008 and the shine (00409000 ->
// 01409000); 38 frames of kicks later 01409000 -> 04408000 (shine off, 0x00001000 off, 0x04000000 on), next frame
// 04000000 (0x00400000 / 0x00008000 off) and the gate wall #1227 off; it stays 04000000. Same as area 29 Door#5.
// Broken = 0x04000000 on with 0x00001000 off (the bump blinks keep 0x1000).
// 11/18 (user, log 20:38): area 40 D#13/14 broken = 0x00001000 off on either (00401040 -> 01401040 shine -> 04400040
// -> 00400040 / D#14 00400040; before the gate opens both have 0x1000).
static bool SpikeoutA40Broken(const UINT8 *ram)
{
	UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	if (dw < 0x10000 || dw >= 0x700000 || *(const UINT16 *) &ram[(dw + 0x800) ^ 2] < 14) return false;
	UINT32 f13 = *(const UINT32 *) &ram[dw + 0x7EC + 13 * 0x18], f14 = *(const UINT32 *) &ram[dw + 0x7EC + 14 * 0x18];
	return !(f13 & 0x00001000u) || !(f14 & 0x00001000u);
}
// 11/18 (user): holding a thing (weapon / chair ...): an area object whose owner (+0x57) is our slot with the held flag
// 0x00020000 (the same test as the weapon seek). 11/25: back for the combos 20 / 21.
static bool SpikeoutHolding(const UINT8 *ram, UINT32 rob)
{
	UINT32 mgr = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	if (mgr < 0x100000 || mgr >= 0x7FF000) return false;
	int cnt = *(const UINT16 *) &ram[(mgr + 0x10) ^ 2]; if (cnt > 0x106) cnt = 0x106;
	const unsigned my = (rob - 0x1A0000) / 0x4000;
	for (int i = 0; i < cnt; i++)
	{
		UINT32 o = 0x1F4000 + (UINT32) i * 0xBC;
		if (ram[(o + 0x57) ^ 3] == my && (*(const UINT32 *) &ram[o] & 0x00020000u)) return true;
	}
	return false;
}
static bool SpikeoutA6D16Broken(const UINT8 *ram)
{
	UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	if (dw < 0x10000 || dw >= 0x700000 || *(const UINT16 *) &ram[(dw + 0x800) ^ 2] < 16) return false;
	UINT32 f = *(const UINT32 *) &ram[dw + 0x7EC + 16 * 0x18];
	return (f & 0x04000000u) && !(f & 0x00001000u);
}
// Hand-tuned per-area fixes (waypoint-measured gate positions, the area 51 jump spot, the area 75 start room).
// Off for now (11/08) to see how the floor-grid nav, step jumps and the stall kick cope on their own.
static const bool SPIKEOUT_HAND_TUNED = false;
// 11/13: only the area 75 start room part of the hand-tuned fixes is back on: leave your own start room by its door
// first, also when an enemy is targeted - unless that enemy is in the same room.
static const bool AI_A75_ROOM_EXIT = true;
// 11/13: a swing door between us and the goal within 2.5 always gets the door pass (SpikeoutSwingDoorAhead).
// Off (11/13, user): the bots only got stuck at swing doors in area 75's start rooms, which AI_A75_ROOM_EXIT covers.
static const bool AI_SWING_DOOR_PASS = false;
struct SpikeoutExitTune { UINT8 area; char kind; UINT8 id; float x, z; };
static const SpikeoutExitTune s_spikeoutExitTune[] =
{
	{ 26, 'S',  8, -18.627f, -18.891f },   // from 01's waypoints (11/07)
	{ 44, 'S', 12, -28.714f,  -3.099f },
	{ 77, 'S', 15, -37.329f,  21.600f },
	{ 78, 'S', 46,  45.911f,  25.368f },
	{ 78, 'S', 23,  85.364f,  24.870f },
};
// Bot filter (11/09): a gate found in game memory counts only if a row of the filtered exit table for this area
// is within r of it - so the memory scan no longer sends bots to shutters / doors the bots are not to open.
static bool SpikeoutNearFilteredExit(unsigned area, float x, float z, float r)
{
	for (const SpikeoutExit &e : s_spikeoutExits)
		if (e.area == area && (e.x - x) * (e.x - x) + (e.z - z) * (e.z - z) < r * r) return true;
	return false;
}
static void SpikeoutExitPos(const SpikeoutExit &e, float *x, float *z)
{
	*x = e.x; *z = e.z;
	if (!SPIKEOUT_HAND_TUNED) return;
	for (const SpikeoutExitTune &t : s_spikeoutExitTune)
		if (t.area == e.area && t.kind == e.kind && t.id == e.id) { *x = t.x; *z = t.z; return; }
}
static unsigned g_spikeoutPrevArea = 0;   // the area before this one (11/10)
// Area 15 hard-coded (11/10): once the plain door D#1 (front Mall) has been opened, D#11/#12 (back Mall) are ignored
// for the rest of the visit. Opened = gone through (SpikeoutDoorPassed) or its shine seen and then gone (hit).
static bool g_a15D1Open = false, g_a15D1Lit = false;
// 11/11: the exit the table picked is a lit one (door shine / shutter shine). An unlit pick (arflg bits only) is
// taken only once no enemy has been around for 1s, like cond 0 - a boss dying in a multi-boss room sets arflg bits
// before the gate is to be broken.
static bool g_teLit = false;
static bool SpikeoutTableExit(const UINT8 *ram, unsigned area, UINT32 arflg, unsigned node, float *gx, float *gz, bool *shutter, int *condOut, int *doorOut = NULL)
{
	if (doorOut) *doorOut = 0;
	const int N = (int) (sizeof(s_spikeoutExits) / sizeof(s_spikeoutExits[0]));
	// 11/18 (user, log 20:38): area 40 D#13/14 - arflg 0x10 (the rows' "done") comes the frame the door is BROKEN
	// (with 0x40; 0x1000 off, a one-frame 0x04000000) - not when it is gone through. The bots took it as passed, stood
	// (mode 0) and slid back down the slope; nobody went through. These two rows are never done in the area: the area
	// change ends them. Broken / not: SpikeoutA40Broken (the gate kick until then, the way through after).
	auto rowDone = [&](const SpikeoutExit &x) { if (x.area == 40 && x.kind == 'D' && (x.id == 13 || x.id == 14)) return false;
		return (x.done && (arflg & x.done)) || (x.kind == 'D' && SpikeoutDoorPassed(ram, x.id)) ||
		(x.area == 15 && x.kind == 'D' && (x.id == 11 || x.id == 12) && g_a15D1Open) ||
		(x.area == 15 && x.kind == 'D' && x.id == 1 && (arflg & 0x0800u)); };   // 11/11: D#11/#12 opened (0x0800) -> D#1 (still lit) ignored
	// The game's own exit arrow decides between exits (11/09): which of two gates is the way on depends on the route
	// taken to the area (area 74: Shutter#20 or #21), not on chance. The game marks the real one with its arrow -
	// door work 0x00800000 (cmd 10; a pulse of a frame or so) / shutter work 0x00020000 (cmd 12). Marks are kept
	// for the visit to the area; a row whose door / shutter got the arrow wins over rows that did not.
	// Shutters also get the arrow when enemies come out of them (area 79: Shutter#19 lit early, the real exit #29 only
	// at gate open), so the LATEST arrow counts: each door / shutter keeps the frame its arrow was last seen rising,
	// and only the rows marked within 30 frames of the newest mark among the open rows are kept.
	// A shutter that is turned off again (its flags back to 0 - area 74 Shutter#21, area 79 Shutter#19, a frame to
	// ~100 frames after their arrow) is not the way on: only shutters still live (0x00060000 arrow / attackable) count.
	static unsigned mkArea = ~0u; static UINT32 dMk[130], sMk[100], sCur[100], dCur[130]; static bool dOn[130], sOn[100]; static bool anyMk = false;
	if (area != mkArea) { mkArea = area; memset(dMk, 0, sizeof(dMk)); memset(sMk, 0, sizeof(sMk)); memset(dOn, 0, sizeof(dOn)); memset(sOn, 0, sizeof(sOn)); memset(sCur, 0, sizeof(sCur)); memset(dCur, 0, sizeof(dCur)); anyMk = false; g_a15D1Open = g_a15D1Lit = false; }
	{
		UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
		if (dw >= 0x10000 && dw < 0x700000)
		{
			unsigned cnt = *(const UINT16 *) &ram[(dw + 0x800) ^ 2]; if (cnt > 128) cnt = 0;
			for (unsigned i = 1; i <= cnt; i++)
			{
				dCur[i] = *(const UINT32 *) &ram[dw + 0x7EC + i * 0x18];
				bool on = (dCur[i] & 0x00800000) != 0;
				if (on && !dOn[i]) { dMk[i] = g_ppcTraceFrame ? g_ppcTraceFrame : 1; anyMk = true; }
				dOn[i] = on;
			}
		}
		UINT32 sw = *(const UINT32 *) &ram[0x104514] & 0x7FFFFF;
		if (sw >= 0x10000 && sw < 0x700000)
		{
			unsigned cnt = ram[(sw + 0x10) ^ 3]; if (cnt > 96) cnt = 0;
			for (unsigned i = 0; i < cnt; i++)
			{
				sCur[i] = *(const UINT32 *) &ram[sw + 0x18 + i * 0x1C];
				bool on = (sCur[i] & 0x00020000) != 0;
				if (on && !sOn[i]) { sMk[i] = g_ppcTraceFrame ? g_ppcTraceFrame : 1; anyMk = true; }
				sOn[i] = on;
			}
		}
	}
	if (area == 15 && !g_a15D1Open)
	{
		if (dCur[1] & 0x01000000u) g_a15D1Lit = true;
		if (SpikeoutDoorPassed(ram, 1) || (g_a15D1Lit && !(dCur[1] & 0x01000000u)))
		{
			g_a15D1Open = true;
			SpikeoutGateNote(g_ppcTraceFrame, "[GATE] node %u: area 15 D#1 opened -> D#11/#12 ignored (hard-coded)\n", node);
		}
	}
	auto mkF = [&](const SpikeoutExit &x) -> UINT32
	{
		if (x.kind == 'D') return x.id < 130 ? dMk[x.id] : 0;
		return (x.id < 100 && (sCur[x.id] & 0x00060000)) ? sMk[x.id] : 0;   // shutter: only while still live
	};
	UINT32 newest = 0;
	if (anyMk)
		for (int i = 0; i < N; i++)
		{
			const SpikeoutExit &e = s_spikeoutExits[i];
			if (e.area == area && (arflg & e.cond) == e.cond && !rowDone(e) && mkF(e) > newest) newest = mkF(e);
		}
	bool useMk = newest != 0;
	auto marked = [&](const SpikeoutExit &x) { UINT32 f = mkF(x); return f && f + 30 >= newest; };
	// The lit exit (11/10, from the ROM's debug names for the door status word, bit 0 = MSB): a door to open now
	// shines - door_shine 0x01000000, set when its flags come up, gone the moment it is hit (seen in areas 75, 86,
	// 4, 6, 1, 2, 5; area 6 lights all four of D#5/6/11/12 = the free choice); a shutter gate that is the way on gets
	// 0x02000000 when the gate comes up (area 74 from 91: only Shutter#20; area 75: Shutter#0/1), 0x00040000 once
	// broken. Every area but a stage's last has one. When any exit-table row of this area is lit, only the lit rows
	// count, whatever their flag condition (this is what picks area 74's gate by the way in); else the table as before.
	auto lit = [&](const SpikeoutExit &x) -> bool
	{
		if (x.kind == 'D') return x.id < 130 && (dCur[x.id] & 0x01000000u);
		return x.id < 100 && (sCur[x.id] & 0x02000000u) && !(sCur[x.id] & 0x00040000u);
	};
	bool anyLit = false;
	g_teLit = false;
	for (int i = 0; i < N; i++)
		if (s_spikeoutExits[i].area == area && lit(s_spikeoutExits[i]) && !rowDone(s_spikeoutExits[i])) anyLit = true;
	int cond = -1;
	for (int i = N - 1; i >= 0 && cond < 0; i--)
	{
		const SpikeoutExit &e = s_spikeoutExits[i];
		if (e.area != area) continue;
		if (anyLit) { if (lit(e) && !rowDone(e)) cond = e.cond; continue; }
		if ((arflg & e.cond) != e.cond) continue;
		if (useMk && !marked(e)) continue;
		bool doneGrp = false;
		for (int j = 0; j < N; j++)
			if (s_spikeoutExits[j].area == area && s_spikeoutExits[j].cond == e.cond && rowDone(s_spikeoutExits[j])) doneGrp = true;
		if (!doneGrp) cond = e.cond;
	}
	if (cond < 0) return false;
	struct { float sx, sz; int n; bool sh; int door; int sid; } cl[8]; int ncl = 0;
	for (int i = 0; i < N; i++)
	{
		const SpikeoutExit &e = s_spikeoutExits[i];
		if (e.area != area || rowDone(e)) continue;
		if (anyLit) { if (!lit(e)) continue; g_teLit = true; }
		else
		{
			if ((int) e.cond != cond) continue;
			if (useMk && !marked(e)) continue;
		}
		float exx, ezz; SpikeoutExitPos(e, &exx, &ezz);
		int c = 0;
		for (; c < ncl; c++) { float dx = cl[c].sx / cl[c].n - exx, dz = cl[c].sz / cl[c].n - ezz; if (dx * dx + dz * dz < 64.0f) break; }
		if (c == ncl) { if (ncl == 8) continue; cl[ncl].sx = 0; cl[ncl].sz = 0; cl[ncl].n = 0; cl[ncl].sh = false; cl[ncl].door = 0; cl[ncl].sid = -1; ncl++; }
		cl[c].sx += exx; cl[c].sz += ezz; cl[c].n++; if (e.kind == 'S') { cl[c].sh = true; if (cl[c].sid < 0) cl[c].sid = e.id; } else if (!cl[c].door) cl[c].door = e.id;
	}
	if (!ncl) return false;
	int pick = 0;   // 11/11: same on every cabinet (was (area + node) % ncl)
	// AIRoute (11/10): Diesel Town's branches by door. Area 6: D#11/12 -> 1 (on to the front Shipyard) or D#5/6 -> 3;
	// area 12: D#43 -> 9 (back Shipyard) or D#7/8 -> 14; area 15: D#1 (front Mall) or D#11/12 (back Mall).
	int forced = -1;
	if (g_spikeoutAIRoute >= 0 && ncl >= 2)
	{
		int want = -1;
		if (area == 6) want = g_spikeoutAIRoute == 2 ? 11 : 5;
		else if (area == 12) want = g_spikeoutAIRoute == 3 ? 43 : 7;
		else if (area == 15) want = g_spikeoutAIRoute == 0 ? 1 : 11;
		for (int c = 0; c < ncl && want >= 0; c++)
			if (cl[c].door == want || cl[c].door == want + 1) { forced = c; break; }
		if (forced >= 0) pick = forced;
	}
	// AIRoute2: the Mall map of area 39 (also used under other area numbers): the gate at (-19,-18) (S#8, on to 19)
	// = 0 or the A+B gate wall at (-29.75,-3.6) (S#12, on to 44) = 1. Matched by position, any area, when both are open.
	if (g_spikeoutAIRoute2 >= 0 && ncl >= 2)
	{
		int c0 = -1, c1 = -1;
		for (int c = 0; c < ncl; c++)
		{
			float cx = cl[c].sx / cl[c].n, cz = cl[c].sz / cl[c].n;
			if ((cx + 19.0f) * (cx + 19.0f) + (cz + 18.0f) * (cz + 18.0f) < 9.0f) c0 = c;
			if ((cx + 29.75f) * (cx + 29.75f) + (cz + 3.6f) * (cz + 3.6f) < 9.0f) c1 = c;
		}
		if (c0 >= 0 && c1 >= 0) { forced = pick = g_spikeoutAIRoute2 == 1 ? c1 : c0; }
		// Area 44 (same map): the A+B gate wall S#12 = 1, or the heavy door D#5 at (-5,-9.5) (hidden route) = 0.
		else if (c1 >= 0)
		{
			int c5 = -1;
			for (int c = 0; c < ncl; c++)
			{
				float cx = cl[c].sx / cl[c].n, cz = cl[c].sz / cl[c].n;
				if ((cx + 5.0f) * (cx + 5.0f) + (cz + 9.5f) * (cz + 9.5f) < 9.0f) c5 = c;
			}
			if (c5 >= 0) { forced = pick = g_spikeoutAIRoute2 == 1 ? c1 : c5; }
		}
	}
	if (g_spikeoutAIRoute3 >= 0 && ncl >= 2 && area == 30)   // AIRoute3 (11/11): area 30 Door#1 (0) or Door#42 (1)
	{
		int want = g_spikeoutAIRoute3 == 1 ? 42 : 1;
		for (int c = 0; c < ncl; c++)
			if (cl[c].door == want) { forced = pick = c; break; }
	}
	// 11/11: no more ../exitpick.txt (02 wrote its pick, the others read it). Every branch is set by AIRoute/2/3 in
	// each cabinet's own ini; an unset one takes the first exit in table order, the same on every cabinet.
	if (ncl >= 2 && forced < 0) pick = 0;
	*gx = cl[pick].sx / cl[pick].n; *gz = cl[pick].sz / cl[pick].n; *shutter = cl[pick].sh; *condOut = cond;
	if (doorOut && !cl[pick].sh) *doorOut = cl[pick].door;
	return true;
}

// Exit gate read from game memory (RE notes, 2026-11-07):
//  Shutters (breakable gates): work = *(0x104514); count u8 at +0x10; ROM defs at *(+0x14), 0x34 bytes each;
//    runtime entries at +0x18, 0x1C bytes each:
//    +0x00 flags (0x00020000 = current NEXT/EXIT shutter, set by area script cmd 12), +0x0C/+0x10/+0x14 x/y/z.
//    If x/z are 0 (e.g. Stage 5 S#41, Stage 6 S#29/#47), fallback to the midpoint of its wall segment at
//    *(*(0x106168)+0x10) + wall_id*4 (wall_id = ROM def +0x2B).
//  Doors: work = *(0x10411C); count u16 at +0x800; Door#i (1-based) at +0x7EC + i*0x18:
//    +0x00 flags (0x00800000 = current NEXT/EXIT door, set by area script cmd 10), +0x04 ROM def (0x34 bytes):
//    +0x06 base angle ay (s16), +0x08/+0x0C/+0x10 hinge x/y/z, +0x14 width, +0x2D dtype.
//    For swing doors (dtype 0,1,2,5), the doorway center is offset from the hinge by -0.5*width*(sin(ay),cos(ay)),
//    or taken straight from its live wall segment endpoints (+0x0C/+0x14 and +0x18/+0x20).
// Returns the doorway/shutter center (*gx,*gz) and the push/through target (*wx,*wz).
static const UINT8 *g_spikeoutCrom = NULL;   // set by CModel3 before SpikeoutAIInputBits
static const UINT8 *g_spikeoutCromBank = NULL;   // 0xFF000000-0xFF7FFFFF window (map data, door defs may live here)
static const UINT8 *g_spikeoutRam = NULL;
static float g_aiLogTx = 0, g_aiLogTz = 0;   // for ai.txt: where the bot steers this frame
static UINT32 g_aiLogNavKey = 0;            // for ai.txt: section key (area << 8 | camar)
static int g_aiLogMemGate = 0;               // for ai.txt: 0 none, 1 shutter, 2 door, 3 table fallback
static float g_aiLogMgX = 0.0f, g_aiLogMgZ = 0.0f;
// Pointer into the PowerPC map -> host bytes (32-bit word native layout), or NULL.
static const UINT8 *SpikeoutMapPtr(UINT32 ptr, UINT32 len)
{
	if (ptr & 3) return NULL;
	if (ptr >= 0xFF800000u) { UINT32 o = ptr - 0xFF800000u; return (g_spikeoutCrom && o + len <= 0x800000u) ? g_spikeoutCrom + o : NULL; }
	if (ptr >= 0xFF000000u) { UINT32 o = ptr & 0x7FFFFF; return (g_spikeoutCromBank && o + len <= 0x800000u) ? g_spikeoutCromBank + o : NULL; }
	if (ptr < 0x800000u) return (g_spikeoutRam && ptr + len <= 0x800000u) ? g_spikeoutRam + ptr : NULL;
	return NULL;
}
// Read a wall segment's midpoint from the live wall table *(*(0x106168)+0x10) + wall_id*4.
// *(0x106168) = 0x480000 (header copied from 0xA0AD4 + stage*0x20 by 0x050154). +0x08 = full wall list (used by the
// player collision 0x050CBC); +0x10 = door/shutter wall list indexed by the ROM def's wall_id (door code 0x03E08C,
// shutters 0x070A48). Both lists end in 0xFFFFFFFF; +0x10 entries are a subset of +0x08.
static bool SpikeoutWallCenter(const UINT8 *ram, unsigned wallId, float *cx, float *cz)
{
	if (wallId >= 0xFE) return false;
	UINT32 wh = *(const UINT32 *) &ram[0x106168] & 0x7FFFFF;
	if (wh < 0x10000 || wh + 0x18 > 0x800000) return false;
	UINT32 wt = *(const UINT32 *) &ram[wh + 0x10] & 0x7FFFFF;
	if (wt < 0x10000 || wt + (wallId + 1) * 4 > 0x800000) return false;
	UINT32 wp = *(const UINT32 *) &ram[wt + wallId * 4] & 0x7FFFFF;
	if (wp < 0x10000 || wp + 0x28 > 0x800000) return false;
	float x0 = *(const float *) &ram[wp + 0x0C], z0 = *(const float *) &ram[wp + 0x14];
	float x1 = *(const float *) &ram[wp + 0x18], z1 = *(const float *) &ram[wp + 0x20];
	if (!(x0 == x0) || !(z0 == z0) || !(x1 == x1) || !(z1 == z1)) return false;
	if (fabsf(x0) >= 1000.0f || fabsf(z0) >= 1000.0f || (x0 == 0.0f && z0 == 0.0f && x1 == 0.0f && z1 == 0.0f)) return false;
	*cx = 0.5f * (x0 + x1); *cz = 0.5f * (z0 + z1);
	return true;
}
// Compute a door's doorway center (cx,cz) and leaf vector (lx,lz) from its ROM definition.
static bool SpikeoutDoorGeom(const UINT8 *ram, UINT32 dp, float *cx, float *cz, float *hx, float *hz, float *lx, float *lz)
{
	const UINT8 *d = SpikeoutMapPtr(dp, 0x34);
	if (!d) return false;
	float x = *(const float *) &d[0x08], z = *(const float *) &d[0x10], w = *(const float *) &d[0x14];
	if (!(x == x) || !(z == z) || !(w == w) || fabsf(x) >= 1000.0f || fabsf(z) >= 1000.0f) return false;
	short ay = (short) *(const UINT16 *) &d[0x06 ^ 2];
	unsigned dtype = d[0x2D ^ 3], wallId = d[0x2C ^ 3];
	float ang = (float) ay * (3.14159265f / 32768.0f);
	float s = sinf(ang), c = cosf(ang);
	*hx = x; *hz = z; *lx = -s; *lz = -c;
	if (dtype <= 2 || dtype == 5) { *cx = x - 0.5f * w * s; *cz = z - 0.5f * w * c; }
	else { *cx = x; *cz = z; }
	if (*cx == 0.0f && *cz == 0.0f && SpikeoutWallCenter(ram, wallId, cx, cz)) { *hx = *cx; *hz = *cz; }
	return (*cx != 0.0f || *cz != 0.0f);
}
// Unit normal (nx,nz) of table door #id, from its ROM definition (perpendicular to the leaf). False if unreadable.
static bool SpikeoutDoorNormal(const UINT8 *ram, unsigned id, float *nx, float *nz)
{
	UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	if (dw < 0x10000 || dw >= 0x700000 || id == 0 || id > 128) return false;
	if (id > *(const UINT16 *) &ram[(dw + 0x800) ^ 2]) return false;
	float cx, cz, hx, hz, lx, lz;
	if (!SpikeoutDoorGeom(ram, *(const UINT32 *) &ram[dw + 0x7EC + id * 0x18 + 4], &cx, &cz, &hx, &hz, &lx, &lz)) return false;
	float l = sqrtf(lx * lx + lz * lz);
	if (!(l > 0.01f)) return false;
	*nx = -lz / l; *nz = lx / l;
	return true;
}
// Width of table door #id (ROM def +0x14), 0 if unreadable.
static float SpikeoutDoorWidth(const UINT8 *ram, unsigned id)
{
	UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	if (dw < 0x10000 || dw >= 0x700000 || id == 0 || id > 128) return 0.0f;
	if (id > *(const UINT16 *) &ram[(dw + 0x800) ^ 2]) return 0.0f;
	const UINT8 *d = SpikeoutMapPtr(*(const UINT32 *) &ram[dw + 0x7EC + id * 0x18 + 4], 0x34);
	if (!d) return 0.0f;
	float w = fabsf(*(const float *) &d[0x14]);
	return (w == w && w < 20.0f) ? w : 0.0f;
}
// 12/22 (owner: "there is a sliding door, but the bot does not see it can go through"): a closed door that opens by itself or by
// walking into it, as the game's door routine (0x3DE9C) has it: there (0x00400000), a swing door (dtype 0-2) or a sliding one
// (5, opens when someone is near), and not still (0x1800 - unless 0xC000: the first push frees it). 0x40000000 is NOT needed: the
// game clears it when the script frees a door (area 75's first room: 60401008 -> 20410008).
static bool SpkDoorWalk(const UINT8 *ram, unsigned id)
{
	const UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	if (dw < 0x10000 || dw >= 0x700000 || id == 0 || id > 128 || id > *(const UINT16 *) &ram[(dw + 0x800) ^ 2]) return false;
	const UINT32 f = *(const UINT32 *) &ram[dw + 0x7EC + id * 0x18];
	if (!(f & 0x00400000u) || ((f & 0x1800u) && !(f & 0xC000u))) return false;
	const UINT8 *d = SpikeoutMapPtr(*(const UINT32 *) &ram[dw + 0x7EC + id * 0x18 + 4], 0x34);
	if (!d) return false;
	const unsigned t = d[0x2D ^ 3];
	return t <= 2 || t == 5;
}
// 12/29 (owner: "outside area 75 the walls that can be passed are passed by the enemies only, not by the players"): a wall that does
// not stop our own Rob, as the player collision (0x50E44) has it: 0x80000000 off, 0x00800000 no player is stopped, the low byte =
// 0x80 >> n lets the character n through (n = the table 0x106E20 by Rob +0x72; the doors of area 75's start rooms). 0x01000000 is
// tested for enemies only (Rob +0 bit 0x2) - it counted as open for us before; still so in area 75.
static inline bool SpkWallOpen(const UINT8 *ram, UINT32 f)
{
	if (f & (0x80000000u | 0x00800000u)) return true;
	if ((f & 0x01000000u) && ram[0x10402D ^ 3] == 75) return true;
	if (!(f & 0xFFu)) return false;
	const unsigned node = ram[0x10065B ^ 3];
	if (node < 1 || node > 8) return false;
	const unsigned p = ram[(0x1A0000 + (node - 1) * 0x4000 + 0x72) ^ 3], n = p < 8 ? ram[(0x106E20 + p) ^ 3] : 8u;
	return n < 8 && (f & (0x80u >> n));
}
// The same for a wall of the live wall list: is it the leaf of such a door?
static bool SpkWallIsDoorWalk(const UINT8 *ram, UINT32 wflg)
{
	if (!(wflg & 0x00010000u)) return false;
	const UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	if (dw < 0x10000 || dw + 0x6000 > 0x800000) return false;
	const UINT8 tag = ram[(dw + 0x5F00 + ((wflg >> 8) & 0xFF)) ^ 3];
	return tag != 0 && !(tag & 0x80) && SpkDoorWalk(ram, tag);
}
static bool SpikeoutMemGate(const UINT8 *ram, unsigned node, unsigned area, bool flagUp, float px, float pz, float *gx, float *gz, float *wx, float *wz, int *kind)
{
	float sx = 0.0f, sz = 0.0f; int n = 0; *kind = 0;
	UINT32 sw = *(const UINT32 *) &ram[0x104514] & 0x7FFFFF;
	if (sw >= 0x10000 && sw < 0x700000)
	{
		unsigned cnt = ram[(sw + 0x10) ^ 3];
		UINT32 sdefBase = *(const UINT32 *) &ram[sw + 0x14];
		if (cnt > 96) cnt = 0;
		for (unsigned i = 0; i < cnt; i++)
		{
			UINT32 e = sw + 0x18 + i * 0x1C;
			UINT32 flg = *(const UINT32 *) &ram[e];
			if (SpikeoutJunkShutter(ram[0x10402C ^ 3], i)) continue;
			if ((flg & 0x00020000) && !(flg & 0x08000000))   // arrow lit (cmd 12) and not yet broken
			{
				float x = *(const float *) &ram[e + 0x0C], z = *(const float *) &ram[e + 0x14];
				if (x == 0.0f && z == 0.0f)
				{
					const UINT8 *sd = SpikeoutMapPtr(sdefBase + i * 0x34, 0x34);
					if (sd) SpikeoutWallCenter(ram, sd[0x2B ^ 3], &x, &z);
				}
				if (x == x && z == z && fabsf(x) < 1000.0f && fabsf(z) < 1000.0f && (x != 0.0f || z != 0.0f)) { sx += x; sz += z; n++; }
			}
		}
		if (n) { *gx = sx / n; *gz = sz / n; *wx = *gx; *wz = *gz; *kind = 1; return true; }
	}
	// Scan doors for arrow lit (0x00800000, cmd 10). Double doors light two entries next to each other (<= 8 units):
	// average their centers into the middle of the double doorway. Branching areas light doors at separate exits:
	// group lit doors into clusters within 8 units and pick one cluster per (node, area).
	UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	if (dw >= 0x10000 && dw < 0x700000)
	{
		unsigned cnt = *(const UINT16 *) &ram[(dw + 0x800) ^ 2];
		if (cnt > 128) cnt = 0;
		struct { float sx, sz, hsx, hsz, lx, lz; int n; } cl[8]; int ncl = 0;
		for (unsigned i = 1; i <= cnt; i++)
		{
			UINT32 e = dw + 0x7EC + i * 0x18;
			UINT32 flg = *(const UINT32 *) &ram[e];
			if (!(flg & 0x40000000) || !(flg & 0x00800000)) continue;   // placed (cmd 7) and arrow lit (cmd 10)
			float cx, cz, hx, hz, lx, lz;
			if (!SpikeoutDoorGeom(ram, *(const UINT32 *) &ram[e + 4], &cx, &cz, &hx, &hz, &lx, &lz)) continue;
			int foundCl = -1;
			for (int c = 0; c < ncl; c++)
			{
				float dx = cl[c].sx / cl[c].n - cx, dz = cl[c].sz / cl[c].n - cz;
				if (dx * dx + dz * dz < 64.0f) { foundCl = c; break; }
			}
			if (foundCl >= 0) { cl[foundCl].sx += cx; cl[foundCl].sz += cz; cl[foundCl].hsx += hx; cl[foundCl].hsz += hz; cl[foundCl].n++; }
			else if (ncl < 8) { cl[ncl].sx = cx; cl[ncl].sz = cz; cl[ncl].hsx = hx; cl[ncl].hsz = hz; cl[ncl].lx = lx; cl[ncl].lz = lz; cl[ncl].n = 1; ncl++; }
		}
		if (ncl > 0)
		{
			int pick = 0;   // 11/11: same door on every cabinet (was (area + node) % ncl)
			float cx = cl[pick].sx / cl[pick].n, cz = cl[pick].sz / cl[pick].n;
			// Normal to the closed door leaf is (-lz, lx); aim 2.5 units past the doorway on the far side from the bot
			float nx = -cl[pick].lz, nz = cl[pick].lx;
			if ((cx - px) * nx + (cz - pz) * nz < 0.0f) { nx = -nx; nz = -nz; }
			*gx = cx; *gz = cz;
			*wx = cx + nx * 2.5f; *wz = cz + nz * 2.5f;
			*kind = 2;
			return true;
		}
	}
	// Fallback 1: any active player-openable door in the area (e.g. a sub-gate door like Area 75 Door#1 or start-room doors not yet opened)
	// Only once the area is cleared (gate flag up): between waves this would send bots to unrelated doors.
	if (dw >= 0x10000 && dw < 0x700000 && flagUp)
	{
		unsigned cnt = *(const UINT16 *) &ram[(dw + 0x800) ^ 2];
		if (cnt > 128) cnt = 0;
		float bestD = 1e30f; float bcx = 0, bcz = 0, bwx = 0, bwz = 0; bool foundDoor = false;
		for (unsigned i = 1; i <= cnt; i++)
		{
			UINT32 e = dw + 0x7EC + i * 0x18;
			UINT32 flg = *(const UINT32 *) &ram[e];
			if (!(flg & 0x40000000) || !(flg & 0x00100000)) continue;    // placed and player-openable
			if (flg & (0x04000000 | 0x00000400)) continue;               // already opened by player or held open
			float cx, cz, hx, hz, lx, lz;
			if (!SpikeoutDoorGeom(ram, *(const UINT32 *) &ram[e + 4], &cx, &cz, &hx, &hz, &lx, &lz)) continue;
			float d = (cx - px) * (cx - px) + (cz - pz) * (cz - pz);
			if (d < bestD)
			{
				float nx = -lz, nz = lx;
				if ((cx - px) * nx + (cz - pz) * nz < 0.0f) { nx = -nx; nz = -nz; }
				bestD = d; bcx = cx; bcz = cz; bwx = cx + nx * 2.5f; bwz = cz + nz * 2.5f; foundDoor = true;
			}
		}
		if (foundDoor) { *gx = bcx; *gz = bcz; *wx = bwx; *wz = bwz; *kind = 4; return true; }
	}
	// Fallback 2: if gateFlag is up (or in Area 75 after the hall gate), scan for any active attackable shutter not yet broken
	if (sw >= 0x10000 && sw < 0x700000 && flagUp)
	{
		unsigned cnt = ram[(sw + 0x10) ^ 3];
		UINT32 sdefBase = *(const UINT32 *) &ram[sw + 0x14];
		if (cnt > 96) cnt = 0;
		for (unsigned i = 0; i < cnt; i++)
		{
			UINT32 e = sw + 0x18 + i * 0x1C;
			UINT32 flg = *(const UINT32 *) &ram[e];
			if (SpikeoutJunkShutter(ram[0x10402C ^ 3], i)) continue;
			if ((flg & 0x40000000) && (flg & 0x00040000) && !(flg & 0x08000000))   // placed, attackable, not broken
			{
				float x = *(const float *) &ram[e + 0x0C], z = *(const float *) &ram[e + 0x14];
				if (x == 0.0f && z == 0.0f)
				{
					const UINT8 *sd = SpikeoutMapPtr(sdefBase + i * 0x34, 0x34);
					if (sd) SpikeoutWallCenter(ram, sd[0x2B ^ 3], &x, &z);
				}
				if (x == x && z == z && fabsf(x) < 1000.0f && fabsf(z) < 1000.0f && (x != 0.0f || z != 0.0f)) { sx += x; sz += z; n++; }
			}
		}
		if (n) { *gx = sx / n; *gz = sz / n; *wx = *gx; *wz = *gz; *kind = 3; return true; }
	}
	if (flagUp && area == 75)
	{
		*gx = 0.5f * (19.64f + 15.66f); *gz = 0.5f * (37.24f + 32.50f);
		*wx = *gx; *wz = *gz; *kind = 3;
		return true;
	}
	return false;
}
// Check if any active wall segment blocks the straight line from (px,py,pz) to (tx,tz), or is right in front of the bot
// within 1.5 units. Ignore wall segments that belong to the target door/shutter (or any lit exit door/shutter) so the bot
// doesn't avoid the gate itself! If a wall blocks the path, sets (*ax,*az) to slide along the wall toward the endpoint closer
// to (tx,tz) (standing 0.8 units clear of the wall on the bot's side), or round the corner once past the endpoint.
// Wall-slide commitment (11/08): the end picked for a wall is kept while we follow that wall, instead of being
// re-picked every frame (the "nearer end" flips as we move along it, and the bot dashed back and forth).
static int g_awCommitWp = 0, g_awCommitEnd = -1, g_awLastWp = 0, g_awLastEnd = -1;
static UINT32 g_awLastFlg = 0; static float g_awLastLen = 0.0f; static bool g_awLastPush = false;   // steer.txt + door push
static UINT32 g_awPushFrame = ~0u;   // frame in which we push into a door wall: Shift held (11/08)
static float g_awPushCx = 0, g_awPushCz = 0, g_awPushNx = 0, g_awPushNz = 0;   // that wall's middle / normal toward its far side
// Door pass (11/08): Shift held = the camera stays put (and no dash). Near a door the camera swung and the lever
// went the wrong way; with Shift held the lever keeps meaning the same, so the bot walks the door's normal straight
// through. Requested by: an exit door within 4, the "door in the way" push (wn 7), a door wall in the way (wn 8).
static UINT32 g_dpReqF = ~0u; static float g_dpReqCx, g_dpReqCz, g_dpReqNx, g_dpReqNz;
static float g_teDoorCx = 1e9f, g_teDoorCz = 1e9f;   // centre of the exit door being gone through (for the stall kick)
static unsigned g_passNextArea = ~0u; static float g_passNextX = 0, g_passNextZ = 0; static bool g_passNextOn = false;   // after a hard-coded pass spot
static void SpikeoutDoorPassReq(float cx, float cz, float nx, float nz)
{
	g_dpReqF = g_ppcTraceFrame; g_dpReqCx = cx; g_dpReqCz = cz; g_dpReqNx = nx; g_dpReqNz = nz;
}
static bool SpikeoutAvoidWallOne(const UINT8 *ram, float px, float py, float pz, float tx, float tz, int skipWp, float *ax, float *az, int *hitWp)
{
	UINT32 wh = *(const UINT32 *) &ram[0x106168] & 0x7FFFFF;
	if (wh < 0x10000 || wh + 0x18 > 0x800000) return false;
	UINT32 wt = *(const UINT32 *) &ram[wh + 0x08] & 0x7FFFFF;
	if (wt < 0x10000 || wt >= 0x800000) return false;
	UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	UINT32 sw = *(const UINT32 *) &ram[0x104514] & 0x7FFFFF;
	float mvx = tx - px, mvz = tz - pz, mv2 = mvx * mvx + mvz * mvz;
	if (mv2 < 0.09f) return false;
	float mvl = sqrtf(mv2), dirx = mvx / mvl, dirz = mvz / mvl;
	float bestScore = 1e30f; int bestWp = 0; float bestSide = 1.0f;
	for (unsigned wid = 0; wid < 2048 && wt + (wid + 1) * 4 <= 0x800000; wid++)
	{
		UINT32 wp = *(const UINT32 *) &ram[wt + wid * 4];
		if (wp == 0xFFFFFFFFu) break;
		wp &= 0x7FFFFF;
		if (wp < 0x10000 || wp + 0x2C > 0x800000) break;
		if ((int) wp == skipWp) continue;
		UINT32 wflg = *(const UINT32 *) &ram[wp + 0x00];
		if (SpkWallOpen(ram, wflg)) continue;
		// Skip if this wall belongs to a lit gate door or shutter. Door/shutter walls (flag 0x00010000) carry their
		// index in the gate wall list *(wh+0x10) in flag bits 8-15; the tag table dw+0x5F00 is indexed by that
		// (0x05103C), NOT by the position in this full list (wh+0x08).
		if ((wflg & 0x00010000u) && dw >= 0x10000 && dw + 0x6000 <= 0x800000)
		{
			UINT8 tag = ram[(dw + 0x5F00 + ((wflg >> 8) & 0xFF)) ^ 3];
			if (tag != 0)
			{
				if (tag & 0x80)
				{
					unsigned si = tag & 0x7F;
					if (sw >= 0x10000 && sw < 0x700000 && si < 96)
					{
						UINT32 sflg = *(const UINT32 *) &ram[sw + 0x18 + si * 0x1C];
						if (sflg & (0x00020000 | 0x00040000)) continue;  // lit exit or attackable shutter: walk right up to it
					}
				}
				else if (tag <= 128)
				{
					UINT32 dflg = *(const UINT32 *) &ram[dw + 0x7EC + (unsigned) tag * 0x18];
					if ((dflg & (0x00800000 | 0x00100000)) || SpkDoorWalk(ram, tag)) continue;     // lit exit door or player-openable door: don't avoid
				}
			}
		}
		float x0 = *(const float *) &ram[wp + 0x0C], y0 = *(const float *) &ram[wp + 0x10], z0 = *(const float *) &ram[wp + 0x14];
		float x1 = *(const float *) &ram[wp + 0x18], y1 = *(const float *) &ram[wp + 0x1C], z1 = *(const float *) &ram[wp + 0x20];
		float dh0 = *(const float *) &ram[wp + 0x24], dh1 = *(const float *) &ram[wp + 0x28];
		if (!(x0 == x0) || !(z0 == z0) || !(x1 == x1) || !(z1 == z1)) continue;
		// Height check: skip walls that are on another floor (entirely below our feet + step or above our head)
		float wyMin = (y0 < y1 ? y0 : y1), wyMax = (y0 + dh0 > y1 + dh1 ? y0 + dh0 : y1 + dh1);
		// py is the Rob's y = feet + 1.15 (FN_BODY): the body is feet+0.6 (a walkable step's top) .. feet+1.8 (11/11:
		// was py+0.25..py+1.8 = feet+1.4..feet+2.95, which missed railings and took beams over the head for walls)
		if (wyMax < py - 1.15f + 0.6f || wyMin > py - 1.15f + 1.8f) continue;
		float wx = x1 - x0, wz = z1 - z0, wl2 = wx * wx + wz * wz;
		if (wl2 < 0.04f || wl2 > 1e6f) continue;
		float wl = sqrtf(wl2), ux = wx / wl, uz = wz / wl;              // unit vector along wall (P0 -> P1)
		float nx = -uz, nz = ux;                                        // unit normal to wall
		// Signed distance from bot (px,pz) to wall line, and projection u along wall [0..wl]
		float rx = px - x0, rz = pz - z0;
		float sBot = rx * nx + rz * nz;
		float uBot = rx * ux + rz * uz;
		float side = sBot >= 0.0f ? 1.0f : -1.0f;
		// If target (tx,tz) is within 0.8 units of this wall segment and we are within 2.5 units of target, don't avoid (it's our gate target)
		float rtx = tx - x0, rtz = tz - z0, sTgt = rtx * nx + rtz * nz, uTgt = rtx * ux + rtz * uz;
		if (mvl < 3.0f && uTgt >= -0.5f && uTgt <= wl + 0.5f && fabsf(sTgt) < 0.8f) continue;
		// Case A: Ray from (px,pz) to (tx,tz) crosses the wall segment within lookahead (up to min(mvl, 15.0f))
		float denom = dirx * nx + dirz * nz;
		bool hit = false; float score = 1e30f;
		if (denom * side < -0.05f && fabsf(sBot) >= 0.0f)               // moving toward the wall plane
		{
			float tHit = -sBot / denom;                                 // distance along movement ray to wall line
			if (tHit >= 0.0f && tHit <= (mvl < 15.0f ? mvl : 15.0f))
			{
				float uHit = uBot + tHit * (dirx * ux + dirz * uz);
				if (uHit >= -0.45f && uHit <= wl + 0.45f) { hit = true; score = tHit; }
			}
		}
		// Case B: Already brushing against the wall (|sBot| < 0.90, uBot in [-0.3, wl+0.3]) and trying to push into it
		if (!hit && fabsf(sBot) < 0.90f && uBot >= -0.3f && uBot <= wl + 0.3f && denom * side < 0.1f)
		{
			hit = true; score = fabsf(sBot);
		}
		if (hit && score < bestScore)
		{
			bestScore = score; bestWp = (int) wp; bestSide = side;
		}
	}
	if (!bestWp) return false;
	float x0 = *(const float *) &ram[bestWp + 0x0C], z0 = *(const float *) &ram[bestWp + 0x14];
	float x1 = *(const float *) &ram[bestWp + 0x18], z1 = *(const float *) &ram[bestWp + 0x20];
	float wx = x1 - x0, wz = z1 - z0, wl = sqrtf(wx * wx + wz * wz);
	float ux = wx / wl, uz = wz / wl, nx = -uz * bestSide, nz = ux * bestSide;   // nx,nz points toward the bot's side of the wall
	// Pick the endpoint (P0 or P1) that leads closer to (tx,tz)
	float e0x = x0 - ux * 1.0f + nx * 1.0f, e0z = z0 - uz * 1.0f + nz * 1.0f;
	float e1x = x1 + ux * 1.0f + nx * 1.0f, e1z = z1 + uz * 1.0f + nz * 1.0f;
	float d0 = sqrtf((tx - e0x) * (tx - e0x) + (tz - e0z) * (tz - e0z)) + sqrtf((e0x - px) * (e0x - px) + (e0z - pz) * (e0z - pz));
	float d1 = sqrtf((tx - e1x) * (tx - e1x) + (tz - e1z) * (tz - e1z)) + sqrtf((e1x - px) * (e1x - px) + (e1z - pz) * (e1z - pz));
	int end = d0 <= d1 ? 0 : 1;
	if (skipWp == 0)
	{
		g_awLastFlg = *(const UINT32 *) &ram[bestWp]; g_awLastLen = wl; g_awLastPush = false;
		// A door / shutter wall (flag 0x00010000, short) in the way: walk into its middle and through it instead of
		// sliding to one of its ends - 05 ran end to end in front of its start-room door for 15s while 04, which just
		// stood pushing at its door, got through (11/08).
		// Only B / A+B gate walls (0x40000): an A-only gate wall (0x20000) is where enemies come in - a plain wall (11/09).
		if ((g_awLastFlg & 0x00010000u) && (g_awLastFlg & 0x00040000u) && wl < 4.0f)
		{
			*ax = 0.5f * (x0 + x1) - nx * 1.5f; *az = 0.5f * (z0 + z1) - nz * 1.5f;   // nx,nz point to our side
			g_awPushCx = 0.5f * (x0 + x1); g_awPushCz = 0.5f * (z0 + z1); g_awPushNx = -nx; g_awPushNz = -nz;
			g_awLastWp = bestWp; g_awLastEnd = -1; g_awLastPush = true;
			if (hitWp) *hitWp = bestWp;
			return true;
		}
	}
	if (skipWp == 0)                                     // the first wall in the way: committed end if it's the same wall
	{
		if (bestWp == g_awCommitWp && g_awCommitEnd >= 0) end = g_awCommitEnd;
		g_awLastWp = bestWp; g_awLastEnd = end;
	}
	if (end == 0) { *ax = e0x; *az = e0z; }
	else          { *ax = e1x; *az = e1z; }
	if (hitWp) *hitWp = bestWp;
	return true;
}
static bool SpikeoutAvoidWall(const UINT8 *ram, float px, float py, float pz, float tx, float tz, float *ax, float *az)
{
	int wp1 = 0, wp2 = 0; float x1 = tx, z1 = tz, x2 = tx, z2 = tz;
	if (!SpikeoutAvoidWallOne(ram, px, py, pz, tx, tz, 0, &x1, &z1, &wp1)) return false;
	if (g_awLastPush) { *ax = x1; *az = z1; return true; }   // through a door wall: no corner lookahead
	// Multi-segment lookahead: if the path to the first wall's corner is itself blocked by another wall, steer around that one first
	if (SpikeoutAvoidWallOne(ram, px, py, pz, x1, z1, wp1, &x2, &z2, &wp2)) { *ax = x2; *az = z2; }
	else { *ax = x1; *az = z1; }
	return true;
}

// ---------------------------------------------------------------------------
// Wall navigation: a grid path over the stage's own wall-collision map
// ---------------------------------------------------------------------------
// The stage's walls are in RAM for the whole stage (*(0x106168) = 0x480000, built at stage load by 0x050154
// from the banked CROM; the same data as 8p\wallmap.bin). The full wall list is at header +0x08, records of
// 0x2C bytes: +00 flags, +0C/10/14 x0/y0/z0, +18/1C/20 x1/y1/z1, +24/+28 wall heights at each end.
// Flags: 0x80000000 disabled (an open door's wall goes off), 0x00800000 not solid for players (SpkWallOpen).
// The walls that stand at the bot's height (same test as SpikeoutAvoidWall: they reach from below
// y+1.8 to above y+0.25) are drawn into a grid of WN_CELL cells, padded by WN_PAD for the body. A breadth-
// first search from the goal fills a distance field; the bot steers for the farthest cell down that path it
// can still see straight from where it stands. The grid is rebuilt when the stage or the bot's floor changes,
// or when a wall is switched on / off (doors opening); cells the bot got stuck in front of are added on top
// (WallNavMarkBlocked) for the rest of the stage. The goal's own surroundings are always open, so a closed
// door or a shutter that is the target doesn't wall itself off.
// 12/03 (owner, t): cells 0.2 (was 0.4), and a cell is blocked when its middle is within WN_PAD of the wall itself (was a 3 x 3
// square of 0.4 cells = 0.4-0.8 from it). Players get no nearer than about 0.45 to a wall (67,658 places, stage 4).
#define WN_MAXW  1280
#define WN_CELL  0.2f
#define WN_PAD   0.45f
static struct
{
	bool ok; unsigned stage; float floorY; UINT32 wallHash;
	float ox, oz, cs; int w, h;
	UINT8 blk[WN_MAXW * WN_MAXW];      // walls (rebuilt)
	UINT32 learn[WN_MAXW * WN_MAXW];   // cells we got stuck at: blocked until this frame (11/11: was for the whole stage)
	int goal; UINT32 goalF;            // goal cell of the current field, frame it was made
	UINT16 dist[WN_MAXW * WN_MAXW];
} g_wn;
static int g_wnQueue[WN_MAXW * WN_MAXW];
static int g_aiLogWn = 0;              // for ai.txt: 0 not used, 1 path, 2 no path (fallback), 3 no wall data, 4 floor-grid (3D) path, 5 no path at all, 6 no floor path but a 2D one
static inline int WnCell(float x, float z)
{
	int cx = (int) floorf((x - g_wn.ox) / g_wn.cs), cz = (int) floorf((z - g_wn.oz) / g_wn.cs);
	if (cx < 0 || cz < 0 || cx >= g_wn.w || cz >= g_wn.h) return -1;
	return cz * g_wn.w + cx;
}
static UINT32 WnWallList(const UINT8 *ram)
{
	UINT32 wh = *(const UINT32 *) &ram[0x106168] & 0x7FFFFF;
	if (wh < 0x10000 || wh + 0x18 > 0x800000) return 0;
	UINT32 wt = *(const UINT32 *) &ram[wh + 0x08] & 0x7FFFFF;
	return (wt < 0x10000 || wt >= 0x800000) ? 0 : wt;
}
static bool WnSolidAt(const UINT8 *ram, UINT32 wp, float py)
{
	UINT32 f = *(const UINT32 *) &ram[wp];
	if (SpkWallOpen(ram, f)) return false;
	if (SpkWallIsDoorWalk(ram, f)) return false;   // 12/22: a door that opens for us is no wall
	float y0 = *(const float *) &ram[wp + 0x10], y1 = *(const float *) &ram[wp + 0x1C];
	float h0 = *(const float *) &ram[wp + 0x24], h1 = *(const float *) &ram[wp + 0x28];
	float lo = y0 < y1 ? y0 : y1, hi = (y0 + h0 > y1 + h1) ? y0 + h0 : y1 + h1;
	return !(hi < py - 1.15f + 0.6f || lo > py - 1.15f + 1.8f);   // py = Rob y = feet + 1.15: body feet+0.6..feet+1.8 (11/11)
}
// A gate's wall gone (11/10): gate walls (0x10000 with the A 0x20000 / B 0x40000 bits) within 2.5 of (x,z): true
// when there is at least one and none of them is solid for players any more (SpkWallOpen).
static bool SpikeoutGateWallOpen(const UINT8 *ram, float x, float z)
{
	UINT32 wt = WnWallList(ram);
	if (!wt) return false;
	bool found = false;
	for (int i = 0; i < 8192 && wt + (i + 1) * 4 <= 0x800000; i++)
	{
		UINT32 wp = *(const UINT32 *) &ram[wt + i * 4];
		if (wp == 0xFFFFFFFFu) break;
		wp &= 0x7FFFFF;
		if (wp < 0x10000 || wp + 0x2C > 0x800000) break;
		UINT32 f = *(const UINT32 *) &ram[wp];
		if (!(f & 0x00010000u) || !(f & 0x00060000u)) continue;
		float ax = *(const float *) &ram[wp + 0x0C], az = *(const float *) &ram[wp + 0x14];
		float bx = *(const float *) &ram[wp + 0x18], bz = *(const float *) &ram[wp + 0x20];
		if (!(ax == ax) || !(az == az) || !(bx == bx) || !(bz == bz)) continue;
		float sx = bx - ax, sz = bz - az, l2 = sx * sx + sz * sz;
		float t = l2 > 1e-6f ? ((x - ax) * sx + (z - az) * sz) / l2 : 0.0f;
		t = t < 0 ? 0 : (t > 1 ? 1 : t);
		float cx = ax + sx * t - x, cz = az + sz * t - z;
		if (cx * cx + cz * cz > 6.25f) continue;
		found = true;
		if (!SpkWallOpen(ram, f)) return false;   // still standing
	}
	return found;
}
// Stuck at a step? Walls within 1.0 (only those toward (dx,dz) if given) that block our body and whose top is
// 0.25..3.0 above our feet = a step a high jump gets over. If a taller wall is also there it is not a step.
static bool SpikeoutStepAhead(const UINT8 *ram, float px, float py, float pz, float dx, float dz)
{
	UINT32 wt = WnWallList(ram);
	if (!wt) return false;
	float dl = sqrtf(dx * dx + dz * dz);
	bool useDir = dl > 0.01f;
	if (useDir) { dx /= dl; dz /= dl; }
	bool step = false;
	for (int i = 0; i < 8192 && wt + (i + 1) * 4 <= 0x800000; i++)
	{
		UINT32 wp = *(const UINT32 *) &ram[wt + i * 4];
		if (wp == 0xFFFFFFFFu) break;
		wp &= 0x7FFFFF;
		if (wp < 0x10000 || wp + 0x2C > 0x800000) break;
		if (SpkWallOpen(ram, *(const UINT32 *) &ram[wp])) continue;
		float ax = *(const float *) &ram[wp + 0x0C], az = *(const float *) &ram[wp + 0x14];
		float bx = *(const float *) &ram[wp + 0x18], bz = *(const float *) &ram[wp + 0x20];
		if (!(ax == ax) || !(az == az) || !(bx == bx) || !(bz == bz)) continue;
		float sx = bx - ax, sz = bz - az, l2 = sx * sx + sz * sz;
		float t = l2 > 1e-6f ? ((px - ax) * sx + (pz - az) * sz) / l2 : 0.0f;
		t = t < 0 ? 0 : (t > 1 ? 1 : t);
		float cx = ax + sx * t - px, cz = az + sz * t - pz, d = sqrtf(cx * cx + cz * cz);
		if (d > 1.0f || (useDir && d > 0.05f && (cx * dx + cz * dz) / d < 0.3f)) continue;   // not close (and ahead)
		float y0 = *(const float *) &ram[wp + 0x10], y1 = *(const float *) &ram[wp + 0x1C];
		float h0 = *(const float *) &ram[wp + 0x24], h1 = *(const float *) &ram[wp + 0x28];
		float lo = y0 < y1 ? y0 : y1, hi = (y0 + h0 > y1 + h1) ? y0 + h0 : y1 + h1;
		if (hi < py + 0.25f || lo > py + 1.8f) continue;                     // below our feet / overhead
		if (hi > py + 3.0f) return false;                                    // a real wall
		step = true;
	}
	return step;
}
static bool WallNavBuild(const UINT8 *ram, float py)
{
	UINT32 wt = WnWallList(ram);
	unsigned stage = ram[0x10402C ^ 3];
	if (!wt) { g_wn.ok = false; return false; }
	// Which walls are on decides the grid: hash their flags (doors switch theirs) every call - cheap.
	UINT32 hsh = 2166136261u; int n = 0;
	for (; n < 8192 && wt + (n + 1) * 4 <= 0x800000; n++)
	{
		UINT32 wp = *(const UINT32 *) &ram[wt + n * 4];
		if (wp == 0xFFFFFFFFu) break;
		wp &= 0x7FFFFF;
		if (wp < 0x10000 || wp + 0x2C > 0x800000) break;
		hsh = (hsh ^ (SpkWallOpen(ram, *(const UINT32 *) &ram[wp]) ? 1u : 0u)) * 16777619u;
	}
	if (n == 0) { g_wn.ok = false; return false; }
	bool newStage = (stage != g_wn.stage);
	if (g_wn.ok && !newStage && hsh == g_wn.wallHash && fabsf(py - g_wn.floorY) < 0.75f) return true;
	if (newStage)
	{
		float x0 = 1e30f, x1 = -1e30f, z0 = 1e30f, z1 = -1e30f;
		for (int i = 0; i < n; i++)
		{
			UINT32 wp = *(const UINT32 *) &ram[wt + i * 4] & 0x7FFFFF;
			float a[4] = { *(const float *) &ram[wp + 0x0C], *(const float *) &ram[wp + 0x14], *(const float *) &ram[wp + 0x18], *(const float *) &ram[wp + 0x20] };
			if (!(a[0] == a[0]) || !(a[1] == a[1]) || !(a[2] == a[2]) || !(a[3] == a[3]) || fabsf(a[0]) > 2000 || fabsf(a[1]) > 2000 || fabsf(a[2]) > 2000 || fabsf(a[3]) > 2000) continue;
			x0 = fminf(x0, fminf(a[0], a[2])); x1 = fmaxf(x1, fmaxf(a[0], a[2]));
			z0 = fminf(z0, fminf(a[1], a[3])); z1 = fmaxf(z1, fmaxf(a[1], a[3]));
		}
		if (x0 > x1) { g_wn.ok = false; return false; }
		x0 -= 2.0f; z0 -= 2.0f; x1 += 2.0f; z1 += 2.0f;
		float span = fmaxf(x1 - x0, z1 - z0);
		g_wn.cs = fmaxf(WN_CELL, span / (float) WN_MAXW);
		g_wn.ox = x0; g_wn.oz = z0;
		g_wn.w = (int) ((x1 - x0) / g_wn.cs) + 1; g_wn.h = (int) ((z1 - z0) / g_wn.cs) + 1;
		if (g_wn.w > WN_MAXW) g_wn.w = WN_MAXW;
		if (g_wn.h > WN_MAXW) g_wn.h = WN_MAXW;
		memset(g_wn.learn, 0, sizeof(g_wn.learn));
		g_wn.stage = stage;
	}
	memset(g_wn.blk, 0, (size_t) g_wn.w * g_wn.h);
	const float pr = WN_PAD > g_wn.cs * 0.75f ? WN_PAD : g_wn.cs * 0.75f;   // a huge stage has bigger cells: still no gaps in a wall
	for (int i = 0; i < n; i++)
	{
		UINT32 wp = *(const UINT32 *) &ram[wt + i * 4] & 0x7FFFFF;
		if (!WnSolidAt(ram, wp, py)) continue;
		float ax = *(const float *) &ram[wp + 0x0C], az = *(const float *) &ram[wp + 0x14];
		float bx = *(const float *) &ram[wp + 0x18], bz = *(const float *) &ram[wp + 0x20];
		if (!(ax == ax) || !(az == az) || !(bx == bx) || !(bz == bz)) continue;
		float dx = bx - ax, dz = bz - az, len = sqrtf(dx * dx + dz * dz);
		if (len > 500.0f) continue;
		const float l2 = dx * dx + dz * dz;
		int cz0 = (int) floorf((fminf(az, bz) - pr - g_wn.oz) / g_wn.cs), cz1 = (int) floorf((fmaxf(az, bz) + pr - g_wn.oz) / g_wn.cs);
		if (cz0 < 0) cz0 = 0;
		if (cz1 >= g_wn.h) cz1 = g_wn.h - 1;
		for (int cz = cz0; cz <= cz1; cz++)                          // row by row, only the part of the wall near that row
		{
			const float qz = g_wn.oz + ((float) cz + 0.5f) * g_wn.cs;
			float t0 = 0.0f, t1 = 1.0f;
			if (fabsf(dz) > 1e-4f)
			{
				const float a = (qz - pr - az) / dz, b = (qz + pr - az) / dz;
				t0 = fmaxf(0.0f, fminf(a, b)); t1 = fminf(1.0f, fmaxf(a, b));
				if (t0 > t1) continue;
			}
			const float xa = ax + dx * t0, xb = ax + dx * t1;
			int cx0 = (int) floorf((fminf(xa, xb) - pr - g_wn.ox) / g_wn.cs), cx1 = (int) floorf((fmaxf(xa, xb) + pr - g_wn.ox) / g_wn.cs);
			if (cx0 < 0) cx0 = 0;
			if (cx1 >= g_wn.w) cx1 = g_wn.w - 1;
			for (int cx = cx0; cx <= cx1; cx++)
			{
				const float qx = g_wn.ox + ((float) cx + 0.5f) * g_wn.cs;
				float t = l2 > 1e-6f ? ((qx - ax) * dx + (qz - az) * dz) / l2 : 0.0f;
				t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
				const float ox = ax + dx * t - qx, oz = az + dz * t - qz;
				if (ox * ox + oz * oz < pr * pr) g_wn.blk[cz * g_wn.w + cx] = 1;
			}
		}
	}
	g_wn.ok = true; g_wn.wallHash = hsh; g_wn.floorY = py; g_wn.goal = -1;
	return true;
}
static inline bool WnOpen(int c, int startC, int goalC)
{
	if (!g_wn.blk[c] && g_wn.learn[c] <= g_ppcTraceFrame) return true;
	// the start's and the goal's surroundings are always open (standing next to a wall / a closed gate)
	int cx = c % g_wn.w, cz = c / g_wn.w;
	int sx = startC % g_wn.w, sz = startC / g_wn.w, gx = goalC % g_wn.w, gz = goalC / g_wn.w;
	int rs = (int) ceilf(0.8f / g_wn.cs), rg = (int) ceilf(1.6f / g_wn.cs);
	return ((cx - sx) * (cx - sx) + (cz - sz) * (cz - sz) <= rs * rs) || ((cx - gx) * (cx - gx) + (cz - gz) * (cz - gz) <= rg * rg);
}
static bool WnSees(int a, int b, int startC, int goalC)   // straight line a -> b over open cells only
{
	int ax = a % g_wn.w, az = a / g_wn.w, bx = b % g_wn.w, bz = b / g_wn.w;
	int n = abs(bx - ax) > abs(bz - az) ? abs(bx - ax) : abs(bz - az);
	for (int k = 1; k <= n; k++)
	{
		int cx = ax + (bx - ax) * k / n, cz = az + (bz - az) * k / n;
		if (!WnOpen(cz * g_wn.w + cx, startC, goalC)) return false;
	}
	return true;
}
// Steering target toward (gx,gz) around the walls. Returns false when there is no wall data or no path
// (the caller keeps its own target then).
static bool SpikeoutWallNav(const UINT8 *ram, float px, float py, float pz, float gx, float gz, float *tx, float *tz)
{
	if (!WallNavBuild(ram, py)) { g_aiLogWn = 3; return false; }
	int sC = WnCell(px, pz), gC = WnCell(gx, gz);
	if (sC < 0 || gC < 0) { g_aiLogWn = 2; return false; }
	if (sC == gC || WnSees(sC, gC, sC, gC)) { *tx = gx; *tz = gz; g_aiLogWn = 1; return true; }   // in plain sight
	// distance field from the goal; reused while the goal stays within 2 cells for under 10 frames
	// 12/02 (owner, Ⓩ): reused 15 frames (was 10), and also when the last search went through every cell it could reach
	// without meeting us (no path: was searched again every frame - heavy in area 3)
	static bool wnFull = false;
	const int near8 = (int) (0.8f / g_wn.cs + 0.5f);   // the goal moved at most 0.8 (2 cells of 0.4, as before)
	bool reuse = g_wn.goal >= 0 && g_ppcTraceFrame - g_wn.goalF < 15 &&
	             abs(g_wn.goal % g_wn.w - gC % g_wn.w) <= near8 && abs(g_wn.goal / g_wn.w - gC / g_wn.w) <= near8 && (g_wn.dist[sC] != 0xFFFF || wnFull);
	if (!reuse)
	{
		int N = g_wn.w * g_wn.h;
		g_aipWnSearch++;
		memset(g_wn.dist, 0xFF, (size_t) N * sizeof(UINT16));
		int qh = 0, qt = 0;
		g_wn.dist[gC] = 0; g_wnQueue[qt++] = gC; wnFull = true;
		static const int ddx[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, ddz[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
		while (qh < qt)
		{
			int c = g_wnQueue[qh++];
			if (c == sC) { wnFull = false; break; }
			int cx = c % g_wn.w, cz = c / g_wn.w; UINT16 d = g_wn.dist[c];
			for (int k = 0; k < 8; k++)
			{
				int nx = cx + ddx[k], nz = cz + ddz[k];
				if (nx < 0 || nz < 0 || nx >= g_wn.w || nz >= g_wn.h) continue;
				int nc = nz * g_wn.w + nx;
				if (g_wn.dist[nc] != 0xFFFF || !WnOpen(nc, sC, gC)) continue;
				if (k >= 4 && (!WnOpen(cz * g_wn.w + nx, sC, gC) || !WnOpen(nz * g_wn.w + cx, sC, gC))) continue;   // no corner cutting
				g_wn.dist[nc] = (UINT16) (d + 1); g_wnQueue[qt++] = nc;
			}
		}
		g_wn.goal = gC; g_wn.goalF = g_ppcTraceFrame;
	}
	if (g_wn.dist[sC] == 0xFFFF) { g_aiLogWn = 2; return false; }
	// walk the field down from the start; steer for the farthest path cell still in plain sight (up to ~8 units)
	int c = sC, best = -1, maxSteps = (int) (8.0f / g_wn.cs);
	for (int step = 0; step < maxSteps && c != gC; step++)
	{
		int cx = c % g_wn.w, cz = c / g_wn.w, nb = -1; UINT16 bd = g_wn.dist[c];
		for (int oz = -1; oz <= 1; oz++)
			for (int ox = -1; ox <= 1; ox++)
			{
				int nx = cx + ox, nz = cz + oz;
				if ((ox == 0 && oz == 0) || nx < 0 || nz < 0 || nx >= g_wn.w || nz >= g_wn.h) continue;
				int nc = nz * g_wn.w + nx;
				if (g_wn.dist[nc] < bd) { bd = g_wn.dist[nc]; nb = nc; }
			}
		if (nb < 0) break;
		c = nb;
		if (WnSees(sC, c, sC, gC)) best = c;
		else if (best >= 0) break;
	}
	if (c == gC && WnSees(sC, gC, sC, gC)) { *tx = gx; *tz = gz; g_aiLogWn = 1; return true; }
	if (best < 0) best = c;
	*tx = g_wn.ox + ((float) (best % g_wn.w) + 0.5f) * g_wn.cs;
	*tz = g_wn.oz + ((float) (best / g_wn.w) + 0.5f) * g_wn.cs;
	g_aiLogWn = 1;
	return true;
}
// Stuck at (px,pz) pushing toward (tx,tz): the cells just ahead count as blocked for the rest of the stage.
static void WallNavMarkBlocked(float px, float pz, float tx, float tz)
{
	if (!g_wn.ok) return;
	float dx = tx - px, dz = tz - pz, d = sqrtf(dx * dx + dz * dz);
	if (d < 0.05f) return;
	dx /= d; dz /= d;
	int c0 = WnCell(px, pz);
	for (float step = 0.5f; step <= 1.0f; step += 0.25f)
	{
		const float mx = px + dx * step, mz = pz + dz * step, hc = 0.2f;   // 0.4 x 0.4 each (one cell before the 0.2 cells)
		for (float oz = -hc + g_wn.cs * 0.5f; oz < hc; oz += g_wn.cs)
			for (float ox = -hc + g_wn.cs * 0.5f; ox < hc; ox += g_wn.cs)
			{
				int c = WnCell(mx + ox, mz + oz);
				if (c >= 0 && c != c0) { g_wn.learn[c] = g_ppcTraceFrame + 600; g_wn.goal = -1; }   // 10s (bots bump into each other too), like FloorNav
			}
	}
}
// ---------------------------------------------------------------------------------------------------------------
// FloorNav: 3D (layered) path finding on the stage's FLOOR collision grid + walls.
// The stage block at *(0x106168) (0x480000, built at stage load by 0x050154) also holds the floor grid:
//   +0x00 -> nx*nz cell pointers (z rows), +0x0C -> grid header { -7, 0x1F, f32 x0, z0, x1, z1, u32 nx, nz } (cell 0.5).
//   A cell's floor list: n x { u32 flags (low 16 = zone), f32 D, nx, ny, nz } then 0xFFFFFFFF; one entry per layer
//   (2+ = a bridge / upper floor over a lower one). y(x,z) = D - (nx*(x-cellX) + nz*(z-cellZ)) / ny.
// A Rob's y (+0x384) stands FN_BODY above its floor.
// Nodes = (cell, layer). Moves to the 8 neighbour cells: walk (|dy| <= FN_STEP), high jump up (dy <= FN_JUMP),
// fall off an edge (to the highest floor below). A move is blocked by a solid wall crossing it (or passing
// within FN_PAD of it) whose height overlaps the body: [top floor + 0.3, top floor + 1.8] - so a step's own face
// (top = the upper floor) never blocks, a railing does. Door walls are read live, so opened doors count at once.
// Dijkstra from the goal node; the field is reused while the goal stays the same node for FN_REUSE frames.
#include <vector>
#include <queue>
static const float FN_BODY = 1.15f, FN_STEP = 0.6f, FN_JUMP = 2.3f, FN_PAD = 0.3f;
static const float FN_ENEMY_BODY = 0.25f;   // an enemy Rob's y stands about 0.25 above its floor (players: FN_BODY)
static const unsigned FN_REUSE = 20;
struct SpikeoutFloorNavData
{
	bool ok = false; unsigned stage = ~0u; UINT32 grid = 0, gh = 0;
	float x0 = 0, z0 = 0, cs = 0.5f; int nx = 0, nz = 0;
	std::vector<int> first;            // cell -> first node (nodes of a cell are consecutive)
	std::vector<UINT8> cnt;            // cell -> node count
	std::vector<int> ncell;            // node -> cell
	std::vector<float> y;              // node -> floor y at the cell centre
	std::vector<UINT32> wfirst;        // cell -> first index in wlist (CSR, ncells+1)
	std::vector<UINT32> wlist;         // wall record addresses near the cell (within FN_PAD)
	std::vector<UINT32> learn;         // cell -> blocked until this frame (stuck there; 10s - bots bump into each other too)
	std::vector<UINT32> dist;          // node -> cost to the goal
	std::vector<int> next;             // node -> next node toward the goal
	std::vector<UINT8> how;            // node -> move to next: 0 walk, 1 jump up, 2 fall
	int goal = -1, start = -1; UINT32 goalF = 0; bool full = false;
	int learnKeep = -1;                // the goal's cell: never blocked by a stuck mark   // full: the last search ran out (no early stop)
};
static SpikeoutFloorNavData g_fn;
static int g_aiLogFn = 0;              // for ai.txt fn=: 0 not used, 1 path, 2 no path, 3 no floor data

static inline float FnRf(const UINT8 *ram, UINT32 a) { return *(const float *) &ram[a]; }
static inline UINT32 FnRw(const UINT8 *ram, UINT32 a) { return *(const UINT32 *) &ram[a]; }

static bool FloorNavBuild(const UINT8 *ram)
{
	UINT32 hdr = FnRw(ram, 0x106168) & 0x7FFFFF;
	unsigned stage = ram[0x10402C ^ 3];
	if (hdr < 0x10000 || hdr + 0x20 > 0x800000) { g_fn.ok = false; return false; }
	UINT32 grid = FnRw(ram, hdr + 0x00) & 0x7FFFFF, gh = FnRw(ram, hdr + 0x0C) & 0x7FFFFF;
	if (g_fn.ok && stage == g_fn.stage && grid == g_fn.grid && gh == g_fn.gh) return true;
	g_fn.ok = false;
	if (grid < 0x10000 || gh < 0x10000 || gh + 0x20 > 0x800000) return false;
	float x0 = FnRf(ram, gh + 0x08), z0 = FnRf(ram, gh + 0x0C), x1 = FnRf(ram, gh + 0x10);
	int nx = (int) FnRw(ram, gh + 0x18), nz = (int) FnRw(ram, gh + 0x1C);
	if (nx <= 0 || nz <= 0 || nx > 1024 || nz > 1024 || !(x1 > x0)) return false;
	int N = nx * nz;
	if (grid + (UINT32) N * 4 > 0x800000) return false;
	g_fn.x0 = x0; g_fn.z0 = z0; g_fn.nx = nx; g_fn.nz = nz; g_fn.cs = (x1 - x0) / (float) nx;
	float cs = g_fn.cs, hc = cs * 0.5f;
	g_fn.first.assign(N, 0); g_fn.cnt.assign(N, 0); g_fn.ncell.clear(); g_fn.y.clear();
	for (int c = 0; c < N; c++)
	{
		UINT32 p = FnRw(ram, grid + (UINT32) c * 4) & 0x7FFFFF;
		g_fn.first[c] = (int) g_fn.y.size();
		if (p < 0x10000 || p >= 0x800000) continue;
		for (int k = 0; k < 16 && p + 24 <= 0x800000 && FnRw(ram, p) != 0xFFFFFFFFu; k++, p += 24)
		{
			float D = FnRf(ram, p + 4), a = FnRf(ram, p + 8), b = FnRf(ram, p + 12), cc = FnRf(ram, p + 16);
			if (!(D == D) || fabsf(D) > 1000.0f) continue;
			float yy = (b > 0.05f) ? D - (a * hc + cc * hc) / b : D;
			g_fn.y.push_back(yy); g_fn.ncell.push_back(c); g_fn.cnt[c]++;
		}
	}
	// walls -> cells within FN_PAD of them (CSR)
	g_fn.wfirst.assign(N + 1, 0); g_fn.wlist.clear();
	UINT32 wt = WnWallList(ram);
	std::vector<std::pair<int, UINT32>> wc;
	if (wt)
	{
		for (int i = 0; i < 8192 && wt + (i + 1) * 4 <= 0x800000; i++)
		{
			UINT32 wp = FnRw(ram, wt + i * 4);
			if (wp == 0xFFFFFFFFu) break;
			wp &= 0x7FFFFF;
			if (wp < 0x10000 || wp + 0x2C > 0x800000) break;
			float ax = FnRf(ram, wp + 0x0C), az = FnRf(ram, wp + 0x14), bx = FnRf(ram, wp + 0x18), bz = FnRf(ram, wp + 0x20);
			if (!(ax == ax) || !(az == az) || !(bx == bx) || !(bz == bz)) continue;
			float minx = fminf(ax, bx) - FN_PAD, maxx = fmaxf(ax, bx) + FN_PAD, minz = fminf(az, bz) - FN_PAD, maxz = fmaxf(az, bz) + FN_PAD;
			int cx0 = (int) floorf((minx - x0) / cs), cx1 = (int) floorf((maxx - x0) / cs);
			int cz0 = (int) floorf((minz - z0) / cs), cz1 = (int) floorf((maxz - z0) / cs);
			if (cx1 < 0 || cz1 < 0 || cx0 >= nx || cz0 >= nz || (cx1 - cx0) * (cz1 - cz0) > 40000) continue;
			if (cx0 < 0) cx0 = 0; if (cz0 < 0) cz0 = 0; if (cx1 >= nx) cx1 = nx - 1; if (cz1 >= nz) cz1 = nz - 1;
			float sx = bx - ax, sz = bz - az, l2 = sx * sx + sz * sz;
			float r = FN_PAD + cs * 0.7072f;                              // cell centre within pad + half diagonal
			for (int cz = cz0; cz <= cz1; cz++)
				for (int cx = cx0; cx <= cx1; cx++)
				{
					float qx = x0 + (cx + 0.5f) * cs, qz = z0 + (cz + 0.5f) * cs;
					float t = l2 > 1e-6f ? ((qx - ax) * sx + (qz - az) * sz) / l2 : 0.0f;
					t = t < 0 ? 0 : (t > 1 ? 1 : t);
					float dx = ax + sx * t - qx, dz = az + sz * t - qz;
					if (dx * dx + dz * dz <= r * r) wc.push_back(std::make_pair(cz * nx + cx, wp));
				}
		}
	}
	std::sort(wc.begin(), wc.end());
	g_fn.wlist.resize(wc.size());
	for (size_t k = 0; k < wc.size(); k++) { g_fn.wfirst[wc[k].first + 1]++; g_fn.wlist[k] = wc[k].second; }
	for (int c = 0; c < N; c++) g_fn.wfirst[c + 1] += g_fn.wfirst[c];
	size_t M = g_fn.y.size();
	g_fn.dist.assign(M, 0xFFFFFFFFu); g_fn.next.assign(M, -1); g_fn.how.assign(M, 0);
	if (stage != g_fn.stage) g_fn.learn.assign(N, 0);
	else if ((int) g_fn.learn.size() != N) g_fn.learn.assign(N, 0);
	g_fn.stage = stage; g_fn.grid = grid; g_fn.gh = gh; g_fn.goal = -1; g_fn.ok = !g_fn.y.empty();
	return g_fn.ok;
}

// Does the segment (ax,az)-(bx,bz) at floor height fy hit (or pass within pad of) a solid wall listed in cell c?
static bool FnSegBlockedIn(const UINT8 *ram, int c, float ax, float az, float bx, float bz, float fy, float pad)
{
	for (UINT32 k = g_fn.wfirst[c]; k < g_fn.wfirst[c + 1]; k++)
	{
		UINT32 wp = g_fn.wlist[k];
		UINT32 f = FnRw(ram, wp);
		if (SpkWallOpen(ram, f)) continue;                               // disabled / passable
		if (SpkWallIsDoorWalk(ram, f)) continue;                         // 12/22: a door that opens for us
		float y0 = FnRf(ram, wp + 0x10), y1 = FnRf(ram, wp + 0x1C), h0 = FnRf(ram, wp + 0x24), h1 = FnRf(ram, wp + 0x28);
		float lo = y0 < y1 ? y0 : y1, hi = (y0 + h0 > y1 + h1) ? y0 + h0 : y1 + h1;
		if (hi < fy + 0.3f || lo > fy + 1.8f) continue;                  // under the feet (a step face) / overhead
		float wx0 = FnRf(ram, wp + 0x0C), wz0 = FnRf(ram, wp + 0x14), wx1 = FnRf(ram, wp + 0x18), wz1 = FnRf(ram, wp + 0x20);
		// segment-segment: crossing?
		float d1x = bx - ax, d1z = bz - az, d2x = wx1 - wx0, d2z = wz1 - wz0;
		float den = d1x * d2z - d1z * d2x;
		if (fabsf(den) > 1e-9f)
		{
			float t = ((wx0 - ax) * d2z - (wz0 - az) * d2x) / den, u = ((wx0 - ax) * d1z - (wz0 - az) * d1x) / den;
			if (t >= 0 && t <= 1 && u >= 0 && u <= 1) return true;
		}
		if (pad <= 0) continue;
		// closest distance: segment end points to the wall, wall end points to the segment
		auto pd = [](float px, float pz, float sx0, float sz0, float sx1, float sz1)
		{
			float sx = sx1 - sx0, sz = sz1 - sz0, l2 = sx * sx + sz * sz;
			float t = l2 > 1e-9f ? ((px - sx0) * sx + (pz - sz0) * sz) / l2 : 0.0f;
			t = t < 0 ? 0 : (t > 1 ? 1 : t);
			float dx = sx0 + sx * t - px, dz = sz0 + sz * t - pz; return dx * dx + dz * dz;
		};
		float p2 = pad * pad;
		if (pd(bx, bz, wx0, wz0, wx1, wz1) < p2 || pd(wx0, wz0, ax, az, bx, bz) < p2 || pd(wx1, wz1, ax, az, bx, bz) < p2) return true;
	}
	return false;
}
// Segment test over every cell it touches.
static bool FnSegBlocked(const UINT8 *ram, float ax, float az, float bx, float bz, float fy, float pad)
{
	float dx = bx - ax, dz = bz - az, len = sqrtf(dx * dx + dz * dz);
	int steps = (int) ceilf(len / (g_fn.cs * 0.5f)) + 1, last = -1;
	for (int k = 0; k <= steps; k++)
	{
		float t = (float) k / (float) steps;
		int cx = (int) floorf((ax + dx * t - g_fn.x0) / g_fn.cs), cz = (int) floorf((az + dz * t - g_fn.z0) / g_fn.cs);
		if (cx < 0 || cz < 0 || cx >= g_fn.nx || cz >= g_fn.nz) return true;
		int c = cz * g_fn.nx + cx;
		if (c == last) continue;
		last = c;
		if (FnSegBlockedIn(ram, c, ax, az, bx, bz, fy, pad)) return true;
	}
	return false;
}
static inline float FnCx(int c) { return g_fn.x0 + ((float) (c % g_fn.nx) + 0.5f) * g_fn.cs; }
static inline float FnCz(int c) { return g_fn.z0 + ((float) (c / g_fn.nx) + 0.5f) * g_fn.cs; }
static int FnCellAt(float x, float z)
{
	int cx = (int) floorf((x - g_fn.x0) / g_fn.cs), cz = (int) floorf((z - g_fn.z0) / g_fn.cs);
	if (cx < 0 || cz < 0 || cx >= g_fn.nx || cz >= g_fn.nz) return -1;
	return cz * g_fn.nx + cx;
}
// Node of (x,z) for feet height fy: the floor under us (highest at or below fy + FN_STEP), else the nearest one.
// Empty cell: look up to 2 cells around.
static int FnNodeAt(float x, float z, float fy, bool any)
{
	int c0 = FnCellAt(x, z);
	if (c0 < 0) return -1;
	for (int r = 0; r <= 2; r++)
	{
		int best = -1; float bs = 1e30f;
		int cx0 = c0 % g_fn.nx, cz0 = c0 / g_fn.nx;
		for (int oz = -r; oz <= r; oz++)
			for (int ox = -r; ox <= r; ox++)
			{
				if (r && abs(ox) != r && abs(oz) != r) continue;
				int cx = cx0 + ox, cz = cz0 + oz;
				if (cx < 0 || cz < 0 || cx >= g_fn.nx || cz >= g_fn.nz) continue;
				int c = cz * g_fn.nx + cx;
				for (int k = 0; k < g_fn.cnt[c]; k++)
				{
					int n = g_fn.first[c] + k; float yy = g_fn.y[n];
					float s = any ? fabsf(yy - fy) : (yy <= fy + FN_STEP ? (fy - yy) : 1000.0f + (yy - fy));
					s += (float) (abs(ox) + abs(oz)) * 0.01f;
					if (s < bs) { bs = s; best = n; }
				}
			}
		if (best >= 0) return best;
	}
	return -1;
}
// Can a bot on node u move into neighbour cell cv's node v? *how: 0 walk, 1 jump up, 2 fall. Wall test included.
static bool FnMove(const UINT8 *ram, int u, int v, int *how, bool padOn)
{
	float yu = g_fn.y[u], yv = g_fn.y[v], dy = yv - yu;
	int cu = g_fn.ncell[u], cv = g_fn.ncell[v];
	// the node of cv a body coming from yu actually ends up on
	int bestW = -1; float bw = 1e30f; int bestJ = -1; float bj = 1e30f; int bestF = -1; float bf = -1e30f; bool face = false;
	for (int k = 0; k < g_fn.cnt[cv]; k++)
	{
		int n = g_fn.first[cv] + k; float d = g_fn.y[n] - yu;
		if (fabsf(d) <= FN_STEP) { if (fabsf(d) < bw) { bw = fabsf(d); bestW = n; } }
		else if (d > FN_STEP && d <= FN_JUMP) { if (d < bj) { bj = d; bestJ = n; } face = true; }
		else if (d > FN_JUMP && d < 2.5f) face = true;                    // a floor at body height: its face blocks a fall
		else if (d < -FN_STEP) { if (g_fn.y[n] > bf) { bf = g_fn.y[n]; bestF = n; } }
	}
	if (v == bestW) *how = 0;
	else if (v == bestJ && bestW < 0) *how = 1;
	else if (v == bestF && bestW < 0 && !face) *how = 2;
	else return false;
	if (g_fn.learn[cv] > g_ppcTraceFrame && cv != g_fn.learnKeep) return false;
	float fy = *how == 2 ? yu : fmaxf(yu, yv);
	(void) dy;
	float ax = FnCx(cu), az = FnCz(cu), bx = FnCx(cv), bz = FnCz(cv);
	float pad = padOn ? FN_PAD : 0.0f;
	if (FnSegBlockedIn(ram, cu, ax, az, bx, bz, fy, pad) || FnSegBlockedIn(ram, cv, ax, az, bx, bz, fy, pad)) return false;
	// diagonal: also the two side cells (no squeezing past a wall corner)
	int ux = cu % g_fn.nx, uz = cu / g_fn.nx, vx = cv % g_fn.nx, vz = cv / g_fn.nx;
	if (ux != vx && uz != vz)
	{
		if (FnSegBlockedIn(ram, uz * g_fn.nx + vx, ax, az, bx, bz, fy, pad) || FnSegBlockedIn(ram, vz * g_fn.nx + ux, ax, az, bx, bz, fy, pad)) return false;
	}
	return true;
}
// Path from the bot (px,py,pz) toward the goal (gx,gz) whose FEET are at gfeet (Rob y minus its body height;
// NAN = unknown: our own level if there is one).
// Returns 0 no floor data (use the old 2D nav), 1 path: steer to (*tx,*tz), *jump = jump now (a step up right
// ahead), 2 no path. *pathDy = height of the node we steer to minus our floor (for logging).
static int SpikeoutFloorNav(const UINT8 *ram, float px, float py, float pz, float gx, float gfeet, float gz, float *tx, float *tz, bool *jump)
{
	*jump = false;
	if (!FloorNavBuild(ram)) { g_aiLogFn = 3; return 0; }
	float feet = py - FN_BODY;
	int s = FnNodeAt(px, pz, feet, false);
	if (s < 0) { g_aiLogFn = 3; return 0; }
	// goal: the floor under its feet (highest floor at most 0.4 above them); height unknown: our level
	int g = (gfeet == gfeet) ? FnNodeAt(gx, gz, gfeet + 0.4f - FN_STEP, false) : FnNodeAt(gx, gz, g_fn.y[s], true);
	if (g < 0) { g_aiLogFn = 2; return 2; }
	if (s == g) { *tx = gx; *tz = gz; g_aiLogFn = 1; return 1; }
	g_fn.learnKeep = g_fn.ncell[g];
	// reuse the field: same goal node, and a path within FN_REUSE frames / no path (searched all) within 90
	bool reuse = g_fn.goal == g && ((g_fn.dist[s] != 0xFFFFFFFFu && g_ppcTraceFrame - g_fn.goalF < FN_REUSE) ||
	                                (g_fn.full && g_ppcTraceFrame - g_fn.goalF < 90));
	if (!reuse)
	{
		std::fill(g_fn.dist.begin(), g_fn.dist.end(), 0xFFFFFFFFu);
		typedef std::pair<UINT32, int> QE;
		std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
		g_fn.dist[g] = 0; g_fn.next[g] = -1; q.push(QE(0, g));
		static const int ddx[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, ddz[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
		int sc = g_fn.ncell[s];
		int pops = 0; g_fn.full = true; g_aipFnSearch++;
		while (!q.empty() && pops < 400000)
		{
			QE e = q.top(); q.pop(); pops++;
			int v = e.second;
			if (e.first != g_fn.dist[v]) continue;
			if (v == s) { g_fn.full = false; break; }
			int cv = g_fn.ncell[v], vx = cv % g_fn.nx, vz = cv / g_fn.nx;
			for (int k = 0; k < 8; k++)                                   // predecessors u: cells next to v
			{
				int ux = vx + ddx[k], uz = vz + ddz[k];
				if (ux < 0 || uz < 0 || ux >= g_fn.nx || uz >= g_fn.nz) continue;
				int cu = uz * g_fn.nx + ux;
				for (int j = 0; j < g_fn.cnt[cu]; j++)
				{
					int u = g_fn.first[cu] + j, how = 0;
					// walls hug the start: no pad on moves out of the start cell, nor into the goal's
					if (!FnMove(ram, u, v, &how, cu != sc && cv != g_fn.ncell[g])) continue;
					UINT32 w = (k < 4 ? 10u : 14u) + (how == 1 ? 30u : (how == 2 ? 40u : 0u));
					UINT32 nd = e.first + w;
					if (nd < g_fn.dist[u]) { g_fn.dist[u] = nd; g_fn.next[u] = v; g_fn.how[u] = (UINT8) how; q.push(QE(nd, u)); }
				}
			}
		}
		g_fn.goal = g; g_fn.goalF = g_ppcTraceFrame; g_aipFnPops += (unsigned) pops;
	}
	if (g_fn.dist[s] == 0xFFFFFFFFu) { g_aiLogFn = 2; return 2; }
	// Walk the path: steer for the farthest node (up to ~6 units) reachable on foot in a straight line from us.
	// A jump/fall move ends the look-ahead: steer just past it; jump when that step up is right in front of us.
	int n = s, best = -1;
	float bestTop = g_fn.y[s];
	for (int step = 0; step < 24 && n != g && g_fn.next[n] >= 0; step++)
	{
		int how = g_fn.how[n], m = g_fn.next[n];
		if (how != 0)
		{
			float ex = FnCx(g_fn.ncell[m]), ez = FnCz(g_fn.ncell[m]);
			float dx = ex - px, dz = ez - pz;
			if (best < 0 || dx * dx + dz * dz < 1.0f)                   // the jump/fall is the next thing to do
			{
				best = m;
				if (how == 1 && dx * dx + dz * dz < 1.44f) *jump = true;
			}
			break;
		}
		bestTop = fmaxf(bestTop, g_fn.y[m]);
		float mdx = FnCx(g_fn.ncell[m]) - px, mdz = FnCz(g_fn.ncell[m]) - pz;
		bool close = mdx * mdx + mdz * mdz < 0.5625f;                  // within 0.75: aiming at it makes the stick flip about (dash breaks)
		if (!FnSegBlocked(ram, px, pz, FnCx(g_fn.ncell[m]), FnCz(g_fn.ncell[m]), bestTop, 0.15f)) { if (!close || best < 0) best = m; }
		else if (best >= 0) break;
		n = m;
	}
	if (best < 0) best = g_fn.next[s] >= 0 ? g_fn.next[s] : g;
	if (best == g) { *tx = gx; *tz = gz; }
	else { *tx = FnCx(g_fn.ncell[best]); *tz = FnCz(g_fn.ncell[best]); }
	g_aiLogFn = 1;
	return 1;
}
// 12/02 (owner, Ⓧ): "is there a floor path from (px, feet) to (gx, gfeet)?" for the spot pickers (lure point, gather
// spot, safe spot). Its own breadth-first search (the main path field of SpikeoutFloorNav is left alone, so the bot's own
// path is not thrown away), at most 20000 cells per check (more = no path), answers kept 180 frames per start / goal cell,
// and at most 40000 cells a frame for all checks: past that it answers -1 (not checked yet - ask again next frame).
static int SpkFnReach(const UINT8 *ram, float px, float py, float pz, float gx, float gfeet, float gz)
{
	if (!FloorNavBuild(ram)) return 0;
	const int s = FnNodeAt(px, pz, py - FN_BODY, false);
	const int g = FnNodeAt(gx, gz, gfeet + 0.4f - FN_STEP, false);
	if (s < 0 || g < 0) return 0;
	if (s == g) return 1;
	struct RC { int s, g; UINT32 f; bool ok; };
	static std::vector<RC> cache; static size_t cacheN = 0; static unsigned cacheArea = 999;
	static UINT32 budF = ~0u; static int budLeft = 0;
	const unsigned area = ram[0x10402D ^ 3];
	if (area != cacheArea || cacheN != g_fn.y.size()) { cache.clear(); cacheArea = area; cacheN = g_fn.y.size(); }
	for (size_t i = 0; i < cache.size(); )
	{
		if (g_ppcTraceFrame - cache[i].f >= 180u) { cache[i] = cache.back(); cache.pop_back(); continue; }
		if (cache[i].s == s && cache[i].g == g) return cache[i].ok ? 1 : 0;
		i++;
	}
	if (budF != g_ppcTraceFrame) { budF = g_ppcTraceFrame; budLeft = 40000; }
	if (budLeft <= 0) return -1;
	static std::vector<UINT32> seen; static UINT32 stamp = 0; static std::vector<int> q;
	if (seen.size() != g_fn.y.size()) { seen.assign(g_fn.y.size(), 0); stamp = 0; }
	if (++stamp == 0) { std::fill(seen.begin(), seen.end(), 0); stamp = 1; }
	q.clear(); q.push_back(s); seen[s] = stamp;
	static const int ddx[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, ddz[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
	const int sc = g_fn.ncell[s], gc = g_fn.ncell[g];
	bool ok = false; int pops = 0;
	for (size_t h = 0; h < q.size() && !ok && pops < 20000; h++)
	{
		const int u = q[h]; pops++;
		const int cu = g_fn.ncell[u], ux = cu % g_fn.nx, uz = cu / g_fn.nx;
		for (int k = 0; k < 8 && !ok; k++)
		{
			const int vx = ux + ddx[k], vz = uz + ddz[k];
			if (vx < 0 || vz < 0 || vx >= g_fn.nx || vz >= g_fn.nz) continue;
			const int cv = vz * g_fn.nx + vx;
			for (int j = 0; j < g_fn.cnt[cv]; j++)
			{
				const int v = g_fn.first[cv] + j; int how = 0;
				if (seen[v] == stamp) continue;
				if (!FnMove(ram, u, v, &how, cu != sc && cv != gc)) continue;
				if (v == g) { ok = true; break; }
				seen[v] = stamp; q.push_back(v);
			}
		}
	}
	budLeft -= pops; g_aipFnSearch++; g_aipFnPops += (unsigned) pops;
	cache.push_back({ s, g, g_ppcTraceFrame, ok });
	return ok ? 1 : 0;
}
// 12/03 (owner, s): every floor node a bot at (px, feet, pz) can walk to (the moves of SpkFnReach, 20000 cells at most), for
// picking a spot among them. Goes through the whole reachable floor: only for one-off picks (the stuck avoidance).
static void SpkFnReachAll(const UINT8 *ram, float px, float py, float pz, std::vector<int> &out)
{
	out.clear();
	if (!FloorNavBuild(ram)) return;
	const int s = FnNodeAt(px, pz, py - FN_BODY, false);
	if (s < 0) return;
	std::vector<UINT8> seen(g_fn.y.size(), 0);
	static const int ddx[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, ddz[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
	const int sc = g_fn.ncell[s];
	out.push_back(s); seen[s] = 1;
	size_t h = 0;
	for (; h < out.size() && h < 20000; h++)
	{
		const int u = out[h], cu = g_fn.ncell[u], ux = cu % g_fn.nx, uz = cu / g_fn.nx;
		for (int k = 0; k < 8; k++)
		{
			const int vx = ux + ddx[k], vz = uz + ddz[k];
			if (vx < 0 || vz < 0 || vx >= g_fn.nx || vz >= g_fn.nz) continue;
			const int cv = vz * g_fn.nx + vx;
			for (int j = 0; j < g_fn.cnt[cv]; j++)
			{
				const int v = g_fn.first[cv] + j; int how = 0;
				if (seen[v] || !FnMove(ram, u, v, &how, cu != sc)) continue;
				seen[v] = 1; out.push_back(v);
			}
		}
	}
	g_aipFnSearch++; g_aipFnPops += (unsigned) h;
}
// Floor node feet at (x, feet, z) stand on (the highest floor at most 0.4 above the feet), -1 = no floor data.
static int SpikeoutFloorUnder(const UINT8 *ram, float x, float z, float feet)
{
	if (!FloorNavBuild(ram)) return -1;
	return FnNodeAt(x, z, feet + 0.4f - FN_STEP, false);
}
// 12/29 (owner): the floor of the gate at (cx, cz): the nearest shutter / door of the game's tables within 2 of it (lit ones - the
// current exit - first), its height taken down to the floor there: the highest one at most 0.6 above it and 3.5 below it (the
// tables have the hinge or the middle of the leaf). NAN = not known.
static float SpkGateFloor(const UINT8 *ram, float cx, float cz)
{
	if (!FloorNavBuild(ram)) return NAN;
	float bd = 1e30f, by = NAN;
	auto take = [&](float x, float y, float z, bool lit)
	{
		if (!(x == x) || !(y == y) || !(z == z) || (x == 0.0f && z == 0.0f)) return;
		float d = (x - cx) * (x - cx) + (z - cz) * (z - cz);
		if (d >= 4.0f) return;
		if (!lit) d += 100.0f;
		if (d < bd) { bd = d; by = y; }
	};
	const UINT32 sw = *(const UINT32 *) &ram[0x104514] & 0x7FFFFF;
	if (sw >= 0x10000 && sw < 0x700000)
	{
		const unsigned cnt = ram[(sw + 0x10) ^ 3];
		for (unsigned i = 0; i < cnt && cnt <= 96; i++)
		{
			const UINT32 e = sw + 0x18 + i * 0x1C;
			take(*(const float *) &ram[e + 0x0C], *(const float *) &ram[e + 0x10], *(const float *) &ram[e + 0x14], (*(const UINT32 *) &ram[e] & 0x00020000u) != 0);
		}
	}
	const UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	if (dw >= 0x10000 && dw < 0x700000)
	{
		const unsigned cnt = *(const UINT16 *) &ram[(dw + 0x800) ^ 2];
		for (unsigned i = 1; i <= cnt && cnt <= 128; i++)
		{
			const UINT32 e = dw + 0x7EC + i * 0x18, dp = *(const UINT32 *) &ram[e + 4];
			float x, z, hx, hz, lx, lz;
			const UINT8 *d = SpikeoutMapPtr(dp, 0x34);
			if (!d || !SpikeoutDoorGeom(ram, dp, &x, &z, &hx, &hz, &lx, &lz)) continue;
			take(x, *(const float *) &d[0x0C], z, (*(const UINT32 *) &ram[e] & 0x00800000u) != 0);
		}
	}
	if (!(by == by)) return NAN;
	const int c0 = FnCellAt(cx, cz);
	if (c0 < 0) return NAN;
	float best = NAN;
	for (int oz = -1; oz <= 1; oz++)
		for (int ox = -1; ox <= 1; ox++)
		{
			const int x = c0 % g_fn.nx + ox, z = c0 / g_fn.nx + oz;
			if (x < 0 || z < 0 || x >= g_fn.nx || z >= g_fn.nz) continue;
			const int c = z * g_fn.nx + x;
			for (int k = 0; k < g_fn.cnt[c]; k++)
			{
				const float y = g_fn.y[g_fn.first[c] + k];
				if (y <= by + 0.6f && y >= by - 3.5f && !(y <= best)) best = y;
			}
		}
	return best;
}
// The goal at (gx, gz) on the floor gy: is it more than AI_HEIGHT_GAP above / below our floor and is there a way there on the floor
// grid (stairs)? True: *ox, *oz = where to go on that floor (the spot itself, or 1 beside it when the closed gate is in the way).
// st: the caller's own memory (which of the spots; the floor is searched again every 180 frames, or at once for another goal).
struct SpkOtherFloor { float gx, gz, gy; int k; UINT32 f; };
static bool SpkGoalOtherFloor(const UINT8 *ram, float px, float py, float pz, float gx, float gz, float gy, float gap, SpkOtherFloor &st, float *ox, float *oz)
{
	static const float off[5][2] = { { 0, 0 }, { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
	if (!(gy == gy) || !FloorNavBuild(ram)) return false;
	const int s = FnNodeAt(px, pz, py - FN_BODY, false);
	if (s < 0 || fabsf(g_fn.y[s] - gy) <= gap) return false;
	if (fabsf(st.gx - gx) > 0.5f || fabsf(st.gz - gz) > 0.5f || fabsf(st.gy - gy) > 0.5f || g_ppcTraceFrame - st.f >= 180u)
	{
		st.gx = gx; st.gz = gz; st.gy = gy; st.f = g_ppcTraceFrame; st.k = -1;
		int g[5];
		for (int k = 0; k < 5; k++)
		{
			g[k] = FnNodeAt(gx + off[k][0], gz + off[k][1], gy, false);
			if (g[k] >= 0 && fabsf(g_fn.y[g[k]] - gy) > FN_STEP) g[k] = -1;   // that spot has no floor at the gate's height
		}
		std::vector<int> way;
		SpkFnReachAll(ram, px, py, pz, way);
		int best = 5;
		for (int n : way) for (int k = 0; k < best; k++) if (g[k] == n) best = k;
		if (best < 5) st.k = best;
	}
	if (st.k < 0) return false;
	*ox = gx + off[st.k][0]; *oz = gz + off[st.k][1];
	return true;
}
// Stuck pushing toward (tx,tz): the cells just ahead count as blocked for the rest of the stage.
static void FloorNavMarkBlocked(float px, float pz, float tx, float tz)
{
	if (!g_fn.ok) return;
	float dx = tx - px, dz = tz - pz, d = sqrtf(dx * dx + dz * dz);
	if (d < 0.05f) return;
	dx /= d; dz /= d;
	int c0 = FnCellAt(px, pz);
	for (float step = 0.5f; step <= 1.0f; step += 0.25f)
	{
		int c = FnCellAt(px + dx * step, pz + dz * step);
		if (c >= 0 && c != c0) { g_fn.learn[c] = g_ppcTraceFrame + 600; g_fn.goal = -1; }
	}
}
// ---------------------------------------------------------------------------------------------------------------
// our movement toward (tx,tz). If so, steer to its doorway center and push/Beat through to the other side.
static bool SpikeoutBlockingDoor(const UINT8 *ram, float px, float py, float pz, float tx, float tz, float *dxOut, float *dzOut, bool *pushOut)
{
	UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	if (dw < 0x10000 || dw >= 0x700000) return false;
	unsigned cnt = *(const UINT16 *) &ram[(dw + 0x800) ^ 2];
	if (cnt > 128) cnt = 0;
	float mvx = tx - px, mvz = tz - pz;
	if (mvx * mvx + mvz * mvz < 0.25f) return false;
	float bestD = 16.0f; bool found = false;
	for (unsigned i = 1; i <= cnt; i++)
	{
		UINT32 e = dw + 0x7EC + i * 0x18;
		UINT32 flg = *(const UINT32 *) &ram[e];
		if (!(flg & 0x40000000)) continue;                              // not active in this area
		if (!(flg & (0x00100000 | 0x00800000))) continue;               // not player-openable (enemy exit door) and not the lit exit
		if (flg & (0x04000000 | 0x00000400)) continue;                  // already opened by player or held open
		UINT32 dp = *(const UINT32 *) &ram[e + 4];
		const UINT8 *d = SpikeoutMapPtr(dp, 0x34);
		if (!d) continue;
		float dy = *(const float *) &d[0x0C] - py;
		if (fabsf(dy) > 3.0f) continue;                                 // another floor
		float cx, cz, hx, hz, lx, lz;
		if (!SpikeoutDoorGeom(ram, dp, &cx, &cz, &hx, &hz, &lx, &lz)) continue;
		float dcx = cx - px, dcz = cz - pz, d2 = dcx * dcx + dcz * dcz;
		if (d2 >= bestD) continue;
		// Only intercept if the door is roughly in front of where we are trying to go (or we are right at it)
		if (d2 > 2.25f && dcx * mvx + dcz * mvz <= 0.0f) continue;
		float nx = -lz, nz = lx;
		if (mvx * nx + mvz * nz < 0.0f) { nx = -nx; nz = -nz; }
		bestD = d2; found = true;
		if (d2 > 2.25f) { *dxOut = cx; *dzOut = cz; *pushOut = false; }
		else { *dxOut = cx + nx * 2.5f; *dzOut = cz + nz * 2.5f; *pushOut = true; }
	}
	return found;
}

// Nearest active door (any open/closed state, same floor) within maxD of (px,pz): id, flags, doorway centre and
// unit normal oriented toward (gx,gz). For the "no path" case: the floor grid treats a closed door as a wall, so
// the wall slide ran the bot up and down in front of it (05's start room, 11/08).
static int g_stDoorId = 0; static UINT32 g_stDoorFlg = 0; static float g_stDoorD = -1.0f;   // steer.txt
static int SpikeoutNearestDoor(const UINT8 *ram, float px, float py, float pz, float gx, float gz, float maxD, float *cxO, float *czO, float *nxO, float *nzO, UINT32 *flgO)
{
	UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	if (dw < 0x10000 || dw >= 0x700000) return 0;
	unsigned cnt = *(const UINT16 *) &ram[(dw + 0x800) ^ 2];
	if (cnt > 128) cnt = 0;
	int best = 0; float bestD = maxD * maxD;
	for (unsigned i = 1; i <= cnt; i++)
	{
		UINT32 e = dw + 0x7EC + i * 0x18;
		UINT32 flg = *(const UINT32 *) &ram[e];
		if (!(flg & 0x40000000) && !SpkDoorWalk(ram, i)) continue;                              // not active in this area
		UINT32 dp = *(const UINT32 *) &ram[e + 4];
		const UINT8 *d = SpikeoutMapPtr(dp, 0x34);
		if (!d) continue;
		if (fabsf(*(const float *) &d[0x0C] - py) > 3.0f) continue;     // another floor
		float cx, cz, hx, hz, lx, lz;
		if (!SpikeoutDoorGeom(ram, dp, &cx, &cz, &hx, &hz, &lx, &lz)) continue;
		float d2 = (cx - px) * (cx - px) + (cz - pz) * (cz - pz);
		if (d2 >= bestD) continue;
		float l = sqrtf(lx * lx + lz * lz); if (!(l > 0.01f)) continue;
		float nx = -lz / l, nz = lx / l;
		if ((gx - cx) * nx + (gz - cz) * nz < 0.0f) { nx = -nx; nz = -nz; }   // toward the goal side
		bestD = d2; best = (int) i;
		*cxO = cx; *czO = cz; *nxO = nx; *nzO = nz; *flgO = flg;
	}
	return best;
}

// 11/13 swing doors: a swing door (dtype 0,1,2,5) whose doorway is within maxD and lies between us and the goal
// (we are not yet through, the goal is beyond it). The path search alone never settles there - the leaf turns as it
// is pushed, so the floor grid / wall path / wall slide take turns (02 in area 75's start room: ~400 frames 0.7-1.5
// from Door#3, wn 4/5/6 flipping, the door pass never asked for). Normal is oriented toward the goal.
static bool SpikeoutSwingDoorAhead(const UINT8 *ram, float px, float py, float pz, float gx, float gz, float maxD, float *cxO, float *czO, float *nxO, float *nzO)
{
	UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	if (dw < 0x10000 || dw >= 0x700000) return false;
	unsigned cnt = *(const UINT16 *) &ram[(dw + 0x800) ^ 2];
	if (cnt > 128) cnt = 0;
	float bestD = maxD * maxD; bool any = false;
	for (unsigned i = 1; i <= cnt; i++)
	{
		UINT32 e = dw + 0x7EC + i * 0x18;
		UINT32 flg = *(const UINT32 *) &ram[e];
		if (!(flg & 0x40000000) && !SpkDoorWalk(ram, i)) continue;                              // not active in this area
		UINT32 dp = *(const UINT32 *) &ram[e + 4];
		const UINT8 *d = SpikeoutMapPtr(dp, 0x34);
		if (!d) continue;
		unsigned dtype = d[0x2D ^ 3];
		if (!(dtype <= 2 || dtype == 5)) continue;                      // swing doors only
		if (fabsf(*(const float *) &d[0x0C] - py) > 3.0f) continue;     // another floor
		float cx, cz, hx, hz, lx, lz;
		if (!SpikeoutDoorGeom(ram, dp, &cx, &cz, &hx, &hz, &lx, &lz)) continue;
		float d2 = (cx - px) * (cx - px) + (cz - pz) * (cz - pz);
		if (d2 >= bestD) continue;
		float l = sqrtf(lx * lx + lz * lz); if (!(l > 0.01f)) continue;
		float nx = -lz / l, nz = lx / l;
		float gs = (gx - cx) * nx + (gz - cz) * nz;
		if (gs < 0.0f) { nx = -nx; nz = -nz; gs = -gs; }               // toward the goal side
		if (gs < 0.8f) continue;                                        // goal not beyond the door
		float ps = (px - cx) * nx + (pz - cz) * nz;
		if (ps > 0.3f) continue;                                        // already through
		float w = *(const float *) &d[0x14];
		// No real leaf (width under 0.5): its "normal" means nothing. Area 6 Door#16 (dtype 1, width 0, hinge 18.14/11.94,
		// normal +-x) - the way through is +z at (18.8, 15.0); pushing along x sent all 8 bots into the wall (11/13).
		if (!(fabsf(w) >= 0.5f)) continue;
		float lat = fabsf((px - cx) * nz - (pz - cz) * nx);
		if (lat > 0.5f * fabsf(w) + 1.5f) continue;                    // well off to the side of the doorway
		bestD = d2; any = true;
		*cxO = cx; *czO = cz; *nxO = nx; *nzO = nz;
	}
	return any;
}

// Auto start / continue: should this bot be pressing coin, start and beat right now? The presence mask
// 0x14002C (MSB = node 1) only holds nodes in this node's group, and groups split by game mode, so a
// node still in attract (mode 0x10402C = 6) sees a mask without node 1 once node 1 has started (measured:
// 0 in attract, then 7000000x on node 2). (11/11: "nodes that start without node 1 hang" was the area 95
// intro stall, fixed by the 0x5BD5C patch - any node can host now.) A bot that dies leaves the mask (it
// goes to 0 on 8-link, which also never shows mode 6), so continuing can't rely on the mask: keep pressing
// for 30s from when it died, then give up.
// "Has a human started?" (11/16 night, owner: no external files). Before, human cabinets wrote
// ../human_state_0N.txt and the bots read it (same PC only). Now it goes over the link itself:
//  - every cabinet's own link record (0x140100, 0x300 bytes) is copied to every other cabinet each frame; the
//    other cabinets' records are at *(0x150060 + 4n), n = 1..total-1. +4 is the link state: 1 title / attract,
//    2 character select, 4 in a game (the attract demo is 1, so it never counts as "started").
//  - +0x230..+0x2FF of the record is never used by the game (always 0 in 8 cabinets x 2 save states, no code
//    touches it) and does reach the others (checked: a byte poked at 0x1403F0 on 01 arrived at 02 every frame).
//  - so every frame a bot cabinet writes SPIKEOUT_BOT_MARK at its own +0x2FC and a human cabinet writes 0 there
//    (the game clears the record now and then, e.g. at link start; the next frame puts it back).
//  - a bot treats "some other cabinet in state 2 or 4 without the bot mark" as a human that has started.
// Works across PCs too (the file did not). Continuing after the bot's own death doesn't depend on it.
#define SPIKEOUT_BOT_MARK 0x424F5421u   // "BOT!"
// 11/13 FloorDump=1 (investigating the vanishing floor on 05-08): a coin on any cabinet writes
// ../floordump_req.txt = (sync counter 0x1000A8) + 20; every cabinet polls it and, when its own sync
// counter reaches that value (the same game moment on all linked cabinets), writes floordump_<target>.bin
// (RAM, the emulator-side task shadow, culling/polygon RAM). Save states are not used: data moved out of
// RAM by the 8-player work is not in them. If the counter never gets there (not in a linked game) the
// dump is written anyway after 180 frames.
#ifndef SPK_AI_COPY
static bool g_floorDump = false;
SpkArena g_arena;	// Arena.h: filled when ArenaTest is on
// 12/23 ArenaTest (see Arena.h): the arena's floor and walls written over the stage's own, once per stage load.
volatile bool g_arenaNow = false;
static void ArenaLoad()
{
	FILE *f = fopen("arena/arena.bin", "rb");
	if (!f) { fprintf(stderr, "ArenaTest: no arena/arena.bin - off\n"); return; }
	char mg[4]; UINT32 n[4]; float h[11];
	SpkArena a;
	if (fread(mg, 1, 4, f) == 4 && !memcmp(mg, "ARN1", 4) && fread(n, 4, 4, f) == 4 && fread(h, 4, 11, f) == 11
	    && n[0] <= 8 && n[1] == 256 && n[2] < 100000 && n[3] < 200)
	{
		a.texN = (int) n[0]; a.texSize = (int) n[1]; a.floorY = h[0];
		memcpy(a.rect, h + 1, 16); memcpy(a.cut, h + 5, 24);
		a.walls.resize(n[3] * 6); a.tris.resize(n[2] * 25); a.tex.resize((size_t) n[0] * n[1] * n[1]);
		a.ok = fread(a.walls.data(), 4, a.walls.size(), f) == a.walls.size() && fread(a.tris.data(), 4, a.tris.size(), f) == a.tris.size()
			&& fread(a.tex.data(), 2, a.tex.size(), f) == a.tex.size();
		a.outer = (int) n[3];
		UINT32 k[2];
		if (a.ok && fread(k, 4, 2, f) == 2 && k[0] == 0x414D414Bu && k[1] <= n[3] && fread(a.kamaAt, 4, 3, f) == 3) { a.kama = true; a.outer = (int) k[1]; }
	}
	fclose(f);
	fprintf(stderr, "ArenaTest: arena.bin %s\n", a.ok ? "loaded" : "is broken - off");
	if (a.ok) g_arena = a;
}
// Floor: *(0x106168) = 0x480000: +0 the grid of cell pointers, +8 the wall pointers, +0xC the grid header. A cell's entry =
// { u32 flags | zone, f32 y, nx, ny, nz, u32 -> its walls (u16 numbers, 0xFFFF ends) }, 0xFFFFFFFF ends (0x4FFE8, 0x50CBC).
// The new entries go to 0x560000: the stage buffer, unused by stage 7 (its data ends at 0x54A84C).
static bool ArenaTick(UINT8 *ram)	// true: just written
{
	auto w = [ram](UINT32 a) -> UINT32 & { return *(UINT32 *) &ram[a & 0x7FFFFC]; };
	auto fl = [ram](UINT32 a) -> float & { return *(float *) &ram[a & 0x7FFFFC]; };
	auto h = [ram](UINT32 a) -> UINT16 & { return *(UINT16 *) &ram[(a & 0x7FFFFE) ^ 2]; };
	if (!g_arena.ok) return false;
	const UINT32 H = 0x480000, NEW = 0x560000, NEWEND = 0x5A0000;
	if (ram[0x10402C ^ 3] != 7 || w(0x106168) != H || w(H) != 0x512980 || w(H + 8) != 0x480020 || w(H + 12) != 0x48F880) { g_arenaNow = false; return false; }
	const UINT32 gh = 0x48F880, grid = 0x512980;
	const float gx = fl(gh + 8), gz = fl(gh + 12);
	const int nx = (int) w(gh + 0x18), nz = (int) w(gh + 0x1C);
	if (nx != 278 || nz != 206 || gx != -73.0f || gz != -36.0f) { g_arenaNow = false; return false; }
	const float *R = g_arena.rect;
	const int cx0 = (int) ((R[0] - gx) * 2), cx1 = (int) ((R[2] - gx) * 2), cz0 = (int) ((R[1] - gz) * 2), cz1 = (int) ((R[3] - gz) * 2);
	const UINT32 first = grid + (UINT32) (cz0 * nx + cx0) * 4;
	if (w(first) >= NEW && w(first) < NEWEND) { g_arenaNow = true; return false; }
	// 1. the building's walls off; the doors between its rooms (flags of their own, switched by the game) lose their height
	std::vector<UINT32> freeIds;
	std::vector<bool> off(4096, false);
	for (UINT32 i = 0; i < 4096 && w(0x480020 + i * 4) != 0xFFFFFFFFu; i++)
	{
		const UINT32 p = w(0x480020 + i * 4);
		const float ax = fl(p + 0xC), az = fl(p + 0x14), bx = fl(p + 0x18), bz = fl(p + 0x20);
		if (std::min(ax, bx) < R[0] - 0.01f || std::max(ax, bx) > R[2] + 0.6f || std::min(az, bz) < R[1] - 0.01f || std::max(az, bz) > R[3] + 0.01f) continue;
		if ((w(p) & 0x00FF0000u) == 0x00050000u) continue;	// the way out's gate (both faces) stays the game's
		off[i] = true;
		if (w(p) == 0) freeIds.push_back(i);
		w(p) |= 0x80000000u;
		fl(p + 0x10) = fl(p + 0x1C) = -100.0f; fl(p + 0x24) = fl(p + 0x28) = 0.0f;
	}
	// 2. our walls in the records of plain ones
	const size_t nw = g_arena.walls.size() / 6;
	std::vector<UINT32> ids;
	for (size_t k = 0; k < nw && k < freeIds.size(); k++)
	{
		const float *v = &g_arena.walls[k * 6];
		const UINT32 p = w(0x480020 + freeIds[k] * 4);
		const float dx = v[2] - v[0], dz = v[3] - v[1], L = std::sqrt(dx * dx + dz * dz);
		fl(p + 4) = dz / L; fl(p + 8) = -dx / L;
		fl(p + 0xC) = v[0]; fl(p + 0x10) = v[4]; fl(p + 0x14) = v[1]; fl(p + 0x18) = v[2]; fl(p + 0x1C) = v[4]; fl(p + 0x20) = v[3];
		fl(p + 0x24) = fl(p + 0x28) = v[5];
		w(p) = 0;
		ids.push_back(freeIds[k]);
	}
	// 3. the floor cells: one flat layer of the big hall's zone; each cell's walls = its old ones still on + ours near it
	auto dist = [](float px, float pz, const float *v) {
		const float dx = v[2] - v[0], dz = v[3] - v[1];
		const float t = std::max(0.0f, std::min(1.0f, ((px - v[0]) * dx + (pz - v[1]) * dz) / (dx * dx + dz * dz)));
		return std::sqrt((v[0] + dx * t - px) * (v[0] + dx * t - px) + (v[1] + dz * t - pz) * (v[1] + dz * t - pz)); };
	std::map<std::vector<UINT32>, UINT32> lists;
	UINT32 at = NEW;
	int cells = 0;
	for (int z = cz0; z < cz1; z++)
		for (int x = cx0; x < cx1; x++)
		{
			const UINT32 cp = grid + (UINT32) (z * nx + x) * 4, old = w(cp);
			std::vector<UINT32> l;
			if (w(old) != 0xFFFFFFFFu)
				for (UINT32 q = w(old + 0x14), k = 0; k < 64 && h(q) != 0xFFFF; q += 2, k++)
					if (h(q) < 4096 && !off[h(q)]) l.push_back(h(q));
			for (size_t k = 0; k < ids.size(); k++)
				if (dist(gx + x * 0.5f + 0.25f, gz + z * 0.5f + 0.25f, &g_arena.walls[k * 6]) < 1.9f) l.push_back(ids[k]);
			UINT32 &lp = lists[l];
			if (at + 28 + l.size() * 2 + 8 > NEWEND) break;
			if (!lp)
			{
				lp = at;
				for (UINT32 id : l) { h(at) = (UINT16) id; at += 2; }
				h(at) = 0xFFFF; at += 2;
				if (at & 2) { h(at) = 0xFFFF; at += 2; }
			}
			w(at) = 0x80000101u; fl(at + 4) = g_arena.floorY; fl(at + 8) = 0; fl(at + 12) = 1.0f; fl(at + 16) = 0; w(at + 20) = lp;
			w(at + 24) = 0xFFFFFFFFu;
			w(cp) = at;
			at += 28;
			cells++;
		}
	fprintf(stderr, "ArenaTest: %d cells, %u walls (%u of the building's off), up to %06X, frame %u\n", cells, (unsigned) ids.size(), (unsigned) std::count(off.begin(), off.end(), true), at, g_ppcTraceFrame);
	g_arenaNow = true;
	return true;
}
static UINT32 g_floorDumpTarget = 0;
#define SPIKEOUT_FLOORDUMP_REQ "../floordump_req.txt"
static void SpikeoutFloorDumpRequest(const UINT8 *ram)
{
	UINT32 target = *(const UINT32 *) &ram[0x1000A8] + 20;
	FILE *f = fopen(SPIKEOUT_FLOORDUMP_REQ, "w");
	if (f) { fprintf(f, "%u\n", target); fclose(f); }
}
static bool SpikeoutFloorDumpDue(const UINT8 *ram)
{
	static bool first = true; static UINT32 pending = 0, done = 0, seenFrame = 0;
	if ((g_ppcTraceFrame % 3) == 0 || first)
	{
		unsigned t = 0;
		FILE *f = fopen(SPIKEOUT_FLOORDUMP_REQ, "r");
		if (f) { if (fscanf(f, "%u", &t) != 1) t = 0; fclose(f); }
		if (first) { done = t; first = false; }			// a request left over from an earlier run
		else if (t && t != done && t != pending) { pending = t; seenFrame = g_ppcTraceFrame; }
	}
	if (!pending) return false;
	UINT32 sync = *(const UINT32 *) &ram[0x1000A8];
	if (sync >= pending || g_ppcTraceFrame - seenFrame > 180)
	{
		g_floorDumpTarget = pending; done = pending; pending = 0;
		return true;
	}
	return false;
}

// 11/17 (owner): the games running in the link, for the lobby / the Discord post ("GAME A: STAGE 7, area 75, 6").
// Every cabinet's link record reaches every cabinet: +4 link state (4 = in a game), +0x3C game number (the games of
// GAME SELECT are grouped by it, 0x4AD08), +0x3E stage (= that cabinet's 0x10402C), +0x3F area (= its 0x10402D).
// Own record 0x140100, the others *(0x150060 + 4n), n = 1..total-1, cabinet = self - n (ring). Once a second the
// cabinets in a game are grouped by game number, ordered by their lowest cabinet number (A, B, ...), and kept as
// "stage,area,players;stage,area,players..." ("" = no game). Read by the Firebase status writer (FirebaseMatchingCpp).
static std::mutex g_sessLock;
static std::string g_sessSummary;
std::string SpikeoutSessionSummary()
{
	std::lock_guard<std::mutex> lock(g_sessLock);
	return g_sessSummary;
}
static void SpikeoutSessionTick(const UINT8 *ram)
{
	if (!g_spikeofe8task || (g_ppcTraceFrame % 60) != 0) return;
	unsigned total = ram[0x10065A ^ 3], self = ram[0x10065B ^ 3];
	if (total < 1 || total > 8 || self < 1 || self > total) return;
	struct Game { unsigned id, stage, area, players, firstNode; } games[8];
	int ng = 0;
	for (unsigned n = 0; n < total; n++)
	{
		UINT32 rec = 0x140100;
		if (n)
		{
			rec = *(const UINT32 *) &ram[SpkNodeTab() + 4 * n];
			if (!SpkNodeRecOk(rec)) continue;
		}
		if (ram[(rec + 4) ^ 3] != 4) continue;
		const unsigned id = *(const UINT16 *) &ram[(rec + 0x3C) ^ 2];
		const unsigned node = ((self - 1 + 8 * total - n) % total) + 1;
		int g = 0;
		while (g < ng && games[g].id != id) g++;
		if (g == ng) { games[ng++] = { id, ram[(rec + 0x3E) ^ 3], ram[(rec + 0x3F) ^ 3], 0, node }; }
		games[g].players++;
		if (node < games[g].firstNode) { games[g].firstNode = node; games[g].stage = ram[(rec + 0x3E) ^ 3]; games[g].area = ram[(rec + 0x3F) ^ 3]; }
	}
	std::sort(games, games + ng, [](const Game &a, const Game &b) { return a.firstNode < b.firstNode; });
	std::string out;
	for (int g = 0; g < ng; g++)
	{
		char buf[32];
		snprintf(buf, sizeof(buf), "%s%u,%u,%u", g ? ";" : "", games[g].stage, games[g].area, games[g].players);
		out += buf;
	}
	std::lock_guard<std::mutex> lock(g_sessLock);
	if (out != g_sessSummary)
		InfoLog("Session summary: \"%s\" (own link state %u)", out.c_str(), (unsigned) ram[0x140104 ^ 3]);
	g_sessSummary = out;
}

// 12/02 (owner): boss lure. The boss handler that got its boss to the lure point writes (boss slot + 1) into its own link
// record +0x2D8 (sent to every cabinet; the game never reads +0x230..+0x2FF), so the others know that boss is taken.
#endif
static UINT32 g_lureMark = 0;
static const bool kLowHpLogic = false;   // 12/03 (owner): the rules for our own low HP are stopped (true = back: 100 and 150)
static const int kLowHp150 = kLowHpLogic ? 150 : 0;
static const int kAllyLowHp = 100;       // an ally's low HP (helping it): not part of that
static const int kLowHp = kLowHpLogic ? 100 : 0;   // 12/02 (owner, 11th): the low-HP line of the bot rules (was 150)
static int g_lowTeam = -1;
static bool g_selfInv = false;   // 12/02 (owner, a/c): getting up, or invincible after it (more than 20 frames left)
static bool g_veryLow = false;   // 12/02 (owner, 12th): HP 50 or less and not everyone low - no fighting, only getting away
static bool g_helpLow = false;
static bool g_aiToAlly = false;   // 12/02 (owner, 29th): this frame, walking to the healthiest ally (a75 182)
static bool g_vlDash = false;   // 12/02 (owner, 15th): HP 50 or less with an enemy on us within 1.5 - dash away (no Shift)
static int g_lureGiveUp = -1;   // 12/02 (owner, 13th): a boss we gave up luring (it did not come within 4 in 5 s)
static bool g_lowGather = false; static float g_lowGX = 0.0f, g_lowGZ = 0.0f;   // 12/02 (owner, 13th): everyone low, no lone enemy - all to one safe spot   // 12/02 (owner, 12th): a waiting boss handler off to an enemy on a low-HP ally   // 12/02 (owner, 9th): HP 150 or less, 2+ low players, one fry round us - all of us on it (its slot)
#ifndef SPK_AI_COPY
static void SpikeoutP1StateTick(UINT8 *ram)   // every frame: mark (bot) or unmark (human) our own link record
{
	if (g_spikeofe8task && !g_satClone.on) *(UINT32 *) &ram[0x140100 + 0x2D8] = g_lureMark;
	// 12/05 (owner: the name over our own player was missing, joined from the lobby): a netlink client runs the slot's
	// game as a clone and skipped the name - it writes its Discord name into the slot's own record too (the host writes
	// the same name there from the session, so both stay alike)
	if (g_spikeofe8task && g_satClone.on && s_linkNameClient)
	{
		std::string nm; uint8_t av[25];
		{
			std::lock_guard<std::mutex> lk(s_linkNameMx);
			nm = s_linkName;
			memcpy(av, s_linkAv, sizeof(av));
		}
		*(UINT32 *) &ram[0x140100 + 0x23C] = 0x4E414D31u;   // "NAM1"
		for (unsigned i = 0; i < 128; i++)
			ram[(0x140100 + 0x240 + i) ^ 3] = i < nm.size() ? (UINT8) nm[i] : 0;
		for (unsigned i = 0; i < 25; i++)
			ram[(0x140100 + 0x2DC + i) ^ 3] = av[i];   // 12/11: the Discord avatar
	}
	if (g_satClone.on || (!g_spikeofe8task && !g_spikeoutAI)) return;   // 11/20: the satellite clone keeps the followed node's mark
	bool bot = g_spikeoutAI && !SpkHumanHere();   // a streaming client that took this slot is a human
	*(UINT32 *) &ram[0x140100 + 0x2FC] = bot ? SPIKEOUT_BOT_MARK : 0;
	if (!g_spikeofe8task) return;   // the original game: only the mark (the bots look for a human that has started)
	// 12/05: our player's name (a bot: none - the others show "<character>_BOT")
	std::string nm; uint8_t av[25] = {};
	if (!bot)
	{
		std::lock_guard<std::mutex> lk(s_linkNameMx);
		nm = s_linkName;
		memcpy(av, s_linkAv, sizeof(av));
	}
	*(UINT32 *) &ram[0x140100 + 0x23C] = 0x4E414D31u;   // "NAM1"
	for (unsigned i = 0; i < 128; i++)
		ram[(0x140100 + 0x240 + i) ^ 3] = i < nm.size() ? (UINT8) nm[i] : 0;
	for (unsigned i = 0; i < 25; i++)
		ram[(0x140100 + 0x2DC + i) ^ 3] = av[i];   // 12/11: the Discord avatar (a bot: none)
}
#endif
static bool SpikeoutP1Started(const UINT8 *ram)   // a human on another linked cabinet has started
{
	unsigned total = ram[0x10065A ^ 3];
	if (total > 8) total = 8;
	for (unsigned n = 1; n < total; n++)
	{
		UINT32 rec = *(const UINT32 *) &ram[SpkNodeTab() + 4 * n];
		if (!SpkNodeRecOk(rec)) continue;   // the records live at 0x150400 + k*0x300
		unsigned st = ram[(rec + 4) ^ 3];
		UINT32 mark = *(const UINT32 *) &ram[rec + 0x2FC];
		if ((st == 2 || st == 4) && mark != SPIKEOUT_BOT_MARK) return true;
	}
	return false;
}
// 11/21 (owner): every cabinet a bot -> cabinet 01 starts on its own, the other bots join once it has started. "Every
// cabinet a bot" = every other cabinet's link record is there and carries the bot mark (a LOCAL cabinet, or a STREAM
// slot - AIPlayer 0, no mark - makes it false: then the bots wait for that human as before). Held 3 s in a row before
// 01 presses Start (the records of the others arrive a little after the link comes up).
static bool SpikeoutAllBots(const UINT8 *ram)
{
	unsigned total = ram[0x10065A ^ 3];
	if (total > 8) total = 8;
	for (unsigned n = 1; n < total; n++)
	{
		UINT32 rec = *(const UINT32 *) &ram[SpkNodeTab() + 4 * n];
		if (!SpkNodeRecOk(rec)) return false;   // not there yet
		if (*(const UINT32 *) &ram[rec + 0x2FC] != SPIKEOUT_BOT_MARK) return false;
	}
	return true;
}
static bool SpikeoutAnyStarted(const UINT8 *ram)   // another cabinet (bot or not) is at the character select / in a game
{
	unsigned total = ram[0x10065A ^ 3];
	if (total > 8) total = 8;
	for (unsigned n = 1; n < total; n++)
	{
		UINT32 rec = *(const UINT32 *) &ram[SpkNodeTab() + 4 * n];
		if (!SpkNodeRecOk(rec)) continue;
		unsigned st = ram[(rec + 4) ^ 3];
		if (st == 2 || st == 4) return true;
	}
	return false;
}
// 11/24 (owner): every LINKED cabinet a bot (a 4-link looks at 01-04 only: the ring's own count) -> each bot keeps
// watching (only while it is out of a game - this is asked from the attract / title only) whether a game is there:
// a game (another cabinet at the character select / in a game) -> join it; no game for a while -> start one. Each
// bot starts after 3 s of "no game" (the records of the others arrive a little after the link comes up), all at
// the same time - separate cabinets starting together make one game (owner, 11/24: no stagger). With any cabinet that is not a bot in the link, the bots only
// join once such a cabinet has started (SpikeoutP1Started, as before).
static bool SpikeoutAllBotStart(const UINT8 *ram, unsigned node)
{
	static UINT32 since = 0;
	if (!SpikeoutAllBots(ram)) { since = 0; return false; }
	if (SpikeoutAnyStarted(ram)) { since = 0; return true; }   // a game is there: join it
	if (!since) since = g_ppcTraceFrame ? g_ppcTraceFrame : 1;
	(void) node;
	return g_ppcTraceFrame - since >= 180u;   // no game for 3 s: start (every bot at once - they make one game)
}

static bool SpikeoutAIWantsStart(const UINT8 *ram)
{
	static bool played = false;
	static bool leftGame = false;             // 12/31 BotContinue = 0: beaten and out, until that game is over for everybody
	static UINT32 deadSince = 0;
	unsigned node = ram[0x10065B ^ 3];
	if (node < 1 || node > 8) return false;   // 01 too when it is an AI (11/09)
	if (ram[0x10402D ^ 3] == SPIKEOUT_AREA_GATE_PASSAGE)   // gate passage (area 36): no continue either - and the
	{                                                      // 30s continue window is paused, not used up meanwhile
		static UINT32 lastFrozen = 0;
		if (deadSince && g_ppcTraceFrame != lastFrozen) deadSince++;
		lastFrozen = g_ppcTraceFrame;
		return false;
	}
	UINT32 mask = *(const UINT32 *) &ram[0x14002C];
	unsigned mode = ram[0x10402C ^ 3];
	bool hasSelf = (mask & (0x80000000u >> (node - 1))) != 0;
	const bool ownPlay = ram[0x140104 ^ 3] == 2 || ram[0x140104 ^ 3] == 4;
	if (leftGame && !ownPlay && !SpikeoutAnyStarted(ram)) { leftGame = false; played = false; }   // nobody plays any more: the next game counts
	if (SpikeoutAttract(ram))   // attract (stage id 6 outside a game; the real Shipyard is also 6)
	{
		played = false;
		if (leftGame) return false;
		return hasSelf && (SpikeoutP1Started(ram) || SpikeoutAllBotStart(ram, node));   // a human on any cabinet has started (11/11: was 01 only; 11/16: from the link records, no file); 11/21: all bots -> 01 starts
	}
	UINT32 rob = 0x1A0000 + (node - 1) * 0x4000;
	int energy = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2];
	if ((*(const UINT32 *) &ram[rob + 0x00] & 1) && energy > 0 && SpikeoutInStage(ram))   // alive AND in a live stage (ignore stale Rob during attract/join)
	{
		if (hasSelf) played = true;
		deadSince = 0; leftGame = false;
		return false;
	}
	if (played)                                   // was in play
	{
		// 11/22 (user; ai.txt 03 17:45): TIME OVER - our own timer ran out with HP left (460): the own link state went back
		// to 1 (title) while the Rob still shows us alive, and we waited for ever. Own link state 1 after playing = our game
		// is over: continue (rejoin) as after a death, our own stale Rob not counted as "anyone".
		const bool timeOver = ram[0x140104 ^ 3] == 1;
		if (energy > 0 && !timeOver) { deadSince = 0; return false; }   // still has HP: an area-move cutscene / gate transition / brief invuln, NOT a death - just wait, don't mash continue
		if (!deadSince) deadSince = g_ppcTraceFrame;        // real death (HP gone) or time over
		if (!g_botContinue) { leftGame = true; return false; }   // 12/31 (owner): BOT CONTINUE off: no continue, out of the game as in SOLO
		// Continue while anyone (01-08) is still in the game session (11/09): a player alive in a stage. With
		// nobody left, the old 30s window from our death.
		bool anyone = false;
		if (!SpikeoutAttract(ram) && mode >= 1 && mode <= 7 && mode != 2)
		{
			unsigned pcnt = ram[0x10065A ^ 3]; if (pcnt > 8) pcnt = 8;
			for (unsigned i = 0; i < pcnt && !anyone; i++)
			{
				if (timeOver && i == node - 1) continue;   // 11/22: our own Rob is stale after a time over
				UINT32 r = 0x1A0000 + i * 0x4000;
				if ((*(const UINT32 *) &ram[r] & 1) && (short) *(const UINT16 *) &ram[(r + 0x3F02) ^ 2] > 0) anyone = true;
			}
		}
		if (anyone || g_ppcTraceFrame - deadSince < 1800) return true;
		played = false;
		return false;
	}
	if (leftGame) return false;
	return hasSelf && (SpikeoutP1Started(ram) || SpikeoutAllBotStart(ram, node));   // join only once a human has started (the mask alone is just "link up"); 11/21: or all bots
}

static UINT32 g_aiContT0 = 0;    // 11/15: start frame of the current continue attempt (0 = not continuing); the coin / Start timing
static int g_aiLogTarget = -1;   // for ai.txt
// 11/25 (owner): the attacks are gone - the bot walks in to 1.5 (engaged out to 2.5) and only turns to its target there.
// 11/17 (user, log 18:31): B-B mostly went out at 2.0-2.5 and missed (hit 6-18% there, up to 40% nearer) - walk in to
// 1.5 (was 2.5), the attack range held out to 2.5 (was 3.5).
// 11/25 (owner, 2nd): the attack range is 1 (in and out) - the bot walks in to 1, faces it, then Shift + b-b (below).
static int g_aiBotSt = 0; static UINT32 g_aiBotStF = 0;   // 11/25: the attack states 0 / 1 / 2 (back from before today)
static bool g_aiDnKeep = false;    // 11/25: our downed target is kept (no other enemy within 3) - see the target search
static int g_aiBossDownSlot = -1;   // 11/25: our boss target that is down (kept while it is down / getting up)
static bool g_aiBossDownWait = false;  // 11/25: waiting for that boss to get up (no other enemy within 2)
static const bool kBossLure = false;   // 12/29 (owner): a boss first in every stage - no luring it away from the small fry any more (true = back)
static int g_lureRole = 0, g_lureBoss = -1;      // 12/02 (owner): boss lure - 0 none, 1 taking our boss to the lure point, 2 there (fixed)
static float g_lureX = 0.0f, g_lureZ = 0.0f;
static int g_pgMode = 0, g_pgSlot = -1, g_pgPh = 0; static UINT32 g_pgF = 0;   // 12/02: dizzy boss - 1 grab / 2 C charge; phase 0 go, 1 face, 2 hold, 3 let go
static bool g_aiForceC2 = false;   // 11/25: the evade asks for B+C - B now
static bool g_aiAfterEv = false;   // 11/25: the evade just ended - the next combo pick is 50% combo 2 (B+C - B)
static bool g_aiRiseHold = false;  // 11/25: C held while that target gets up (rise)
static bool g_aiForceC6 = false;   // 12/01: the kept downed target gets up (rise) - combo 6 now
static UINT32 g_aiBossDashUntil = 0;   // 11/25: dashing away from a boss after us that turned MUT
static UINT32 g_aiSpecOkUntil = 0;   // 12/02 (owner, Ⓥ): B+C+J allowed until this frame (a planned special is running)
static UINT32 g_aiSpecNext = 0;    // 11/13: next frame a special may be used again (3 s after the last); 11/25: grab specials only
static const float AI_ENG_IN2 = 4.0f, AI_ENG_OUT2 = 4.0f, AI_FACE30 = 0.5236f;   // 2^2, 2^2, 30 deg (11/25: the range by the target 2; was 3, 4, 2)
static bool g_aiTgtOnMe = false;  // 11/13: our target was picked because it is after us (enemy +0x32E4 = our Rob); steer.txt onme=
static bool g_aiItemSeek = false;   // 11/17: going for an item this frame (top priority: no back-off, no boss escape over it)
static bool g_aiWeaponPress = false;   // 11/17: standing on a weapon to pick up: B+C (pulsed) this frame
// 11/17 (user, log 23:02): chairs / tables are there from the start and can't be stood on, only picked up - the bots
// stopped 0.6-1.4 from them and never got the B+C in (it waited for 0.6 / 0.8). The human picked things from 0.6-1.3.
// Close enough to press B+C: within 1.3, or within 2.0 and no nearer for 18 frames (bumped into it). Per caller (k).
static bool SpikeoutPickReach(int k, int idx, float d2, float ox, float oz)
{
	// 4th (user: "it moves in jerks - just walk straight at it and press"): the press 24 / walk 18 turns and the
	// stalled / pushing checks are gone. Within 2.0 the caller keeps the lever on the thing and pulses B+C.
	// 5th (11/18, user): the pick-up input is lever DOWN + B+C standing on the thing, whatever the camera. Within 1.3
	// (the human took them from 0.6-1.3): the press frames send DOWN + B+C, the others walk at it.
	(void) k; (void) idx; (void) ox; (void) oz;
	return d2 < 1.69f;
}
// Height check in attack range: an enemy within 1.5 units on the ground plane but more than AI_HEIGHT_GAP
// above or below us (another floor, a ledge, the stairs' other end) can't be hit. Held for
// AI_HEIGHT_HOLD frames (so a jump doesn't count), it is dropped as a target for AI_HEIGHT_EXCL frames (10 s).
#define AI_HEIGHT_GAP   2.0f
#define AI_HEIGHT_HOLD  15u
#define AI_HEIGHT_EXCL  600u
static UINT32 g_aiHeightExclUntil[20];
// 11/11: only enemies on another level left (none we can reach). Then, in an area with a wait spot, go and wait
// there instead of standing under them, so they come down to us (area 47: tall room, enemies stay right above).
static bool g_aiOtherLevelOnly = false;
struct SpikeoutWaitSpot { unsigned area; float x, z; };
static const SpikeoutWaitSpot s_waitSpots[] = {
	// 11/28 (owner): the area 47 wait spot (-49.557, -66.624, recorded 11/11, y -5.87) is removed - area 47 now runs the
	// marathon route instead, and the two collided.
	// 11/28 (owner): area 41 (the same room as 47, same scripts 0xBCD4C / 0xBCE20) too - its wait spot is removed, it runs
	// the area 47 marathon route. No wait spot is left; the entry below matches no area (keeps the table non-empty).
	{ 0xFFFFu, 0.0f, 0.0f },
};
static float g_aiLogDy = 0.0f;
static float g_aiLogPy = 0.0f;      // ai.txt py=: own height
// steer.txt (AIPlayerLog=1, every frame in play, 11/08): camera forward, the world direction asked for, the
// stick bits sent and the move actually made - to see whether the lever goes the wrong way when the camera swings.
static bool g_stValid = false;
static float g_stFx = 0, g_stFz = 0, g_stDx = 0, g_stDz = 0, g_stTx = 0, g_stTz = 0;
static float g_stCamY = 0, g_stCamM = 0, g_stCamPitch = 0;   // 11/13 steer.txt: camera y, horizontal length of (interest - camera), pitch (deg, - = looking down)
static int g_stFstate = 0, g_stStucks = 0, g_stMode = 0, g_stGate = 0, g_stDash = 0;
static UINT32 g_stMyAct = 0; static float g_stFaceErr = -1.0f;   // 11/17 steer.txt: own action (Rob +0x38), target off our facing (deg, -1 unknown)
static UINT32 g_wpJumpUntil = 0;   // area 53 route: big jump (dash + Jump) at the last point (11/08)
// Jump-kick spots (11/08): every line of ../waypoints.txt (the file the coin-press recorder appends to) is a spot
// where the bots do the running big jump kick - recorded at doors / gates they miss or can't open. The file is
// re-read every second, so a spot recorded in play works straight away. Area 53 (its own climb route) is left out.
// A spot is used: (a) when the bot jump-kicks a gate / door within 6 of it - the kick goes at the spot instead;
// (b) with no enemy and nothing else to do in its area, on our level (within 4 in y) - the bot goes there and
// kicks. Done for this visit to the area once the area flags change during the kicks there.
// Gate passed = the camera changed (11/09): once a bot has jump-kicked a gate / door, the first change of its
// camera (camar or camsar) while it is within 8 of that gate means it went through - measured: area 75 Door#1,
// 86 Door#13, area 4 Door#9 / #45, area 6 Door#16, 150-500 frames after the kick. That gate is then done for this
// visit to the area (no more going back to it); reset on an area change. The game's own flags still count too.
static unsigned g_cpArea = ~0u, g_cpCam = ~0u; static float g_cpKx = 1e9f, g_cpKz = 1e9f; static bool g_cpKicked = false;
static float g_cpBx = 0.0f, g_cpBz = 0.0f;   // where we stood at the kick (11/10: passed = past the gate, see below)
static std::vector<std::pair<float, float> > g_cpPassed;
static bool SpikeoutGatePassedCam(float x, float z)
{
	for (const std::pair<float, float> &p : g_cpPassed)
		if ((p.first - x) * (p.first - x) + (p.second - z) * (p.second - z) < 25.0f) return true;
	return false;
}
struct SpikeoutWpKick { unsigned area; float x, y, z; };
static std::vector<SpikeoutWpKick> g_wpk;
// Mall area 44 hidden route (11/10): when the pick is the heavy door D#5 (the other way is the A+B gate wall at
// S#12), the bots follow the area 44 lines of ../waypoints.txt in file order: Beat Door#11/#12 open (it takes two
// hits) at the point nearest them, walk on through the auto doors #9/#10, and from the last point the usual jump kick
// at D#5. No area 44 points recorded: straight at D#5 as before.
// 11/11: hard-coded from the three area 44 points recorded on 11/11 (file area 44 lines are no longer used).
static const SpikeoutWpKick s_r44Fixed[] = {
	{ 44, -20.908f, -6.930f,  2.818f },   // in front of Door#11/#12 (Beat them open)
	{ 44, -12.048f, -6.838f,  8.582f },   // on through the auto doors #9/#10
	{ 44,  -6.347f, -7.079f, -8.510f },   // last point: jump kick at D#5
};
static std::vector<SpikeoutWpKick> g_r44(s_r44Fixed, s_r44Fixed + sizeof(s_r44Fixed) / sizeof(s_r44Fixed[0]));
static std::vector<bool> g_wpkDone;
static UINT32 g_wpkChkF = ~0u; static unsigned g_wpkArea = ~0u;
static std::vector<char> g_wpkRaw;
// 12/05 (owner): the area 27 keep-out circle (s_koPts: -40.739, -36.874, radius 3) - a recorded spot inside it is no jump-kick spot
// (its own line is in waypoints.txt; the bots would run at it for ever).
static bool SpkWpkKeepOut(const SpikeoutWpKick &w)
{
	const float dx = w.x + 40.739f, dz = w.z + 36.874f;
	return w.area == 27 && dx * dx + dz * dz < 9.0f;
}
static void SpikeoutWpKickLoad()
{
	if (g_wpkChkF != ~0u && g_ppcTraceFrame - g_wpkChkF < 60) return;
	g_wpkChkF = g_ppcTraceFrame;
	std::vector<char> raw;
	if (FILE *f = fopen(SPIKEOUT_WAYPOINT_FILE, "rb"))
	{
		char buf[4096]; size_t n;
		while ((n = fread(buf, 1, sizeof(buf), f)) > 0 && raw.size() < (1u << 20)) raw.insert(raw.end(), buf, buf + n);
		fclose(f);
	}
	if (raw == g_wpkRaw) return;
	g_wpkRaw = raw;
	std::vector<SpikeoutWpKick> v;
	raw.push_back(0);
	for (const char *p = raw.data(); *p; )
	{
		const char *e = strchr(p, '\n');
		SpikeoutWpKick w;
		if (sscanf(p, "area=%u x=%f y=%f z=%f", &w.area, &w.x, &w.y, &w.z) == 4 && w.area != 53 && w.area != 44 && w.area != 47) v.push_back(w);
		if (!e) break;
		p = e + 1;
	}
	g_wpk = v; g_wpkDone.assign(v.size(), false);
	printf("[WPKICK] %u spot(s) loaded, area 44 route %u point(s)\n", (unsigned) v.size(), (unsigned) g_r44.size());
}

// 11/26 (owner): area 40 marathon mode - see the target search in SpikeoutAIInputBits.
static bool g_marOn = false; static float g_marX = 0.0f, g_marZ = 0.0f;
// 12/03 (owner, test - to work on the evading): the only attack is B-B (combo 8); landed or not, then Shift + the lever away from
// the target until 1.8 away. 2nd: and throws - the back grab, walking into a dizzy boss (no C charge), the usual hold handling.
// No other combo, dash attack, special, charge, juggle, throw of a thing, Linda's front-hold sequence. false = the usual attacks.
// 3rd (owner, 12/03): in to 1.2, then B-B. 4th (owner, "B-B with the lever at the target first"): the lever stays at the target, no
// Shift, all the way in and through the B-B (near enough that grabs it by itself); no waiting for a grab, no ending the dash first.
// After the B-B: an enemy after us within 3 - back to 1.8; nobody after us - on at the target. An attack (ATK) of one after us:
// out of it as before (cntMode 2).
// 5th (owner: "no ATK on it, a boss too - B-B"; "it goes round behind it instead"): evading / going round only from an attack that is out
// (ATK; small fry: between the hits of its combo too), not from one that is only in the input queue, not from another enemy merely
// being near, and no going round to a target's back for the grab.
// 12/03 (owner, later: "merge this evade into the logic from before"): the test is over - the usual attacks are back (false);
static const bool kTestBB = false;
// and the evade of the test stays in place of the older ones: those wait, hold outside or judge (cntMode 1-4, 6, the boss back-off 162, the
// boss dash 140 / 141, the crowd evade 127) - see SpkFleeOnly.
static const bool kNewEv = true;
static bool g_a30GatePri = false;     // 12/06 (owner): area 30 (Route3 DIRECT) - the last marathon point reached: the gate first for the rest of the visit
static const bool kMarathon = true;    // 12/03 (owner): off for a while; 12/05 (owner): back, in every area (false = off)
// 12/05 (owner): an enemy within 1 of us on the marathon: attack it (the usual attacks), the marathon goes on. The slot being attacked
// (-1 none); meanwhile g_marOn is off for the rest of the AI and is put back at the start of the next frame.
static int g_marHit = -1;
static int g_aiCbPat = -1;             // the combo that is running (-1 none)
static int g_stkPh = 0;                // 12/03 (owner): stuck avoidance - 0 off, 1 going to the spot 10 away, 2 waiting there (uses g_marOn / X / Z)
// 11/29 (owner, area 38 anew): g_a38Mv 0 off, 1 dash to (g_a38X, g_a38Z), 4 walk there, 6 lever neutral + g_a38Btn
static int g_a38Mv = 0; static float g_a38X = 0.0f, g_a38Z = 0.0f; static UINT8 g_a38Btn = 0;
// 7 = the lever toward (g_a38X, g_a38Z) + g_a38Btn (the throw); g_a38NoHit: fighting RYUJI but a small fry is close - no B / C
static bool g_a38NoHit = false;
static bool g_a38On = false;   // 12/05: the script runs this frame (RYUJI / KEISER is out)
static int g_aiLogA75 = 0;   // for ai.txt: 0 none, 2..5 start-room Door#2..5, 9 going to the area's exit (ROM table), 10 at it
static int g_aiLogEhp = -1;
static UINT32 g_aiLogArflg = 0;   // for ai.txt: area flags (0x60 = gate open)   // for ai.txt: enemy slot assigned to this bot (-1 = none: shares its nearest)
// gatelog.txt (AIPlayerLog=1, 11/09): every change of a door's or shutter's state bits, the area flags and the
// camera (camar / camsar, with our position) on this cabinet, to see
// whether a door opened by one node shows as open on the others (thought: nodes 0-3 sync, 4-7 don't).
// Doors: *(0x10411C)+0x7EC+id*0x18 - 0x40000000 placed, 0x00800000 arrow lit, 0x04000000 gone through, 0x400 held open.
// Shutters: *(0x104514)+0x18+id*0x1C - 0x40000000 placed, 0x00020000 arrow lit, 0x00040000 attackable, 0x08000000 broken.
static void SpikeoutGateFlagLog(const UINT8 *ram, unsigned node)
{
	static UINT32 pd[130], ps[100]; static unsigned pArea = ~0u, pCamar = ~0u, pCamsar = ~0u; static UINT32 pArflg = 0; FILE *&f = g_gateLogF;   // 11/18: shared with SpikeoutGateNote
	unsigned area = ram[0x10402D ^ 3];
	UINT32 fs = *(const UINT32 *) &ram[0x10413C] & 0x7FFFFF;
	UINT32 arflg = (fs >= 0x10000 && fs < 0x7FF000) ? *(const UINT32 *) &ram[fs + 0x284] : 0;
	if (!f) { f = fopen("gatelog.txt", "w"); if (!f) return; }
	bool fresh = area != pArea;
	if (fresh || arflg != pArflg) fprintf(f, "f=%u id=%u area=%u arflg %08X -> %08X\n", g_ppcTraceFrame, node - 1, area, pArflg, arflg);
	UINT32 cam = *(const UINT32 *) &ram[0x104150] & 0x7FFFFF;   // camera: +0xC0 camar, +0xC1 camsar (11/09)
	if (cam >= 0x10000 && cam < 0x7FF000)
	{
		unsigned camar = ram[(cam + 0xC0) ^ 3], camsar = ram[(cam + 0xC1) ^ 3];
		if (fresh || camar != pCamar || camsar != pCamsar)
			fprintf(f, "f=%u id=%u area=%u camar %u -> %u camsar %u -> %u p=(%.2f,%.2f,%.2f)\n", g_ppcTraceFrame, node - 1, area,
			        pCamar, camar, pCamsar, camsar, *(const float *) &ram[0x1A0000 + (node - 1) * 0x4000 + 0x380],
			        *(const float *) &ram[0x1A0000 + (node - 1) * 0x4000 + 0x384], *(const float *) &ram[0x1A0000 + (node - 1) * 0x4000 + 0x388]);
		pCamar = camar; pCamsar = camsar;
	}
	UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	if (dw >= 0x10000 && dw < 0x700000)
	{
		unsigned cnt = *(const UINT16 *) &ram[(dw + 0x800) ^ 2]; if (cnt > 128) cnt = 0;
		for (unsigned i = 1; i <= cnt; i++)
		{
			UINT32 v = *(const UINT32 *) &ram[dw + 0x7EC + i * 0x18];   // 11/10: every bit (was & 0x44800400)
			if (!fresh && v != pd[i]) fprintf(f, "f=%u id=%u area=%u Door#%u %08X -> %08X%s%s%s%s\n", g_ppcTraceFrame, node - 1, area, i, pd[i], v,
			                                  (v & ~pd[i] & 0x01000000u) ? " +SHINE" : "", (pd[i] & ~v & 0x01000000u) ? " -SHINE" : "",
			                                  (v & ~pd[i] & 0x00008000u) ? " +BROKEN" : "", (pd[i] & ~v & 0x00008000u) ? " -BROKEN" : "");
			pd[i] = v;
		}
	}
	UINT32 sw = *(const UINT32 *) &ram[0x104514] & 0x7FFFFF;
	if (sw >= 0x10000 && sw < 0x700000)
	{
		unsigned cnt = ram[(sw + 0x10) ^ 3]; if (cnt > 96) cnt = 0;
		for (unsigned i = 0; i < cnt; i++)
		{
			UINT32 v = *(const UINT32 *) &ram[sw + 0x18 + i * 0x1C];   // 11/10: every bit (was & 0x48060000)
			if (!fresh && v != ps[i]) fprintf(f, "f=%u id=%u area=%u Shutter#%u %08X -> %08X%s%s%s%s\n", g_ppcTraceFrame, node - 1, area, i, ps[i], v,
			                                  (v & ~ps[i] & 0x01000000u) ? " +SHINE" : "", (ps[i] & ~v & 0x01000000u) ? " -SHINE" : "",
			                                  (v & ~ps[i] & 0x00008000u) ? " +BROKEN" : "", (ps[i] & ~v & 0x00008000u) ? " -BROKEN" : "");
			ps[i] = v;
		}
	}
	// GW (11/10): gate walls (0x10000 with A 0x20000 / B 0x40000) whose flags change - to see a gate wall go off when
	// it is broken (SpikeoutGateWallOpen relies on it).
	{
		static UINT32 gwPrev[8192]; static UINT32 gwList = 0;
		UINT32 wt = WnWallList(ram);
		bool reinit = fresh || wt != gwList; gwList = wt;
		for (int i = 0; wt && i < 8192 && wt + (i + 1) * 4 <= 0x800000; i++)
		{
			UINT32 wp = *(const UINT32 *) &ram[wt + i * 4];
			if (wp == 0xFFFFFFFFu) break;
			wp &= 0x7FFFFF;
			if (wp < 0x10000 || wp + 0x2C > 0x800000) break;
			UINT32 fl = *(const UINT32 *) &ram[wp];
			if ((fl & 0x00010000u) && (fl & 0x00060000u) && !reinit && fl != gwPrev[i])
				fprintf(f, "f=%u id=%u area=%u GateWall#%d %08X -> %08X at (%.2f,%.2f)-(%.2f,%.2f)\n", g_ppcTraceFrame, node - 1, area, i, gwPrev[i], fl,
				        *(const float *) &ram[wp + 0x0C], *(const float *) &ram[wp + 0x14], *(const float *) &ram[wp + 0x18], *(const float *) &ram[wp + 0x20]);
			gwPrev[i] = fl;
		}
	}
	// SC (11/10): fa_scenario fields, to find "BREAK THE GATE", the screen arrow and "gate opened". Each change is
	// logged (new bits +, cleared bits -) with our position; the whole set once on entering an area (base).
	if (fs >= 0x10000 && fs < 0x7FF000)
	{
		static const struct { UINT16 off; const char *name; } scf[] =
		{
			{ 0x020, "flag0" }, { 0x024, "flag1" }, { 0x028, "flag2" }, { 0x02C, "flag3" },
			{ 0x030, "flag4" }, { 0x034, "flag5" }, { 0x038, "flag6" }, { 0x03C, "flag7" },
			{ 0x19C, "gflg" },
			{ 0x220, "G01-02" }, { 0x224, "G03-04" }, { 0x228, "G05-06" }, { 0x22C, "G07-08" },
			{ 0x230, "G09-10" }, { 0x234, "G11-12" }, { 0x238, "G13-14" }, { 0x23C, "G15-16" },
			{ 0x240, "gflgo" },
			{ 0x244, "a00-03" }, { 0x248, "a04-07" }, { 0x24C, "a08-11" }, { 0x250, "a12-15" },
			{ 0x288, "STflg" }, { 0x2A8, "gflgt" }, { 0x2D4, "DFSUM/ALara" }, { 0x39C, "DIcnd" },
		};
		const unsigned NSC = sizeof(scf) / sizeof(scf[0]);
		static UINT32 pv[32]; static bool scInit = false;
		const UINT32 me = 0x1A0000 + (node - 1) * 0x4000;
		float mx = *(const float *) &ram[me + 0x380], mz = *(const float *) &ram[me + 0x388];
		if (fresh || !scInit)
		{
			fprintf(f, "f=%u id=%u area=%u SC base", g_ppcTraceFrame, node - 1, area);
			for (unsigned k = 0; k < NSC; k++) { pv[k] = *(const UINT32 *) &ram[fs + scf[k].off]; fprintf(f, " %s=%08X", scf[k].name, pv[k]); }
			fprintf(f, "\n");
			scInit = true;
		}
		else for (unsigned k = 0; k < NSC; k++)
		{
			UINT32 v = *(const UINT32 *) &ram[fs + scf[k].off];
			if (v != pv[k])
				fprintf(f, "f=%u id=%u area=%u SC +%03X %s %08X -> %08X (+%08X -%08X) p=(%.2f,%.2f)\n", g_ppcTraceFrame, node - 1, area,
				        scf[k].off, scf[k].name, pv[k], v, v & ~pv[k], pv[k] & ~v, mx, mz);
			pv[k] = v;
		}
	}
	pArea = area; pArflg = arflg;
	fflush(f);
}
static bool g_lindaSeqOn = false;   // 11/30: Linda's front-hold sequence is running (set at the end of SpikeoutAIInputBits)
// 12/02 (owner): an enemy is gone for the bot (all its checks) only when it is off (Rob +0 bit 1 clear) or has HP 0 with
// DOWN (0x00020000), LIE (down_pose 0x00008000) and KAM (kamae 0x00400000) all on in mot_kind (+0x44). HP 0 otherwise
// (e.g. DOWN + AIR, still flying) counts as alive.
// 12/02 (owner, 21st): the attacks rebuilt from the owner's combo list and beginner guide - per character a fry list,
// a boss list (no BBBBBB>C4 on a boss: C3 first), and for all a list when enemies are grouped (2+ live within 3 of us:
// the sweep B+C_B, BB>BBB>C3 to stun). A combo = button holds { from, to (not included), buttons }; the lever goes to
// the target. B 0x01, C 0x02, Shift 0x04, J 0x08. C2 = C held ~30 f, C3 ~60 f, C4 ~116 f (57.5 fps); B taps 4 on / 8 apart.
struct SpkCbHold { UINT16 from, to; UINT8 btn; };
struct SpkCombo { const char *name; UINT8 chars; UINT8 kind; const SpkCbHold *h; unsigned nh; unsigned len; };   // kind 0 fry, 1 boss, 2 grouped
static const SpkCbHold s_cbH0[] = { { 0, 6, 0x03 }, { 14, 18, 0x01 } };
static const SpkCbHold s_cbH1[] = { { 0, 76, 0x02 }, { 0, 4, 0x01 }, { 8, 12, 0x01 }, { 24, 28, 0x01 }, { 32, 36, 0x01 }, { 40, 44, 0x01 }, { 48, 76, 0x04 } };
static const SpkCbHold s_cbH2[] = { { 0, 4, 0x01 }, { 8, 12, 0x01 } };
static const SpkCbHold s_cbH3[] = { { 0, 118, 0x02 }, { 0, 4, 0x01 }, { 8, 12, 0x01 }, { 16, 20, 0x01 }, { 24, 28, 0x01 }, { 32, 36, 0x01 }, { 40, 44, 0x01 }, { 48, 118, 0x04 } };
static const SpkCbHold s_cbH4[] = { { 0, 118, 0x02 }, { 0, 4, 0x01 }, { 8, 12, 0x01 }, { 24, 28, 0x01 }, { 32, 36, 0x01 }, { 40, 44, 0x01 }, { 48, 52, 0x01 }, { 56, 60, 0x01 }, { 64, 68, 0x01 }, { 72, 118, 0x04 } };
static const SpkCbHold s_cbH5[] = { { 0, 6, 0x03 }, { 14, 18, 0x01 }, { 20, 136, 0x02 }, { 20, 136, 0x04 } };
static const SpkCbHold s_cbH6[] = { { 0, 4, 0x01 }, { 8, 12, 0x01 }, { 16, 20, 0x01 }, { 24, 28, 0x02 }, { 32, 36, 0x02 } };
static const SpkCbHold s_cbH7[] = { { 0, 6, 0x09 }, { 10, 126, 0x02 }, { 10, 126, 0x04 } };
static const SpkCbHold s_cbH8[] = { { 0, 60, 0x02 }, { 0, 60, 0x04 }, { 62, 178, 0x02 }, { 62, 178, 0x04 } };
static const SpkCbHold s_cbH9[] = { { 0, 60, 0x02 }, { 0, 60, 0x04 }, { 62, 68, 0x03 }, { 76, 80, 0x01 }, { 84, 200, 0x02 }, { 86, 90, 0x01 }, { 94, 98, 0x01 }, { 102, 106, 0x01 }, { 110, 200, 0x04 } };
static const SpkCbHold s_cbH10[] = { { 0, 6, 0x09 }, { 12, 72, 0x02 }, { 12, 72, 0x04 }, { 74, 190, 0x02 }, { 76, 80, 0x01 }, { 84, 88, 0x01 }, { 92, 96, 0x01 }, { 100, 190, 0x04 } };
static const SpkCbHold s_cbH11[] = { { 0, 4, 0x01 }, { 8, 12, 0x01 }, { 16, 20, 0x01 }, { 24, 28, 0x02 }, { 32, 36, 0x02 } };
static const SpkCbHold s_cbH12[] = { { 0, 60, 0x02 }, { 0, 60, 0x04 }, { 62, 82, 0x08 }, { 66, 70, 0x01 }, { 72, 76, 0x01 }, { 90, 206, 0x02 }, { 92, 96, 0x01 }, { 100, 104, 0x01 }, { 108, 112, 0x01 }, { 116, 206, 0x04 } };
static const SpkCbHold s_cbH13[] = { { 0, 60, 0x02 }, { 0, 60, 0x04 }, { 62, 178, 0x02 }, { 64, 68, 0x01 }, { 72, 76, 0x01 }, { 80, 84, 0x01 }, { 88, 178, 0x04 } };
static const SpkCbHold s_cbH14[] = { { 0, 60, 0x02 }, { 0, 60, 0x04 }, { 62, 178, 0x02 }, { 62, 178, 0x04 } };
static const SpkCbHold s_cbH15[] = { { 0, 6, 0x0A }, { 12, 16, 0x02 }, { 22, 52, 0x02 }, { 24, 28, 0x01 }, { 32, 36, 0x01 }, { 40, 44, 0x01 }, { 56, 86, 0x02 } };
static const SpkCbHold s_cbH16[] = { { 0, 4, 0x01 }, { 8, 12, 0x01 }, { 16, 20, 0x01 }, { 24, 28, 0x02 }, { 32, 36, 0x02 } };
static const SpkCbHold s_cbH17[] = { { 0, 60, 0x02 }, { 0, 60, 0x04 } };
static const SpkCbHold s_cbH18[] = { { 0, 60, 0x02 }, { 0, 60, 0x04 }, { 62, 178, 0x02 }, { 62, 178, 0x04 } };
static const SpkCbHold s_cbH19[] = { { 0, 6, 0x09 }, { 10, 126, 0x02 }, { 10, 126, 0x04 } };
static const SpkCbHold s_cbH20[] = { { 0, 4, 0x01 }, { 8, 12, 0x01 }, { 16, 20, 0x01 }, { 24, 28, 0x02 }, { 32, 36, 0x02 } };
static const SpkCbHold s_cbH21[] = { { 0, 6, 0x03 }, { 14, 18, 0x01 }, { 28, 34, 0x03 }, { 42, 46, 0x01 }, { 56, 62, 0x09 }, { 66, 96, 0x02 } };
static const SpkCbHold s_cbH22[] = { { 0, 6, 0x0A }, { 12, 130, 0x02 }, { 14, 18, 0x01 }, { 22, 26, 0x01 }, { 30, 34, 0x01 }, { 38, 42, 0x01 }, { 46, 50, 0x01 }, { 54, 58, 0x01 }, { 62, 130, 0x04 } };
static const SpkCbHold s_cbH23[] = { { 0, 60, 0x02 }, { 0, 60, 0x04 }, { 62, 178, 0x02 }, { 62, 178, 0x04 }, { 180, 184, 0x02 }, { 188, 192, 0x02 }, { 196, 200, 0x02 }, { 204, 234, 0x02 }, { 238, 268, 0x02 } };
static const SpkCbHold s_cbH24[] = { { 0, 60, 0x02 }, { 0, 60, 0x04 }, { 62, 178, 0x02 }, { 62, 178, 0x04 } };
static const SpkCombo s_cbTab[] = {
	{ "B+C_B (sweep)", 0x1F, 2, s_cbH0, 2, 28 },
	{ "BB>BBB>C3 (stun)", 0x1F, 2, s_cbH1, 7, 86 },
	{ "BB>grab", 0x1F, 0, s_cbH2, 2, 40 },
	{ "W BBBBBB>C4", 0x02, 0, s_cbH3, 8, 128 },
	{ "W BB>BBBBBB>C4", 0x02, 0, s_cbH4, 10, 128 },
	{ "W B+C_B>C4", 0x02, 0, s_cbH5, 4, 146 },
	{ "W BBBCC", 0x02, 0, s_cbH6, 5, 46 },
	{ "W B+J>C4", 0x02, 0, s_cbH7, 3, 136 },
	{ "W C3>C4", 0x02, 1, s_cbH8, 4, 188 },
	{ "W C3>B+C_B>BBB>C4", 0x02, 1, s_cbH9, 9, 210 },
	{ "T B+J>C3>BBB>C4", 0x08, 0, s_cbH10, 8, 200 },
	{ "T BBBCC", 0x08, 0, s_cbH11, 5, 46 },
	{ "T C3>jumpkick>BBB>C4", 0x08, 0, s_cbH12, 10, 216 },
	{ "T C3>BBB>C4", 0x08, 1, s_cbH13, 7, 188 },
	{ "T C3>C4", 0x08, 1, s_cbH14, 4, 188 },
	{ "L C+J_C>BBB>C2>C2", 0x04, 0, s_cbH15, 7, 96 },
	{ "L BBBCC>grab", 0x04, 0, s_cbH16, 5, 56 },
	{ "L C3>grab", 0x04, 1, s_cbH17, 2, 84 },
	{ "L C3>C4", 0x04, 1, s_cbH18, 4, 188 },
	{ "S B+J>C4", 0x11, 0, s_cbH19, 3, 136 },
	{ "S BBBCC", 0x11, 0, s_cbH20, 5, 46 },
	{ "S B+C_B>B+C_B>B+J>C2", 0x11, 0, s_cbH21, 6, 104 },
	{ "S knee>BBBBBB>C4", 0x11, 0, s_cbH22, 9, 140 },
	{ "S C3>C4>CCC>C2>C2", 0x11, 1, s_cbH23, 9, 276 },
	{ "S C3>C4", 0x11, 1, s_cbH24, 4, 188 },
};
static const unsigned kCbN = sizeof(s_cbTab) / sizeof(s_cbTab[0]);
static const int kCbBase = 100;   // cbPat = kCbBase + index
// one for this character (0 Spike, 1 White, 2 Linda, 3 Tenshin, 4 Spike II; others as Spike) of that kind
static int SpkComboPick(int chr, int kind, UINT32 rnd)
{
	if (chr < 0 || chr > 4) chr = 0;
	int idx[32]; unsigned n = 0;
	for (unsigned i = 0; i < kCbN && n < 32; i++) if ((s_cbTab[i].chars & (1u << chr)) && s_cbTab[i].kind == kind) idx[n++] = (int) i;
	if (!n) return -1;
	return kCbBase + idx[rnd % n];
}
// 12/10 (owner: "surrounded, the bots only do B+C - B: make it 50 % and other moves too"): with 2+ enemies near - 50 % B+C - B
// (the sweep), else one of this character's other combos (the grouped and the usual lists, none that starts with B+C - B)
static int SpkComboPickCrowd(int chr, UINT32 rnd)
{
	if (chr < 0 || chr > 4) chr = 0;
	if (((rnd >> 7) % 100u) < 50u) return kCbBase + 0;   // "B+C_B (sweep)"
	int idx[32]; unsigned n = 0;
	for (unsigned i = 1; i < kCbN && n < 32; i++)
	{
		const SpkCombo &c = s_cbTab[i];
		if (!(c.chars & (1u << chr)) || (c.kind != 0 && c.kind != 2)) continue;
		const char *nm = c.name; if (nm[0] && nm[1] == ' ') nm += 2;   // "W ", "S " ...
		if (strncmp(nm, "B+C_B", 5) == 0) continue;
		idx[n++] = (int) i;
	}
	if (!n) return kCbBase + 0;
	return kCbBase + idx[rnd % n];
}
static UINT8 SpkComboButtons(int p, unsigned e)
{
	const SpkCombo &c = s_cbTab[p - kCbBase]; UINT8 b = 0;
	for (unsigned i = 0; i < c.nh; i++) if (e >= c.h[i].from && e < c.h[i].to) b |= c.h[i].btn;
	return b;
}
// 12/02: a combo's length in frames (the same as the play part of SpikeoutAIInputBits)
static unsigned SpkComboLen(int p)
{
	if (p >= kCbBase && p < kCbBase + (int) kCbN) return s_cbTab[p - kCbBase].len;   // 12/02 (owner, 21st)
	const unsigned wait = 10u, after = p == 6 ? 30u : 10u;
	return p == 20 ? 24u : p == 21 ? 6u : p <= 1 ? 48u : p == 19 ? 40u : p == 2 ? 28u :
	       (p == 5 || p == 6) ? wait + 24 + after + (p == 6 ? 0u : 10u) : p == 8 ? 16u :
	       (p >= 16 && p <= 18) ? 92u + 24u * (unsigned) (p - 16) : 30u;
}
static inline bool SpkEnemyLive(const UINT8 *ram, UINT32 er)
{
	if (!(*(const UINT32 *) &ram[er] & 1)) return false;
	if ((short) *(const UINT16 *) &ram[(er + 0x3F02) ^ 2] > 0) return true;
	return (*(const UINT32 *) &ram[er + 0x44] & 0x00428000u) != 0x00428000u;
}
// 12/03 (owner): enemies with a flamethrower, per slot (SpkFlameTick, once a frame): 0 nothing; 1 it presses B / C (or is about
// to) - we keep out of / step out of its area with Shift; 2 it attacks (ATK), or it pressed B / C while we were in its area and
// Shift would not get us out in time - not a target, and out of the area at a dash.
// g_flBack: its ATK is up and we are behind it (120+ degrees off its front, until under 110) - the only place to attack it from
// meanwhile (it can not turn), so it stays a target and we may go near.
static UINT8 g_flSt[20] = { 0 }; static bool g_flBack[20] = { false };
// 12/03 (owner): after the flame it can not move for a while - the flame motion plays on 74 frames with ATK off (logs: 74 / 60+,
// nothing between 2679 and 2680 when it fires on). g_flPun: frames of that left (0 none), g_flOffF: when ATK went off. Near enough
// to get there in time: our target, dash at it and hit it (or the grab, walking into it).
static int g_flPun[20] = { 0 }; static UINT32 g_flOffF[20] = { 0 };
static bool SpkFlamePunish(const UINT8 *ram, UINT32 rob, int sl);
static inline bool SpkFlameOn(const UINT8 *ram, UINT32 er) { (void) ram; const UINT32 e = (er - 0x1A0000) / 0x4000; return e < 20 && g_flSt[e] == 2 && !g_flBack[e]; }
// 12/03 (owner): area 75's start room (until its Door#1 is passed) - PYTHON (names 88 / 1766) is there from the start and goes
// first: while it lives nothing else is a target. PYTHON dead: only bosses while one lives; none: everyone, as in other areas.
// 12/03 (owner, later): no boss first in area 75 any more - this and the stage 7 rule are off there (true = both back).
static const bool kA75BossFirst = false;
// 12/22 (owner: "Gorn can not leave the first room, it targets an enemy behind the wall; it must target the boss"): in area 75's
// start room, small fry (class under 4) with a solid wall on the straight line from us are no targets, as long as there is something
// else: a live boss or fry without a wall between (g_a75Walled, once a frame; kept 30 frames, so it does not flip at a corner).
static bool g_a75Walled[20] = { false };
static bool SpkWallBetween(const UINT8 *ram, float ax, float ay, float az, float bx, float bz)
{
	const UINT32 wt = WnWallList(ram);
	if (!wt) return false;
	for (unsigned i = 0; i < 2048 && wt + (i + 1) * 4 <= 0x800000; i++)
	{
		UINT32 wp = *(const UINT32 *) &ram[wt + i * 4];
		if (wp == 0xFFFFFFFFu) break;
		wp &= 0x7FFFFF;
		if (wp < 0x10000 || wp + 0x2C > 0x800000) break;
		if (!WnSolidAt(ram, wp, ay)) continue;
		const float cx = *(const float *) &ram[wp + 0x0C], cz = *(const float *) &ram[wp + 0x14], dx = *(const float *) &ram[wp + 0x18], dz = *(const float *) &ram[wp + 0x20];
		const float s1 = (bx - ax) * (cz - az) - (bz - az) * (cx - ax), s2 = (bx - ax) * (dz - az) - (bz - az) * (dx - ax);
		const float s3 = (dx - cx) * (az - cz) - (dz - cz) * (ax - cx), s4 = (dx - cx) * (bz - cz) - (dz - cz) * (bx - cx);
		if (s1 * s2 < 0.0f && s3 * s4 < 0.0f) return true;
	}
	return false;
}
static void SpkA75WallTick(const UINT8 *ram, UINT32 rob, unsigned estart)
{
	static UINT32 until[20] = { 0 }; static bool on = false;
	const bool now = SpikeoutA75BossOnly(ram);
	if (!now) { if (on) { on = false; memset(g_a75Walled, 0, sizeof(g_a75Walled)); memset(until, 0, sizeof(until)); } return; }
	on = true;
	const float x = *(const float *) &ram[rob + 0x380], y = *(const float *) &ram[rob + 0x384], z = *(const float *) &ram[rob + 0x388];
#ifdef PONMI_DEV
	if (DevEnv("PONMI_DOORLOG") && g_ppcTraceFrame % 120 == 0)	// TEMP 12/22: the doors of the area and the walls round us
	{
		static FILE *f = fopen("doorlog.txt", "w");
		if (f)
		{
			fprintf(f, "== %u me %.2f %.2f %.2f\n", g_ppcTraceFrame, x, y, z);
			for (unsigned e = estart; e < 20; e++) { const UINT32 er = 0x1A0000 + e * 0x4000; if (SpkEnemyLive(ram, er)) fprintf(f, " E%u class %u %.2f %.2f %.2f\n", e, ram[(er + 0x73) ^ 3], *(const float *) &ram[er + 0x380], *(const float *) &ram[er + 0x384], *(const float *) &ram[er + 0x388]); }
			const UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF; const unsigned cnt = *(const UINT16 *) &ram[(dw + 0x800) ^ 2];
			for (unsigned i = 1; i <= cnt && i <= 128; i++)
			{
				const UINT32 en = dw + 0x7EC + i * 0x18; const UINT8 *d = SpikeoutMapPtr(*(const UINT32 *) &ram[en + 4], 0x34); if (!d) continue;
				const float dx = *(const float *) &d[8], dz = *(const float *) &d[0x10]; if (fabsf(dx - x) + fabsf(dz - z) > 25.0f) continue;
				fprintf(f, " D%u flg %08X type %u wall %u | def", i, *(const UINT32 *) &ram[en], d[0x2D ^ 3], d[0x2C ^ 3]);
				for (int k = 0; k < 0x34; k += 4) { if (k >= 8 && k < 0x2C) fprintf(f, " %.2f", *(const float *) &d[k]); else fprintf(f, " %08X", *(const UINT32 *) &d[k]); }
				fprintf(f, "\n");
			}
			const UINT32 wt = WnWallList(ram);
			for (unsigned i = 0; wt && i < 2048; i++)
			{
				UINT32 wp = *(const UINT32 *) &ram[wt + i * 4]; if (wp == 0xFFFFFFFFu) break; wp &= 0x7FFFFF; if (wp < 0x10000 || wp + 0x2C > 0x800000) break;
				const float *q = (const float *) &ram[wp + 0x0C]; if (std::min(fabsf(q[0] - x) + fabsf(q[2] - z), fabsf(q[3] - x) + fabsf(q[5] - z)) > 9.0f) continue;
				const UINT32 fl = *(const UINT32 *) &ram[wp];
				fprintf(f, " W%u %08X (%.2f %.2f %.2f)-(%.2f %.2f %.2f) h %.2f %.2f solid %d tag %02X\n", i, fl, q[0], q[1], q[2], q[3], q[4], q[5], q[6], q[7], WnSolidAt(ram, wp, y) ? 1 : 0, fl & 0x10000 ? ram[(dw + 0x5F00 + ((fl >> 8) & 0xFF)) ^ 3] : 0);
			}
			fflush(f);
		}
	}
	if (DevEnv("PONMI_A75OLD")) return;
#endif
	bool other = false;
	for (unsigned e = 0; e < 20; e++)
	{
		g_a75Walled[e] = false;
		const UINT32 er = 0x1A0000 + e * 0x4000;
		if (e < estart || !SpkEnemyLive(ram, er)) { until[e] = 0; continue; }
		if (ram[(er + 0x73) ^ 3] >= 4) { other = true; continue; }
		if (SpkWallBetween(ram, x, y, z, *(const float *) &ram[er + 0x380], *(const float *) &ram[er + 0x388])) until[e] = g_ppcTraceFrame + 30;
		if (g_ppcTraceFrame < until[e]) g_a75Walled[e] = true; else other = true;
	}
	if (!other) memset(g_a75Walled, 0, sizeof(g_a75Walled));
}
static bool SpkA75Skip(const UINT8 *ram, unsigned estart, int sl)
{
	if (!kA75BossFirst || !SpikeoutA75BossOnly(ram)) return false;
	bool boss = false; int py = -1;
	for (unsigned e = estart; e < 20; e++)
	{
		const UINT32 er = 0x1A0000 + e * 0x4000;
		if (!SpkEnemyLive(ram, er) || SpkFlameOn(ram, er)) continue;   // PYTHON firing: the others are targets meanwhile
		const UINT16 nm = *(const UINT16 *) &ram[(er + 0x15C) ^ 2];
		if (nm == 88 || nm == 1766) { if (py < 0) py = (int) e; }
		if (ram[(er + 0x73) ^ 3] >= 4) boss = true;
	}
	if (py >= 0) return sl != py;
	return boss && ram[(0x1A0000 + (unsigned) sl * 0x4000 + 0x73) ^ 3] < 4;
}
// 12/03 (owner): foreseeing an enemy's attack. Its AI (0x65380) writes the whole input of a move at once: the buttons of each
// step +0x227C.. (as a player's pad: B 01, C 02, S 04, J 08, lever in the high half; FF ends), the frames left of each step
// +0x228C.., the step now +0x227A (FF done); 0x65408 feeds one step a frame to +0x2000. True: a B or C is being pressed now or
// within kForesee frames and the enemy can act (not down / lying / getting up / reeling / dizzy, not in a hold). Logs of 7
// runs: 74% of these became an attack (ATK); ordinary moves show ATK 1 frame later, charges / rushes 17-50 frames later.
static const unsigned kForesee = 20;
static bool SpkEnemyAtkSoon(const UINT8 *ram, UINT32 er)
{
	if (*(const UINT32 *) &ram[er + 0x44] & 0x0003C800u) return false;
	if (*(const UINT32 *) &ram[er + 0x48] & 0x00300000u) return false;
	if (ram[(er + 0x2000) ^ 3] & 0x03) return true;
	unsigned wait = 0;
	for (unsigned k = ram[(er + 0x227A) ^ 3]; k < 16; k++)
	{
		const UINT8 v = ram[(er + 0x227C + k) ^ 3];
		if (v == 0xFF || wait > kForesee) return false;
		if (v & 0x03) return true;
		wait += ram[(er + 0x228C + k) ^ 3];
	}
	return false;
}
// 12/03 (owner, wait / step back / hit after it): measured from 13,774 enemy attacks (enemy_reach.html; all the stages to MIKHAIL 12/03). By the attack's motion
// (Rob +0x3C while ATK): reach x 100 = how far from where the enemy stood when it began it still hits (95% of its hits; 0 not
// known), rec = frames from its last hitting frame (ATK off) until it can act again (0 not known).
struct SpkAtkInfo { UINT16 m, reach, rec; };
static const SpkAtkInfo s_atkTab[] = {
	{ 221, 0, 39 }, { 308, 177, 40 }, { 329, 135, 26 }, { 334, 191, 40 }, { 335, 147, 26 }, { 475, 261, 50 }, { 487, 209, 30 }, { 488, 172, 28 },
	{ 490, 0, 0 }, { 492, 209, 0 }, { 493, 169, 36 }, { 506, 242, 43 }, { 507, 243, 61 }, { 509, 265, 46 }, { 594, 172, 26 }, { 614, 0, 46 },
	{ 622, 189, 61 }, { 623, 0, 42 }, { 624, 0, 25 }, { 625, 0, 21 }, { 626, 0, 21 }, { 694, 321, 46 }, { 695, 302, 43 }, { 696, 215, 48 },
	{ 745, 122, 40 }, { 824, 591, 46 }, { 826, 451, 38 }, { 1077, 246, 30 }, { 1078, 178, 33 }, { 1079, 171, 34 }, { 1085, 203, 35 }, { 1089, 219, 30 },
	{ 1090, 170, 38 }, { 1112, 0, 30 }, { 1113, 0, 38 }, { 1145, 222, 40 }, { 1146, 243, 40 }, { 1156, 216, 50 }, { 1157, 129, 51 }, { 1179, 224, 43 },
	{ 1181, 166, 34 }, { 1182, 181, 44 }, { 1183, 175, 34 }, { 1184, 168, 36 }, { 1205, 0, 20 }, { 1206, 209, 19 }, { 1207, 0, 19 }, { 1212, 177, 39 },
	{ 1217, 128, 22 }, { 1219, 207, 40 }, { 1257, 210, 40 }, { 1258, 193, 32 }, { 1263, 231, 41 }, { 1264, 213, 33 }, { 1281, 183, 20 }, { 1282, 207, 30 },
	{ 1285, 0, 33 }, { 1286, 0, 47 }, { 1298, 161, 33 }, { 1299, 132, 0 }, { 1300, 120, 39 }, { 1326, 219, 43 }, { 1327, 260, 48 }, { 1328, 169, 0 },
	{ 1331, 0, 31 }, { 1333, 171, 47 }, { 1355, 173, 32 }, { 1357, 208, 34 }, { 1361, 235, 40 }, { 1362, 0, 34 }, { 1372, 157, 28 }, { 1373, 213, 0 },
	{ 1384, 0, 66 }, { 1390, 179, 26 }, { 1391, 165, 26 }, { 1401, 221, 31 }, { 1405, 187, 38 }, { 1406, 0, 33 }, { 1407, 0, 32 }, { 1426, 204, 39 },
	{ 1448, 0, 0 }, { 1450, 206, 0 }, { 1451, 162, 41 }, { 1452, 236, 42 }, { 1453, 193, 28 }, { 1458, 0, 34 }, { 1459, 243, 54 }, { 1460, 184, 35 },
	{ 1461, 230, 42 }, { 1462, 182, 35 }, { 1514, 228, 25 }, { 1515, 186, 0 }, { 1516, 153, 0 }, { 1517, 147, 0 }, { 1518, 156, 0 }, { 1519, 226, 38 },
	{ 1538, 0, 37 }, { 1539, 114, 0 }, { 1540, 153, 36 }, { 1541, 0, 41 }, { 1542, 195, 32 }, { 1543, 178, 40 }, { 1544, 121, 28 }, { 1545, 243, 40 },
	{ 1548, 153, 52 }, { 1668, 145, 40 }, { 1703, 235, 47 }, { 1709, 273, 47 }, { 1754, 171, 30 }, { 1755, 166, 35 }, { 1757, 227, 35 }, { 1781, 154, 15 },
	{ 1782, 130, 23 }, { 1788, 166, 0 }, { 1789, 166, 44 }, { 1814, 113, 42 }, { 1818, 239, 49 }, { 1853, 240, 30 }, { 1854, 95, 32 }, { 1879, 291, 43 },
	{ 1935, 197, 47 }, { 1983, 303, 22 }, { 1984, 262, 22 }, { 1985, 261, 22 }, { 2121, 177, 33 }, { 2143, 585, 47 }, { 2144, 465, 36 }, { 2145, 484, 36 },
	{ 2154, 467, 49 }, { 2155, 451, 49 }, { 2156, 575, 38 }, { 2171, 0, 0 }, { 2189, 159, 40 }, { 2190, 206, 46 }, { 2196, 209, 40 }, { 2211, 240, 35 },
	{ 2212, 149, 41 }, { 2213, 202, 0 }, { 2214, 162, 30 }, { 2215, 0, 34 }, { 2227, 239, 0 }, { 2228, 240, 37 }, { 2230, 178, 21 }, { 2233, 167, 35 },
	{ 2234, 169, 37 }, { 2235, 0, 44 }, { 2236, 149, 21 }, { 2249, 236, 43 }, { 2253, 112, 0 }, { 2411, 325, 35 }, { 2462, 194, 0 }, { 2463, 185, 37 },
	{ 2464, 201, 35 }, { 2465, 195, 0 }, { 2466, 139, 0 }, { 2524, 0, 0 }, { 2527, 0, 0 }, { 2528, 232, 30 }, { 2530, 116, 0 }, { 2531, 84, 35 },
	{ 2549, 341, 0 }, { 2553, 378, 39 }, { 2554, 214, 42 }, { 2555, 288, 0 }, { 2566, 0, 0 }, { 2567, 0, 0 }, { 2568, 123, 33 }, { 2572, 168, 31 },
	{ 2582, 201, 0 }, { 2650, 201, 34 }, { 2652, 167, 47 }, { 2663, 195, 0 }, { 2680, 422, 0 }, { 2683, 0, 0 }, { 2684, 0, 0 }, { 2720, 220, 30 },
	{ 2721, 175, 28 }, { 2723, 174, 0 }, { 2724, 166, 30 }, { 2733, 179, 26 }, { 2749, 177, 30 }, { 2750, 164, 36 }, { 2753, 90, 30 }, { 2754, 261, 35 },
	{ 2760, 186, 0 }, { 2761, 198, 29 }, { 2769, 0, 66 }, { 2772, 312, 32 }, { 2777, 220, 24 }, { 2791, 0, 0 }, { 2792, 0, 0 }, { 2793, 0, 26 },
	{ 2796, 240, 29 }, { 2797, 179, 31 }, { 2807, 173, 45 }, { 2826, 183, 37 }, { 2876, 0, 36 }, { 2981, 121, 30 }, { 2982, 0, 0 }, { 2984, 0, 0 },
	{ 2988, 0, 36 }, { 3024, 157, 0 }, { 3025, 0, 30 }, { 3034, 0, 32 }, { 3035, 159, 0 }, { 3053, 182, 0 }, { 3065, 294, 46 }, { 3080, 0, 0 },
	{ 3084, 188, 34 }, { 3085, 165, 37 }, { 3086, 221, 34 }, { 3094, 193, 0 }, { 3097, 0, 0 }, { 3098, 251, 42 }, { 3100, 278, 38 }, { 3101, 256, 44 },
	{ 3107, 141, 30 }, { 3111, 271, 54 }, { 3161, 163, 0 }, { 3162, 229, 40 }, { 3163, 0, 36 }, { 3168, 0, 11 }, { 3170, 0, 0 }, { 3171, 0, 0 },
	{ 3329, 124, 46 }, { 3345, 370, 44 }, { 3356, 0, 40 }, { 3362, 324, 30 }, { 3366, 190, 32 }, { 3377, 80, 24 }, { 3378, 0, 40 }, { 3387, 170, 23 },
	{ 3388, 94, 1 },
};
static const float kCntReachDef = 2.1f; static const unsigned kCntRecDef = 35;   // not known: 75% / the middle of all the attacks
static void SpkAtkLookup(int m, float &reach, unsigned &rec)
{
	reach = kCntReachDef; rec = kCntRecDef;
	for (const SpkAtkInfo &a : s_atkTab)
		if ((int) a.m == m) { if (a.reach) reach = (float) a.reach * 0.01f; if (a.rec >= 10) rec = a.rec; return; }
}
// each enemy's attack: where it stood when this attack motion began, the motion, and the frame its ATK went off
struct SpkAtkTrack { bool on; int m; float x, z; UINT32 offF; int chain; UINT32 endF; int left; UINT32 planF; UINT8 st; UINT8 q[16]; };   // left: attacks still to come of the input it wrote   // chain: which attack in a row this is, endF: ATK off (0: cut short)
static SpkAtkTrack g_atkTrk[20]; static UINT32 g_atkTrkF = 0;
static UINT32 g_cntPunUntil = 0;   // going in / hitting after its attack: the boss back-off (162) waits
static const unsigned kFryGap = 15;
// 12/03 (owner: "foresee the input, not the ATK flag, and evade by that"): an enemy decides once and writes the whole input of it
// (01 00 01 00 01 00 02 = B-B-B-C). The number of presses is the number of attacks to come; it is kept after the input has run
// out and goes down with each attack that starts. Over: all done, hit / down, or none of them for kPlanGap frames.
// 5437 hits in the logs: 92% foreseen 10 or more frames before, half of them 18 or more (ATK alone 88% / 42%).
static const unsigned kPlanGap = 20;
static void SpkAtkPlan(const UINT8 *ram, UINT32 er, SpkAtkTrack &t, bool atkStart)
{
	UINT8 q[16]; for (unsigned i = 0; i < 16; i++) q[i] = ram[(er + 0x227C + i) ^ 3];
	const UINT8 st = ram[(er + 0x227A) ^ 3];
	if (st < 16 && (t.st > 16 || st < t.st || memcmp(q, t.q, 16) != 0))          // a new input
	{
		int n = 0; UINT8 pv = 0;
		for (unsigned i = 0; i < 16 && q[i] != 0xFF; i++) { if ((q[i] & 3) && !(pv & 3) && (i + 1 >= st || st <= 1)) n++; pv = q[i]; }
		if (n) { t.left = t.on && t.left > n ? t.left : n; t.planF = g_ppcTraceFrame; }
	}
	t.st = st; memcpy(t.q, q, 16);
	if (atkStart && t.left > 0) t.left--;
	const UINT32 k = *(const UINT32 *) &ram[er + 0x44];
	if (k & 0x00800000u) t.planF = g_ppcTraceFrame;
	if ((k & 0x0003C800u) || (!(k & 0x00800000u) && t.left && g_ppcTraceFrame - t.planF > kPlanGap)) t.left = 0;
}
static void SpkAtkTrackTick(const UINT8 *ram, unsigned estart)
{
	if (g_atkTrkF == g_ppcTraceFrame) return;
	const bool gap = g_atkTrkF + 1 != g_ppcTraceFrame;
	g_atkTrkF = g_ppcTraceFrame;
	for (unsigned e = 0; e < 20; e++)
	{
		SpkAtkTrack &t = g_atkTrk[e]; const UINT32 er = 0x1A0000 + e * 0x4000;
		if (gap || e < estart || !SpkEnemyLive(ram, er)) { t.left = 0; t.st = 0xFF; t.on = false; t.offF = 0; t.m = 0; t.chain = 0; t.endF = 0; if (e < estart || !SpkEnemyLive(ram, er)) continue; }
		const UINT32 k = *(const UINT32 *) &ram[er + 0x44]; const int m = (int) (short) *(const UINT16 *) &ram[(er + 0x3C) ^ 2];
		SpkAtkPlan(ram, er, t, (k & 0x00800000u) && (!t.on || t.m != m));
		if (k & 0x00800000u)
		{
			if (!t.on) t.chain = t.endF && g_ppcTraceFrame - t.endF <= kFryGap ? t.chain + 1 : 1;
			else if (t.m != m) t.chain++;
			if (!t.on || t.m != m) { t.m = m; t.x = *(const float *) &ram[er + 0x380]; t.z = *(const float *) &ram[er + 0x388]; }
			t.on = true; t.offF = 0;
		}
		else
		{
			if (t.on) t.offF = t.endF = g_ppcTraceFrame;
			if (k & 0x0003C800u) { t.endF = 0; t.chain = 0; }   // hit / down: the combo is over
			t.on = false;
			if (k & 0x0043C800u) t.offF = 0;   // it can act again (kamae), or was hit / is down
		}
	}
}
// 12/03 (owner): small fry (class under 4) may have a 3-hit combo - for 15 frames after their 1st and 2nd attack they count as still
// attacking (logs: the next one of a combo comes 0-14 frames after ATK goes off, the presses are not in the input queue by
// then); after the 3rd, or hit / down: over at once.
static bool SpkFryCombo(const UINT8 *ram, unsigned e)
{
	const SpkAtkTrack &t = g_atkTrk[e];
	(void) ram;
	return !t.on && t.left > 0;   // 12/03 (owner, later): by the input it wrote, bosses too (was: 15 frames after the 1st / 2nd attack)
}
// 12/03 (owner, "enemies with a flamethrower, PYTHON and others: a wide dodge"). The flame is motion 2679 (249 frames: 60 of
// getting ready, then the flame) and 2680 (98, the flame at once, after 2679), used by nobody else - 17 enemies in the logs:
// PYTHON, KAKU, HAWK, WASP, WOLF, HOUND, LYNX, BOAR, BUTTERFLY, GORILLA, OWL, FLY, JACKAL. 319 hits: up to 4.55 away, within
// about 60 degrees of its front (106 when touching it); it turns at most 54 degrees meanwhile. Whoever it is after.
//   In the area (within 5.0, less than 60 degrees off its front (owner; first 110, then 20), height within 2.65): dash the shortest way out - 5.5 away or
//   75 degrees off its front, whichever is nearer; 16 directions, no wall / no drop on the way (a75 = 200).
//   Outside, and the lever would take us in: round it towards its back instead, else stand with Shift (a75 = 201).
// Behind it we fight on as usual. Not in a hold / held.
// The area (owner): 60 degrees each side of its front (96% of the 319 hits; 20 before), 5.0 far; out of it at 75 degrees / 5.5.
// 12/03 (owner, later: "evade it widely, angle and distance"): 80 / 95 degrees, 6.0 / 6.5 (were 60 / 75, 5.0 / 5.5)
static const float FLM_A_IN = 1.3963f, FLM_A_OUT = 1.6581f, FLM_R_IN = 6.0f, FLM_R_OUT = 6.5f;
static bool g_flHas[20];   // holds a flamethrower
static inline bool SpkFlameHolder(const UINT8 *, unsigned e) { return e < 20 && g_flHas[e]; }
static void SpkFlameTick(const UINT8 *ram, UINT32 rob, unsigned estart, unsigned node)
{
	static UINT32 lf = ~0u, until[20] = { 0 }; static bool fired[20] = { false };   // fired: the flame's ATK was up in the last frame
	if (lf == g_ppcTraceFrame) return;
	lf = g_ppcTraceFrame;
	// who holds one: the held object's type (+4). 0xFFF6FCB4 = PYTHON's (save states); any other type is learnt from whoever
	// holds it while the flame motion (2679 / 2680) plays.
	static UINT32 types[8] = { 0xFFF6FCB4u }; static int nt = 1;
	bool has[20] = { false };
	const UINT32 mgr = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
	if (mgr >= 0x100000 && mgr < 0x7FF000)
	{
		int cnt = *(const UINT16 *) &ram[(mgr + 0x10) ^ 2]; if (cnt > 0x106) cnt = 0x106;
		for (int i = 0; i < cnt; i++)
		{
			const UINT32 o = 0x1F4000 + (UINT32) i * 0xBC;
			const unsigned own = ram[(o + 0x57) ^ 3];
			if (own < estart || own >= 20 || !(*(const UINT32 *) &ram[o] & 0x00020000u)) continue;
			const UINT32 er = 0x1A0000 + own * 0x4000, ty = *(const UINT32 *) &ram[o + 4];
			bool known = false;
			for (int k = 0; k < nt; k++) if (types[k] == ty) known = true;
			const int m = (int) (short) *(const UINT16 *) &ram[(er + 0x3C) ^ 2];
			if (!known && nt < 8 && SpkEnemyLive(ram, er) && (*(const UINT32 *) &ram[er + 0x44] & 0x00800000u) && (m == 2679 || m == 2680))
			{
				types[nt++] = ty; known = true;
				SpikeoutGateNote(g_ppcTraceFrame, "[FLAME] node %u: E%u fires with an object of type %08X\n", node, own, ty);
			}
			if (known) has[own] = true;
		}
	}
	memcpy(g_flHas, has, sizeof(g_flHas));
	const float px = *(const float *) &ram[rob + 0x380], pz = *(const float *) &ram[rob + 0x388];
	const UINT32 act = *(const UINT32 *) &ram[rob + 0x38]; const unsigned cat = act >> 24;
	const bool busy = (act != 0 && cat == 0x00) || cat == 0x04 || (cat >= 0x06 && cat <= 0x0A);
	for (unsigned e = 0; e < 20; e++)
	{
		const UINT32 er = 0x1A0000 + e * 0x4000;
		const UINT8 was = g_flSt[e]; const bool wasBack = g_flBack[e]; g_flBack[e] = false;
		const int pun = g_flPun[e]; g_flPun[e] = 0;
		if (e < estart || !SpkEnemyLive(ram, er)) { g_flSt[e] = 0; until[e] = 0; fired[e] = false; continue; }
		const int m = (int) (short) *(const UINT16 *) &ram[(er + 0x3C) ^ 2];
		const bool atk = (*(const UINT32 *) &ram[er + 0x44] & 0x00800000u) != 0;
		if (atk && (has[e] || m == 2679 || m == 2680)) 
		{
			g_flSt[e] = 2; until[e] = 0; fired[e] = m == 2679 || m == 2680;
			const float y = (float) (short) *(const UINT16 *) &ram[(er + 0x2A) ^ 2] * (3.14159265f / 32768.0f);
			const float dx = px - *(const float *) &ram[er + 0x380], dz = pz - *(const float *) &ram[er + 0x388], d = sqrtf(dx * dx + dz * dz);
			g_flBack[e] = d > 1e-3f && (dx * -sinf(y) + dz * -cosf(y)) / d < (wasBack ? -0.342f : -0.5f);   // 110 / 120 degrees
			if (g_flBack[e] && !wasBack) SpikeoutGateNote(g_ppcTraceFrame, "[FLAME] node %u: behind E%u (%.2f away) - attacking it\n", node, e, d);
			continue;
		}
		if ((m == 2679 || m == 2680) && !(*(const UINT32 *) &ram[er + 0x44] & 0x0003C800u) && (fired[e] || pun > 0))   // the flame is over, it is stuck
		{
			if (fired[e]) g_flOffF[e] = g_ppcTraceFrame;
			fired[e] = false; g_flPun[e] = 74 - (int) (g_ppcTraceFrame - g_flOffF[e]); g_flSt[e] = 0; until[e] = 0;
			if (g_flPun[e] > 0) continue;
			g_flPun[e] = 0;
		}
		fired[e] = false;
		if (has[e] && SpkEnemyAtkSoon(ram, er))
		{
			until[e] = g_ppcTraceFrame + 20;                                          // from the press to ATK
			if (was == 2) { g_flSt[e] = 2; continue; }
			const float y = (float) (short) *(const UINT16 *) &ram[(er + 0x2A) ^ 2] * (3.14159265f / 32768.0f), fx = -sinf(y), fz = -cosf(y);
			const float dx = px - *(const float *) &ram[er + 0x380], dz = pz - *(const float *) &ram[er + 0x388], d = sqrtf(dx * dx + dz * dz);
			float c = d > 1e-3f ? (dx * fx + dz * fz) / d : 1.0f; c = c > 1.0f ? 1.0f : c < -1.0f ? -1.0f : c;
			const float off = acosf(c);
			g_flSt[e] = 1;
			if (d < FLM_R_IN && off < FLM_A_IN)
			{
				const float out = FLM_R_OUT - d, side = (FLM_A_OUT - off) * (d > 0.8f ? d : 0.8f), w = out < side ? out : side;
				if (busy || w > 20.0f * 0.085f) g_flSt[e] = 2;                         // Shift: 0.085 a frame (measured), 20 frames
				if (g_flSt[e] == 2) SpikeoutGateNote(g_ppcTraceFrame, "[FLAME] node %u: E%u presses B / C, %.2f away, %.2f to get out - off it, dash\n", node, e, d, w);
			}
			continue;
		}
		if (g_ppcTraceFrame >= until[e]) g_flSt[e] = 0;
	}
}
// In time: 9 frames for the dash, 0.1 a frame to 1.2 of it, 12 to spare; same level, nothing in between.
static bool SpkFlamePunish(const UINT8 *ram, UINT32 rob, int sl)
{
	if (sl < 0 || sl >= 20 || g_flPun[sl] <= 0) return false;
	const UINT32 er = 0x1A0000 + (unsigned) sl * 0x4000;
	const float px = *(const float *) &ram[rob + 0x380], py = *(const float *) &ram[rob + 0x384], pz = *(const float *) &ram[rob + 0x388];
	const float x = *(const float *) &ram[er + 0x380], z = *(const float *) &ram[er + 0x388], d = sqrtf((x - px) * (x - px) + (z - pz) * (z - pz));
	if (fabsf(*(const float *) &ram[er + 0x384] - py) > 1.5f) return false;
	if ((d > 1.2f ? 9 + (int) ((d - 1.2f) / 0.1f) : 0) + 12 > g_flPun[sl]) return false;
	return !FloorNavBuild(ram) || !FnSegBlocked(ram, px, pz, x, z, py - FN_BODY, FN_PAD);
}
static UINT32 g_flmUntil = 0;          // dodging a flame: the combo is dropped
// 12/03 (owner): a boss (class 4+) that presses B+C or B+C+S (B+C+S - B+C+S is its combo: invincible, then the grab) is out to
// grab - a small jump (J pressed shortly) straight away from it; the grab misses who is in the air. Logs of 177 boss grabs: 106
// by B+C (we are caught 1 frame after the press), 68 out of the B+C+S invincibility, 19-47 frames after it began (so this
// one is seen in time). The grab-in itself: mot_kind 0x2000 with motion 1114 / 710 / 712 / 525 / 2773 (MIKHAIL, out to 2.8).
// The small jump (motion 524) is off the ground from frame 9 to 32. Again while the boss stays invincible near us. a75 = 205.
static void SpkGrabJump(const UINT8 *ram, UINT32 rob, unsigned estart, unsigned node, UINT8 &bits)
{
	const UINT8 UP = 0x20, DOWN = 0x10, LEFT = 0x80, RIGHT = 0x40, JUMP = 0x08;
	const float kR = 3.0f;                  // from how near
	const UINT32 kTap = 3, kLen = 36;       // J held, the whole jump
	static bool latch[20] = {};             // pressed B+C+S, its invincibility goes on
	static UINT32 start = 0, lastF = 0; static bool on = false; static float dx = 0.0f, dz = 0.0f;
	if (lastF + 1 != g_ppcTraceFrame) { on = false; for (int i = 0; i < 20; i++) latch[i] = false; }
	lastF = g_ppcTraceFrame;
	const float px = *(const float *) &ram[rob + 0x380], py = *(const float *) &ram[rob + 0x384], pz = *(const float *) &ram[rob + 0x388];
	int be = -1; float bd = kR;
	for (unsigned e = estart; e < 20; e++)
	{
		const UINT32 er = 0x1A0000 + e * 0x4000;
		if (!SpkEnemyLive(ram, er) || ram[(er + 0x73) ^ 3] < 4) { latch[e] = false; continue; }
		const UINT32 k = *(const UINT32 *) &ram[er + 0x44];
		UINT8 in = ram[(er + 0x2000) ^ 3];                                   // pressed now, or the step that is fed next
		const unsigned st = ram[(er + 0x227A) ^ 3];
		const UINT8 q = st < 16 ? ram[(er + 0x227C + st) ^ 3] : 0xFF;
		const bool bc = (in & 0x0B) == 0x03 || (q != 0xFF && (q & 0x0B) == 0x03);   // B+C or B+C+S, not with J
		const bool bcs = (in & 0x0F) == 0x07 || (q != 0xFF && (q & 0x0F) == 0x07);
		if (bcs) latch[e] = true; else if (!(k & 0x00000001u)) latch[e] = false;
		const UINT16 m = *(const UINT16 *) &ram[(er + 0x3C) ^ 2];
		const bool grabIn = (k & 0x00002000u) && (m == 1114 || m == 710 || m == 712 || m == 525 || m == 2773);
		if (!bc && !latch[e] && !grabIn) continue;
		if (*(const UINT32 *) &ram[er + 0x48] & 0x00300000u) continue;       // it holds someone / is held
		const float ex = *(const float *) &ram[er + 0x380] - px, ez = *(const float *) &ram[er + 0x388] - pz, d = sqrtf(ex * ex + ez * ez);
		if (d >= bd || fabsf(*(const float *) &ram[er + 0x384] - py) > 1.5f) continue;
		if ((*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) != (rob & 0x7FFFFF)) continue;   // 12/03 (owner): only those after us (was: one after an ally too when right next to it)
		bd = d; be = (int) e;
	}
	const UINT32 mk = *(const UINT32 *) &ram[rob + 0x44];
	// held / holding, or down / lying / getting up / reeling / dizzy: no jump
	if ((*(const UINT32 *) &ram[rob + 0x48] & 0x00300000u) || (mk & 0x0003C800u)) { on = false; return; }
	const bool air = (mk & 0x08080000u) != 0;
	if (on)
	{
		const UINT32 t = g_ppcTraceFrame - start;
		if (t >= kLen || (t >= 8 && !air)) on = false;                       // over, or it did not come out (we were busy): again if still needed
	}
	if (!on)
	{
		if (be < 0 || air) return;
		const UINT32 er = 0x1A0000 + (unsigned) be * 0x4000;
		float ax = px - *(const float *) &ram[er + 0x380], az = pz - *(const float *) &ram[er + 0x388];
		const float al = sqrtf(ax * ax + az * az);
		if (al > 1e-3f) { ax /= al; az /= al; } else { ax = -g_stFx; az = -g_stFz; }
		dx = ax; dz = az;
		if (FloorNavBuild(ram))
		{
			const float feet = py - FN_BODY;
			static const float T[7] = { 0.0f, 0.5236f, -0.5236f, 1.0472f, -1.0472f, 1.5708f, -1.5708f };   // a wall or a drop there: the nearest side that is free
			for (int i = 0; i < 7; i++)
			{
				const float c = cosf(T[i]), n = sinf(T[i]), vx = ax * c - az * n, vz = ax * n + az * c;
				if (FnSegBlocked(ram, px, pz, px + vx * 2.0f, pz + vz * 2.0f, feet, FN_PAD)) continue;
				const int f = SpikeoutFloorUnder(ram, px + vx * 2.0f, pz + vz * 2.0f, feet);
				if (f >= 0 && fabsf(g_fn.y[f] - feet) > FN_STEP * 2.0f) continue;
				dx = vx; dz = vz; break;
			}
		}
		on = true; start = g_ppcTraceFrame;
		SpikeoutGateNote(g_ppcTraceFrame, "[GRABJUMP] node %u: E%d %s (%.2f away) - small jump away\n", node, be, latch[be] ? "B+C+S" : "B+C / grab", bd);
	}
	const float fw = dx * g_stFx + dz * g_stFz, rg = dx * (-g_stFz) + dz * g_stFx;
	UINT8 b = 0;
	if (fw > 0.38f) b |= UP; else if (fw < -0.38f) b |= DOWN;
	if (rg > 0.38f) b |= RIGHT; else if (rg < -0.38f) b |= LEFT;
	if (g_ppcTraceFrame - start < kTap) b |= JUMP;
	bits = b;
	g_flmUntil = g_ppcTraceFrame + 2; g_aiLogA75 = 205;
}
static void SpkFlameDodge(const UINT8 *ram, UINT32 rob, unsigned estart, unsigned node, UINT8 &bits)
{
	const UINT8 UP = 0x20, DOWN = 0x10, LEFT = 0x80, RIGHT = 0x40, SHIFT = 0x04;
	// 12/03 (owner: still hit by it; the log of 4 hits): 3 - out to 6-7, then dashing back at it from the front and sliding in to 4.2 while
	// the dash taps away (9 frames) played; 1 - from 2.0 in front up to its body and stuck there. Now out with Shift + the lever at once
	// (it cancels the dash / slide in 2-3 frames, 0.085 a frame: sooner out than the taps for anything under 4), turned back
	// from 1.0 further out when we are moving, and no way out leads closer to it.
	static float lx = 0.0f, lz = 0.0f, spd = 0.0f, mvx = 0.0f, mvz = 0.0f, hdx = 0.0f, hdz = 0.0f;
	static UINT32 lf = 0, dirF = 0; static bool on = false;
	const float px = *(const float *) &ram[rob + 0x380], py = *(const float *) &ram[rob + 0x384], pz = *(const float *) &ram[rob + 0x388];
	if (lf != g_ppcTraceFrame)
	{
		spd = lf + 1 == g_ppcTraceFrame ? sqrtf((px - lx) * (px - lx) + (pz - lz) * (pz - lz)) : 0.0f;
		if (lf + 1 != g_ppcTraceFrame) on = false;
		mvx = px - lx; mvz = pz - lz;
		lx = px; lz = pz; lf = g_ppcTraceFrame;
	}
	struct Fl { float x, z, fx, fz; int e; bool atk; } fl[16]; int n = 0;   // 12/06: 16 (was 12)
	for (unsigned e = estart; e < 20 && n < 16; e++)
	{
		const UINT32 er = 0x1A0000 + e * 0x4000;
		if (!SpkEnemyLive(ram, er) || !g_flSt[e] || (*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) != (rob & 0x7FFFFF)) continue;   // 12/03 (owner): only of those after us
		if (fabsf(*(const float *) &ram[er + 0x384] - py) > 2.65f) continue;
		const float y = (float) (short) *(const UINT16 *) &ram[(er + 0x2A) ^ 2] * (3.14159265f / 32768.0f);
		fl[n].x = *(const float *) &ram[er + 0x380]; fl[n].z = *(const float *) &ram[er + 0x388];
		fl[n].fx = -sinf(y); fl[n].fz = -cosf(y); fl[n].e = (int) e; fl[n].atk = (*(const UINT32 *) &ram[er + 0x44] & 0x00800000u) != 0; n++;    // its front (from the hits: yaw + 180 degrees)
	}
	if (n == 0 || (*(const UINT32 *) &ram[rob + 0x48] & 0x00300000u)) { on = false; return; }
	// how far (x,z) is from being safe from flame i: 0 = safe (R away, or more than A radians off its front)
	auto depth = [&](const Fl &q, float x, float z, float R, float A) -> float {
		const float dx = x - q.x, dz = z - q.z, d = sqrtf(dx * dx + dz * dz);
		if (d >= R) return 0.0f;
		float c = d > 1e-3f ? (dx * q.fx + dz * q.fz) / d : 1.0f;
		c = c > 1.0f ? 1.0f : c < -1.0f ? -1.0f : c;
		const float off = acosf(c);
		if (off >= A) return 0.0f;
		const float out = R - d, round = (A - off) * (d > 2.0f ? d : 2.0f);   // not less for being nearer to it
		return out < round ? out : round; };
	auto total = [&](float x, float z, float R, float A) -> float { float t = 0.0f; for (int i = 0; i < n; i++) t += depth(fl[i], x, z, R, A); return t; };
	const float A_IN = FLM_A_IN, A_OUT = FLM_A_OUT;
	const float feet = py - FN_BODY;
	auto free_ = [&](float dx, float dz, float len) -> bool {
		if (!FloorNavBuild(ram)) return true;
		if (FnSegBlocked(ram, px, pz, px + dx * len, pz + dz * len, feet, FN_PAD)) return false;   // the walls on the line itself
		const int fn = SpikeoutFloorUnder(ram, px + dx * len, pz + dz * len, feet);
		return fn < 0 || fabsf(g_fn.y[fn] - feet) <= FN_STEP * 2.0f; };
	auto lever = [&](float vx, float vz) -> UINT8 {
		const float fw = vx * g_stFx + vz * g_stFz, rg = vx * (-g_stFz) + vz * g_stFx, th = 0.38f * sqrtf(vx * vx + vz * vz);
		UINT8 b = 0;
		if (fw > th) b |= UP; else if (fw < -th) b |= DOWN;
		if (rg > th) b |= RIGHT; else if (rg < -th) b |= LEFT;
		return b; };
	const bool in = total(px, pz, on ? FLM_R_OUT : FLM_R_IN, on ? A_OUT : A_IN) > 0.0f;
	if (in)
	{
		if (!on)
		{
			on = true; dirF = 0;
			SpikeoutGateNote(g_ppcTraceFrame, "[FLAME] node %u: out of the flame of E%d (%.2f away)\n", node, fl[0].e, sqrtf((fl[0].x - px) * (fl[0].x - px) + (fl[0].z - pz) * (fl[0].z - pz)));
		}
		if (dirF == 0 || g_ppcTraceFrame - dirF >= 12u)
		{
			float best = 1e30f, bx = 0.0f, bz = 0.0f;
			for (int k = 0; k < 16; k++)
			{
				const float a = (float) k * 0.392699f, dx = cosf(a), dz = sinf(a);
				float sc = total(px + dx * 1.5f, pz + dz * 1.5f, FLM_R_OUT, A_OUT);
				for (int i = 0; i < n; i++)                                           // not through its body
				{
					const float ox = fl[i].x - px, oz = fl[i].z - pz, al = ox * dx + oz * dz;
					if (al > 0.0f && al < 2.0f && fabsf(ox * dz - oz * dx) < 0.7f) sc += 3.0f;
				}
				if (dirF) sc -= 0.6f * (dx * hdx + dz * hdz);                          // rather on the way we are going
				if (sc >= best || !free_(dx, dz, 1.5f)) continue;
				best = sc; bx = dx; bz = dz;
			}
			if (best < 1e29f) { hdx = bx; hdz = bz; }
			else { hdx = px - fl[0].x; hdz = pz - fl[0].z; }                         // walls all round: straight away from it
			dirF = g_ppcTraceFrame;
		}
		const bool runOut = ram[(rob + 0x38) ^ 3] == 0x0C && spd >= 0.09f && mvx * hdx + mvz * hdz >= 0.7f * spd;   // already dashing that way: on with it
		bits = (UINT8) (lever(hdx, hdz) | (runOut ? 0 : SHIFT));
		g_flmUntil = g_ppcTraceFrame + 2; g_aiLogA75 = 200;
		return;
	}
	on = false;
	if (!(bits & 0xF0)) return;
	// outside: would the lever take us in?
	const float f = (float) (((bits & UP) ? 1 : 0) - ((bits & DOWN) ? 1 : 0)), g = (float) (((bits & RIGHT) ? 1 : 0) - ((bits & LEFT) ? 1 : 0));
	float mx = g_stFx * f - g_stFz * g, mz = g_stFz * f + g_stFx * g; const float ml = sqrtf(mx * mx + mz * mz);
	if (ml < 1e-3f) return;
	mx /= ml; mz /= ml;
	// 12/03 (owner): the flame is out all the while ATK is up, coming near is enough to be hit, and it can not turn meanwhile - so
	// no step nearer to it while within 5.5 of it (0.1: going past it is fine) unless we are behind it.
	bool nearer = false;
	for (int i = 0; i < n; i++)
	{
		const float vx = fl[i].x - px, vz = fl[i].z - pz, d = sqrtf(vx * vx + vz * vz);
		if (fl[i].atk && !g_flBack[fl[i].e] && d < FLM_R_OUT + (spd >= 0.06f ? 1.0f : 0.0f) && (d < 1e-3f || (vx * mx + vz * mz) / d > 0.1f)) nearer = true;
	}
	bool into = false;                                                             // not for one we are behind: going at its back is fine
	for (int i = 0; i < n; i++)
		if (!g_flBack[fl[i].e] && (depth(fl[i], px + mx * 0.6f, pz + mz * 0.6f, FLM_R_IN, A_IN) > 0.0f || depth(fl[i], px + mx * 0.3f, pz + mz * 0.3f, FLM_R_IN, A_IN) > 0.0f)) into = true;
	if (!into && !nearer) return;
	int w = 0; float wd = 1e30f;                                                   // the flame nearest to us (not one we are behind)
	for (int i = 0; i < n; i++) { if (g_flBack[fl[i].e]) continue; const float d = (fl[i].x - px) * (fl[i].x - px) + (fl[i].z - pz) * (fl[i].z - pz); if (d < wd) { wd = d; w = i; } }
	const float ox = px - fl[w].x, oz = pz - fl[w].z, sd = fl[w].fx * oz - fl[w].fz * ox >= 0.0f ? 1.0f : -1.0f;
	const float ol = sqrtf(ox * ox + oz * oz) + 1e-4f;
	bits = (UINT8) (lever(ox, oz) | SHIFT);                           // 12/03 (owner: not one frame of waiting): no way round - straight away from it (was Shift alone)
	for (int k = 0; k < 2; k++)                                       // round it, further off its front (the side we are on), or a bit outwards
	{
		float dx = -oz / ol * sd + (k ? ox / ol * 0.6f : 0.0f), dz = ox / ol * sd + (k ? oz / ol * 0.6f : 0.0f); const float l = sqrtf(dx * dx + dz * dz); dx /= l; dz /= l;
		if (total(px + dx * 0.6f, pz + dz * 0.6f, FLM_R_IN, A_IN) > 0.0f || !free_(dx, dz, 1.0f)) continue;
		bits = (UINT8) (lever(dx, dz) | SHIFT); break;               // Shift: ends the dash at once
	}
	g_flmUntil = g_ppcTraceFrame + 2; g_aiLogA75 = 201;
}
// 12/03 (owner: "every attack is evaded, first of all, the small fry's too"; "look at the enemy's input, it attacks because we are in
// its range"; "out of their ranges: attack one that can be attacked"): the one evade for all attacks but the flame, over the
// other moves. From 712 hits of the logs: the hit comes about 13 frames after ATK goes on, from 1.3 away and within 1.2-1.4;
// half of a boss's hits are on someone it is not after; straight out is in time for 61-65%, round to its side for 8% / 19%.
// A threat: any live enemy, whoever it is after, from the frame it writes a B / C into its input until the last attack of that
// input is over (SpkAtkPlan), or an invincible boss. Its range: the attack's reach from where it began (s_atkTab; 2.1 not known), at
// least 1.5 round it now, 65 degrees (boss 80) each side of its front.
//   In a range: Shift + the lever the best of 16 ways, a step of 1.0 (12 frames) - least deep in all the ranges, not at another
//   enemy, a wall or a drop (a75 = 210). Outside, and the lever would take us in: round it with Shift, else out (a75 = 211).
struct SpkThreat { float x, z, cx, cz, fx, fz, R, A; int e; };
// 12/03 (owner: no attacking an enemy an ally holds): held, or holding. The flags (+0x48) are off during the knees, going round and the
// throw (log: 30 hits on such enemies, flag 0); its own action group (+0x38, top byte) stays 09 all the while it is held.
static inline bool SpkInHold(const UINT8 *ram, UINT32 er) { return (*(const UINT32 *) &ram[er + 0x48] & 0x00300000u) || ram[(er + 0x38) ^ 3] == 0x09; }
static int SpkThreats(const UINT8 *ram, UINT32 rob, unsigned estart, float py, SpkThreat *t, int maxN)
{
	int n = 0;
	for (unsigned e = estart; e < 20 && n < maxN; e++)
	{
		const UINT32 er = 0x1A0000 + e * 0x4000;
		if (!SpkEnemyLive(ram, er) || g_flSt[e]) continue;                                     // the flame: SpkFlameDodge
		if ((*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) != (rob & 0x7FFFFF)) continue;      // 12/03 (owner): no need to evade the attacks of those after someone else
		const UINT32 k = *(const UINT32 *) &ram[er + 0x44];
		if (SpkInHold(ram, er)) continue;                                                       // holding / held
		if (fabsf(*(const float *) &ram[er + 0x384] - py) > 2.0f) continue;
		const bool boss = ram[(er + 0x73) ^ 3] >= 4, on = g_atkTrk[e].on;
		if (!on && ((k & 0x0003C800u) || !(SpkEnemyAtkSoon(ram, er) || SpkFryCombo(ram, e) || (boss && (k & 0x00000001u))))) continue;
		float reach = kCntReachDef; unsigned rec = 0;
		SpkAtkLookup(on ? g_atkTrk[e].m : (int) (short) *(const UINT16 *) &ram[(er + 0x3C) ^ 2], reach, rec);   // a charge shows its motion before ATK
		const float y = (float) (short) *(const UINT16 *) &ram[(er + 0x2A) ^ 2] * (3.14159265f / 32768.0f);
		SpkThreat &q = t[n++];
		q.cx = *(const float *) &ram[er + 0x380]; q.cz = *(const float *) &ram[er + 0x388];
		q.x = on ? g_atkTrk[e].x : q.cx; q.z = on ? g_atkTrk[e].z : q.cz;
		q.fx = -sinf(y); q.fz = -cosf(y); q.R = reach + 0.2f; q.A = boss ? 1.3963f : 1.1345f; q.e = (int) e;
	}
	return n;
}
static float SpkThreatDepth(const SpkThreat &q, float x, float z, float more)   // how far (x,z) is from being safe from it, 0 = safe
{
	const float dx = x - q.cx, dz = z - q.cz, d = sqrtf(dx * dx + dz * dz), ox = x - q.x, oz = z - q.z;
	float out = q.R + more - sqrtf(ox * ox + oz * oz); const float near_ = 1.5f + more - d;
	if (near_ > out) out = near_;
	if (out <= 0.0f) return 0.0f;
	float c = d > 1e-3f ? (dx * q.fx + dz * q.fz) / d : 1.0f;
	c = c > 1.0f ? 1.0f : c < -1.0f ? -1.0f : c;
	const float off = acosf(c), A = q.A + more;
	if (off >= A) return 0.0f;
	const float side = (A - off) * (d > 1.2f ? d : 1.2f) * 1.5f;                                // it turns with us: going round counts less
	return out < side ? out : side;
}
// 12/03 (owner, two drawings): each enemy has its attack range, a circle (2.1). 001: where two or more of them overlap - round to the
// left or the right, the shorter way, until only one is left (a75 = 212); 002: in one only - fight that one and evade by its input.
// Not counted: an enemy that can not attack now (down, reeling, dizzy, in a hold, stuck after its attack for 12 more frames or longer).
static bool SpkCanAttack(const UINT8 *ram, unsigned e, float py, UINT32 rob)
{
	const UINT32 er = 0x1A0000 + e * 0x4000;
	if ((*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) != (rob & 0x7FFFFF)) return false;   // 12/03 (owner): only those that are after us
	if (!SpkEnemyLive(ram, er) || g_flSt[e] || (*(const UINT32 *) &ram[er + 0x44] & 0x0003C800u) || SpkInHold(ram, er)) return false;
	if (fabsf(*(const float *) &ram[er + 0x384] - py) > 2.0f) return false;
	const SpkAtkTrack &t = g_atkTrk[e];
	if (t.offF && t.left == 0)
	{
		float reach; unsigned rec; SpkAtkLookup(t.m, reach, rec);
		if ((int) rec - (int) (g_ppcTraceFrame - t.offF) >= 12) return false;
	}
	return true;
}
static void SpkEvadeAll(const UINT8 *ram, UINT32 rob, unsigned estart, unsigned node, UINT8 &bits)
{
	const UINT8 UP = 0x20, DOWN = 0x10, LEFT = 0x80, RIGHT = 0x40, SHIFT = 0x04;
	static bool on = false; static float hx = 0.0f, hz = 0.0f, lx = 0.0f, lz = 0.0f, mvx = 0.0f, mvz = 0.0f; static UINT32 dirF = 0, lastF = 0;
	const float px = *(const float *) &ram[rob + 0x380], py = *(const float *) &ram[rob + 0x384], pz = *(const float *) &ram[rob + 0x388];
	if (lastF != g_ppcTraceFrame)
	{
		const bool gap = lastF + 1 != g_ppcTraceFrame;
		if (gap) on = false;
		mvx = gap ? 0.0f : px - lx; mvz = gap ? 0.0f : pz - lz; lx = px; lz = pz; lastF = g_ppcTraceFrame;
	}
	SpkAtkTrackTick(ram, estart);
	if ((*(const UINT32 *) &ram[rob + 0x48] & 0x00300000u) || (*(const UINT32 *) &ram[rob + 0x44] & 0x0803C000u) || g_selfInv) { on = false; return; }   // held / holding, hit, down, in the air, invincible
	SpkThreat t[16]; const int n = SpkThreats(ram, rob, estart, py, t, 16);   // 12/06: 16 (was 12)
	if (n == 0) on = false;
	float cx[16], cz[16]; int cs[16]; int nc = 0;                                                            // the enemies that can attack now
	for (unsigned e = estart; e < 20 && nc < 16; e++)
		if (SpkCanAttack(ram, e, py, rob)) { cx[nc] = *(const float *) &ram[0x1A0000 + e * 0x4000 + 0x380]; cz[nc] = *(const float *) &ram[0x1A0000 + e * 0x4000 + 0x388]; cs[nc] = (int) e; nc++; }
	auto inRanges = [&](float x, float z, float R, int skip) -> int {
		int v = 0;
		for (int i = 0; i < nc; i++) if (i != skip && (cx[i] - x) * (cx[i] - x) + (cz[i] - z) * (cz[i] - z) < R * R) v++;
		return v; };
	auto total = [&](float x, float z, float more) -> float { float v = 0.0f; for (int i = 0; i < n; i++) v += SpkThreatDepth(t[i], x, z, more); return v; };
	const float feet = py - FN_BODY;
	auto free_ = [&](float dx, float dz, float len) -> bool {
		if (!FloorNavBuild(ram)) return true;
		if (FnSegBlocked(ram, px, pz, px + dx * len, pz + dz * len, feet, FN_PAD)) return false;
		const int f = SpikeoutFloorUnder(ram, px + dx * len, pz + dz * len, feet);
		return f < 0 || fabsf(g_fn.y[f] - feet) <= FN_STEP * 2.0f; };
	auto bodies = [&](float x, float z) -> float {                                               // next to other enemies there (their range)
		float v = 0.0f;
		for (unsigned e = estart; e < 20; e++)
		{
			const UINT32 er = 0x1A0000 + e * 0x4000;
			if (!SpkEnemyLive(ram, er) || (*(const UINT32 *) &ram[er + 0x44] & 0x00028000u)) continue;
			const float ox = *(const float *) &ram[er + 0x380] - x, oz = *(const float *) &ram[er + 0x388] - z, d = sqrtf(ox * ox + oz * oz);
			if (d < 1.5f && fabsf(*(const float *) &ram[er + 0x384] - py) < 2.0f) v += (1.5f - d) * 0.5f;
		}
		return v; };
	auto lever = [&](float vx, float vz) -> UINT8 {
		const float fw = vx * g_stFx + vz * g_stFz, rg = vx * (-g_stFz) + vz * g_stFx, th = 0.38f * sqrtf(vx * vx + vz * vz);
		UINT8 b = 0;
		if (fw > th) b |= UP; else if (fw < -th) b |= DOWN;
		if (rg > th) b |= RIGHT; else if (rg < -th) b |= LEFT;
		return b; };
	auto pick = [&]() {
		float best = 1e30f, bx = 0.0f, bz = 0.0f;
		for (int k = 0; k < 16; k++)
		{
			const float a = (float) k * 0.392699f, dx = cosf(a), dz = sinf(a);
			float sc = 2.0f * total(px + dx, pz + dz, 0.1f) + total(px + dx * 0.4f, pz + dz * 0.4f, 0.1f) + bodies(px + dx, pz + dz)
				+ 0.3f * (float) inRanges(px + dx, pz + dz, kCntReachDef, -1);
			if (on) sc -= 0.3f * (dx * hx + dz * hz);
			if (sc >= best || !free_(dx, dz, 1.0f)) continue;
			best = sc; bx = dx; bz = dz;
		}
		if (best < 1e29f) { hx = bx; hz = bz; }
		else { hx = px - t[0].cx; hz = pz - t[0].cz; }
		dirF = g_ppcTraceFrame; };
	if (total(px, pz, on ? 0.2f : 0.0f) > 0.0f)
	{
		if (!on || g_ppcTraceFrame - dirF >= 6u)
		{
			const bool first = !on;
			pick(); on = true;
			if (first) SpikeoutGateNote(g_ppcTraceFrame, "[EVADE] node %u: out of the range of %d, E%d %s\n", node, n, t[0].e, g_atkTrk[t[0].e].on ? "ATK" : "input");
		}
		const float sp = sqrtf(mvx * mvx + mvz * mvz);
		const bool runOut = ram[(rob + 0x38) ^ 3] == 0x0C && sp >= 0.09f && mvx * hx + mvz * hz >= 0.7f * sp;   // already dashing that way
		bits = (UINT8) (lever(hx, hz) | (runOut ? 0 : SHIFT));
		g_flmUntil = g_ppcTraceFrame + 2; g_aiLogA75 = 210;
		return;
	}
	on = false;
	// 001: in two or more ranges, or the lever leads into them: round the enemy the lever goes to (none: the one with the shortest way),
	// left or right, to the place 1.3 from it that the fewest others reach. Kept to until there; no better place: fight on.
	{
		static int ovE = -1, ovS = 0, ovM = 0; static UINT32 ovF = 0, ov0 = 0;
		if (g_a38Mv || ovF + 1 != g_ppcTraceFrame) ovE = -1;
		ovF = g_ppcTraceFrame;
		int bk = -1, bs = 0, bm = 0;
		auto others = [&](int i, float a, float R) -> int { return inRanges(cx[i] + cosf(a) * 1.3f, cz[i] + sinf(a) * 1.3f, R, i); };
		for (int i = 0; i < nc; i++)                                                             // on the way already
			if (cs[i] == ovE)
			{
				const float ax = px - cx[i], az = pz - cz[i], a = atan2f(az, ax), d = sqrtf(ax * ax + az * az), r = d < 1.3f ? 1.3f : d;
				const float vx = cx[i] + cosf(a + 0.5f * (float) ovS) * r - px, vz = cz[i] + sinf(a + 0.5f * (float) ovS) * r - pz, vl = sqrtf(vx * vx + vz * vz) + 1e-4f;
				if (d < 4.0f && others(i, a, kCntReachDef + 0.1f) > ovM && g_ppcTraceFrame - ov0 < 90u && free_(vx / vl, vz / vl, 0.6f)) { bk = i; bs = ovS; bm = ovM; }
			}
		if (bk < 0)
		{
			ovE = -1;
			bool ov = !g_a38Mv && inRanges(px, pz, kCntReachDef, -1) >= 2; int keepL = -1;      // RYUJI's script: only for an attack that reaches us
			if (!g_a38Mv && (bits & 0xF0))
			{
				const float f = (float) (((bits & UP) ? 1 : 0) - ((bits & DOWN) ? 1 : 0)), g = (float) (((bits & RIGHT) ? 1 : 0) - ((bits & LEFT) ? 1 : 0));
				float mx = g_stFx * f - g_stFz * g, mz = g_stFz * f + g_stFx * g; const float ml = sqrtf(mx * mx + mz * mz);
				if (ml > 1e-3f)
				{
					mx /= ml; mz /= ml;
					if (inRanges(px + mx * 0.4f, pz + mz * 0.4f, kCntReachDef, -1) >= 2) ov = true;
					float bd = 1e30f;                                                    // the one the lever goes to
					for (int i = 0; i < nc; i++)
					{
						const float ax = cx[i] - px, az = cz[i] - pz, al = ax * mx + az * mz, off = fabsf(ax * mz - az * mx) + 0.3f * sqrtf(ax * ax + az * az);
						if (al > 0.0f && off < bd) { bd = off; keepL = i; }
					}
				}
			}
			float bc = 1e30f;
			for (int pass = keepL >= 0 ? 0 : 1; pass < 2 && ov && bk < 0; pass++)
				for (int i = 0; i < nc; i++)
				{
					const float ax = px - cx[i], az = pz - cz[i], d = sqrtf(ax * ax + az * az), a0 = atan2f(az, ax), r = d < 1.3f ? 1.3f : d;
					if (d >= 4.0f || (pass == 0 && i != keepL)) continue;
					const int base = others(i, a0, kCntReachDef);
					for (int sg = -1; sg <= 1; sg += 2)
					{
						int bn = base;
						for (int k = 1; k <= 15 && bn > 0; k++)
						{
							const float a = a0 + (float) sg * 0.2f * (float) k, x = cx[i] + cosf(a) * r, z = cz[i] + sinf(a) * r;
							if (inRanges(x, z, 0.9f, i) > 0) break;                  // another one stands in the way
							if (k == 3) { const float vx = x - px, vz = z - pz, vl = sqrtf(vx * vx + vz * vz) + 1e-4f; if (!free_(vx / vl, vz / vl, vl < 1.0f ? vl : 1.0f)) break; }
							const int m = others(i, a, kCntReachDef + 0.1f);
							if (m >= bn) continue;
							bn = m;
							const float c = r * 0.2f * (float) k + 3.0f * (float) m;
							if (c < bc) { bc = c; bk = i; bs = sg; bm = m; }
						}
					}
				}
			if (bk >= 0)
			{
				ovE = cs[bk]; ovS = bs; ovM = bm; ov0 = g_ppcTraceFrame;
				SpikeoutGateNote(g_ppcTraceFrame, "[EVADE] node %u: ranges overlap, round E%d (%d others reach there)\n", node, ovE, bm);
			}
		}
		if (bk >= 0)
		{
			const float ax = px - cx[bk], az = pz - cz[bk], d = sqrtf(ax * ax + az * az), a = atan2f(az, ax) + 0.5f * (float) bs, r = d < 1.3f ? 1.3f : d;
			bits = (UINT8) (lever(cx[bk] + cosf(a) * r - px, cz[bk] + sinf(a) * r - pz) | SHIFT);
			g_flmUntil = g_ppcTraceFrame + 2; g_aiLogA75 = 212;
		}
	}
	if (n == 0 || !(bits & 0xF0)) return;
	const float f = (float) (((bits & UP) ? 1 : 0) - ((bits & DOWN) ? 1 : 0)), g = (float) (((bits & RIGHT) ? 1 : 0) - ((bits & LEFT) ? 1 : 0));
	float mx = g_stFx * f - g_stFz * g, mz = g_stFz * f + g_stFx * g; const float ml = sqrtf(mx * mx + mz * mz);
	if (ml < 1e-3f) return;
	mx /= ml; mz /= ml;
	if (total(px + mx * 0.4f, pz + mz * 0.4f, 0.0f) <= 0.0f) return;
	int w = 0; float wd = -1.0f;
	for (int i = 0; i < n; i++) { const float d = SpkThreatDepth(t[i], px + mx * 0.4f, pz + mz * 0.4f, 0.0f); if (d > wd) { wd = d; w = i; } }
	const float ox = px - t[w].cx, oz = pz - t[w].cz, ol = sqrtf(ox * ox + oz * oz) + 1e-4f, sd = t[w].fx * oz - t[w].fz * ox >= 0.0f ? 1.0f : -1.0f;
	bits = (UINT8) (lever(ox, oz) | SHIFT);
	for (int k = 0; k < 3; k++)                                                                  // round it to its side, a bit outwards, the other side
	{
		const float s2 = k == 2 ? -sd : sd, o2 = k == 1 ? 0.6f : 0.0f;
		float dx = (-oz * s2 + ox * o2) / ol, dz = (ox * s2 + oz * o2) / ol; const float l = sqrtf(dx * dx + dz * dz); dx /= l; dz /= l;
		if (total(px + dx * 0.4f, pz + dz * 0.4f, 0.0f) > 0.0f || !free_(dx, dz, 1.0f)) continue;
		bits = (UINT8) (lever(dx, dz) | SHIFT); break;
	}
	g_flmUntil = g_ppcTraceFrame + 2; g_aiLogA75 = 211;
}
// 12/03 (owner: "only run away now, stop every attack; only go near the enemies and run away; cornered: dash through between a and b,
// until away; stop with Shift and turn back to the enemies; again and again"). Only enemies after us are run away from.
//   near (a75 = 214): at the nearest one (after us first), lever only; the AI's own way while it is 6 or more away or behind a wall.
//   away (215; 210 / 212 of SpkEvadeAll first): one within 1.8, or an attack written that reaches us, or two ranges over us: Shift + lever,
//     facing them, until all are 3.0 away and nothing is coming.
//   cornered (216): no way of 2.0 that keeps off them (1.5, or as near as now) and is free of walls: dash through the widest gap - lever 3,
//     off 1, then held, no Shift - until all are 3.5 away. Then Shift until the dash has stopped (217), lever at the nearest until we
//     face it within 30 degrees (218), near again.
// 12/03 (owner, later: "attacks: only b-b at an enemy that came into 1.2; right after b-b away, as now"): near goes on in to 1.2 (was: away at 1.8);
// an enemy that comes within 1.2 and can be hit, with no attack coming at us - b-b at it (219: the lever at it, B 4, off 4, B 4, off 4),
// then away. The same one again only once it was 1.8 away. An attack coming cuts the b-b.
// 12/03 (owner, later: "merge this evade into the logic from before"; kTestBB off): the AI's own moves and attacks go through as they are -
// until an attack is written that reaches us (or an invincible one after us is within 1.8): away / cornered dash / stop / turn as above, then
// back to the AI's own. Two ranges over us: round one first (212). No attack is started while one after us has an attack written or on that
// reaches us, or at an enemy an ally holds. A C held stays held on the way. Nothing of it while we are invincible.
static int g_fleeTgt = -1; static UINT32 g_fleeTgtF = 0;   // whom it goes for, for the target marker
static bool g_fleeGate = false;        // going at a gate to break (BotCanOpenGate): the AI's own lever and buttons
static UINT32 g_fleeBBF = 0;           // the frame of a b-b: B is let through
static void SpkFleeOnly(const UINT8 *ram, UINT32 rob, unsigned estart, unsigned node, UINT8 &bits)
{
	const UINT8 UP = 0x20, DOWN = 0x10, LEFT = 0x80, RIGHT = 0x40, SHIFT = 0x04;
	enum { NEAR_, AWAY, DASH, STOP, TURN, BB };
	static bool used[20] = {}; static int bbE = -1;                                              // used: hit, and not 1.8 away since
	static int st = NEAR_; static UINT32 stF = 0, lastF = 0, dirF = 0, slowF = 0, dsF = 0; static int lastA = 0; static float hx = 0.0f, hz = 0.0f, lx = 0.0f, lz = 0.0f; static UINT8 lastB = 0;
	const UINT32 now = g_ppcTraceFrame;
	if (lastF == now) { bits = lastB; if (lastA) g_aiLogA75 = lastA; return; }                                                   // called several times a frame
	const float px = *(const float *) &ram[rob + 0x380], py = *(const float *) &ram[rob + 0x384], pz = *(const float *) &ram[rob + 0x388];
	const bool gap = lastF + 1 != now;
	const float spd = gap ? 0.0f : sqrtf((px - lx) * (px - lx) + (pz - lz) * (pz - lz));
	if (gap) { st = NEAR_; for (bool &u : used) u = false; }
	lastF = now; lx = px; lz = pz;
	const UINT8 prevB = gap ? 0 : lastB;
	if (*(const UINT32 *) &ram[rob + 0x48] & 0x00300000u) { st = NEAR_; lastB = bits; lastA = 0; return; }   // 12/03 (owner): holding: round to its back and the throw, as before (held: getting free)
	const UINT8 aiB = bits; const int aiA = g_aiLogA75;
	if (kTestBB && !g_fleeGate) bits &= (UINT8) ~0x03;                                          // no B, no C, but for a gate
	lastB = bits; lastA = 0;
	if (*(const UINT32 *) &ram[rob + 0x44] & 0x0003C800u) { st = NEAR_; return; }               // hit, down
	if (!kTestBB && g_selfInv) { st = NEAR_; return; }
	struct En { float x, z, d; bool me, hit, after, held, inv; int e; } q[20]; int n = 0; int nr = -1, nrMe = -1, nrH = -1; float dMe = 1e30f;
	for (unsigned e = estart; e < 20; e++)
	{
		const UINT32 er = 0x1A0000 + e * 0x4000;
		if (!SpkEnemyLive(ram, er)) { used[e] = false; continue; }
		if (fabsf(*(const float *) &ram[er + 0x384] - py) > 2.0f) continue;
		En &v = q[n]; v.x = *(const float *) &ram[er + 0x380]; v.z = *(const float *) &ram[er + 0x388]; v.e = (int) e;
		v.d = sqrtf((v.x - px) * (v.x - px) + (v.z - pz) * (v.z - pz));
		if (v.d >= 1.8f) used[e] = false;
		const UINT32 k = *(const UINT32 *) &ram[er + 0x44]; const bool after = (*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) == (rob & 0x7FFFFF);
		v.after = after; v.held = SpkInHold(ram, er); v.inv = (k & 0x00000001u) || *(const UINT16 *) &ram[(er + 0x3F22) ^ 2] != 0;
		v.hit = !(k & 0x08038001u) && *(const UINT16 *) &ram[(er + 0x3F22) ^ 2] == 0 && !v.held;   // not down / lying / rising / in the air / invincible / in a hold
		v.me = !v.held && (used[e] || (after && !(k & 0x00028000u)));                                        // away from it: after us and up, or just hit
		if (v.d < 4.0f && FloorNavBuild(ram) && FnSegBlocked(ram, px, pz, v.x, v.z, py - FN_BODY, 0.05f)) { v.hit = false; v.me = false; used[e] = false; }   // behind a wall or a closed gate
		if (nr < 0 || v.d < q[nr].d) nr = n;
		if (v.hit && (nrH < 0 || v.d < q[nrH].d)) nrH = n;
		if (v.hit && after && (nrMe < 0 || v.d < q[nrMe].d)) nrMe = n;
		if (v.me && v.d < dMe) dMe = v.d;
		n++;
	}
	if (n == 0) { st = NEAR_; return; }                                                          // nobody here: the AI's own way
	const En &tg = q[nrMe >= 0 && q[nrMe].d < 10.0f ? nrMe : nrH >= 0 ? nrH : nr];                // one that can be hit, after us first
	g_fleeTgt = tg.e; g_fleeTgtF = now;
	const float feet = py - FN_BODY;
	auto free_ = [&](float dx, float dz, float len) -> bool {
		if (!FloorNavBuild(ram)) return true;
		if (FnSegBlocked(ram, px, pz, px + dx * len, pz + dz * len, feet, FN_PAD)) return false;
		const int f = SpikeoutFloorUnder(ram, px + dx * len, pz + dz * len, feet);
		return f < 0 || fabsf(g_fn.y[f] - feet) <= FN_STEP * 2.0f; };
	auto lever = [&](float vx, float vz) -> UINT8 {
		const float fw = vx * g_stFx + vz * g_stFz, rg = vx * (-g_stFz) + vz * g_stFx, th = 0.38f * sqrtf(vx * vx + vz * vz);
		UINT8 b = 0;
		if (fw > th) b |= UP; else if (fw < -th) b |= DOWN;
		if (rg > th) b |= RIGHT; else if (rg < -th) b |= LEFT;
		return b; };
	auto minMe = [&](float x, float z) -> float { float m = 1e30f; for (int i = 0; i < n; i++) if (q[i].me) { const float d = sqrtf((q[i].x - x) * (q[i].x - x) + (q[i].z - z) * (q[i].z - z)); if (d < m) m = d; } return m; };
	auto enter = [&](int s) { st = s; stF = now; dirF = 0; };
	SpkThreat t[16]; const int nt = SpkThreats(ram, rob, estart, py, t, 16);   // 12/06: 16 (was 12)
	float dep = 0.0f; for (int i = 0; i < nt; i++) dep += SpkThreatDepth(t[i], px, pz, 0.2f);
	int in = 0; for (int i = 0; i < n; i++) if (q[i].me && q[i].d < kCntReachDef && SpkCanAttack(ram, (unsigned) q[i].e, py, rob)) in++;
	bool no18 = false; for (int i = 0; i < n; i++) if (q[i].me && q[i].d < 1.8f && (kTestBB ? used[q[i].e] || !q[i].hit : q[i].inv)) no18 = true;   // just hit, or can not be hit
	const bool danger = st == NEAR_ ? dep > 0.0f || no18 : dMe < 1.8f || dep > 0.0f || in >= 2;
	const bool clear = dMe >= 1.8f && dep <= 0.0f;                                              // 12/03 (owner): 1.8 (was 3.0)
	if (st == AWAY && clear) enter(NEAR_);
	if ((st == NEAR_ || st == TURN || st == STOP) && danger) enter(AWAY);
	UINT8 evB = 0; int evA = -1;                                                                 // SpkEvadeAll once a frame (it keeps the side it goes round)
	auto evade = [&](UINT8 b) { if (evA >= 0) return; evB = b; g_aiLogA75 = 0; SpkEvadeAll(ram, rob, estart, node, evB); evA = g_aiLogA75; };
	bool round_ = false;                                                                         // two ranges over us and a way out of one: that before the b-b
	if (kTestBB && in >= 2 && st != BB && st != DASH) { evade(lever(tg.x - px, tg.z - pz)); round_ = evA == 212; }
	// b-b
	if (st == BB && (dep > 0.0f || now - stF >= 16u)) enter(AWAY);
	// 12/03 (owner): an enemy an ally holds is not hit - nor by a b-b at the one beside it (within 1.35, 45 degrees of that way)
	auto heldIn = [&](float x, float z) -> bool {
		const float vx = x - px, vz = z - pz, vl = sqrtf(vx * vx + vz * vz) + 1e-4f;
		for (int i = 0; i < n; i++)
			if (q[i].held && q[i].d <= 1.35f && ((q[i].x - px) * vx + (q[i].z - pz) * vz) > 0.7071f * vl * q[i].d) return true;
		return false; };
	if (st == BB) { const UINT32 br = 0x1A0000 + (UINT32) bbE * 0x4000; if (heldIn(*(const float *) &ram[br + 0x380], *(const float *) &ram[br + 0x388])) enter(AWAY); }
	// 12/03 (owner): the input of those after us before we attack - one that has an attack written or on and reaches us, whichever way it
	// faces now (it turns, we can not move until our attack is over): no attack, away from it.
	bool risk = false;
	for (int i = 0; i < nt; i++)
	{
		const float d1 = (t[i].cx - px) * (t[i].cx - px) + (t[i].cz - pz) * (t[i].cz - pz), d2 = (t[i].x - px) * (t[i].x - px) + (t[i].z - pz) * (t[i].z - pz);
		if ((d1 < d2 ? d1 : d2) < t[i].R * t[i].R) risk = true;
	}
	if (!kTestBB && st == NEAR_ && !g_fleeGate && (aiB & 0x03 & ~prevB))                           // the AI starts an attack: not in the middle of our own move
	{
		const UINT32 act = *(const UINT32 *) &ram[rob + 0x38]; const UINT8 c = (UINT8) (act >> 24);
		if (risk && (act == 0 || c == 0x01 || c == 0x02 || c == 0x0C || c == 0x0D || c == 0x10 || c == 0x12)) enter(AWAY);
	}
	bool back = false; for (int i = 0; i < n; i++) if (used[q[i].e]) back = true;                // still on the way back from the last one: no other b-b
	if (kTestBB && st != BB && st != DASH && dep <= 0.0f && !back && !round_)
	{
		const UINT8 act = ram[(rob + 0x38) ^ 3];
		// 12/03 (owner): one that is not after us in there - the target goes over to it. Running from those after us comes first: not
		// while we are on the way away, nor with one of them (up) within its range (2.1) of us.
		int b = -1, o = -1; bool chased = st == AWAY;
		for (int i = 0; i < n; i++)
		{
			if (q[i].after && q[i].me && q[i].d < kCntReachDef) chased = true;
			if (!q[i].hit || used[q[i].e] || q[i].d > 1.35f || heldIn(q[i].x, q[i].z)) continue;                            // 12/03 (owner): attack range 1.35 (tried 1.8, 1.5, 1.2)
			int &w = q[i].after ? b : o;
			if (w < 0 || q[i].d < q[w].d) w = i;
		}
		if (o >= 0 && !chased) b = o;
		if (b >= 0 && (act == 0x00 || act == 0x01 || act == 0x02 || act == 0x12)) { if (risk) enter(AWAY); else { enter(BB); bbE = q[b].e; used[bbE] = true; } }
	}
	if (st == BB)
	{
		const UINT32 de = now - stF, er = 0x1A0000 + (UINT32) bbE * 0x4000;
		bits = lever(*(const float *) &ram[er + 0x380] - px, *(const float *) &ram[er + 0x388] - pz);
		if ((de & 7u) < 4u) bits |= 0x01;
		g_fleeTgt = bbE; g_fleeTgtF = now; g_fleeGate = false;
		g_fleeBBF = now; g_aiLogA75 = 219; lastB = bits; lastA = 219; g_flmUntil = now + 2;
		return;
	}
	// away: the best way, and whether there is one
	float bx = 0.0f, bz = 0.0f; bool way = false;
	if (st == AWAY)
	{
		float best = 1e30f;
		for (int k = 0; k < 24; k++)
		{
			const float a = (float) k * 0.261799f, dx = cosf(a), dz = sinf(a);
			bool ok = true; float sc = 0.0f;
			for (int i = 0; i < n && ok; i++)
			{
				if (!q[i].me) continue;
				const float lim = (q[i].d < 1.5f ? q[i].d : 1.5f) - 0.15f;
				for (int s = 1; s <= 4; s++)
				{
					const float x = px + dx * 0.5f * (float) s - q[i].x, z = pz + dz * 0.5f * (float) s - q[i].z, d = sqrtf(x * x + z * z);
					if (d < lim) { ok = false; break; }
					if (d < 3.5f) sc += (3.5f - d) * (3.5f - d);
				}
			}
			if (!ok) continue;
			for (int i = 0; i < nt; i++) sc += 3.0f * SpkThreatDepth(t[i], px + dx, pz + dz, 0.2f);
			if (dirF) sc -= 2.0f * (dx * hx + dz * hz);
			if (sc >= best || !free_(dx, dz, 1.0f) || !free_(dx, dz, 2.0f)) continue;
			best = sc; bx = dx; bz = dz; way = true;
		}
		if (!way && dMe < 2.5f) enter(DASH);
	}
	if (st == AWAY)
	{
		evade(lever(tg.x - px, tg.z - pz));                                                      // an attack coming, two ranges: as before
		if (evA == 210 || evA == 212) { bits = evB; g_aiLogA75 = evA; dirF = 0; }
		else if (way)
		{
			if (!dirF || now - dirF >= 6u) { hx = bx; hz = bz; dirF = now; }
			bits = (UINT8) (lever(hx, hz) | SHIFT); g_aiLogA75 = 215;
		}
		else { bits = (UINT8) (lever(px - tg.x, pz - tg.z) | SHIFT); g_aiLogA75 = 215; }
	}
	else if (st == DASH)
	{
		if (!dirF) dsF = now;
		const UINT32 de = now - dsF;
		if (spd >= 0.04f) slowF = now;
		if (de > 10u && (dMe >= 3.5f || de >= 120u)) { enter(STOP); }
		else
		{
			if (!dirF || (de > 14u && (now - slowF > 8u || !free_(hx, hz, 0.8f))))               // the gap: wide, free behind, far from them at the end
			{
				float best = -1e30f;
				for (int k = 0; k < 32; k++)
				{
					const float a = (float) k * 0.196350f, dx = cosf(a), dz = sinf(a);
					float len = 4.0f; while (len > 0.9f && !free_(dx, dz, len)) len -= 1.0f;
					if (len < 0.9f) continue;
					float c = 1.2f;                                                  // the nearest body beside the way
					for (int i = 0; i < n; i++)
					{
						const float ox = q[i].x - px, oz = q[i].z - pz, al = ox * dx + oz * dz, lat = fabsf(ox * dz - oz * dx);
						if (al > 0.0f && al < len + 0.5f && lat < c) c = lat;
					}
					const float end = minMe(px + dx * len, pz + dz * len);
					float sc = 2.0f * c + (end < 4.0f ? end : 4.0f) + (c < 0.5f ? (c - 0.5f) * 10.0f : 0.0f);
					if (sc > best) { best = sc; hx = dx; hz = dz; }
				}
				if (!dirF) SpikeoutGateNote(now, "[FLEE] node %u: cornered (%.2f to the nearest, %d after us in range) - dash through\n", node, dMe, in);
				dirF = slowF = stF = now;
			}
			const UINT32 d2 = now - stF; const UINT8 b = lever(hx, hz);
			const UINT32 off = (prevB & 0xF0) == b && d2 == 0 ? 1u : 0u;                     // already held that way: let go first, else no tap
			static UINT32 sh = 0; if (d2 == 0) sh = off;
			if (d2 < sh) bits = 0;
			else bits = d2 - sh == 3u ? 0 : b;
			if (d2 >= 18u && spd >= 0.04f && spd < 0.09f && ram[(rob + 0x38) ^ 3] != 0x0C) stF = now + 1;   // walking: the taps again
			g_aiLogA75 = 216;
		}
	}
	if (st == STOP)
	{
		const UINT8 act = ram[(rob + 0x38) ^ 3];
		if (now - stF >= 1u && act != 0x0C && act != 0x0D && act != 0x10) enter(TURN);
		else if (now - stF >= 8u) enter(TURN);
		else { bits = SHIFT; g_aiLogA75 = 217; }
	}
	if (st == TURN)
	{
		const float y = (float) (short) *(const UINT16 *) &ram[(rob + 0x2A) ^ 2] * (3.14159265f / 32768.0f);
		const float c = ((tg.x - px) * -sinf(y) + (tg.z - pz) * -cosf(y)) / (tg.d + 1e-4f);
		if (c > 0.866f || now - stF >= 30u) enter(NEAR_);
		else { bits = lever(tg.x - px, tg.z - pz); g_aiLogA75 = 218; }
	}
	if (!kTestBB)
	{
		if (st == NEAR_)                                                                     // the AI's own way; round two ranges / an attack
		{
			evade(aiB);
			if (evA >= 210 && evA <= 212) { bits = evB; g_aiLogA75 = evA; }
			else
			{
				bits = aiB; g_aiLogA75 = aiA;
				const float y = (float) (short) *(const UINT16 *) &ram[(rob + 0x2A) ^ 2] * (3.14159265f / 32768.0f);
				if ((bits & 0x03) && !g_fleeGate && heldIn(px - sinf(y), pz - cosf(y))) bits &= (UINT8) ~0x03;   // an ally's hold in front of us
				lastB = bits; lastA = aiA;
				return;
			}
		}
		if (*(const UINT16 *) &ram[(rob + 0x224E) ^ 2] && (prevB & 0x02)) bits |= 0x02;          // a C held: letting go of it here is an attack
		g_fleeGate = false; lastB = bits; lastA = g_aiLogA75; g_flmUntil = now + 2;              // the combo is dropped
		return;
	}
	if (st == NEAR_ && tg.d < 6.0f && !g_fleeGate)
	{
		const float dx = (tg.x - px) / (tg.d + 1e-4f), dz = (tg.z - pz) / (tg.d + 1e-4f);
		if (free_(dx, dz, tg.d > 1.0f ? tg.d - 0.5f : 0.5f))
		{
			bits = !tg.hit && tg.d < 1.8f ? (UINT8) (lever(-dx, -dz) | SHIFT) : (UINT8) (lever(dx, dz) | (tg.d <= 1.2f ? SHIFT : 0));   // in to 1.2 (Shift from there: no grab)
			g_aiLogA75 = 214;
			if (tg.hit) { evade(bits); if (evA >= 210 && evA <= 212) { bits = evB; g_aiLogA75 = evA; } else g_aiLogA75 = 214; }   // round two ranges on the way in (212), round an attack (211)
		}
	}
	if (!(g_fleeGate && st == NEAR_)) bits &= (UINT8) ~0x03;
	lastB = bits; lastA = g_aiLogA75;
	g_fleeGate = g_fleeGate && st == NEAR_;                                                      // running away first: no kick then
	g_flmUntil = now + 2;                                                                        // the combo is dropped
}
// 12/02 (owner): a nearby ally using its SP - we hold ours back. Every player's SP (Rob +0x3F25) is watched; a drop is an SP
// used (a special, the appeal). True when another live player within 6 of us (me = our Rob) dropped SP in the last 60 frames.
static bool SpkAllySpNear(const UINT8 *ram, UINT32 me)
{
	static UINT32 lastF = ~0u; static UINT8 spPrev[8]; static UINT32 spUsedF[8]; static bool init = false;
	if (!init) { for (int i = 0; i < 8; i++) { spPrev[i] = 0; spUsedF[i] = 0; } init = true; }
	if (lastF != g_ppcTraceFrame)
	{
		lastF = g_ppcTraceFrame;
		for (unsigned p = 0; p < 8; p++)
		{
			const UINT32 pr = 0x1A0000 + p * 0x4000;
			const UINT8 sp = (*(const UINT32 *) &ram[pr] & 1) ? ram[(pr + 0x3F25) ^ 3] : 0;
			if (sp < spPrev[p]) spUsedF[p] = g_ppcTraceFrame;
			spPrev[p] = sp;
		}
	}
	const unsigned pc = ram[0x10065A ^ 3];
	const unsigned np = (pc >= 1 && pc <= 8) ? pc : 4;
	const float mx = *(const float *) &ram[me + 0x380], mz = *(const float *) &ram[me + 0x388];
	for (unsigned p = 0; p < np; p++)
	{
		const UINT32 pr = 0x1A0000 + p * 0x4000;
		if (pr == me || !(*(const UINT32 *) &ram[pr] & 1) || !spUsedF[p] || g_ppcTraceFrame - spUsedF[p] >= 60u) continue;
		const float qx = *(const float *) &ram[pr + 0x380] - mx, qz = *(const float *) &ram[pr + 0x388] - mz;
		if (qx * qx + qz * qz < 36.0f) return true;
	}
	return false;
}
static UINT8 SpikeoutAIInputBits(const UINT8 *ram);
// 12/02 (owner, Ⓨ): the game reads the inputs twice a frame - the bot thinks once a frame, the 2nd read gets the same answer
static UINT8 SpikeoutAIOnce(const UINT8 *ram)
{
	static UINT32 f = ~0u; static UINT8 b = 0;
	if (f != g_ppcTraceFrame) { f = g_ppcTraceFrame; b = SpikeoutAIInputBits(ram);
		static const bool s_cmb = DevEnv("PONMI_COMBO") != nullptr;	// TEMP 12/21: B-B-B, C-C-C, C+J, dash B+C in turn (looking at the motions)
		if (s_cmb && g_ppcTraceFrame > 2000 && ram[0x10402D ^ 3])
		{
			const unsigned t = g_ppcTraceFrame % 960; b = 0;
			auto on = [&](unsigned a, unsigned n) { return t >= a && t < a + n; };
			if (on(0, 44) && t % 8 < 4) b = 0x01;	// B-B-B then C
			if (on(44, 110) && t % 8 < 4) b = 0x02;
			if (on(220, 130) && t % 8 < 4) b = 0x02;	// C string
			if (on(400, 4)) b = 0x0A;	// C+J, C, C
			if (on(404, 80) && t % 8 < 4) b = 0x02;
			if (on(540, 4)) b = 0x03;	// B+C
			if (on(700, 3) || on(707, 45)) b = 0x20;	// dash, C, C
			if (on(746, 4)) b = 0x22;
			if (on(756, 60) && t % 8 < 4) b = 0x02;
			if (on(850, 3) || on(857, 45)) b = 0x20;	// dash, jump, C, C
			if (on(886, 6)) b = 0x28;
			if (on(900, 50) && t % 8 < 4) b = 0x02;
			return b;
		}
		static const char *s_idle = DevEnv("PONMI_IDLE");	// TEMP 12/21: no input from this frame on
		if (s_idle && g_ppcTraceFrame > (UINT32) atoi(s_idle)) { b = (g_ppcTraceFrame % 1500 < 20) ? 0x20 : 0; return b; }	// (a step now and then: does the pose let go?)
		static const char *s_bj = DevEnv("PONMI_BJ");	// TEMP 12/22: B+J, C+J, B-B-B in turn; the player's height and joints each frame -> bjlog.txt
		if (s_bj && g_ppcTraceFrame > 2060 && ram[0x10402D ^ 3])
		{
			const unsigned t = g_ppcTraceFrame % 600; const UINT8 bot = b; b = 0;
			static const int s_bjm = atoi(s_bj);	// 2: B-B-B only, 3: C-C-C, every 200 frames (an enemy is put in front); 4: dash B+J
			if ((s_bjm == 2 || s_bjm == 3) && (!g_bjEnemy || ram[0x10402C ^ 3] == 7)) return b = bot;	// the bot clears the prologue;	// (the bot walks on until an enemy is there)
			if (s_bjm == 2 || s_bjm == 3) { const unsigned u = g_ppcTraceFrame % 200; static const unsigned s_bjEnd = DevEnv("PONMI_BJEND") ? atoi(DevEnv("PONMI_BJEND")) : 92; if (u >= 60 && u < s_bjEnd && u % 8 < 4) b = s_bjm == 2 ? 0x01 : 0x02; if (u >= 5 && u < std::max(170u, s_bjEnd) && !DevEnv("PONMI_BJNOSHIFT")) b |= 0x04; return b; }	// Shift held, as the owner plays
			if (s_bjm == 4) { const unsigned u = g_ppcTraceFrame % 300; if ((u >= 100 && u < 103) || (u >= 107 && u < 150)) b = 0x20; if (u >= 130 && u < 134) b |= 0x09; return b; }
			if (s_bjm == 6) { const unsigned u = g_ppcTraceFrame % 200, w = g_ppcTraceFrame / 200 % 3; if (w < 2) { const UINT8 d = g_ppcTraceFrame / 600 % 2 ? 0x10 : 0x20; if ((u >= 40 && u < 43) || (u >= 47 && u < 90)) b = d; if (u >= 70 && u < 74) b |= w ? 0x0A : 0x03; } else if (u >= 20 && u < 170 && u % 8 < 4) b = 0x01; return b; }	// 6: dash B+C, dash C+J, B-B-B-B-B-B (in the air)
			if (s_bjm == 5) { const unsigned u = g_ppcTraceFrame % 400; if (u >= 100 && u < 104) b = 0x09; if (u >= 200 && u < 204) b = 0x03; if (u >= 300 && u < 304) b = 0x0A; return b; }	// 5: B+J, B+C, C+J
			if (t >= 100 && t < 104) b = 0x09;
			if (t >= 300 && t < 304) b = 0x0A;
			if (t >= 450 && t < 500 && t % 8 < 4) b = 0x01;
			return b;
		}
		static const bool s_emo = DevEnv("PONMI_EMOTE") != nullptr;	// TEMP 12/21: the lever once round (right, then left in turn) + B
		if (s_emo && g_ppcTraceFrame > 2060 && ram[0x10402D ^ 3])
		{
			static const UINT8 kR[4] = { 0x40, 0x10, 0x80, 0x20 }, kL[4] = { 0x80, 0x10, 0x40, 0x20 };
			const unsigned t = g_ppcTraceFrame % 500, r = t - 100; b = 0;
			if (r < 24) { b = (g_ppcTraceFrame / 500 & 1 ? kL : kR)[r / 6]; if (r >= 20) b |= 0x01; }
			return b;
		}
		static const bool s_thr = DevEnv("PONMI_THRBOT") != nullptr;	// TEMP 12/21: walk into the nearest enemy (the grab), then try the throw inputs in turn
		if (s_thr && g_ppcTraceFrame > 2000 && ram[0x10402D ^ 3])	// not on the character select
		{
			const unsigned node = ram[0x10065B ^ 3], pc = ram[0x10065A ^ 3];
			if (node >= 1 && node <= 8 && pc >= 1)
			{
				const UINT32 rob = 0x1A0000 + (node - 1) * 0x4000;
				const float px = *(const float *) &ram[rob + 0x380], pz = *(const float *) &ram[rob + 0x388];
				float bd = 2.2f, vx = 0, vz = 0;
				for (unsigned r = pc; r < 20; r++)
				{
					const UINT32 rb = 0x1A0000 + r * 0x4000;
					if (!(*(const UINT32 *) &ram[rb] & 0x80000000u) && *(const UINT32 *) &ram[rb] == 0) continue;
					if ((short) *(const UINT16 *) &ram[(rb + 0x3F02) ^ 2] <= 0) continue;
					const float dx = *(const float *) &ram[rb + 0x380] - px, dz = *(const float *) &ram[rb + 0x388] - pz, dd = sqrtf(dx * dx + dz * dz);
					if (dd < bd) { bd = dd; vx = dx; vz = dz; }
				}
				auto lev = [&](float x, float z) -> UINT8 {
					const float fw = x * g_stFx + z * g_stFz, rg = x * (-g_stFz) + z * g_stFx, th = 0.38f * sqrtf(x * x + z * z);
					UINT8 q = 0; if (fw > th) q |= 0x20; else if (fw < -th) q |= 0x10; if (rg > th) q |= 0x40; else if (rg < -th) q |= 0x80; return q; };
				static unsigned n = 0, held = 0;
				const unsigned m = *(const UINT16 *) &ram[(rob + 0x3C) ^ 2];
				if (*(const UINT32 *) &ram[rob + 0x48] & 0x00200000u)
				{
					if (!held) n++;
					held++; b = 0;
					// the owner: C = round to the back (not from a back hold), B = a hit in the hold (the third downs), lever + B = the throw
					const bool back = m == 749 || (*(const UINT32 *) &ram[rob + 0x48] & 0x2000u);
					if (held > 24 && (held & 15) < 4)
						if (n >= 2) { b = 0x0B; g_aiSpecOkUntil = g_ppcTraceFrame + 30; } else switch ((n / 2) % 5) { case 1: b = (UINT8) (lev(vx, vz) | 0x01); break; case 2: b = 0x01; break; case 3: b = back ? 0x01 : 0x02; break;
							case 4: b = back ? 0x08 : 0x02; break; case 0: b = (UINT8) (lev(-vx, -vz) | 0x01); break; }
				}
				else { held = 0; if (bd < 2.2f && (vx != 0 || vz != 0)) b = lev(vx, vz); }
			}
		}
	}
	return b;
}
// 12/02 (owner, Ⓥ): outside a planned special (crowd special, appeal, grab specials), B / C / J must not all come together within
// 4 frames (the game takes a B then C+J on the next frame as B+C+J - the special). A button newly pressed that would complete the
// set is held back for that frame. Once per frame (later calls in the same frame give the same answer).
static UINT8 SpkBcjGuard(UINT8 bits)
{
	static UINT32 lastF = ~0u; static UINT8 lastOut = 0, prevOut = 0; static UINT32 pressF[3] = { 0, 0, 0 };
	if (g_ppcTraceFrame == lastF) return lastOut;
	if (lastF != ~0u) prevOut = lastOut;
	lastF = g_ppcTraceFrame;
	static const UINT8 K[3] = { 0x01, 0x02, 0x08 };   // B, C, J
	UINT8 out = bits;
	if (g_ppcTraceFrame >= g_aiSpecOkUntil && !g_lindaSeqOn)   // 12/02 (owner): Linda's front-hold sequence (C, then B+J with C held) is let through
	{
		// "recent" = down now or newly pressed within the last 4 frames
		bool recent[3]; bool fresh[3];
		for (int k = 0; k < 3; k++)
		{
			fresh[k] = (bits & K[k]) && !(prevOut & K[k]);
			recent[k] = (bits & K[k]) || (g_ppcTraceFrame - pressF[k] < 4u && pressF[k]);
		}
		if (recent[0] && recent[1] && recent[2])
		{
			for (int k = 0; k < 3; k++) if (fresh[k]) out &= (UINT8) ~K[k];
			if (out == bits)   // nothing fresh (all three held on from before): let go of J
				out &= (UINT8) ~0x08;
		}
	}
	for (int k = 0; k < 3; k++) if ((out & K[k]) && !(prevOut & K[k])) pressF[k] = g_ppcTraceFrame ? g_ppcTraceFrame : 1;
	lastOut = out;
	return out;
}

static UINT8 SpikeoutAIInputBits(const UINT8 *ram)   // returns active-high bits to press
{
	static unsigned fr = 0; fr++;
	g_aiItemSeek = false;   // 11/17: set again below by the item seek when it runs this call
	g_aiWeaponPress = false;
	unsigned node = ram[0x10065B ^ 3];
	if (g_spikeoutAILog && node >= 1 && node <= 8 && ram[0x10402D ^ 3]) SpikeoutGateFlagLog(ram, node);
	unsigned pcnt = ram[0x10065A ^ 3];            // player count: players are slots 0..pcnt-1,
	if (node < 1 || node > 8) return 0;           //   enemies start at slot pcnt (4 in 4-link, 8 in 8-link)
	{   // the area we came from (11/10, for area 74's gate): the last area before this one, the passage (36) skipped
		static unsigned curA = 0; unsigned a = ram[0x10402D ^ 3];
		if (a && a != SPIKEOUT_AREA_GATE_PASSAGE && a != curA) { g_spikeoutPrevArea = curA; curA = a; }
	}
	if (ram[0x10402D ^ 3] == SPIKEOUT_AREA_GATE_PASSAGE) return 0;   // gate passage (area 36): the AI stops thinking
	UINT32 rob = 0x1A0000 + (node - 1) * 0x4000;
	UINT32 pflags = *(const UINT32 *) &ram[rob + 0x00];
	// 12/02 (owner): after a down, getting up + about 100 frames is invincible. The get-up motion writes the timer Rob +0x3F22
	// itself (motion command at 0x2215C; it ticks down at 0x1E384). g_selfInv: our mot_kind shows rise (0x00010000), or the
	// get-up ended within 200 frames and the timer has more than 20 frames left (owner c: the last 20 frames are normal). If the
	// timer was 0 when the get-up ended: 80 frames from then (100 - 20).
	{
		static UINT32 riseEndF = 0; static bool rising = false, riseSeen = false, invPrev = false; static UINT16 timerAtEnd = 0;
		const bool aliveMe = (pflags & 1) && (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > 0;
		const bool riseNow = aliveMe && (*(const UINT32 *) &ram[rob + 0x44] & 0x00010000u);
		const UINT16 invT = *(const UINT16 *) &ram[(rob + 0x3F22) ^ 2];
		if (rising && !riseNow) { riseEndF = g_ppcTraceFrame; timerAtEnd = invT; riseSeen = true; }
		rising = riseNow;
		bool inv = riseNow;
		if (!inv && riseSeen && aliveMe && g_ppcTraceFrame - riseEndF < 200u)
			inv = timerAtEnd > 0 ? invT > 20 : g_ppcTraceFrame - riseEndF < 80u;
		if (inv != invPrev)
			SpikeoutGateNote(g_ppcTraceFrame, inv ? "[RISEINV] node %u: getting up - invincible, no evading / getting away (timer %u)\n"
			                                      : "[RISEINV] node %u: invincibility over (timer %u)\n", node, (unsigned) invT);
		invPrev = inv; g_selfInv = inv;
	}
	float px = *(const float *) &ram[rob + 0x380];
	float pz = *(const float *) &ram[rob + 0x388];
	unsigned estart = (pcnt >= 1 && pcnt <= 8) ? pcnt : 4;
	float bestd = 1e30f, ex = 0, ez = 0; int found = 0, nact = 0, tSlot = -1;
	for (unsigned e = estart; e < 20; e++)   // enemy Robs (12/06: every slot up to 19 - with 5-7 players the copies fill 17-19; was 12 slots from estart)
	{
		UINT32 er = 0x1A0000 + e * 0x4000;
		if (!(*(const UINT32 *) &ram[er + 0x00] & 1)) continue;
		nact++;
		float cx = *(const float *) &ram[er + 0x380];
		float cz = *(const float *) &ram[er + 0x388];
		float dx = cx - px, dz = cz - pz, d = dx * dx + dz * dz;
		if (d < bestd) { bestd = d; ex = cx; ez = cz; found = 1; tSlot = (int) e; }
	}
	SpkFlameTick(ram, rob, estart, node);
	SpkA75WallTick(ram, rob, estart);
	// 11/25 (owner, 3rd): the target is simply the nearest live enemy (Rob +0 bit 1, HP > 0). Left out only: one on another
	// level we could not get to (held out 10 s while it stays there, g_aiHeightExclUntil) and, in area 75's start room,
	// anything but PYTHON while it lives (SpkA75Skip) - the area's own rule.
	{
		const float myY = *(const float *) &ram[rob + 0x384];
		// 12/29 (owner): the floor heights count, by the rule the game's enemies pick a player with (0x53F70, 0x540FC; +0x1ACC = the
		// floor under a Rob): the floors 1.69 or more apart and further apart than the way there on the ground (d2 = its square) -
		// (nearly) right above / below, not picked. Bosses are gone for on any floor. ovr[]: those for us, filled in further down.
		bool ovr[20] = { false };
		auto overRule = [&](UINT32 pr, UINT32 er, float d2) {
			if (ram[(er + 0x73) ^ 3] >= 4) return false;
			const float dy = fabsf(*(const float *) &ram[er + 0x1ACC] - *(const float *) &ram[pr + 0x1ACC]);
			return dy >= 1.69f && dy * dy > d2; };
		auto hExcl = [&](int sl) { return sl >= 0 && sl < 20 && (g_a75Walled[sl] || (g_ppcTraceFrame < g_aiHeightExclUntil[sl] &&
			fabsf(*(const float *) &ram[0x1A0000 + (unsigned) sl * 0x4000 + 0x384] - myY) > AI_HEIGHT_GAP) || ovr[sl]); };   // 11/11: came down -> fair game again
		// 11/25 (owner, 4th): the pairing from before today back. Every cabinet sees the same game state, so each works out the
		// same player <-> enemy pairs for EVERYONE: the closest free player and free enemy are paired, again and again (last
		// frame's pairs count at a quarter of the distance, so they don't flip); players left over take the enemy nearest to
		// them. Two players don't pile onto one enemy while another stands free. All live players and enemies are paired (the
		// same on every cabinet); our own rules come after it.
		static int prevAssign[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
		int plist[8], np = 0, elist[16], ne = 0;   // 12/06: 16 enemy slots (4-19 with 4 players; was 12)
		float ppx[8], ppz[8], eex[16], eez[16];
		for (unsigned p = 0; p < estart && p < 8; p++)
		{
			const UINT32 pr = 0x1A0000 + p * 0x4000;
			if (!(*(const UINT32 *) &ram[pr] & 1) || (short) *(const UINT16 *) &ram[(pr + 0x3F02) ^ 2] <= 0) continue;
			ppx[np] = *(const float *) &ram[pr + 0x380]; ppz[np] = *(const float *) &ram[pr + 0x388]; plist[np++] = (int) p;
		}
		for (unsigned e = estart; e < 20 && ne < 16; e++)
		{
			const UINT32 er = 0x1A0000 + e * 0x4000;
			if (!SpkEnemyLive(ram, er)) continue;
			eex[ne] = *(const float *) &ram[er + 0x380]; eez[ne] = *(const float *) &ram[er + 0x388]; elist[ne++] = (int) e;
		}
		int assign[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };   // per player slot: enemy slot
		bool pUsed[8] = { false }, eUsed[16] = { false };
		// 11/25 (owner): no pair with an enemy 8 or more further than that player's nearest enemy (log, area 86: two bots were
		// paired with enemies 22-24 away while one stood 2-4 from them). Such a player is left over (-> its nearest enemy).
		float pNear[8];
		bool over[8][16] = { { false } };                      // 12/29: [player][enemy] right above / below (none when all of them are)
		for (int i = 0; i < np; i++)
		{
			bool other = false;
			for (int j = 0; j < ne; j++)
			{
				const float dx = eex[j] - ppx[i], dz = eez[j] - ppz[i];
				over[i][j] = overRule(0x1A0000 + (unsigned) plist[i] * 0x4000, 0x1A0000 + (unsigned) elist[j] * 0x4000, dx * dx + dz * dz);
				if (!over[i][j]) other = true;
			}
			if (!other) for (int j = 0; j < ne; j++) over[i][j] = false;
		}
		for (int i = 0; i < np; i++)
		{
			pNear[i] = 1e30f;
			for (int j = 0; j < ne; j++)
			{
				const float dx = eex[j] - ppx[i], dz = eez[j] - ppz[i], d = sqrtf(dx * dx + dz * dz);
				if (d < pNear[i] && !over[i][j]) pNear[i] = d;
			}
		}
		// 12/03 (owner): area 75 - small fry (class under 4) 6 or more from a player are nothing to that player, as long as there is something else
		// for it: a boss anywhere or fry nearer than 6 (else nobody would finish the last ones). far75[i]: player i ignores them.
		bool far75[8] = { false };
		const bool inA75 = ram[0x10402D ^ 3] == 75;
		auto fry75 = [&](int sl) { return ram[(0x1A0000 + (unsigned) sl * 0x4000 + 0x73) ^ 3] < 4; };
		if (inA75)
			for (int i = 0; i < np; i++)
				for (int j = 0; j < ne && !far75[i]; j++)
				{
					const float dx = eex[j] - ppx[i], dz = eez[j] - ppz[i];
					if (hExcl(elist[j])) continue;
					if (!fry75(elist[j]) || dx * dx + dz * dz < 36.0f) far75[i] = true;
				}
		auto skip75 = [&](int i, int j) { const float dx = eex[j] - ppx[i], dz = eez[j] - ppz[i]; return far75[i] && fry75(elist[j]) && dx * dx + dz * dz >= 36.0f; };
		for (int k = 0; k < np && k < ne; k++)
		{
			float bd2 = 1e30f; int bp = -1, be = -1;
			for (int i = 0; i < np; i++)
			{
				if (pUsed[i]) continue;
				for (int j = 0; j < ne; j++)
				{
					if (eUsed[j] || skip75(i, j) || over[i][j]) continue;
					float dx = eex[j] - ppx[i], dz = eez[j] - ppz[i], d = dx * dx + dz * dz;
					if (sqrtf(d) >= pNear[i] + 8.0f) continue;   // 11/25: too far beyond its nearest

					if (prevAssign[plist[i]] == elist[j]) d *= 0.25f;
					if (d < bd2) { bd2 = d; bp = i; be = j; }
				}
			}
			if (bp < 0) break;
			pUsed[bp] = true; eUsed[be] = true; assign[plist[bp]] = elist[be];
		}
		for (int i = 0; i < np; i++)                          // left over: the nearest enemy
		{
			if (pUsed[i] || ne == 0) continue;
			float bd2 = 1e30f; int be = -1;
			for (int j = 0; j < ne; j++)
			{
				if (skip75(i, j) || over[i][j]) continue;
				float dx = eex[j] - ppx[i], dz = eez[j] - ppz[i], d = dx * dx + dz * dz;
				if (prevAssign[plist[i]] == elist[j]) d *= 0.25f;
				if (d < bd2) { bd2 = d; be = j; }
			}
			if (be >= 0) assign[plist[i]] = elist[be];
		}
		for (int i = 0; i < 8; i++) prevAssign[i] = assign[i];
		bool ign75[20] = { false };                            // area 75: the far fry we ignore - off the list for all the rules below
		for (int i = 0; i < np; i++)
			if (plist[i] == (int) node - 1)
			{
				int n2 = 0;
				for (int j = 0; j < ne; j++) { if (skip75(i, j)) { ign75[elist[j]] = true; continue; } eex[n2] = eex[j]; eez[n2] = eez[j]; elist[n2++] = elist[j]; }
				ne = n2; break;
			}
		// 11/25 (owner, 4th): the lock from before today (only this part): an enemy held by another player (its mot_kind2
		// tsukamare 0x00100000) is left to them - unless we hold someone and it is within 2 of us (then it is ours).
		const bool meHold = (*(const UINT32 *) &ram[rob + 0x48] & 0x00200000u) != 0;
		auto locked = [&](int sl) {
			const UINT32 er = 0x1A0000 + (unsigned) sl * 0x4000;
			if (!(*(const UINT32 *) &ram[er + 0x48] & 0x00100000u) && ram[(er + 0x38) ^ 3] != 0x09) return false;   // 12/03: 09 = held, the flag is off during the knees and the throw
			const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
			return !(meHold && qx * qx + qz * qz < 4.0f); };
		// ours: the paired one if we can go for it; else the nearest one we can (as before: not on another level we could not
		// get to, area 75's bosses-only rule; now also not locked)
		auto distOf = [&](int sl) { const UINT32 er = 0x1A0000 + (unsigned) sl * 0x4000;
			const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz; return qx * qx + qz * qz; };
		auto usable = [&](int sl) { return !SpkFlameOn(ram, 0x1A0000 + (unsigned) sl * 0x4000) && !SpkA75Skip(ram, estart, sl) && !hExcl(sl) && !locked(sl); };
		// 12/29: those right above / below us are off our list while there is another one we can go for (at low HP: other than a
		// boss); else they stay on it and the floor path takes us up / down the stairs to them.
		{
			const bool lowMe = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= kLowHp;
			bool r[20] = { false }, other = false;
			for (int j = 0; j < ne; j++)
			{
				const int sl = elist[j]; const UINT32 er = 0x1A0000 + (unsigned) sl * 0x4000;
				if (overRule(rob, er, distOf(sl))) r[sl] = true;
				else if (usable(sl) && !(lowMe && ram[(er + 0x73) ^ 3] >= 4)) other = true;
			}
			if (other) memcpy(ovr, r, sizeof(ovr));
		}
		int mine = -1; float bd = 1e30f; bool anyHigh = false;
		const int paired = assign[node - 1];
		if (paired >= 0 && usable(paired)) { mine = paired; bd = distOf(paired); }
		else
			for (int j = 0; j < ne; j++)
			{
				const int sl = elist[j];
				if (SpkA75Skip(ram, estart, sl)) continue;
				if (hExcl(sl)) { anyHigh = true; continue; }
				if (locked(sl)) continue;
				const float d = distOf(sl);
				if (d < bd) { bd = d; mine = sl; }
			}
		// 11/25 (owner): area 87 - with a live boss (class 4+) and 2 or fewer small fry left, the target is the boss (the
		// nearest one); but a small fry within 2 of us is fought first (the nearest such). Not held-by-another / other level.
		if (ram[0x10402D ^ 3] == 87)
		{
			int nFry = 0, boss = -1, fry2 = -1; float bossD = 1e30f, fryD = 4.0f;
			for (int j = 0; j < ne; j++)
			{
				const int sl = elist[j];
				const bool isBoss = ram[(0x1A0000 + (unsigned) sl * 0x4000 + 0x73) ^ 3] >= 4;
				const float d = distOf(sl);
				if (isBoss) { if (!hExcl(sl) && !locked(sl) && d < bossD) { bossD = d; boss = sl; } }
				else
				{
					nFry++;
					if (!hExcl(sl) && !locked(sl) && d < fryD) { fryD = d; fry2 = sl; }
				}
			}
			if (boss >= 0 && nFry <= 2)   // 11/25 (owner): 2 or fewer small fry left (back from "whatever the count")
			{
				if (fry2 >= 0) { mine = fry2; bd = fryD; }
				else { mine = boss; bd = bossD; }
			}
		}
		// 11/25 (owner): our target is down (mot_kind down 0x00020000 / down_pose 0x00008000) or getting up (rise 0x00010000)
		// and no other live enemy is within 3 of us -> it stays our target (no switch). Ends when it is up, dead or gone, or
		// another enemy comes within 3.
		{
			static int dnPrev = -1;
			g_aiDnKeep = false;
			if (dnPrev >= (int) estart && dnPrev < 20)
			{
				const UINT32 dr = 0x1A0000 + (unsigned) dnPrev * 0x4000;
				const bool alive = SpkEnemyLive(ram, dr);
				const UINT32 dk = *(const UINT32 *) &ram[dr + 0x44];
				bool other3 = false;
				for (int j = 0; j < ne && !other3; j++) if (elist[j] != dnPrev && !ovr[elist[j]] && distOf(elist[j]) < 9.0f) other3 = true;
				if (alive && (dk & 0x00038000u) && !other3) { mine = dnPrev; bd = distOf(dnPrev); g_aiDnKeep = true; }
			}
			dnPrev = mine;
		}
		// 11/25 (owner): our target is a boss that is down (down 0x00020000 / down_pose 0x00008000 / rise 0x00010000): an
		// enemy other than a boss within 2 of us -> that one is the target (the nearest) and we fight it; none -> the boss
		// stays the target and we wait for it to get up (g_aiBossDownWait; the input part stands, then dashes away at its
		// rise). Remembered while the boss stays down (g_aiBossDownSlot), so a fight with the small fry does not lose it.
		{
			// 11/25 (owner, 2nd): "down" = (down or down_pose) and not air (0x08000000); kept on through its rise (0x00010000)
			auto bossDown = [&](int sl, bool keep) { if (sl < (int) estart || sl >= 20) return false; const UINT32 br = 0x1A0000 + (unsigned) sl * 0x4000;
				if (!SpkEnemyLive(ram, br) || ram[(br + 0x73) ^ 3] < 4) return false;
				const UINT32 k = *(const UINT32 *) &ram[br + 0x44];
				return ((k & 0x00028000u) && !(k & 0x08000000u)) || (keep && (k & 0x00010000u)); };
			if (!bossDown(g_aiBossDownSlot, true)) g_aiBossDownSlot = -1;
			if ((short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= kLowHp) g_aiBossDownSlot = -1;   // 12/02 (owner): no waiting for a downed boss at HP 150 or less
			else if (g_aiBossDownSlot < 0 && bossDown(mine, false)) g_aiBossDownSlot = mine;
			g_aiBossDownWait = false;
			if (g_aiBossDownSlot >= 0)
			{
				int fry = -1; float fd = 1e30f;   // 12/29 (owner): any we can go for, however far (was: within 2)
				for (int j = 0; j < ne; j++)
				{
					const int sl = elist[j];
					if (ram[(0x1A0000 + (unsigned) sl * 0x4000 + 0x73) ^ 3] >= 4 || hExcl(sl) || locked(sl)) continue;
					const float d = distOf(sl);
					if (d < fd) { fd = d; fry = sl; }
				}
				if (fry >= 0) { if (mine != fry) g_aiDnKeep = false; mine = fry; bd = fd; }
				else { if (mine != g_aiBossDownSlot) g_aiDnKeep = false; mine = g_aiBossDownSlot; bd = distOf(mine); g_aiBossDownWait = true; }
				if (mine == g_aiBossDownSlot) g_aiDnKeep = false;   // no C hold at a boss's get-up: we dash away instead
			}
		}
		// 12/02 (owner): enemies on the ground come first - an enemy in the air (mot_kind air 0x08000000) or down and not in
		// the air (down 0x00020000 / down_pose 0x00008000) is our target only while no enemy on the ground can be gone for
		// (the nearest such one otherwise). After all the rules above (the down-keep and the boss-down wait included).
		{
			auto grounded = [&](int sl) { const UINT32 k = *(const UINT32 *) &ram[0x1A0000 + (unsigned) sl * 0x4000 + 0x44];
				return !(k & 0x08000000u) && !(k & 0x00028000u); };
			if (mine >= 0 && !grounded(mine))
			{
				int gs = -1; float gd = 4.0f;   // 12/02 (owner, 2nd): only a ground enemy within 2
				for (int j = 0; j < ne; j++)
				{
					const int sl = elist[j];
					if (!usable(sl) || !grounded(sl)) continue;
					const float d = distOf(sl);
					if (d < gd) { gd = d; gs = sl; }
				}
				if (gs >= 0) { mine = gs; bd = gd; g_aiDnKeep = false; g_aiBossDownWait = false; }
			}
		}
		// 12/02 (owner, from the logs): help a surrounded ally. No live enemy within 3 of us and an ally (a live player, not
		// us) within 10 of us has 3 or more live enemies within 3 of it -> our target is the one of those enemies nearest to us
		// (one we can go for). The nearest such ally first.
		{
			bool mineNear = false;
			for (int j = 0; j < ne && !mineNear; j++) if (!ovr[elist[j]] && distOf(elist[j]) < 9.0f) mineNear = true;
			if (!mineNear)
			{
				int hs = -1; float hAllyD = 100.0f, hd = 1e30f;
				for (int i = 0; i < np; i++)
				{
					if (plist[i] == (int) node - 1) continue;
					const float ax = ppx[i] - px, az = ppz[i] - pz, ad = ax * ax + az * az;
					if (ad >= hAllyD) continue;
					int cnt = 0, best = -1; float bdm = 1e30f;
					for (int j = 0; j < ne; j++)
					{
						const float qx = eex[j] - ppx[i], qz = eez[j] - ppz[i];
						if (qx * qx + qz * qz >= 9.0f) continue;
						cnt++;
						if (!usable(elist[j])) continue;
						const float d = distOf(elist[j]);
						if (d < bdm) { bdm = d; best = elist[j]; }
					}
					if (cnt >= 3 && best >= 0) { hAllyD = ad; hs = best; hd = bdm; }
				}
				if (hs >= 0) { mine = hs; bd = hd; g_aiDnKeep = false; g_aiBossDownWait = false; }
			}
		}
		// 12/02 (owner): our HP 150 or less - not a boss (class 4+) as the target while an enemy other than a boss can be gone
		// for (the nearest such one).
		if (mine >= 0 && (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= kLowHp && ram[(0x1A0000 + (unsigned) mine * 0x4000 + 0x73) ^ 3] >= 3 &&
		    (short) *(const UINT16 *) &ram[(0x1A0000 + (unsigned) mine * 0x4000 + 0x3F02) ^ 2] > 100)   // 12/02 (owner, 10th): one with HP 100 or less is fine   // 12/02 (owner, 2nd): class 3+ (was 4+)
		{
			int fs = -1; float fd = 1e30f;
			for (int j = 0; j < ne; j++)
			{
				const int sl = elist[j];
				if (ram[(0x1A0000 + (unsigned) sl * 0x4000 + 0x73) ^ 3] >= 3 || !usable(sl)) continue;   // 12/02 (owner, 2nd): class 3+
				const float d = distOf(sl);
				if (d < fd) { fd = d; fs = sl; }
			}
			if (fs >= 0) { mine = fs; bd = fd; g_aiDnKeep = false; g_aiBossDownWait = false; }
		}
		// 12/02 (owner): boss lure. The fry spawn points come from the area's init script (group 2 command 0x29 -> a table of
		// x, y, z, direction, 16 bytes each, up to x = FFFFFFFF). A boss (class 4+) is taken away from them by its handler:
		// before it reaches the lure point the handler is whoever that boss targets (it changes with the boss's target);
		// once the handler is there (within 1.5) it stays the handler of that boss (marked in its link record +0x2D8, so no
		// one else takes that boss) until the boss is gone or the handler dies / leaves the area. The lure point: a floor cell
		// on our level, floor 1 to every side, 10 or more from every spawn point, with a floor path from us; the nearest such.
		// 15 s without getting there: that point (and 3 round it) is left out and the next one is picked. Not in area 75's
		// bosses-only start room. Handlers: their boss is the target. Everyone else: no boss as the target while an enemy
		// other than a boss can be gone for.
		{
			static unsigned lArea = ~0u; static float spX[32], spZ[32]; static unsigned nSp = 0;
			static float badX[8], badZ[8]; static unsigned nBad = 0; static UINT32 lPickF = 0; static bool lHave = false;
			const unsigned curA = ram[0x10402D ^ 3];
			auto rb = [&](UINT32 a) { return (UINT32) ram[a ^ 3]; };
			auto rw = [&](UINT32 a) { return (rb(a) << 24) | (rb(a + 1) << 16) | (rb(a + 2) << 8) | rb(a + 3); };
			if (curA != lArea)
			{
				lArea = curA; nSp = 0; nBad = 0; lHave = false; g_lureRole = 0; g_lureBoss = -1; g_lureMark = 0; g_lureGiveUp = -1;
				UINT32 a = *(const UINT32 *) &ram[0xA1D24 + 8 * curA], t = 0;
				for (int k = 0; k < 256 && a >= 0x80000 && a < 0x800000; k++)
				{
					const UINT32 g = rb(a), c = rb(a + 1), l = rb(a + 2);
					if (l == 0) break;
					if (g == 2 && c == 0x29) t = rw(a + 4);
					a += l;
				}
				if (t >= 0x80000 && t < 0x800000)
					for (unsigned i = 0; i < 32; i++)
					{
						const UINT32 xw = *(const UINT32 *) &ram[t + 16 * i];
						if (xw == 0xFFFFFFFFu) break;
						const float x = *(const float *) &ram[t + 16 * i], z = *(const float *) &ram[t + 16 * i + 8];
						if (!(x == x) || fabsf(x) > 2000.0f || fabsf(z) > 2000.0f) break;
						spX[nSp] = x; spZ[nSp] = z; nSp++;
					}
				SpikeoutGateNote(g_ppcTraceFrame, "[LURE] node %u: area %u - %u fry spawn points\n", node, curA, nSp);
			}
			auto isBoss = [&](int sl) { return sl >= (int) estart && sl < 20 && ram[(0x1A0000 + (unsigned) sl * 0x4000 + 0x73) ^ 3] >= 4; };
			const bool lureOn = kBossLure && nSp > 0 && !SpikeoutA75BossOnly(ram) && (*(const UINT32 *) &ram[rob] & 1) && ram[0x10402C ^ 3] != 7;   // 12/02 (owner, 16th): no lure in stage 7
			const bool lowMe = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= kLowHp;   // 12/02 (owner, 2nd): HP 150 or less - no boss handler
			// bosses held by a handler that is there (their link records), us included
			auto takenByOther = [&](int sl) {
				unsigned total = ram[0x10065A ^ 3]; if (total > 8) total = 8;
				for (unsigned n2 = 1; n2 < total; n2++)
				{
					const UINT32 rec = *(const UINT32 *) &ram[SpkNodeTab() + 4 * n2];
					if (rec < 0x100000 || rec >= 0x7FF000) continue;
					if ((*(const UINT32 *) &ram[rec + 0x2D8] & 0xFF) == (UINT32) (sl + 1)) return true;
				}
				return false; };
			if (!lureOn || (g_lureBoss >= 0 && !SpkEnemyLive(ram, 0x1A0000 + (unsigned) g_lureBoss * 0x4000))) { g_lureRole = 0; g_lureBoss = -1; lHave = false; }
			// 12/02 (owner, 9th): every other live player at HP 150 or less - no luring; the fry first (the nearest one).
			bool othersLow = false;
			{
				unsigned nOth = 0, nLowO = 0;
				for (unsigned p2 = 0; p2 < estart && p2 < 8; p2++)
				{
					const UINT32 pr = 0x1A0000 + p2 * 0x4000;
					if (pr == rob || !(*(const UINT32 *) &ram[pr] & 1)) continue;
					nOth++; if ((short) *(const UINT16 *) &ram[(pr + 0x3F02) ^ 2] <= kAllyLowHp) nLowO++;
				}
				othersLow = nOth > 0 && nLowO == nOth;
			}
			static bool lOthersLow = false;
			if (othersLow != lOthersLow && lureOn && !lowMe)
				SpikeoutGateNote(g_ppcTraceFrame, "[LURE] node %u: %s\n", node, othersLow ? "everyone else at HP 150 or less - no luring, the fry first" : "someone else over HP 150 again - luring again");
			lOthersLow = othersLow;
			if (othersLow && g_lureRole != 0) { g_lureRole = 0; g_lureBoss = -1; lHave = false; }
			if (lowMe && g_lureRole != 0) { SpikeoutGateNote(g_ppcTraceFrame, "[LURE] node %u: HP 150 or less - no longer the handler of boss E%d\n", node, g_lureBoss); g_lureRole = 0; g_lureBoss = -1; lHave = false; }
			if (lureOn && !lowMe && !othersLow && g_lureRole != 2)
			{
				int b = -1;                                          // a boss targeting us that no one there holds
				for (int j = 0; j < ne && b < 0; j++)
				{
					const int sl = elist[j];
					if (!isBoss(sl) || takenByOther(sl) || sl == g_lureGiveUp) continue;
					if ((*(const UINT32 *) &ram[0x1A0000 + (unsigned) sl * 0x4000 + 0x32E4] & 0x7FFFFF) == (rob & 0x7FFFFF)) b = sl;
				}
				if (b < 0) { g_lureRole = 0; g_lureBoss = -1; }
				else
				{
					if (b != g_lureBoss) { g_lureBoss = b; lHave = false; }
					g_lureRole = 1;
					if (lHave && g_ppcTraceFrame - lPickF > 863u && nBad < 8) { badX[nBad] = g_lureX; badZ[nBad] = g_lureZ; nBad++; lHave = false;
						SpikeoutGateNote(g_ppcTraceFrame, "[LURE] node %u: lure point (%.1f, %.1f) not reached in 15 s - next\n", node, g_lureX, g_lureZ); }
					// 12/02 (owner, 3rd): the lure point per boss, in boss slot order (the same on every cabinet): among the floor
					// cells on that boss's level (floor 1 to every side, 10+ from every spawn point, 3+ from a point left out),
					// within 25 of the boss, 8+ from the points of the bosses before it - the one furthest from the spawn points
					// and the live small fry (the nearest of those counts); of the best 8, the first with a floor path from the
					// boss. Ours is the one for our boss.
					static UINT32 lRetryF = 0; bool lDefer = false;   // 12/02 (owner, Ⓧ): a failed pick waits 2 s before the next try
					if (!lHave && g_ppcTraceFrame >= lRetryF && FloorNavBuild(ram))
					{
						float usedX[8], usedZ[8]; unsigned nUsed = 0;
						for (int j = 0; j < ne && !lHave; j++)
						{
							const int bs = elist[j];
							if (!isBoss(bs)) continue;
							const UINT32 br = 0x1A0000 + (unsigned) bs * 0x4000;
							const float bx = *(const float *) &ram[br + 0x380], bz = *(const float *) &ram[br + 0x388];
							const float bfeet = *(const float *) &ram[br + 0x384] - FN_ENEMY_BODY;
							struct Cand { float sc, x, z, y; }; std::vector<Cand> cs;
							for (size_t n = 0; n < g_fn.y.size(); n++)
							{
								const float y = g_fn.y[n];
								if (fabsf(y - bfeet) > FN_STEP) continue;
								const int c = g_fn.ncell[n]; const float x = FnCx(c), z = FnCz(c);
								if ((x - bx) * (x - bx) + (z - bz) * (z - bz) > 625.0f) continue;
								bool ok = true; float sc = 1e30f;
								for (unsigned i = 0; i < nSp && ok; i++) { const float d = (x - spX[i]) * (x - spX[i]) + (z - spZ[i]) * (z - spZ[i]); if (d < 100.0f) ok = false; if (d < sc) sc = d; }
								for (unsigned i = 0; i < nBad && ok; i++) if ((x - badX[i]) * (x - badX[i]) + (z - badZ[i]) * (z - badZ[i]) < 9.0f) ok = false;
								for (unsigned i = 0; i < nUsed && ok; i++) if ((x - usedX[i]) * (x - usedX[i]) + (z - usedZ[i]) * (z - usedZ[i]) < 64.0f) ok = false;
								if (!ok) continue;
								for (int k2 = 0; k2 < ne; k2++)
								{
									if (isBoss(elist[k2])) continue;
									const UINT32 er = 0x1A0000 + (unsigned) elist[k2] * 0x4000;
									const float d = (x - *(const float *) &ram[er + 0x380]) * (x - *(const float *) &ram[er + 0x380]) + (z - *(const float *) &ram[er + 0x388]) * (z - *(const float *) &ram[er + 0x388]);
									if (d < sc) sc = d;
								}
								static const float sdx[4] = { 1, -1, 0, 0 }, sdz[4] = { 0, 0, 1, -1 };
								for (int k = 0; k < 4 && ok; k++)
								{
									const int q = FnNodeAt(x + sdx[k], z + sdz[k], y + 0.4f - FN_STEP, false);
									if (q < 0 || fabsf(g_fn.y[q] - y) > 0.3f) ok = false;
								}
								if (ok) cs.push_back({ sc, x, z, y });
							}
							std::sort(cs.begin(), cs.end(), [](const Cand &u, const Cand &v) { return u.sc > v.sc; });
							bool got = false; float gx = 0.0f, gz = 0.0f;
							for (size_t i = 0; i < cs.size() && i < 8 && !got; i++)
							{
								float tx2, tz2; bool jp;
								(void) tx2; (void) tz2; (void) jp;
								const int rr = SpkFnReach(ram, bx, bfeet + FN_BODY, bz, cs[i].x, cs[i].y, cs[i].z);
								if (rr < 0) { lDefer = true; break; }
								if (rr == 1) { got = true; gx = cs[i].x; gz = cs[i].z; }
							}
							if (lDefer) break;
							if (!got) continue;
							if (nUsed < 8) { usedX[nUsed] = gx; usedZ[nUsed] = gz; nUsed++; }
							if (bs == b)
							{
								g_lureX = gx; g_lureZ = gz; lHave = true; lPickF = g_ppcTraceFrame;
								SpikeoutGateNote(g_ppcTraceFrame, "[LURE] node %u: boss E%d - lure point (%.1f, %.1f), %.1f away, %.1f from spawn / fry\n", node, b, g_lureX, g_lureZ,
								                 sqrtf((gx - px) * (gx - px) + (gz - pz) * (gz - pz)), sqrtf(cs[0].sc));
							}
						}
					}
					if (lHave && (g_lureX - px) * (g_lureX - px) + (g_lureZ - pz) * (g_lureZ - pz) < 2.25f)
					{ g_lureRole = 2; SpikeoutGateNote(g_ppcTraceFrame, "[LURE] node %u: at the lure point with boss E%d - its handler now\n", node, b); }
					if (!lHave) { g_lureRole = 0; lRetryF = g_ppcTraceFrame + (lDefer ? 1u : 115u); }          // no lure point: fight it where it is
				}
			}
			if (g_lureGiveUp >= 0 && !SpkEnemyLive(ram, 0x1A0000 + (unsigned) g_lureGiveUp * 0x4000)) g_lureGiveUp = -1;
			// 12/02 (owner, 13th): taking a boss (role 1) and it stays further than 4 from us for 5 s - give up luring that boss.
			{
				static UINT32 wStart = ~0u;
				bool waiting = false;
				if (g_lureRole == 1 && g_lureBoss >= 0)
				{
					const UINT32 br = 0x1A0000 + (unsigned) g_lureBoss * 0x4000;
					const float qx = *(const float *) &ram[br + 0x380] - px, qz = *(const float *) &ram[br + 0x388] - pz;
					waiting = qx * qx + qz * qz > 16.0f;
				}
				if (!waiting) wStart = ~0u;
				else if (wStart == ~0u) wStart = g_ppcTraceFrame;
				else if (g_ppcTraceFrame - wStart >= 288u)
				{
					SpikeoutGateNote(g_ppcTraceFrame, "[LURE] node %u: boss E%d did not come within 4 in 5 s - no more luring it\n", node, g_lureBoss);
					g_lureGiveUp = g_lureBoss; g_lureRole = 0; g_lureBoss = -1; lHave = false; wStart = ~0u;
				}
			}
			g_lureMark = g_lureRole == 2 ? (UINT32) (g_lureBoss + 1) : 0;
			if (g_lureRole >= 1 && g_lureBoss >= 0) { mine = g_lureBoss; bd = distOf(mine); g_aiDnKeep = false; g_aiBossDownWait = false; }
			else if (lureOn && mine >= 0 && isBoss(mine))
			{
				int fs = -1; float fd = 1e30f;
				for (int j = 0; j < ne; j++)
				{
					const int sl = elist[j];
					if (isBoss(sl) || !usable(sl)) continue;
					const float d = distOf(sl);
					if (d < fd) { fd = d; fs = sl; }
				}
				if (fs >= 0) { mine = fs; bd = fd; g_aiDnKeep = false; g_aiBossDownWait = false; }
			}
			// 12/02 (owner, 2nd): not a handler - first of all, guard the handlers (the other players a live boss targets): an
			// enemy other than a boss that targets one of them or is within 3 of one of them (the nearest such to us). At HP 150 or
			// less, not one of class 3+.
			if (lureOn && othersLow)
			{
				int fs = -1; float fd = 1e30f;
				for (int j = 0; j < ne; j++)
				{
					const int sl = elist[j];
					if (isBoss(sl) || !usable(sl)) continue;
					const float d = distOf(sl);
					if (d < fd) { fd = d; fs = sl; }
				}
				if (fs >= 0) { mine = fs; bd = fd; g_aiDnKeep = false; g_aiBossDownWait = false; }
			}
			if (lureOn && g_lureRole == 0 && !othersLow)
			{
				bool guarded[8] = { false }; bool anyG = false;
				for (int j = 0; j < ne; j++)
				{
					const int sl = elist[j];
					if (!isBoss(sl)) continue;
					const UINT32 tr = *(const UINT32 *) &ram[0x1A0000 + (unsigned) sl * 0x4000 + 0x32E4] & 0x7FFFFF;
					for (unsigned p2 = 0; p2 < estart && p2 < 8; p2++)
					{
						const UINT32 pr = 0x1A0000 + p2 * 0x4000;
						if (pr != rob && tr == (pr & 0x7FFFFF) && (*(const UINT32 *) &ram[pr] & 1)) { guarded[p2] = true; anyG = true; }
					}
				}
				if (anyG)
				{
					int gs = -1; float gd = 1e30f;
					for (int j = 0; j < ne; j++)
					{
						const int sl = elist[j];
						if (isBoss(sl) || !usable(sl)) continue;
						const UINT32 er = 0x1A0000 + (unsigned) sl * 0x4000;
						if (lowMe && ram[(er + 0x73) ^ 3] >= 3) continue;
						const UINT32 tr = *(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF;
						bool g = false;
						for (unsigned p2 = 0; p2 < estart && p2 < 8 && !g; p2++)
						{
							if (!guarded[p2]) continue;
							const UINT32 pr = 0x1A0000 + p2 * 0x4000;
							if (tr == (pr & 0x7FFFFF)) g = true;
							const float qx = *(const float *) &ram[er + 0x380] - *(const float *) &ram[pr + 0x380], qz = *(const float *) &ram[er + 0x388] - *(const float *) &ram[pr + 0x388];
							if (qx * qx + qz * qz < 9.0f) g = true;
						}
						if (!g) continue;
						const float d = distOf(sl);
						if (d < gd) { gd = d; gs = sl; }
					}
					if (gs >= 0) { mine = gs; bd = gd; g_aiDnKeep = false; g_aiBossDownWait = false; }
				}
			}
		}
		// 12/02 (owner, 9th): our HP 150 or less, 2+ live players (us included) at HP 150 or less, and the only enemy within 8 of
		// us (same level within 2.65) is one enemy other than a boss - all of us go for it (it is the target, class 3 or not, and
		// no getting away from it / following an ally this frame).
		// 12/02 (owner, 12th): not low on HP ourselves, and not a handler with its boss close (a handler waiting for its boss
		// further than 4 is fine): first an enemy within 10 of us that targets another live player at low HP (the nearest such).
		g_helpLow = false;
		g_aiToAlly = false;
		if ((short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > kLowHp150 && (pflags & 1))   // 12/02 (owner, 33rd): the helper over HP 150 (was 100)
		{
			bool free = g_lureRole == 0;
			if (!free && g_lureRole == 1 && g_lureBoss >= 0)
			{
				const UINT32 br = 0x1A0000 + (unsigned) g_lureBoss * 0x4000;
				const float qx = *(const float *) &ram[br + 0x380] - px, qz = *(const float *) &ram[br + 0x388] - pz;
				free = qx * qx + qz * qz > 16.0f;
			}
			if (free)
			{
				// 12/02 (owner, 26th): the enemy picked here (HELPLOW / HELPCROWD) is kept 90 frames - let go when it dies or
				// targets no other live player any more.
				// 12/02 (owner, 28th): every other live player at HP 100 or less - no enemy within 4 of a live boss is picked here
				bool lastUp = true;
				for (unsigned p2 = 0; p2 < estart && p2 < 8 && lastUp; p2++)
				{
					const UINT32 pr = 0x1A0000 + p2 * 0x4000;
					if (pr != rob && (*(const UINT32 *) &ram[pr] & 1) && (short) *(const UINT16 *) &ram[(pr + 0x3F02) ^ 2] > kAllyLowHp) lastUp = false;
				}
				auto nearBoss = [&](unsigned e) -> bool {
					if (!lastUp) return false;
					const UINT32 er = 0x1A0000 + e * 0x4000;
					const float ex2 = *(const float *) &ram[er + 0x380], ez2 = *(const float *) &ram[er + 0x388];
					for (unsigned b2 = estart; b2 < 20; b2++)
					{
						const UINT32 br = 0x1A0000 + b2 * 0x4000;
						if (!SpkEnemyLive(ram, br) || ram[(br + 0x73) ^ 3] < 4) continue;
						const float qx = *(const float *) &ram[br + 0x380] - ex2, qz = *(const float *) &ram[br + 0x388] - ez2;
						if (qx * qx + qz * qz < 16.0f) return true;
					}
					return false; };
				static int hHold = -1; static UINT32 hHoldF = 0;
				bool held = false;
				if (hHold >= 0 && g_ppcTraceFrame - hHoldF < 90u)
				{
					const UINT32 er = 0x1A0000 + (unsigned) hHold * 0x4000;
					if (SpkEnemyLive(ram, er) && usable(hHold) && !nearBoss((unsigned) hHold) && ram[(er + 0x73) ^ 3] < 4)
					{
						const UINT32 tr = *(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF;
						for (unsigned p2 = 0; p2 < estart && p2 < 8 && !held; p2++)
						{
							const UINT32 pr = 0x1A0000 + p2 * 0x4000;
							if (pr != rob && tr == (pr & 0x7FFFFF) && (*(const UINT32 *) &ram[pr] & 1) && (short) *(const UINT16 *) &ram[(pr + 0x3F02) ^ 2] > 0) held = true;
						}
					}
				}
				if (held)
				{
					mine = hHold; bd = distOf(hHold); g_aiDnKeep = false; g_aiBossDownWait = false;
					if (g_lureRole == 1) g_helpLow = true;
				}
				else hHold = -1;
				// 12/02 (owner, 32nd): an ally at HP 150 or less with 3+ live enemies after it within 3 counts here too (as
				// one at HP 100 or less did).
				bool crowd3[8] = { false, false, false, false, false, false, false, false };
				for (unsigned p2 = 0; p2 < estart && p2 < 8; p2++)
				{
					const UINT32 pr = 0x1A0000 + p2 * 0x4000;
					if (pr == rob || !(*(const UINT32 *) &ram[pr] & 1)) continue;
					const int ph = (short) *(const UINT16 *) &ram[(pr + 0x3F02) ^ 2];
					if (ph <= 0 || ph > 150) continue;
					const float ax = *(const float *) &ram[pr + 0x380], az = *(const float *) &ram[pr + 0x388];
					int n3 = 0;
					for (unsigned e = estart; e < 20; e++)
					{
						const UINT32 er = 0x1A0000 + e * 0x4000;
						if (!SpkEnemyLive(ram, er) || (*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) != (pr & 0x7FFFFF)) continue;
						const float qx = *(const float *) &ram[er + 0x380] - ax, qz = *(const float *) &ram[er + 0x388] - az;
						if (qx * qx + qz * qz < 9.0f) n3++;
					}
					crowd3[p2] = n3 >= 3;
				}
				int hs = -1; float hd = 100.0f;
				for (unsigned e = estart; !held && e < 20; e++)
				{
					const UINT32 er = 0x1A0000 + e * 0x4000;
					if (!SpkEnemyLive(ram, er) || !usable((int) e) || nearBoss(e) || ram[(er + 0x73) ^ 3] >= 4) continue;   // 12/02 (owner, 33rd): no boss
					const UINT32 tr = *(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF;
					bool onLow = false;
					for (unsigned p2 = 0; p2 < estart && p2 < 8 && !onLow; p2++)
					{
						const UINT32 pr = 0x1A0000 + p2 * 0x4000;
						if (pr != rob && tr == (pr & 0x7FFFFF) && (*(const UINT32 *) &ram[pr] & 1) && ((short) *(const UINT16 *) &ram[(pr + 0x3F02) ^ 2] <= kAllyLowHp || crowd3[p2])) onLow = true;
					}
					if (!onLow) continue;
					const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
					float q = qx * qx + qz * qz;
					if (q >= 100.0f) continue;
					// 12/02 (owner, 22nd): one attacking (mot_kind 0x00800000) within 3 of that ally goes first
					if (*(const UINT32 *) &ram[er + 0x44] & 0x00800000u)
						for (unsigned p2 = 0; p2 < estart && p2 < 8; p2++)
						{
							const UINT32 pr = 0x1A0000 + p2 * 0x4000;
							if (tr != (pr & 0x7FFFFF)) continue;
							const float ax = *(const float *) &ram[er + 0x380] - *(const float *) &ram[pr + 0x380], az = *(const float *) &ram[er + 0x388] - *(const float *) &ram[pr + 0x388];
							if (ax * ax + az * az < 9.0f) q -= 1000.0f;
						}
					if (q < hd) { hd = q; hs = (int) e; }
				}
				if (hs >= 0)
				{
					mine = hs; bd = distOf(hs); g_aiDnKeep = false; g_aiBossDownWait = false;
					if (g_lureRole == 1) g_helpLow = true;
					static int lHelpLog = -1;
					if (lHelpLog != hs) SpikeoutGateNote(g_ppcTraceFrame, "[HELPLOW] node %u: on E%d (it targets a low-HP ally)\n", node, hs);
					lHelpLog = hs;
					hHold = hs; hHoldF = g_ppcTraceFrame;
				}
				// 12/02 (owner, 23rd): still no target - an ally (any HP) with 2+ live enemies after it within 3 (same level
				// within 2.65) and within 20 of us: the one of those enemies nearest to us is the target.
				if (!held && hs < 0 && mine < 0)
				{
					int cs = -1; float cd = 400.0f;
					for (unsigned p2 = 0; p2 < estart && p2 < 8; p2++)
					{
						const UINT32 pr = 0x1A0000 + p2 * 0x4000;
						if (pr == rob || !(*(const UINT32 *) &ram[pr] & 1) || (short) *(const UINT16 *) &ram[(pr + 0x3F02) ^ 2] <= 0) continue;
						const float ax = *(const float *) &ram[pr + 0x380], ay = *(const float *) &ram[pr + 0x384], az = *(const float *) &ram[pr + 0x388];
						int n2 = 0, best = -1; float bq = 1e30f;
						for (unsigned e = estart; e < 20; e++)
						{
							const UINT32 er = 0x1A0000 + e * 0x4000;
							if (!SpkEnemyLive(ram, er) || !usable((int) e)) continue;
							if ((*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) != (pr & 0x7FFFFF)) continue;
							if (nearBoss(e) || ram[(er + 0x73) ^ 3] >= 4) continue;   // 12/02 (owner, 33rd): no boss
							const float ex2 = *(const float *) &ram[er + 0x380] - ax, ez2 = *(const float *) &ram[er + 0x388] - az;
							if (ex2 * ex2 + ez2 * ez2 >= 9.0f || fabsf(*(const float *) &ram[er + 0x384] - ay) > 2.65f) continue;
							n2++;
							const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
							if (qx * qx + qz * qz < bq) { bq = qx * qx + qz * qz; best = (int) e; }
						}
						if (n2 >= 2 && bq < cd) { cd = bq; cs = best; }
					}
					if (cs >= 0)
					{
						mine = cs; bd = distOf(cs); g_aiDnKeep = false; g_aiBossDownWait = false;
						if (g_lureRole == 1) g_helpLow = true;
						static int lCrowdLog = -1;
						if (lCrowdLog != cs) SpikeoutGateNote(g_ppcTraceFrame, "[HELPCROWD] node %u: on E%d (an ally has 2+ enemies on it)\n", node, cs);
						lCrowdLog = cs;
						hHold = cs; hHoldF = g_ppcTraceFrame;
					}
				}
			}
		}
		// 12/02 (owner, 16th): stage 7 - a boss before the small fry: the nearest live boss (class 4+) we can go for is the
		// target (not at low HP - the low-HP rules below stay as they are).
		// 12/29 (owner): in every stage, area 75 too. A boss that is down (or getting up from it) is no such target: another boss
		// that is up, else the small fry; nobody else to go for - the downed one, we go up to 2 of it (g_aiBossDownWait, the input part).
		if ((short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > kLowHp && (pflags & 1))
		{
			int bs = -1, ds = -1, fs = -1; float bdd = 1e30f, dd = 1e30f, fd = 1e30f;
			for (int j = 0; j < ne; j++)
			{
				const int sl = elist[j];
				const UINT32 er = 0x1A0000 + (unsigned) sl * 0x4000;
				if (!usable(sl) || !SpkEnemyLive(ram, er)) continue;
				const float d = distOf(sl);
				if (ram[(er + 0x73) ^ 3] < 4) { if (d < fd) { fd = d; fs = sl; } continue; }
				const UINT32 k = *(const UINT32 *) &ram[er + 0x44];
				const bool down = ((k & 0x00028000u) && !(k & 0x08000000u)) || (sl == g_aiBossDownSlot && (k & 0x00010000u));
				if (down) { if (d < dd) { dd = d; ds = sl; } }
				else if (d < bdd) { bdd = d; bs = sl; }
			}
			if (bs >= 0)
			{
				if (bs != mine) { mine = bs; bd = bdd; g_aiDnKeep = false; }
				g_aiBossDownWait = false;
				static int lS7Log = -1;
				if (lS7Log != bs) SpikeoutGateNote(g_ppcTraceFrame, "[BOSS] node %u: boss E%d first\n", node, bs);
				lS7Log = bs;
			}
			else if (ds >= 0)
			{
				if (g_aiBossDownSlot < 0 || fs < 0) g_aiBossDownSlot = ds;
				if (fs < 0) { mine = ds; bd = dd; g_aiDnKeep = false; g_aiBossDownWait = true; }
				else
				{
					if (mine < 0 || ram[(0x1A0000 + (unsigned) mine * 0x4000 + 0x73) ^ 3] >= 4) { mine = fs; bd = fd; g_aiDnKeep = false; }
					g_aiBossDownWait = false;
				}
			}
		}
		g_lowTeam = -1; g_veryLow = false; g_lowGather = false; g_vlDash = false;
		if ((short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= kLowHp && (pflags & 1))
		{
			unsigned nLow = 0, nAlive = 0;
			for (unsigned p2 = 0; p2 < estart && p2 < 8; p2++)
			{
				const UINT32 pr = 0x1A0000 + p2 * 0x4000;
				if (!(*(const UINT32 *) &ram[pr] & 1)) continue;
				nAlive++;
				if ((short) *(const UINT16 *) &ram[(pr + 0x3F02) ^ 2] <= kLowHp) nLow++;
			}
			// 12/02 (owner, 10th): every live player at HP 150 or less - no getting away (no one to go behind): all of us on the
			// enemy with the least HP within 8 (same level within 2.65), a boss too.
			g_veryLow = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= 50 && nLow != nAlive;   // 12/02 (owner, 12th)
			// 12/02 (owner, 15th): HP 50 or less and an enemy that targets us within 1.5 (same level within 2.65; the nearest):
			// its HP 100 or less and no other live enemy within 3 of us - fight it (no getting away); else dash away from it.
			if (g_veryLow)
			{
				int adj = -1; float ad = 2.25f; bool other3 = false;
				const float myY = *(const float *) &ram[rob + 0x384];
				for (unsigned e = estart; e < 20; e++)
				{
					const UINT32 er = 0x1A0000 + e * 0x4000;
					if (!SpkEnemyLive(ram, er)) continue;
					const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz, q = qx * qx + qz * qz;
					if (fabsf(*(const float *) &ram[er + 0x384] - 0.25f - (myY - 1.15f)) > 2.65f) continue;
					if ((*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) == (rob & 0x7FFFFF) && q < ad) { ad = q; adj = (int) e; }
				}
				if (adj >= 0)
				{
					for (unsigned e = estart; e < 20 && !other3; e++)
					{
						if ((int) e == adj) continue;
						const UINT32 er = 0x1A0000 + e * 0x4000;
						if (!SpkEnemyLive(ram, er)) continue;
						const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
						if (qx * qx + qz * qz < 9.0f) other3 = true;
					}
					const int ah = (short) *(const UINT16 *) &ram[(0x1A0000 + (unsigned) adj * 0x4000 + 0x3F02) ^ 2];
					static int lVlLog = -2;
					if (ah <= 100 && !other3 && usable(adj))
					{
						g_veryLow = false; g_lowTeam = adj; mine = adj; bd = distOf(adj); g_aiDnKeep = false; g_aiBossDownWait = false;
						if (lVlLog != adj) SpikeoutGateNote(g_ppcTraceFrame, "[VERYLOW] node %u: E%d (HP %d) on us alone - fighting it\n", node, adj, ah);
						lVlLog = adj;
					}
					else
					{
						g_vlDash = true;
						if (lVlLog != -1 - adj) SpikeoutGateNote(g_ppcTraceFrame, "[VERYLOW] node %u: E%d on us within 1.5 - dashing away\n", node, adj);
						lVlLog = -1 - adj;
					}
				}
			}
			if (nLow == nAlive && nAlive >= 1)
			{
				int ls = -1; int lh = 0x7FFF; bool anyNear = false;
				const float myY = *(const float *) &ram[rob + 0x384];
				// 12/02 (owner, 24th): every live enemy within 3 of us at HP 50 or less - grouped or not, go for the weakest
				bool weak3 = false;
				{
					unsigned n3 = 0, w3 = 0;
					for (unsigned e = estart; e < 20; e++)
					{
						const UINT32 er = 0x1A0000 + e * 0x4000;
						if (!SpkEnemyLive(ram, er)) continue;
						const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
						if (qx * qx + qz * qz >= 9.0f) continue;
						n3++; if ((short) *(const UINT16 *) &ram[(er + 0x3F02) ^ 2] <= 50) w3++;
					}
					weak3 = n3 > 0 && w3 == n3;
				}
				for (unsigned e = estart; e < 20; e++)
				{
					const UINT32 er = 0x1A0000 + e * 0x4000;
					if (!SpkEnemyLive(ram, er) || !usable((int) e)) continue;
					const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
					if (qx * qx + qz * qz >= 64.0f || fabsf(*(const float *) &ram[er + 0x384] - 0.25f - (myY - 1.15f)) > 2.65f) continue;
					const int h = (short) *(const UINT16 *) &ram[(er + 0x3F02) ^ 2];
					bool alone = true;                   // 12/02 (owner, 13th): no other live enemy within 3 of it
					for (unsigned e2 = estart; e2 < 20 && alone; e2++)
					{
						if (e2 == e) continue;
						const UINT32 er2 = 0x1A0000 + e2 * 0x4000;
						if (!SpkEnemyLive(ram, er2)) continue;
						const float rx = *(const float *) &ram[er2 + 0x380] - *(const float *) &ram[er + 0x380], rz = *(const float *) &ram[er2 + 0x388] - *(const float *) &ram[er + 0x388];
						if (rx * rx + rz * rz < 9.0f) alone = false;
					}
					if (!alone && !weak3) { anyNear = true; continue; }
					if (h < lh) { lh = h; ls = (int) e; }
				}
				if (ls >= 0)
				{
					g_lowTeam = ls; mine = ls; bd = distOf(ls); g_aiDnKeep = false; g_aiBossDownWait = false;
					static int lAllLog = -1;
					if (lAllLog != ls) SpikeoutGateNote(g_ppcTraceFrame, "[LOWTEAM] node %u: everyone at low HP - all on E%d (HP %d)\n", node, ls, lh);
					lAllLog = ls;
				}
				else if (anyNear)                        // 12/02 (owner, 13th): only enemies in groups - all to one safe spot
				{
					// round the middle of the live players, within 12 of it, furthest from every live enemy; recomputed every 30
					// frames (the same on every cabinet but for the floor path from us)
					static UINT32 gF = ~0u; static bool gOk = false; static float gX = 0.0f, gZ = 0.0f;
					if (gF == ~0u || g_ppcTraceFrame - gF >= 30u)
					{
						gF = g_ppcTraceFrame; gOk = false;
						float cx = 0.0f, cz = 0.0f; unsigned nc = 0;
						for (unsigned p2 = 0; p2 < estart && p2 < 8; p2++)
						{
							const UINT32 pr = 0x1A0000 + p2 * 0x4000;
							if (!(*(const UINT32 *) &ram[pr] & 1)) continue;
							cx += *(const float *) &ram[pr + 0x380]; cz += *(const float *) &ram[pr + 0x388]; nc++;
						}
						if (nc && FloorNavBuild(ram))
						{
							cx /= nc; cz /= nc;
							const float myFeet = *(const float *) &ram[rob + 0x384] - FN_BODY;
							struct Cand { float sc, x, z, y; }; std::vector<Cand> cs;
							for (size_t n = 0; n < g_fn.y.size(); n++)
							{
								const float y = g_fn.y[n];
								if (fabsf(y - myFeet) > FN_STEP) continue;
								const int c = g_fn.ncell[n]; const float x = FnCx(c), z = FnCz(c);
								if ((x - cx) * (x - cx) + (z - cz) * (z - cz) > 144.0f) continue;
								float sc = 1e30f;
								for (unsigned e = estart; e < 20; e++)
								{
									const UINT32 er = 0x1A0000 + e * 0x4000;
									if (!SpkEnemyLive(ram, er)) continue;
									const float qx = x - *(const float *) &ram[er + 0x380], qz = z - *(const float *) &ram[er + 0x388];
									float d = qx * qx + qz * qz;
									if (ram[(er + 0x73) ^ 3] >= 4 && d < 25.0f) { sc = -1.0f; break; }   // 12/02 (owner, 35th): not within 5 of a boss
									if (ram[(er + 0x73) ^ 3] >= 4) d *= 0.25f;   // 12/02 (owner, 25th): a boss counts as twice as near
									if (d < sc) sc = d;
								}
								bool ok = true;
								static const float sdx[4] = { 1, -1, 0, 0 }, sdz[4] = { 0, 0, 1, -1 };
								for (int k = 0; k < 4 && ok; k++)
								{
									const int q = FnNodeAt(x + sdx[k], z + sdz[k], y + 0.4f - FN_STEP, false);
									if (q < 0 || fabsf(g_fn.y[q] - y) > 0.3f) ok = false;
								}
								if (ok && sc >= 0.0f) cs.push_back({ sc, x, z, y });
							}
							std::sort(cs.begin(), cs.end(), [](const Cand &u, const Cand &v) { return u.sc > v.sc; });
							for (size_t i = 0; i < cs.size() && i < 8 && !gOk; i++)
							{
								float tx2, tz2; bool jp;
								(void) tx2; (void) tz2; (void) jp;
								const int rr = SpkFnReach(ram, px, myFeet + FN_BODY, pz, cs[i].x, cs[i].y, cs[i].z);
								if (rr < 0) break;
								if (rr == 1) { gOk = true; gX = cs[i].x; gZ = cs[i].z; }
							}
						}
					}
					if (gOk)
					{
						g_lowGather = true; g_lowGX = gX; g_lowGZ = gZ;
						static bool lGLog = false;
						if (!lGLog) SpikeoutGateNote(g_ppcTraceFrame, "[LOWTEAM] node %u: everyone at low HP, enemies only in groups - to (%.1f, %.1f)\n", node, gX, gZ);
						lGLog = true;
					}
				}
			}
			if (g_lowTeam < 0 && nLow >= 2 && !g_veryLow)
			{
				int only = -1, cnt = 0; bool boss = false;
				const float myY = *(const float *) &ram[rob + 0x384];
				for (unsigned e = estart; e < 20; e++)
				{
					const UINT32 er = 0x1A0000 + e * 0x4000;
					if (!SpkEnemyLive(ram, er)) continue;
					const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
					if (qx * qx + qz * qz >= 64.0f || fabsf(*(const float *) &ram[er + 0x384] - 0.25f - (myY - 1.15f)) > 2.65f) continue;
					cnt++; only = (int) e;
					if (ram[(er + 0x73) ^ 3] >= 4) boss = true;
				}
				if (cnt == 1 && !boss && usable(only))
				{
					g_lowTeam = only; mine = only; bd = distOf(only); g_aiDnKeep = false; g_aiBossDownWait = false;
					static int lTeamLog = -1;
					if (lTeamLog != only) SpikeoutGateNote(g_ppcTraceFrame, "[LOWTEAM] node %u: %u at low HP - all on E%d\n", node, nLow, only);
					lTeamLog = only;
				}
			}
		}
		// 12/03 (owner, test: "out of their ranges - attack one that can be attacked"; "a flamethrower whose flame is not out: first of all"): of the
		// enemies within 8 (and our target), by distance, less for one that can not hit back (stuck after its attack for longer than
		// the way there, reeling, dizzy: -3), one after someone else or with its side / back to us (-1), our target so far (-0.7); more
		// for one attacking or about to with us in front of it (+3), down / lying / invincible (+8), or with the place next to it in
		// another one's range (+3). A flamethrower's holder that is not firing and can be hit: -100.
		if (kNewEv && mine >= 0)
		{
			SpkAtkTrackTick(ram, estart);
			static int tpPrev = -1; static UINT32 tpF = 0;
			if (tpF + 1 < g_ppcTraceFrame) tpPrev = -1;
			tpF = g_ppcTraceFrame;
			SpkThreat th[16]; const int nt = SpkThreats(ram, rob, estart, *(const float *) &ram[rob + 0x384], th, 16);   // 12/06: 16 (was 12)
			int bs = -1; float bsc = 1e30f;
			for (int j = 0; j < ne; j++)
			{
				const int sl = elist[j];
				if (!usable(sl)) continue;
				if (!kTestBB && (!SpkFlameHolder(ram, (unsigned) sl) || (*(const UINT32 *) &ram[0x1A0000 + (unsigned) sl * 0x4000 + 0x44] & 0x00038001u))) continue;   // the usual choice, but a flamethrower not firing comes first
				const float d = sqrtf(distOf(sl));
				if (d >= 8.0f && sl != mine) continue;
				const UINT32 er = 0x1A0000 + (unsigned) sl * 0x4000, k = *(const UINT32 *) &ram[er + 0x44];
				if (fabsf(*(const float *) &ram[er + 0x384] - myY) > 2.65f && sl != mine) continue;
				const float x = *(const float *) &ram[er + 0x380], z = *(const float *) &ram[er + 0x388];
				const float yw = (float) (short) *(const UINT16 *) &ram[(er + 0x2A) ^ 2] * (3.14159265f / 32768.0f);
				const bool front = ((px - x) * -sinf(yw) + (pz - z) * -cosf(yw)) > 0.0f;
				float sc = d; const bool cant = (k & 0x00038001u) != 0;
				float reach; unsigned rec; SpkAtkLookup(g_atkTrk[sl].m, reach, rec);
				const int left = g_atkTrk[sl].offF ? (int) rec - (int) (g_ppcTraceFrame - g_atkTrk[sl].offF) : 0;
				if ((k & 0x00004800u) || (left > (d > 1.2f ? (int) ((d - 1.2f) / 0.08f) : 0) + 8 && !SpkFryCombo(ram, (unsigned) sl))) sc -= 3.0f;
				if (!front || (*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) != (rob & 0x7FFFFF)) sc -= 1.0f;
				if (sl == tpPrev) sc -= 0.7f;
				if (cant) sc += 8.0f;
				const float ux = d > 1e-3f ? (px - x) / d : 1.0f, uz = d > 1e-3f ? (pz - z) / d : 0.0f;
				float own = 0.0f, other = 0.0f;
				for (int i = 0; i < nt; i++) { const float q = SpkThreatDepth(th[i], x + ux * 1.1f, z + uz * 1.1f, 0.0f); if (th[i].e == sl) own = q; else if (q > other) other = q; }
				if (own > 0.0f) sc += 3.0f;
				if (other > 0.0f) sc += 3.0f;
				for (unsigned o = estart; o < 20; o++)                                           // +3 for each other one whose range (2.1) that place is in
				{
					const float ox = *(const float *) &ram[0x1A0000 + o * 0x4000 + 0x380] - (x + ux * 1.1f), oz = *(const float *) &ram[0x1A0000 + o * 0x4000 + 0x388] - (z + uz * 1.1f);
					if ((int) o != sl && ox * ox + oz * oz < kCntReachDef * kCntReachDef && SpkCanAttack(ram, o, *(const float *) &ram[rob + 0x384], rob)) sc += 3.0f;
				}
				if (!cant && SpkFlameHolder(ram, (unsigned) sl)) sc -= 100.0f;
				if (sc < bsc) { bsc = sc; bs = sl; }
			}
			if (bs >= 0 && bs != mine) { mine = bs; bd = distOf(bs); g_aiDnKeep = false; g_aiBossDownWait = false; }
			tpPrev = mine;
		}
		// 12/03 (owner): our target is firing a flamethrower - off it, the nearest other enemy we can go for instead. Over all the
		// rules above. Nobody else: it stays the target (so we don't walk off to the exit) - SpkFlameDodge keeps us out of the flame.
		{
			static int ftLog = -1;
			const bool fire = mine >= 0 && SpkFlameOn(ram, 0x1A0000 + (unsigned) mine * 0x4000);
			if (fire)
			{
				int ns = -1; float nd = 1e30f;
				for (int j = 0; j < ne; j++)
				{
					if (elist[j] == mine || !usable(elist[j])) continue;
					const float d = distOf(elist[j]);
					if (d < nd) { nd = d; ns = elist[j]; }
				}
				if (ns >= 0)
				{
					if (ftLog != mine) SpikeoutGateNote(g_ppcTraceFrame, "[FLAME] node %u: E%d is firing - on E%d instead\n", node, mine, ns);
					ftLog = mine;
					mine = ns; bd = nd; g_aiDnKeep = false; g_aiBossDownWait = false;
				}
			}
			else if (mine >= 0) ftLog = -1;
			// one just done firing and near enough to get at while it is stuck: that one (the nearest), not at low HP
			if ((short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > kLowHp)
			{
				int ps = -1; float pd = 1e30f;
				for (int j = 0; j < ne; j++)
				{
					if (hExcl(elist[j]) || locked(elist[j]) || !SpkFlamePunish(ram, rob, elist[j])) continue;
					const float d = distOf(elist[j]);
					if (d < pd) { pd = d; ps = elist[j]; }
				}
				static int fpLog = -1;
				if (ps >= 0)
				{
					if (fpLog != ps) SpikeoutGateNote(g_ppcTraceFrame, "[FLAME] node %u: E%d is done firing, %d frames left, %.2f away - at it\n", node, ps, g_flPun[ps], sqrtf(pd));
					if (mine != ps) { g_aiDnKeep = false; g_aiBossDownWait = false; }
					mine = ps; bd = pd;
				}
				fpLog = ps;
			}
		}
		if (mine >= 0 && mine < 20 && (ign75[mine] || g_a75Walled[mine]))             // area 75: one of the rules above still took a far one
		{
			mine = -1; bd = 1e30f;
			for (int j = 0; j < ne; j++)
			{
				if (hExcl(elist[j]) || locked(elist[j])) continue;
				const float d = distOf(elist[j]);
				if (d < bd) { bd = d; mine = elist[j]; }
			}
			g_aiDnKeep = false; g_aiBossDownWait = false;
		}
		g_aiOtherLevelOnly = mine < 0 && anyHigh;   // only enemies on another level left (the wait spots use it)
		g_aiTgtOnMe = false;
		found = 0;
		if (mine >= 0)
		{
			const UINT32 er = 0x1A0000 + (unsigned) mine * 0x4000;
			ex = *(const float *) &ram[er + 0x380]; ez = *(const float *) &ram[er + 0x388];
			bestd = bd; found = 1;
			g_aiTgtOnMe = (*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) == (rob & 0x7FFFFF);
		}
		// 12/11 (owner) FriendlyAttack=1: a live player of the other side (slots 0-3 / 4-7) is an enemy too - the nearest one is
		// our target when it is nearer than the enemy chosen above
		if (g_spikeoutFriendly)
		{
			const int mySl = (int) ((rob - 0x1A0000) / 0x4000);
			for (int i = 0; i < np; i++)
			{
				const int p = plist[i];
				if (p == mySl || (!g_spikeoutFriendlyAll && (p < 4) == (mySl < 4)) || hExcl(p)) continue;   // 12/26: or everybody
				const float qx = ppx[i] - px, qz = ppz[i] - pz, d = qx * qx + qz * qz;
				if (mine < 0 || d < bd)
				{
					bd = d; mine = p;
					ex = ppx[i]; ez = ppz[i]; bestd = d; found = 1;
					g_aiTgtOnMe = (*(const UINT32 *) &ram[0x1A0000 + (unsigned) p * 0x4000 + 0x32E4] & 0x7FFFFF) == (rob & 0x7FFFFF);
				}
			}
		}
		tSlot = mine;
		g_aiLogTarget = mine;
		// 11/26 (owner): area 40 only (2nd-4th: and areas 27 / 29 / 43, each its own route) - marathon mode. Neither our HP going down nor one of our attacks landing for 15 s while
		// we have a target: stop the enemy search and run the area 40 points (hard-coded below) - first the nearest point, then
		// the next one in file order on each arrival (within 1.5), and from the last one back the other way (and so on, to and
		// fro). Hit by an enemy (our HP goes down) on the way: marathon over, the search and the fight again (the 15 s count
		// starts over). Also over: out of area 40, dead, or no live enemy left (the gate handling takes over then).
		// "An attack landed" = a live enemy within 3 of us (height within 2) lost HP while we were attacking (mot_kind attack
		// 0x00800000 within the last 30 frames). a75 = 190.
		{
			static UINT32 mLastF = ~0u, mStillF = 0, mAtkF = 0; static int mPrevHp = -1, mEnHp[20], mIdx = -1, mDir = 1, mArrived = 0; static bool mEnInit = false, mResume = false;
			static UINT32 mRunF = 0, mTimedF = 0; static float mRunPx = 0.0f, mRunPz = 0.0f; static bool mRunPrev = false, mTimed = false;   // 12/02 (owner): running 5 s -> a 6 s marathon
			if (g_ppcTraceFrame != mLastF)
			{
				mLastF = g_ppcTraceFrame;
				if (g_marHit >= 0 && !g_stkPh) g_marOn = true;                          // 12/05: was attacking on the way
				// 11/26 (owner, 2nd): areas 27 and 40 (each its own route). An area change ends a marathon and forgets the route.
				static unsigned mArea = 0;
				const unsigned curAm = ram[0x10402D ^ 3];
				const bool areaChanged = curAm != mArea; mArea = curAm;
				const bool inA40 = kMarathon && (curAm == 40 || curAm == 27 || curAm == 29 || curAm == 43 || curAm == 6 || curAm == 20 || (curAm == 30 && g_spikeoutAIRoute3 == 1 && !g_a30GatePri)) && (pflags & 1) && !areaChanged;   // 12/06 (owner): + Opera area 30, only with Route3 DIRECT, until its last point; 12/29 (owner): no longer in RYUJI's areas 38 / 41 / 47
				if (areaChanged) g_a30GatePri = false;
				// 12/06 (owner): area 30 with Route3 DIRECT - once the gate is open (arflg 0x40 at fa_scenario +0x284; logs: 0207 -> 0260 when
				// it opened) the marathon is forced: it starts at once and only death, leaving the area or the last point end it.
				static bool mForced = false;
				bool a30Force = false;
				// 12/10 (owner: "it does not start - make it start in save slot 0's state"): that state is area 30 with no enemy left and
				// arflg 0x207 (no 0x40 yet). So also: the area's exit condition (0x04, as the exit table's row) on and no live enemy
				// for 3 s (180 frames - not a gap between enemies coming in).
				static UINT32 a30NoEnF = 0; static bool a30NoEnOn = false;
				if (curAm == 30 && g_spikeoutAIRoute3 == 1 && !g_a30GatePri)
				{
					const UINT32 fs = *(const UINT32 *) &ram[0x10413C] & 0x7FFFFF;
					const UINT32 af = (fs >= 0x10000 && fs < 0x700000) ? *(const UINT32 *) &ram[fs + 0x284] : 0;
					bool anyEn = false;
					for (unsigned e = estart; e < 20 && !anyEn; e++) anyEn = SpkEnemyLive(ram, 0x1A0000 + e * 0x4000);
					if (anyEn || areaChanged) a30NoEnOn = false;
					else if (!a30NoEnOn) { a30NoEnOn = true; a30NoEnF = g_ppcTraceFrame; }
					a30Force = (af & 0x40u) != 0 || ((af & 0x04u) && a30NoEnOn && g_ppcTraceFrame - a30NoEnF >= 180u);
				}
				else a30NoEnOn = false;
				if (!a30Force) mForced = false;
				const int hpMe = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2];
				const float myYm = *(const float *) &ram[rob + 0x384];
				static UINT32 mNoTgtF = 0;                                                // 11/28: areas 47 / 41, the last frame with a target
				if (*(const UINT32 *) &ram[rob + 0x44] & 0x00800000u) mAtkF = g_ppcTraceFrame;
				bool landed = false;
				for (unsigned e = estart; e < 20; e++)
				{
					const UINT32 er = 0x1A0000 + e * 0x4000;
					const bool act = (*(const UINT32 *) &ram[er] & 1) != 0;
					const int h = act ? (short) *(const UINT16 *) &ram[(er + 0x3F02) ^ 2] : -1;
					if (mEnInit && act && mEnHp[e] > 0 && h < mEnHp[e] && g_ppcTraceFrame - mAtkF <= 30u)
					{
						const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
						if (qx * qx + qz * qz < 9.0f && fabsf(*(const float *) &ram[er + 0x384] - myYm) < 2.0f) landed = true;
					}
					mEnHp[e] = h;
				}
				mEnInit = true;
				const bool hurt = mPrevHp > 0 && hpMe < mPrevHp;
				// 12/02 (owner): running = our own action is the dash run (Rob +0x38 top byte 0x0C), counted only outside a marathon
				{ const float vx = px - mRunPx, vz = pz - mRunPz; (void) vx; (void) vz; const bool runNow = (ram[(rob + 0x38) ^ 3] == 0x0C) && !areaChanged;   // 12/02 (owner, 2nd): by our own action (Rob +0x38 top byte 0C = dash run; a wall does not stop it), not the speed
				  if (!runNow || g_marOn || !mRunPrev) mRunF = g_ppcTraceFrame; mRunPrev = runNow; mRunPx = px; mRunPz = pz; }
				mPrevHp = hpMe;
				// 11/26 (owner): the route is hard-coded - the area 40 lines of bin64\PonMi\waypoints.txt (10:15), in that order
				// (all at y -12.2..-12.5). The file is no longer read for it.
				// 12/05 (owner): the area 40 lines of 12/05 09:45 instead (18 points, y -12.3..-12.6; were the 10 points of 11/26)
				static const std::pair<float, float> wp40[] = {
					{ -21.035f, -64.428f }, {  -9.577f, -61.941f }, {  -8.724f, -45.038f }, { -14.847f, -42.529f }, { -14.901f, -24.896f },
					{ -53.043f, -24.035f }, { -53.658f, -41.371f }, { -38.770f, -42.901f }, { -27.982f, -43.106f }, { -16.332f, -43.612f },
					{ -15.235f, -25.229f }, { -29.894f, -24.301f }, { -40.526f, -23.905f }, { -51.160f, -23.509f }, { -53.146f, -40.677f },
					{ -43.470f, -41.954f }, { -28.816f, -43.647f }, { -13.897f, -43.051f },
				};
				// 12/05 (owner): area 27 - its own route again: the area 27 lines of waypoints.txt (12/05 11:01), in that order
				// (9 points, y -12.2..-12.5; for a while it had the route of area 40, the same map 0x10).
				static const std::pair<float, float> wp27[] = {
					{ -19.327f, -43.638f }, { -35.406f, -43.105f }, { -54.667f, -42.940f }, { -53.855f, -61.949f }, { -33.618f, -62.741f },
					{ -6.541f, -61.972f }, { -7.256f, -45.441f }, { -31.347f, -43.067f }, { -54.872f, -43.734f },
				};
				// 11/26 (owner, 3rd): area 29. 12/05 (owner): the area 29 lines of bin64\PonMi\waypoints.txt (12/05 10:27), in that order
				// (30 points, y -4.8..-5.0; were the 6 points of 11/26).
				static const std::pair<float, float> wp29[] = {
					{ 102.520f, -12.673f }, { 103.434f, -19.735f }, { 103.580f, -28.634f }, { 104.113f, -36.149f }, { 109.893f, -37.541f },
					{ 114.255f, -34.716f }, { 114.510f, -26.865f }, { 115.464f, -20.020f }, { 115.039f, -11.821f }, { 114.852f, -0.661f },
					{ 110.829f, -1.004f }, { 103.953f, -0.299f }, { 97.483f, -1.088f }, { 91.850f, -0.235f }, { 90.912f, 9.527f },
					{ 101.633f, 10.874f }, { 109.290f, 11.081f }, { 115.456f, 11.230f }, { 115.574f, 17.481f }, { 115.852f, 26.952f },
					{ 111.340f, 30.539f }, { 104.251f, 36.671f }, { 96.440f, 36.951f }, { 88.415f, 37.834f }, { 81.654f, 30.151f },
					{ 82.013f, 23.763f }, { 84.415f, 28.546f }, { 81.009f, 34.464f }, { 76.399f, 29.689f }, { 84.152f, 21.995f },
				};
				// 11/26 (owner, 4th): area 43 - the area 43 lines of bin64\PonMi\waypoints.txt (13:18), in that order (y 9.1..9.2).
				static const std::pair<float, float> wp43[] = { { -29.401f, -34.864f }, { -29.238f, -46.644f }, { -51.599f, -44.680f } };
				// 11/28 (owner, 5th): area 6 - the area 6 lines of bin64\PonMi\waypoints.txt (11/28 11:22), in that order (y 0.3).
				static const std::pair<float, float> wp6[] = { { 18.068f, 24.176f }, { 46.445f, 23.964f } };
				// 11/28 (owner, 6th): area 47 (and 41, 38: the same map). 12/05 (owner): the area 41 lines of bin64\PonMi\waypoints.txt
				// (12/05 09:12), in that order (y -6.9..-5.9; were the 7 points of 11/28).
				static const std::pair<float, float> wp47[] = {
					{ -38.371f, -57.609f }, { -43.816f, -60.852f }, { -50.661f, -64.785f }, { -46.432f, -68.936f }, { -52.327f, -73.191f },
					{ -57.212f, -76.923f },
				};
				// 11/29 (owner, 7th): area 20 - the area 20 lines of bin64\PonMi\waypoints.txt (11/29 17:26), in that order (y -6.9..-7.1).
				static const std::pair<float, float> wp20[] = {
					{  -9.005f,  11.107f }, {  -3.778f,   9.147f }, {  -4.163f,   3.257f }, { -11.047f,   4.579f }, {  -8.007f,   7.649f },
				};
				// 12/06 (owner): Opera area 30 - the area 30 lines of bin64\PonMi\waypoints.txt (12/06 12:32), in that order (y 1.1..7.1).
				static const std::pair<float, float> wp30[] = { { 41.499f, -0.127f }, { 34.250f, 0.290f }, { 25.696f, -0.071f }, { 20.081f, -0.241f } };
				static const float wp30y[] = { 1.156f, 1.117f, 3.717f, 7.098f };   // their heights (the last one is up on the landing)
				// 11/28 (owner): area 41 = the same room as 47 - the same route.
				const bool a47 = curAm == 47 || curAm == 41 || curAm == 38;   // 12/05 (owner): 38 too - map 0x12 is areas 38 / 41 / 47
				const std::pair<float, float> *wp = curAm == 30 ? wp30 : curAm == 20 ? wp20 : curAm == 29 ? wp29 : curAm == 43 ? wp43 : curAm == 6 ? wp6 : a47 ? wp47 : curAm == 27 ? wp27 : wp40;
				const int nWp = curAm == 30 ? (int) (sizeof(wp30) / sizeof(wp30[0])) : curAm == 20 ? (int) (sizeof(wp20) / sizeof(wp20[0])) : curAm == 29 ? (int) (sizeof(wp29) / sizeof(wp29[0])) : curAm == 43 ? 3
				                                                                                   : curAm == 6 ? 2 : a47 ? (int) (sizeof(wp47) / sizeof(wp47[0]))
				                                                                                   : curAm == 27 ? (int) (sizeof(wp27) / sizeof(wp27[0])) : (int) (sizeof(wp40) / sizeof(wp40[0]));
				// 12/05 (owner: "area 41 - it does not start, a small fry right above does not come down"): areas 47 / 41 / 38 count the time
				// with no hit either way while a live enemy is there, target or not (mNoTgtF). Before, "15 s with a target" and "15 s without
				// one" each started over when the other was true, and an enemy on another level is a target again for a moment every 10 s.
				// The 15 s also end the stuck avoidance (10 s, it always came first).
				// 12/05 (owner): areas 27 / 40 by the same rule.
				const bool any15 = a47 || curAm == 27 || curAm == 40 || curAm == 30;   // 12/06 (owner: area 30 never started): + area 30
				if (!any15 || hurt || landed || ne == 0) mNoTgtF = g_ppcTraceFrame;
				if (g_stkPh && inA40 && any15 && hpMe > kLowHp && g_ppcTraceFrame - mNoTgtF >= 863u) { g_stkPh = 0; g_marOn = false; }
				if (g_stkPh && inA40)
				{
					// 12/05: the stuck avoidance (12/03) has g_marOn / X / Z now - no marathon until it is over; the 15 s go on as usual
					if (hurt || landed || mine < 0) mStillF = g_ppcTraceFrame;
				}
				else if (!inA40 || hpMe <= 0 || nWp == 0)
				{
					if (g_marOn && !g_stkPh && kMarathon) SpikeoutGateNote(g_ppcTraceFrame, "[MARATHON] node %u: over (%s)\n", node, !inA40 ? "left the area" : hpMe <= 0 ? "dead" : "no waypoints");
					g_marOn = false; mTimed = false; mStillF = g_ppcTraceFrame; mResume = false;
				}
				else if (g_marOn)
				{
					// 12/06: area 30 forced (mForced) - neither of these ends it; on to the last point (the arrival below)
					if (!mForced && mTimed && (hurt || (g_ppcTraceFrame - mTimedF >= 345u && curAm != 30)))   // 12/02 (owner): the running way in - 6 s, or hit by an enemy (12/06: area 30 - no 6 s, on to the last point)
					{
						SpikeoutGateNote(g_ppcTraceFrame, "[MARATHON] node %u: over (%s) at (%.2f,%.2f)\n", node, hurt ? "hit by an enemy" : "6 s", px, pz);
						g_marOn = false; mTimed = false; mStillF = g_ppcTraceFrame; mResume = !hurt;   // 6 s: the next run goes on from the next point
					}
					else if (!mForced && !mTimed && (hurt || ne == 0 || hpMe <= kLowHp))   // 12/02 (owner, 19th): and at HP 100 or less
					{
						SpikeoutGateNote(g_ppcTraceFrame, "[MARATHON] node %u: over (%s) at (%.2f,%.2f)\n", node, hurt ? "hit by an enemy" : ne == 0 ? "no live enemy left" : "HP 100 or less", px, pz);
						g_marOn = false; mTimed = false; mStillF = g_ppcTraceFrame; mResume = false;
					}
					else
					{
						if (mIdx >= nWp) mIdx = nWp - 1;
						const float dx = wp[mIdx].first - px, dz = wp[mIdx].second - pz;
						if (dx * dx + dz * dz < 2.25f)
						{
							// 11/26 (owner, 2nd/3rd): the enemy search again at a point - but not at the first point of this run:
							// from the 2nd point reached on (marathon over, the 15 s count starts over). The next marathon in this
							// area goes on to the next point (mResume), not the nearest one.
							// 12/06 (owner): area 30 - at the last point the marathon ends and the gate comes first (g_a30GatePri)
							if (curAm == 30 && mIdx == nWp - 1)
							{
								SpikeoutGateNote(g_ppcTraceFrame, "[MARATHON] node %u: area 30 last point - over, the gate first\n", node);
								g_a30GatePri = true; g_marOn = false; mTimed = false; mStillF = g_ppcTraceFrame; mResume = false;
							}
							else {
							int nx = mIdx;
							if (nWp > 1) { nx = mIdx + mDir; if (nx < 0 || nx >= nWp) { mDir = -mDir; nx = mIdx + mDir; } }
							mArrived++;
							// 11/28 (owner): areas 47 / 41 kept running without a search for a while (2nd: taken back; 3rd: back in -
							// they run on from point to point; the other areas search again after 2 points).
							// 12/05 (owner): areas 40 / 27 run on too.
							if (mArrived >= 2 && !a47 && curAm != 40 && curAm != 27 && curAm != 30 && !mTimed)   // 12/06: area 30 runs on to its last point   // 12/02 (owner): the running way in does not stop at points
							{
								SpikeoutGateNote(g_ppcTraceFrame, "[MARATHON] node %u: at point %d (%d reached) - searching again (next point %d)\n", node, mIdx + 1, mArrived, nx + 1);
								mIdx = nx; mResume = true;
								g_marOn = false; mTimed = false; mStillF = g_ppcTraceFrame;
							}
							else
							{
								SpikeoutGateNote(g_ppcTraceFrame, "[MARATHON] node %u: at point %d (1st of this run) -> %d\n", node, mIdx + 1, nx + 1);
								mIdx = nx;
							}
							}   // 12/06: area 30 last point
						}
					}
				}
				else
				{
					const bool still15 = !(hurt || landed || mine < 0) && g_ppcTraceFrame - mStillF >= 863u;   // 15 s (57.5 fps)
					if (hurt || landed || mine < 0) mStillF = g_ppcTraceFrame;
					// 11/28 (owner): areas 47 / 41 - a 2nd way in: no target for 15 s while a live enemy is there (the enemies of
					// that room stay on another level, so the bots there have no target and the way above never counts). 12/05: with a
					// target too, see above.
					const bool noTgt15 = any15 && g_ppcTraceFrame - mNoTgtF >= 863u;
					const bool run5 = g_ppcTraceFrame - mRunF >= 288u;   // 12/02 (owner): running 5 s (57.5 fps) -> a 6 s marathon
					// 12/10 (owner: "area 30 has two marathons - the one up starts with the gate not open, 3 bosses still there"): area 30's
					// marathon only once the gate is open (the forced one); the 15 s / 5 s run ways in are off there
					if (a30Force || (curAm != 30 && (still15 || noTgt15 || run5) && hpMe > kLowHp))   // 12/02 (owner, 19th): not started at HP 100 or less (12/06: area 30 gate open - forced)
					{
						mNoTgtF = g_ppcTraceFrame;
						if (noTgt15) SpikeoutGateNote(g_ppcTraceFrame, "[MARATHON] node %u: 15 s with no hit either way, target or not (area %u)\n", node, curAm);
						float bd2 = 1e30f;
						if (!mResume || mIdx < 0 || mIdx >= nWp) { mResume = false; mIdx = 0; mDir = 1; }
						for (int k = 0; k < nWp && !mResume; k++)
						{
							// 12/06 (owner: area 30 never ran - all picked the last point, up on the landing 4.5 above them): area 30 takes
							// only points within 2 of our height, the first point if none; it always runs toward the last point
							if (curAm == 30 && fabsf(wp30y[k] - myYm) > 2.0f) continue;
							const float dx = wp[k].first - px, dz = wp[k].second - pz;
							if (dx * dx + dz * dz < bd2) { bd2 = dx * dx + dz * dz; mIdx = k; }
						}
						if (curAm == 30) mDir = 1;
						mResume = false; mArrived = 0;
						g_marOn = true;
						mTimed = run5 && !still15 && !noTgt15 && !a30Force; mTimedF = g_ppcTraceFrame; mRunF = g_ppcTraceFrame;
						mForced = a30Force;
						SpikeoutGateNote(g_ppcTraceFrame, "[MARATHON] node %u: %s - running, point %d of %d first (me (%.2f,%.2f))\n", node,
						                 a30Force ? "area 30 gate open (forced)" : mTimed ? "running for 5 s (6 s marathon)" : noTgt15 ? "15 s with nothing" : "15 s with no hit either way", mIdx + 1, nWp, px, pz);
					}
				}
				if ((g_marOn && !g_stkPh && !mTimed) || !inA40) mNoTgtF = g_ppcTraceFrame;   // the no-target count starts over after a marathon / outside
				if (g_marOn && !g_stkPh) { g_marX = wp[mIdx].first; g_marZ = wp[mIdx].second; }
				// 12/05 (owner): an enemy within 1 (same level, not down / invincible): attack it. The one we are at first, else the
				// nearest. A combo, an attack or a hold once begun is finished, also when it is further than 1 by then.
				{
					int hs = -1;
					if (g_marOn && !g_stkPh)
					{
						const bool busy = g_aiCbPat >= 0 || (*(const UINT32 *) &ram[rob + 0x44] & 0x00800000u) || (*(const UINT32 *) &ram[rob + 0x48] & 0x00200000u);
						float hd = 1.0f;
						for (unsigned e = estart; e < 20; e++)
						{
							const UINT32 er = 0x1A0000 + e * 0x4000;
							if (!SpkEnemyLive(ram, er)) continue;
							if ((int) e == g_marHit && busy) { hs = (int) e; break; }
							if (fabsf(*(const float *) &ram[er + 0x384] - myYm) > 2.0f || (*(const UINT32 *) &ram[er + 0x44] & 0x00038001u)) continue;
							const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz, d2 = qx * qx + qz * qz;
							if (d2 > 1.0f) continue;
							if ((int) e == g_marHit) { hs = (int) e; hd = -1.0f; }
							else if (d2 <= hd) { hs = (int) e; hd = d2; }
						}
						if (hs >= 0 && hs != g_marHit) SpikeoutGateNote(g_ppcTraceFrame, "[MARATHON] node %u: E%d within 1 - attacking it\n", node, hs);
					}
					g_marHit = hs;
				}
			}
			// 12/03 (owner): stuck avoidance (every area) - 10 s (575 frames) with an enemy within 6 (our target, else the nearest live
			// one) and in that time: it did not get 0.5 nearer than before, we did not hurt any enemy, we were not hurt, and no
			// hold either way -> go to a random spot about 10 from here (a75 = 197), wait there 10 s (a75 = 198). Over: hurt (also on
			// the way), that enemy within 4 of us while waiting, it is gone, 10 s of waiting, out of the area, dead.
			{
				static UINT32 sLastF = ~0u, sStill = 0, sPhF = 0, sRng = 0x1234567u; static unsigned sArea = 999; static int sSlot = -1, sPrevHp = -1, sRefSl = -1, sEnHp[20];
				static float sRef = 1e9f; static bool sInit = false;
				if (g_ppcTraceFrame != sLastF)
				{
					const bool gap = sLastF + 1 != g_ppcTraceFrame; sLastF = g_ppcTraceFrame;
					const unsigned area = ram[0x10402D ^ 3];
					const int hp = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2];
					const UINT8 myObj = ram[(rob + 0x72) ^ 3];
					const float py0 = *(const float *) &ram[rob + 0x384];
					bool hitIt = false;
					for (unsigned e = 0; e < 20; e++)
					{
						const UINT32 er = 0x1A0000 + e * 0x4000;
						const int h = (e >= estart && (*(const UINT32 *) &ram[er] & 1)) ? (int) (short) *(const UINT16 *) &ram[(er + 0x3F02) ^ 2] : -1;
						if (sInit && h >= 0 && h < sEnHp[e] && ram[(er + 0x1BD0) ^ 3] == myObj) hitIt = true;
						sEnHp[e] = h;
					}
					sInit = true;
					const bool hurt = sPrevHp > 0 && hp < sPrevHp; sPrevHp = hp;
					const bool held = (*(const UINT32 *) &ram[rob + 0x48] & 0x00300000u) != 0;
					int sub = mine; float sd2 = 1e30f;
					if (sub < 0)
						for (unsigned e = estart; e < 20; e++)
						{
							const UINT32 er = 0x1A0000 + e * 0x4000;
							if (!SpkEnemyLive(ram, er)) continue;
							const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
							if (qx * qx + qz * qz < sd2) { sd2 = qx * qx + qz * qz; sub = (int) e; }
						}
					float sd = 1e9f;
					if (sub >= 0)
					{
						const UINT32 er = 0x1A0000 + (unsigned) sub * 0x4000;
						const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
						sd = sqrtf(qx * qx + qz * qz);
					}
					const char *end = NULL;
					if (gap || area != sArea || !(pflags & 1) || hp <= 0)
					{
						if (g_stkPh) end = "left the area / dead";
						sArea = area; sStill = g_ppcTraceFrame; sRef = 1e9f;
					}
					else if (g_stkPh == 0)
					{
						if (sub != sRefSl) { sRefSl = sub; sRef = sd; }          // another enemy: its distance is the new mark, the 10 s go on
						if (g_marOn || hurt || hitIt || held || sub < 0 || sd > 6.0f || sd < sRef - 0.5f) { sStill = g_ppcTraceFrame; sRef = sd; }
						if (g_ppcTraceFrame - sStill >= 575u && FloorNavBuild(ram))
						{
							sSlot = sub; bool ok = false; float gx = 0.0f, gz = 0.0f;
							std::vector<int> c, rch;
							SpkFnReachAll(ram, px, py0, pz, rch);                   // only floor we can walk to (was 8 tries among all the floor 10 away, other floors and rooms too)
							for (const int n : rch)
							{
								const float x = FnCx(g_fn.ncell[n]), z = FnCz(g_fn.ncell[n]), d = sqrtf((x - px) * (x - px) + (z - pz) * (z - pz));
								if (d < 9.5f || d > 10.5f) continue;
								bool open = true;                                   // floor 1 to every side
								static const float sdx[4] = { 1, -1, 0, 0 }, sdz[4] = { 0, 0, 1, -1 };
								for (int k = 0; k < 4 && open; k++)
								{
									const int q = FnNodeAt(x + sdx[k], z + sdz[k], g_fn.y[n] + 0.4f - FN_STEP, false);
									if (q < 0 || fabsf(g_fn.y[q] - g_fn.y[n]) > 0.3f) open = false;
								}
								if (open) c.push_back((int) n);
							}
							sRng ^= g_ppcTraceFrame * 2654435761u + rob;
							sRng = sRng * 1103515245u + 12345u;
							if (!c.empty()) { const int n = c[(sRng >> 16) % c.size()]; ok = true; gx = FnCx(g_fn.ncell[n]); gz = FnCz(g_fn.ncell[n]); }
							if (ok)
							{
								g_stkPh = 1; sPhF = g_ppcTraceFrame; g_marX = gx; g_marZ = gz;
								SpikeoutGateNote(g_ppcTraceFrame, "[STUCK] node %u area %u: 10 s by E%d (%.2f away) with nothing - from (%.2f,%.2f) to (%.2f,%.2f)\n", node, area, sub, sd, px, pz, gx, gz);
							}
							else
							{
								SpikeoutGateNote(g_ppcTraceFrame, "[STUCK] node %u area %u: 10 s by E%d, no spot 10 away from (%.2f,%.2f)\n", node, area, sub, px, pz);
								sStill = g_ppcTraceFrame; sRef = sd;
							}
						}
					}
					else
					{
						const UINT32 er = 0x1A0000 + (unsigned) (sSlot < 0 ? 0 : sSlot) * 0x4000;
						const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
						if (hurt) end = "hit by an enemy";
						else if (sSlot < 0 || !SpkEnemyLive(ram, er)) end = "that enemy is gone";
						else if (g_stkPh == 1)
						{
							const float dx = g_marX - px, dz = g_marZ - pz;
							if (dx * dx + dz * dz < 2.25f || g_ppcTraceFrame - sPhF >= 575u) { g_stkPh = 2; sPhF = g_ppcTraceFrame; }   // there (or 10 s on the way): wait here
						}
						else if (qx * qx + qz * qz < 16.0f) end = "it came near";
						else if (g_ppcTraceFrame - sPhF >= 575u) end = "waited 10 s";
					}
					if (end)
					{
						SpikeoutGateNote(g_ppcTraceFrame, "[STUCK] node %u: over (%s) at (%.2f,%.2f)\n", node, end, px, pz);
						g_stkPh = 0; g_marOn = false; sStill = g_ppcTraceFrame; sRef = 1e9f; sRefSl = -1;
					}
				}
				if (g_stkPh) g_marOn = true;
			}
			if (g_marHit >= 0 && !g_stkPh)                           // 12/05 (owner): the enemy within 1 is our target for now
			{
				const UINT32 er = 0x1A0000 + (unsigned) g_marHit * 0x4000;
				ex = *(const float *) &ram[er + 0x380]; ez = *(const float *) &ram[er + 0x388];
				bestd = (ex - px) * (ex - px) + (ez - pz) * (ez - pz); found = 1;
				if (tSlot != g_marHit) { g_aiDnKeep = false; g_aiBossDownWait = false; }
				tSlot = g_marHit; g_aiLogTarget = g_marHit;
				g_aiTgtOnMe = (*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) == (rob & 0x7FFFFF);
				g_marOn = false;
			}
			if (g_marOn)
			{
				found = 0; tSlot = -1; g_aiLogTarget = -1;
				g_aiTgtOnMe = false; g_aiDnKeep = false; g_aiBossDownWait = false;
			}
		}
		// 11/29 (owner, area 38 anew): only while RYUJI (the enemy named RYUJI in the game's name table) is out; else the usual AI.
		//   - RYUJI held: B mashed (4 on / 4 off, lever neutral) - the throw; when the hold is over, the run-away mode again.
		//   - RYUJI within 3 and dizzy (mot_kind 0x00000800): first of all, walk into it (the grab).
		//   - Run-away mode: RYUJI or a small fry after us within 3 (height within 2.65): dash away from them.
		//   - Otherwise (2nd): RYUJI is the target and we fight it (the usual attacks); a small fry within 1.8 of us (same level):
		//     no B / C that frame (only RYUJI may be hit).
		//   - RYUJI held (2nd): B mashed with the lever away from the small fry (the throw goes that way; none: lever neutral).
		//   - An ally held (3rd): let go at once. A small fry held: C mashed until we hold it from behind, then jump only.
		// 12/05 (owner: "attack only RYUJI / SENCHO; run from the others; one of them held: let go by the jump"; the log: 70% of the hits were
		// on small fry, and we ran from RYUJI itself):
		//   - run from a small fry after us only (in at 3, out at 4; not one that is down or in a hold), never from RYUJI - its attacks are
		//     evaded by SpkFleeOnly. The way: the one of 24 furthest from those after us, free of walls, kept 6 frames.
		//   - no B / C at all (also the dash attack, the crowd special, at the very end) with another enemy within 1.8 or between us and RYUJI.
		//   - a hold lasts as long as our action group is 08: the hold flag drops while going round and in the jump, and the dash cut in.
		//   - no luring of a boss while the script runs.
		// a75 = 191. The script's input is put back at the end (a38Bits). Log: [A38] (gatelog, AIPlayerLog = 1).
		{
			static UINT32 sLastF = ~0u; static int sWhat = -1; static int sBoss = -1; static UINT32 sJumpF = 0;
			static int sHeld = -1; static bool sRun = false; static float sRx = 0.0f, sRz = 0.0f; static UINT32 sRunF = 0;
			if (g_ppcTraceFrame != sLastF)
			{
				sLastF = g_ppcTraceFrame;
				g_a38Mv = 0; g_a38Btn = 0; g_a38NoHit = false; g_a38On = false; sBoss = -1;
				int what = -1;
				const float myY = *(const float *) &ram[rob + 0x384];
				const UINT32 me = rob & 0x7FFFFF;
				int boss = -1; float bx = 0.0f, bz = 0.0f, by = 0.0f, bD2 = 1e30f; bool dizzy = false;
				float ax = 0.0f, az = 0.0f; bool threat = false;
				float ox_[20], oz_[20]; bool oMe[20]; int no = 0;   // the others on our level within 10 (from us), and whether after us and up
				float fax = 0.0f, faz = 0.0f; bool fryClose = false;   // away from all the small fry (within 10); one within 1.8
				const unsigned curA38 = ram[0x10402D ^ 3];   // 11/29: areas 38 / 41 / 47 (the same map), ini RyujiOnly = 1 only
				const bool a38Ryu = g_spikeoutRyujiOnly && (curA38 == 38 || curA38 == 41 || curA38 == 47);
				const bool a38Kei = g_spikeoutSenchoOnly && (curA38 == 81 || curA38 == 82);   // 11/30: KEISER instead of RYUJI
				const char *const kName = a38Kei ? "KEISER" : "RYUJI"; const int kNameLen = a38Kei ? 6 : 5;
				if ((a38Ryu || a38Kei) && (pflags & 1) && (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > 0)
				{
					for (unsigned e = estart; e < 20; e++)
					{
						const UINT32 er = 0x1A0000 + e * 0x4000;
						if (!SpkEnemyLive(ram, er)) continue;
						bool ryuji = false;   // by name: CROM 0xFFF80A60 + Rob +0x15C x 4
						{
							const unsigned ni = *(const UINT16 *) &ram[(er + 0x15C) ^ 2];
							if (g_spikeoutCrom && ni < 2000)
							{
								const UINT32 np = *(const UINT32 *) &g_spikeoutCrom[0x780A60 + ni * 4];
								if (np >= 0xFF800000u && np < 0xFFFFFFF0u)
								{
									const UINT32 o = np - 0xFF800000u;
									ryuji = true;
									for (int k = 0; k <= kNameLen && ryuji; k++) { const UINT8 ch = g_spikeoutCrom[(o + k) ^ 3]; if (k < kNameLen ? ch != (UINT8) kName[k] : (ch >= 0x20 && ch < 0x7F)) ryuji = false; }
								}
							}
						}
						const float ex2 = *(const float *) &ram[er + 0x380], ez2 = *(const float *) &ram[er + 0x388], ey2 = *(const float *) &ram[er + 0x384];
						const float ox = ex2 - px, oz = ez2 - pz, d2 = ox * ox + oz * oz;
						if (ryuji && boss < 0)
						{
							boss = (int) e; bx = ex2; bz = ez2; by = ey2; bD2 = d2;
							dizzy = (*(const UINT32 *) &ram[er + 0x44] & 0x00000800u) != 0;
						}
						if (!ryuji && d2 < 100.0f && fabsf(ey2 - myY) < 2.65f)
						{
							const float w2 = 1.0f / (d2 > 0.01f ? d2 : 0.01f);
							fax -= ox * w2; faz -= oz * w2;
							const UINT32 k2 = *(const UINT32 *) &ram[er + 0x44];
							const bool lying = (k2 & 0x00008000u) && !(k2 & 0x08000000u);
							if (d2 < 3.24f && !lying) fryClose = true;
							ox_[no] = ox; oz_[no] = oz;
							oMe[no] = (*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) == me && !(k2 & 0x00028000u) && !SpkInHold(ram, er);
							if (!lying) no++;
						}
						if (!ryuji && (*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) == me && d2 < (sRun ? 16.0f : 9.0f) && fabsf(ey2 - myY) < 2.65f &&
						    !(*(const UINT32 *) &ram[er + 0x44] & 0x00028000u) && !SpkInHold(ram, er))
						{
							threat = true;
							const float w = 1.0f / (d2 > 0.01f ? d2 : 0.01f);
							ax -= ox * w; az -= oz * w;
						}
					}
				}
				const bool in08 = ram[(rob + 0x38) ^ 3] == 0x08;                    // our own hold, from the grab-in to the landing of the jump
				sRun = false;
				if (boss < 0) { sHeld = -1; sJumpF = 0; }
				else
				{
					g_a38On = true;
					{                                                               // another one between us and RYUJI
						const float vx = bx - px, vz = bz - pz, vl = sqrtf(bD2) + 1e-4f;
						if (vl < 10.0f)
							for (int i = 0; i < no; i++)
							{
								const float al = (ox_[i] * vx + oz_[i] * vz) / vl;
								if (al > 0.0f && al < vl && fabsf(ox_[i] * vz - oz_[i] * vx) / vl < 0.8f) fryClose = true;
							}
					}
					// whom we hold: the nearest other Rob within 2 that is held (mot_kind2 0x00100000)
					int held = -1;
					if (*(const UINT32 *) &ram[rob + 0x48] & 0x00200000u)
					{
						float hd2 = 4.0f;
						for (unsigned r = 0; r < 20; r++)
						{
							const UINT32 rb = 0x1A0000 + r * 0x4000; if (rb == rob) continue;
							if (!(*(const UINT32 *) &ram[rb + 0x48] & 0x00100000u)) continue;
							const float qx = *(const float *) &ram[rb + 0x380] - px, qz = *(const float *) &ram[rb + 0x388] - pz;
							if (qx * qx + qz * qz < hd2) { hd2 = qx * qx + qz * qz; held = (int) r; }
						}
					}
					sBoss = boss;
					const bool flagHeld = held >= 0;
					if (flagHeld) sHeld = held;
					else if (!in08) { sHeld = -1; sJumpF = 0; }
					held = sHeld;
					if (held < 0 && in08) { g_a38X = px; g_a38Z = pz; g_a38Mv = 6; g_a38Btn = 0; what = 7; }   // the grab-in: hands off
					else if (held >= 0 && held == boss)
					{
						const UINT8 b = (g_ppcTraceFrame & 7u) < 4u ? 0x01 : 0;
						const float fl = sqrtf(fax * fax + faz * faz);
						if (fl > 1e-4f) { g_a38X = px + fax / fl * 5.0f; g_a38Z = pz + faz / fl * 5.0f; g_a38Mv = 7; }   // the lever away from the small fry
						else { g_a38X = px; g_a38Z = pz; g_a38Mv = 6; }
						g_a38Btn = b; what = 1;
					}
					else if (held >= 0 && held < (int) estart)        // 3rd: an ally held - let go at once (lever left, down, right, up 4 frames each, B on the up)
					{
						static const UINT8 kRot[4] = { 0x80, 0x10, 0x40, 0x20 };
						const unsigned st = (g_ppcTraceFrame >> 2) & 3u;
						g_a38X = px; g_a38Z = pz; g_a38Mv = 6; g_a38Btn = (UINT8) (kRot[st] | (st == 3 ? 0x01 : 0)); what = 5;
					}
					else if (held >= 0)                                 // 3rd: a small fry held - C mashed until from behind; from behind: jump only
					{
						const int myMot = (short) *(const UINT16 *) &ram[(rob + 0x3C) ^ 2];
						const bool back = myMot == 749 || (*(const UINT32 *) &ram[rob + 0x48] & 0x00002000u) != 0;
						if (back && !sJumpF) sJumpF = g_ppcTraceFrame ? g_ppcTraceFrame : 1;
						g_a38X = px; g_a38Z = pz; g_a38Mv = 6; what = 6;
						if (sJumpF) g_a38Btn = g_ppcTraceFrame - sJumpF < 20u ? 0x08 : 0;   // J 20 frames, then nothing (lever neutral, no B / C)
						else g_a38Btn = flagHeld && (g_ppcTraceFrame & 7u) < 4u ? 0x02 : 0;   // C 4 on / 4 off; nothing while going round
						if (sJumpF && g_ppcTraceFrame - sJumpF > 120u) sJumpF = 0;
					}
					else if (dizzy && bD2 < 9.0f && fabsf(by - myY) < 2.65f) { g_a38X = bx; g_a38Z = bz; g_a38Mv = 4; what = 2; }
					else if (threat)
					{
						sRun = true;
						const bool first = sWhat != 3;
						if (first || g_ppcTraceFrame - sRunF >= 6u)
						{
							float l = sqrtf(ax * ax + az * az);
							if (l < 1e-4f) { ax = 1.0f; az = 0.0f; l = 1.0f; }
							float best = 1e30f, wx = ax / l, wz = az / l;
							const bool fn = FloorNavBuild(ram); const float feet = myY - FN_BODY;
							auto open = [&](float dx, float dz, float len) -> bool {
								if (!fn) return true;
								if (FnSegBlocked(ram, px, pz, px + dx * len, pz + dz * len, feet, FN_PAD)) return false;
								const int f = SpikeoutFloorUnder(ram, px + dx * len, pz + dz * len, feet);
								return f < 0 || fabsf(g_fn.y[f] - feet) <= FN_STEP * 2.0f; };
							for (int k = 0; k < 24; k++)
							{
								const float a = (float) k * 0.261799f, dx = cosf(a), dz = sinf(a);
								float sc = 0.0f;
								for (int i = 0; i < no; i++)
									for (int s2 = 1; s2 <= 3; s2++)
									{
										const float qx = ox_[i] - dx * (float) s2, qz = oz_[i] - dz * (float) s2, q = sqrtf(qx * qx + qz * qz);
										if (q < 4.0f) sc += (oMe[i] ? 1.0f : 0.3f) * (4.0f - q) * (4.0f - q);
									}
								if (!first) sc -= 2.0f * (dx * sRx + dz * sRz);
								if (sc >= best || !open(dx, dz, 1.0f) || !open(dx, dz, 2.5f)) continue;
								best = sc; wx = dx; wz = dz;
							}
							sRx = wx; sRz = wz; sRunF = g_ppcTraceFrame;
						}
						g_a38X = px + sRx * 5.0f; g_a38Z = pz + sRz * 5.0f; g_a38Mv = 1; what = 3;
					}
					else { g_a38NoHit = fryClose; what = 4; }   // 2nd: fight RYUJI (target set below)
				}
				if (what != sWhat)
				{
					if (what == 1) SpikeoutGateNote(g_ppcTraceFrame, "[A38] node %u: holding RYUJI - B mashed\n", node);
					else if (what == 2) SpikeoutGateNote(g_ppcTraceFrame, "[A38] node %u: RYUJI dizzy within 3 - grabbing it\n", node);
					else if (what == 5) SpikeoutGateNote(g_ppcTraceFrame, "[A38] node %u: holding an ally - letting go\n", node);
					else if (what == 6) SpikeoutGateNote(g_ppcTraceFrame, "[A38] node %u: holding a small fry - C to its back, then jump\n", node);
					else if (what == 4) SpikeoutGateNote(g_ppcTraceFrame, "[A38] node %u: fighting RYUJI\n", node);
					else if (what == 3) SpikeoutGateNote(g_ppcTraceFrame, "[A38] node %u: a small fry after us - dashing away\n", node);
					sWhat = what;
				}
			}
			if (g_a38Mv)
			{
				found = 0; tSlot = -1; g_aiLogTarget = -1;
				g_aiTgtOnMe = false; g_aiDnKeep = false; g_aiBossDownWait = false;
				g_marOn = false; g_marHit = -1;
			}
			else if (sBoss >= 0)                                 // 2nd: RYUJI is our only target
			{
				const UINT32 br = 0x1A0000 + (unsigned) sBoss * 0x4000;
				ex = *(const float *) &ram[br + 0x380]; ez = *(const float *) &ram[br + 0x388];
				bestd = (ex - px) * (ex - px) + (ez - pz) * (ez - pz); found = 1;
				if (tSlot != sBoss) { g_aiDnKeep = false; g_aiBossDownWait = false; }   // 12/05: those were for the usual choice
				tSlot = sBoss; g_aiLogTarget = sBoss;
				g_aiTgtOnMe = (*(const UINT32 *) &ram[br + 0x32E4] & 0x7FFFFF) == (rob & 0x7FFFFF);
				g_marOn = false; g_marHit = -1;
			}
		}
	}
	const UINT8 UP = 0x20, DOWN = 0x10, LEFT = 0x80, RIGHT = 0x40, BEAT = 0x01;
	UINT8 bits = 0;
	UINT8 a38Bits = 0;   // 11/29: area 38 - what the script presses, put back over everything after it
	bool piyoGoAny = false;  // 12/02: the dizzy boss branch ran this frame
	bool lowEsc = false;     // 12/02: HP 150 or less - getting away / staying behind an ally this frame (a75 163-165)
	UINT8 dashAtkBits = 0;   // 11/30: the dash attack (lever + B+C), put back over everything after it
	UINT8 ds3Lever = 0;      // 11/30: in 3 at dash speed - the lever kept at the target (its bits) or 0xFF = neutral, put back at the end
	int mode = 0;   // 0 idle, 1 engage enemy, 2 follow P1, 3 calibration
	unsigned phase = 0;
	if ((pflags & 1) && SpikeoutInStage(ram))   // active AND actually in a live stage (any stage's scene id); ignore stale Rob during attract/join
	{
		if (g_spikeoutAICalib)                    // calibration: cycle directions, ignore enemies
		{
			mode = 3;
			phase = (g_ppcTraceFrame / 90) % 4;   // ~1.5 s each
			bits = phase == 0 ? UP : phase == 1 ? DOWN : phase == 2 ? LEFT : RIGHT;
		}
		else
		{
			// Enemy search, 2 stages (squared distances):
			//   stage 1 - an enemy within NEAR (1.5 units): go straight at it and attack (pre-aim, combos)
			//   stage 2 - farther: walk to it (wall avoidance below detours walls), until it is within NEAR
			const float dead = 0.5f;
			const UINT8 DIRS = UP | DOWN | LEFT | RIGHT;
			// Stuck handling: 0 straight at the target -> 1 turn along the wall -> 3 slide off along the wall for
			// 1.5s. "Hit a wall" = stick held 30f, moved < 0.3.
			static UINT32 lastF = 0, chkF = 0, stateF = 0, lastStuckF = 0;
			static float chkX = 0, chkZ = 0, lastP1x = 0, lastP1z = 0;
			static int prevPressed = 0, prevMode = 0, fstate = 0, stucks = 0, side = 0;
			static UINT32 escRng = 0x1234567u; static float escA = 0;   // fstate 3: random escape heading
			static UINT32 jumpUntil = 0; static bool stepJumpReq = false;
			static UINT32 floorJumpNext = 0; bool floorJumpReq = false;   // floor nav: a step up right ahead on the path
			UINT32 p1 = 0x1A0000;
			float p1x = *(const float *) &ram[p1 + 0x380], p1z = *(const float *) &ram[p1 + 0x388];
			int p1active = (*(const UINT32 *) &ram[p1 + 0x00] & 1);
			if (g_ppcTraceFrame != lastF)
			{
				lastF = g_ppcTraceFrame;
				if (p1active)
				{
					float jx = p1x - lastP1x, jz = p1z - lastP1z;
					if (jx * jx + jz * jz > 25.0f) { fstate = 0; stucks = 0; }   // P1 warped (gate): new area, start over
					lastP1x = p1x; lastP1z = p1z;
				}
				if (fstate == 1 && g_ppcTraceFrame - stateF >= 60) fstate = 0;   // turned for 1s: try straight again
				if (fstate == 3 && g_ppcTraceFrame - stateF >= 90) { fstate = 0; stucks = 0; }   // escaped for 1.5s: try the target again
				if (!prevPressed) { chkF = g_ppcTraceFrame; chkX = px; chkZ = pz; }
				else if (g_ppcTraceFrame - chkF >= 30)
				{
					float mx = px - chkX, mz = pz - chkZ;
					if (mx * mx + mz * mz < 0.09f)
					{
						if (prevMode == 2)
						{
							WallNavMarkBlocked(px, pz, g_aiLogTx, g_aiLogTz);   // the wall grid missed this: block the cells ahead
							FloorNavMarkBlocked(px, pz, g_aiLogTx, g_aiLogTz);
							if (g_ppcTraceFrame - lastStuckF > 300) stucks = 0;
							if (stucks == 0) side = side > 0 ? -1 : (side < 0 ? 1 : ((node & 1) ? 1 : -1));   // keep one side per wall
							lastStuckF = g_ppcTraceFrame; stucks++;
							if (SpikeoutStepAhead(ram, px, *(const float *) &ram[rob + 0x384] - FN_BODY, pz, 0.0f, 0.0f))   // the walls we are up against (feet height: Rob y - body)
								stepJumpReq = true;               // stuck at a step: jump it
							if (fstate == 3) { fstate = 0; stucks = 0; }
							else if (stucks >= 3)                                      // slide along the wall normal/tangent (or random if none) for 1.5s
							{
								float wnx = *(const float *) &ram[rob + 0x1D28], wnz = *(const float *) &ram[rob + 0x1D2C];
								float wnl2 = wnx * wnx + wnz * wnz;
								if ((*(const UINT32 *) &ram[rob + 0x1D30] & 1) && (wnx == wnx) && (wnz == wnz) && wnl2 > 1e-6f && wnl2 < 100.0f)
								{
									float wnl = sqrtf(wnl2); wnx /= wnl; wnz /= wnl;
									// Tangent along the wall toward (g_aiLogTx, g_aiLogTz), angled 30 deg away from the wall
									float tgx = -wnz * side, tgz = wnx * side;
									if ((stucks & 1) == 0 && tgx * (g_aiLogTx - px) + tgz * (g_aiLogTz - pz) < 0.0f) { tgx = -tgx; tgz = -tgz; }
									escA = atan2f(tgz * 0.866f + wnz * 0.5f, tgx * 0.866f + wnx * 0.5f);
								}
								else
								{
									escRng = escRng * 1103515245u + 12345u + node;
									escA = ((escRng >> 16) % 360u) * 0.0174533f;
								}
								fstate = 3; stateF = g_ppcTraceFrame;
							}
							else { fstate = 1; stateF = g_ppcTraceFrame; }
						}
					}
					chkF = g_ppcTraceFrame; chkX = px; chkZ = pz;
				}
			}
			float tx = px, tz = pz; int attack = 0, followMode = 0, gateMash = 0, gatePush = 0, dashMode = 0;
			bool r44Beat = false;   // area 44 hidden route: Beat Door#11/#12
			// Grabs (11/10): Rob +0x48 mot_kind2, names from the ROM's debug table (0x859D2, bit 0 = MSB): bit 10
			// tsukami (we hold someone) = 0x00200000, bit 11 tsukamare (someone holds us) = 0x00100000. Checked in
			// the 11/10 logs: 0x00200000 with an ally 0.77 away (k1 nage 0x2000), 0x00100000 with an enemy whose
			// own k2 had 0x00200000 (k1 nagerare 0x1000).
			UINT32 myK2 = *(const UINT32 *) &ram[rob + 0x48];
			bool grabbing = (myK2 & 0x00200000u) != 0, grabbed = (myK2 & 0x00100000u) != 0;
			bool grabEsc = false, grabSpecial = false, grabBossHold = false;
			int grabHp = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2];
			float grabOx = 0.0f, grabOz = 0.0f; bool grabAlly = false, grabHasPartner = false; int grabIdx = -1;
			if (grabbing || grabbed)
			{
				// The partner (11/13): the nearest other Rob within 2 whose own mot_kind2 shows the other side of the hold -
				// tsukamare 0x00100000 when we hold, tsukami 0x00200000 when we are held. Just the nearest Rob took an ally
				// standing by for the one we held: "holding an ally" -> lever up + Beat, mid-hold. No such Rob: the nearest.
				float bd2 = 4.0f, nd2 = 4.0f; int nIdx = -1; float nOx = 0.0f, nOz = 0.0f;
				UINT32 want = grabbing ? 0x00100000u : 0x00200000u;
				for (unsigned r = 0; r < 20; r++)
				{
					UINT32 rb = 0x1A0000 + r * 0x4000; if (rb == rob) continue;
					float ox = *(const float *) &ram[rb + 0x380], oz = *(const float *) &ram[rb + 0x388];
					float d2 = (ox - px) * (ox - px) + (oz - pz) * (oz - pz);
					if (d2 < nd2) { nd2 = d2; nIdx = (int) r; nOx = ox; nOz = oz; }
					if (d2 < bd2 && (*(const UINT32 *) &ram[rb + 0x48] & want)) { bd2 = d2; grabOx = ox; grabOz = oz; grabAlly = r < pcnt; grabHasPartner = true; grabIdx = (int) r; }
				}
				if (!grabHasPartner && nIdx >= 0) { grabOx = nOx; grabOz = nOz; grabAlly = (unsigned) nIdx < pcnt; grabHasPartner = true; grabIdx = nIdx; }
				// Special attack (11/13) only: low on life while holding an ENEMY, or held by a boss (class Rob +0x73 >= 4), and
				// at least 3s after the last one. Not ready yet: the normal hold / escape handling, so the bot never just stands.
				bool specReady = !kTestBB && g_ppcTraceFrame >= g_aiSpecNext && ram[(rob + 0x3F25) ^ 3] > 0 && !SpkAllySpNear(ram, rob);   // 12/02 (owner): not while an ally near uses SP   // 12/02 (owner, 22nd): and SP left
				bool bossHold = grabbed && grabIdx >= 0 && (unsigned) grabIdx >= (unsigned) pcnt && ram[(0x1A0000 + (unsigned) grabIdx * 0x4000 + 0x73) ^ 3] >= 4;
				// 11/15 (user): not Linda (Rob +0x3F00 = 2) - B+C+J while she holds one gives no special (her hold has its own
				// recorded combo instead, gkPh 6).
				// Live enemies around (within 3, height within 1.5, as the crowd special) and a live boss (class Rob +0x73 >= 4)
				// within 3 - for the ally holds below.
				int nNearG = 0; bool bossNearG = false;
				if (grabAlly)
				{
					const float myYg = *(const float *) &ram[rob + 0x384];
					for (unsigned e3 = estart; e3 < 20; e3++)
					{
						UINT32 er = 0x1A0000 + e3 * 0x4000;
						if (!SpkEnemyLive(ram, er)) continue;
						float ox = *(const float *) &ram[er + 0x380] - px, oz = *(const float *) &ram[er + 0x388] - pz;
						if (ox * ox + oz * oz < 9.0f && fabsf(*(const float *) &ram[er + 0x384] - myYg) < 1.5f) nNearG++;
						if (ox * ox + oz * oz < 4.0f && ram[(er + 0x73) ^ 3] >= 4) bossNearG = true;   // 11/22 (user): within 2 (was 3)
					}
				}
				// 11/21 (user, 3rd): holding an ally OR held by one - first of all, a boss within 3: the special B+C+J.
				// 11/21 (owner: "the special doesn't come out" in holds): the special is B+C+J held 30 frames, but from its 2nd
				// frame on specReady was false (g_aiSpecNext moved 3 s on), so the escape / ally throw / enemy hold handling
				// took the buttons back after one frame. While a special runs (its 30 frames: g_aiSpecNext - 180 + 30), keep it.
				const bool specRunning = g_ppcTraceFrame + 120u < g_aiSpecNext;   // 11/21: its 60 frames (mashed)
				// 11/21 (owner): the grab specials below run in the attack test too (they had !s_aiAttack0Test and never fired).
				// 11/22 (user): a BOSS held from the front (our motion 1118) with special stock left (Rob +0x3F25): half the
				// holds (drawn once, when the hold starts) the special, the other half the usual B, B, C hold handling.
				static UINT32 gbLastF = 0, gbRng = 0x6C8E9CF5u; static bool gbSpec = false;
				if (grabbing && g_ppcTraceFrame - gbLastF > 10u) { gbRng = gbRng * 1103515245u + 12345u + node; gbSpec = ((gbRng >> 16) % 10u) == 0u; }   // 11/25 (owner): 10% (was half)
				if (grabbing) gbLastF = g_ppcTraceFrame;
				const bool gbBossFront = grabbing && !grabAlly && grabIdx >= (int) pcnt && grabIdx < 20 &&
				                         ram[(0x1A0000 + (unsigned) grabIdx * 0x4000 + 0x73) ^ 3] >= 4 &&
				                         (short) *(const UINT16 *) &ram[(rob + 0x3C) ^ 2] == 1118 && ram[(rob + 0x3F25) ^ 3] > 0;
				if (specRunning) grabSpecial = true;
				// 11/22 (user): the ally hold with a boss near (within 2) only when we are low on life too (under 150, as the others)
				else if (specReady && grabAlly && grabHp > 0 && grabHp < 150 && bossNearG) grabSpecial = true;
				else if (specReady && gbBossFront && gbSpec && grabHp > 0) grabSpecial = true;
				// 11/21 (user): Linda too - everyone can.
				else if (specReady && grabbing && !grabAlly && grabHp > 0 && grabHp < 150) grabSpecial = true;   // holding an enemy, low on life
				// 11/21 (user): held by a boss - no more special: the lever round clockwise twice (grabEsc, inputs at the end).
				else if (bossHold) { grabEsc = true; grabBossHold = true; }
				// 11/21 (user): held by an enemy other than a boss, low on life (under 150, as the hold above): the special.
				else if (specReady && grabbed && !grabAlly && grabHp > 0 && grabHp < 150) grabSpecial = true;
				// 11/21 (user): holding an ALLY with 3+ live enemies around: the special instead of letting go (Linda too).
				else if (specReady && grabbing && grabAlly && grabHp > 0 && nNearG >= 3) grabSpecial = true;
				else if (grabbed || (grabbing && grabAlly)) grabEsc = true;               // held, or holding an ally: get out (inputs at the end)
			}
			bool grabEnemy = grabbing && !grabAlly && grabHasPartner && !grabSpecial;   // holding an enemy: knee x2, then a throw (end)
			bool jkWant = false, jkJump = false, jkBeat = false; float jkGx = 0, jkGz = 0, jkNx = 0, jkNz = 0;   // running big jump kick at a gate / door
			UINT32 navCam = *(const UINT32 *) &ram[0x104150] & 0x7FFFFF;
			UINT32 navKey = ((unsigned) ram[0x10402D ^ 3] << 8) | ram[(navCam + 0xC0) ^ 3];
			{
				unsigned camNow = ((unsigned) ram[(navCam + 0xC0) ^ 3] << 8) | ram[(navCam + 0xC1) ^ 3];
				if ((navKey >> 8) != g_cpArea) { g_cpArea = navKey >> 8; g_cpPassed.clear(); g_cpKicked = false; }
				if (g_cpKicked && (camNow >> 8) != (g_cpCam >> 8))   // 11/10: camar only - camsar flips just walking about (area 74: 3<->4 right in front of S#20/21)
				{
					if ((px - g_cpKx) * (px - g_cpKx) + (pz - g_cpKz) * (pz - g_cpKz) < 64.0f)
					{
						g_cpPassed.push_back(std::make_pair(g_cpKx, g_cpKz));
						SpikeoutGateNote(g_ppcTraceFrame, "[GATE] node %u passed the gate at (%.1f,%.1f) in area %u: camera %04X -> %04X (camar.camsar) me=(%.2f,%.2f) d=%.2f\n", node, g_cpKx, g_cpKz, navKey >> 8, g_cpCam, camNow, px, pz, sqrtf((px - g_cpKx) * (px - g_cpKx) + (pz - g_cpKz) * (pz - g_cpKz)));
					}
					g_cpKicked = false;
				}
			}
			g_aiLogNavKey = navKey;
			// Gate open = "BREAK THE GATE": the area flags at fa_scenario(+0x10413C)+0x284 gain 0x20|0x40 when the
			// area's last enemy falls (measured in area 75: 0x219 -> 0x279 at the final KO, cleared again in area 36).
			UINT32 scen = *(const UINT32 *) &ram[0x10413C] & 0x7FFFFF;
			UINT32 arflg = (scen >= 0x10000 && scen < 0x700000) ? *(const UINT32 *) &ram[scen + 0x284] : 0;
			bool gateFlag = (arflg & 0x60) != 0;
			g_aiLogArflg = arflg;
			SpikeoutWpKickLoad();
			if ((navKey >> 8) != g_wpkArea) { g_wpkArea = navKey >> 8; g_wpkDone.assign(g_wpk.size(), false); }
			int wpkIdx = -1;   // (b): nearest unused spot of this area on our level
			{
				float myY = *(const float *) &ram[rob + 0x384], bd = 1e30f;
				for (size_t k = 0; k < g_wpk.size(); k++)
				{
					if (g_wpk[k].area != (navKey >> 8) || g_wpkDone[k] || fabsf(g_wpk[k].y - myY) > 4.0f) continue;
					if (SpkWpkKeepOut(g_wpk[k])) continue;
					float d = (g_wpk[k].x - px) * (g_wpk[k].x - px) + (g_wpk[k].z - pz) * (g_wpk[k].z - pz);
					if (d < bd) { bd = d; wpkIdx = (int) k; }
				}
			}
			// 11/17 (user, test): attack range. Engaged once within 2.5 (AI_ENG_IN2), until it is further than 3.5 (AI_ENG_OUT2)
			// or the target changes; before 11/17 (s_aiAttack0Test false) 1.5 (near2).
			static bool engaged = false; static int engSlot = -1;
			if (!found || tSlot != engSlot) engaged = false;
			engSlot = found ? tSlot : -1;
			if (found) { if (bestd < AI_ENG_IN2) engaged = true; else if (bestd > AI_ENG_OUT2) engaged = false; }
			const float atkR2 = engaged ? AI_ENG_OUT2 : AI_ENG_IN2;
			// Height: in attack range but on another level. If the floor grid has a way up/down to it, go round there
			// (heightChase: no attacking from below); otherwise drop it as a target for 10 s.
			bool heightChase = false;
			{
				static int hSlot = -1; static UINT32 hFrames = 0;
				g_aiLogDy = 0.0f;
				if (found && tSlot >= 0 && tSlot < 20 && bestd < atkR2)   // 11/17: atkR2 (was near2)
				{
					float py = *(const float *) &ram[rob + 0x384];
					float ey = *(const float *) &ram[0x1A0000 + (unsigned) tSlot * 0x4000 + 0x384];
					g_aiLogDy = ey - py;
					// Another level? Compare the floors under us and under it (Rob heights above the floor differ between
					// players and enemies); no floor data: the Rob heights.
					int myN = SpikeoutFloorUnder(ram, px, pz, py - FN_BODY), enN = SpikeoutFloorUnder(ram, ex, ez, ey - FN_ENEMY_BODY);
					bool otherLevel = (myN >= 0 && enN >= 0) ? (myN != enN && fabsf(g_fn.y[enN] - g_fn.y[myN]) > FN_STEP) : fabsf(ey - py) > AI_HEIGHT_GAP;
					float hx = px, hz = pz; bool hj = false;
					if (otherLevel && SpikeoutFloorNav(ram, px, py, pz, ex, ey - FN_ENEMY_BODY, ez, &hx, &hz, &hj) == 1)
					{
						heightChase = true; hSlot = -1; hFrames = 0;           // there is a way up/down: go round, don't hit from below
					}
					else if (otherLevel || fabsf(ey - py) > AI_HEIGHT_GAP)
					{
						if (tSlot != hSlot) { hSlot = tSlot; hFrames = 0; }
						if (++hFrames >= AI_HEIGHT_HOLD) { g_aiHeightExclUntil[tSlot] = g_ppcTraceFrame + AI_HEIGHT_EXCL; hSlot = -1; hFrames = 0; found = 0; g_aiOtherLevelOnly = true; }
					}
					else hSlot = -1;
				}
				else hSlot = -1;
			}
			float py = *(const float *) &ram[rob + 0x384];
			float gtx = px, gtz = pz, gwx = px, gwz = pz; int mgKind = 0;
			bool mgOn = !found && !g_spikeoutWaypointRecord && SpikeoutMemGate(ram, node, navKey >> 8, gateFlag, px, pz, &gtx, &gtz, &gwx, &gwz, &mgKind);
			if (mgOn && SpikeoutGatePassedCam(gtx, gtz)) mgOn = false;   // went through it already (camera changed)
			if (mgOn && !SpikeoutNearFilteredExit(navKey >> 8, gtx, gtz, 6.0f)) mgOn = false;   // bot filter (11/09)
			if (mgOn && (navKey >> 8) == 15 && g_a15D1Open && (gtx - 9.0f) * (gtx - 9.0f) + (gtz - 23.8f) * (gtz - 23.8f) < 36.0f) mgOn = false;   // area 15: D#1 open -> not D#11/#12
			if (mgOn && (navKey >> 8) == 15 && (arflg & 0x0800u) && (gtx + 6.375f) * (gtx + 6.375f) + (gtz + 3.45f) * (gtz + 3.45f) < 36.0f) mgOn = false;   // area 15: D#11/#12 open -> not D#1
			g_aiLogMemGate = mgOn ? mgKind : 0; if (mgOn) { g_aiLogMgX = gtx; g_aiLogMgZ = gtz; }
			// 12/29 (owner): a gate / exit on another floor: its height goes to the floor path (up / down the stairs), and no pushing,
			// kicking or door pass from below / above it. (goX, goZ, goY) the table exit, (moX, ..) the gate from game memory.
			float goX = 1e9f, goZ = 1e9f, goY = NAN, moX = 1e9f, moZ = 1e9f, moY = NAN; bool mgOther = false, teOther = false;
			if (mgOn)
			{
				static SpkOtherFloor st = { 1e9f, 1e9f, 0.0f, -1, 0 };
				const float gy = SpkGateFloor(ram, gtx, gtz);
				mgOther = SpkGoalOtherFloor(ram, px, py, pz, gtx, gtz, gy, AI_HEIGHT_GAP, st, &moX, &moZ);
				if (mgOther) moY = gy;
			}
			// Fully autonomous AI (no canwalk.bin or waypoints.txt):
			// 1. Prologue (area 75) start-room exit & sub-gate handling when no enemies are present
			// 2. Enemy present & close (bestd < near2): engage & attack
			// 3. Enemy present & far: approach enemy directly (wall avoidance below detours around walls/doors)
			// 4. No enemies: approach active door / exit gate from game memory (wall avoidance below detours around walls)
			bool a75 = (navKey >> 8) == 75 && !found;
			float a75x = 0.0f, a75z = 0.0f; bool a75On = false, a75Push = false;
			{
				static const float rd[4][2] = { { 55.2f, 38.1f }, { 42.8f, 38.1f }, { 60.2f, 51.9f }, { 42.8f, 51.9f } };   // Door#2..5 doorway centers (x, z)
				static int startDoor = -1; static bool latched = false, exited = false;
				if ((navKey >> 8) != 75) { latched = false; exited = false; startDoor = -1; }
				bool inRoom = py > 11.0f && (pz < 40.0f || pz > 50.0f);
				if ((navKey >> 8) == 75 && !latched)
				{
					latched = true; startDoor = -1;
					if (inRoom)
					{
						float bd = 1e30f;
						for (int k = 0; k < 4; k++) { float dx = rd[k][0] - px, dz = rd[k][1] - pz, d = dx * dx + dz * dz; if (d < bd) { bd = d; startDoor = k; } }
					}
				}
				if (latched && !inRoom) exited = true;
				g_aiLogA75 = 0;
				// 11/13 (B): an enemy targeted while still in the start room - leave the room first unless the enemy is in
				// this same room (in a start room, and nearest to the same door).
				bool a75EnemyOut = false;
				if ((navKey >> 8) == 75 && found && startDoor >= 0)
				{
					float ey = (tSlot >= 0 && tSlot < 20) ? *(const float *) &ram[0x1A0000 + (unsigned) tSlot * 0x4000 + 0x384] : py;
					bool eRoom = ey > 11.0f && (ez < 40.0f || ez > 50.0f);
					int eDoor = -1; float ebd = 1e30f;
					for (int k = 0; k < 4; k++) { float dx = rd[k][0] - ex, dz = rd[k][1] - ez, d = dx * dx + dz * dz; if (d < ebd) { ebd = d; eDoor = k; } }
					a75EnemyOut = !(eRoom && eDoor == startDoor);
				}
				if ((SPIKEOUT_HAND_TUNED || AI_A75_ROOM_EXIT) && (a75 || a75EnemyOut) && inRoom && !exited && startDoor >= 0)
				{
					float dx = rd[startDoor][0], dz = rd[startDoor][1];
					float ddx = dx - px, ddz = dz - pz;
					if (ddx * ddx + ddz * ddz > 2.25f) { a75x = dx; a75z = dz; }
					else { a75x = dx; a75z = dz + (dz < 45.0f ? 3.0f : -3.0f); a75Push = true; }
					a75On = true; g_aiLogA75 = 2 + startDoor;
					// 11/17 (user, log 19:57): the swing door leaf held them - 04 ~1070f, 01 ~350f at Door#2 (55.2, 38.1),
					// z ~39.5, the target flipping between the doorway and 3 past it (a75 2) and the push never getting
					// through. Within 3 of the doorway and under 0.3 moved in 60f: ask for the door pass (straight along
					// the door's normal out of the room, running big jump kick - wn 9 / a75 41-43). Its centre is put 1.6
					// out (where they stall) so that "through" (1.2 past it) means past the leaf.
					static UINT32 stF = 0; static float stX = 0.0f, stZ = 0.0f;
					const float nz = dz < 45.0f ? 1.0f : -1.0f;
					if (ddx * ddx + ddz * ddz < 9.0f)
					{
						if (!stF || (px - stX) * (px - stX) + (pz - stZ) * (pz - stZ) > 0.09f) { stF = g_ppcTraceFrame; stX = px; stZ = pz; }
						else if (g_ppcTraceFrame - stF >= 60) SpikeoutDoorPassReq(dx, dz + 1.6f * nz, 0.0f, nz);
					}
					else stF = 0;
				}
			}
			// The exit the area script has lit (ROM table above) comes first, enemies or not: once the gate can be
			// opened the leftover grunts run away, and some areas keep spawning them for ever, so waiting for "no
			// enemies" could mean never going. Walk to it (taking on only enemies that come within 1.5 on the way);
			// from within 3 units push into it and Beat (shutters must be broken; doors open as a player goes
			// through - Beat also hits whoever is next to us there).
			// Exits whose table cond is 0 (lit with no arflg bit set first - the script may be waiting on something
			// else, e.g. the wave count) are only taken once no enemy has been around for 1s.
			static UINT32 noEnemySince = 0; static bool hadEnemy = true;
			if (found) hadEnemy = true;
			else if (hadEnemy) { hadEnemy = false; noEnemySince = g_ppcTraceFrame; }
			float tex = 0.0f, tez = 0.0f; bool teShutter = false, tePush = false; int teCond = -1, teDoor = 0;
			SpikeoutDoorPassedTick(ram, navKey >> 8);
			UINT32 teFlags = arflg;   // area 74: the way in, as 0x4000 (from 91) / 0x8000 (from 93); both when unknown
			if ((navKey >> 8) == 74) teFlags |= g_spikeoutPrevArea == 91 ? 0x4000u : g_spikeoutPrevArea == 93 ? 0x8000u : 0xC000u;
			bool teOn = SpikeoutTableExit(ram, navKey >> 8, teFlags, node, &tex, &tez, &teShutter, &teCond, &teDoor);
			// 11/14 (user): Opera area 29 Door#5 is in the door table but is a GATE, broken by attacks (a running big jump
			// kick is fine; a cut-scene follows). As a door, the target went 3 past it once within 6-9, the floor path found
			// no way through the closed leaf and the 2D path ran off to z 40 (all 8 stuck there 3 hours, 11/14 log). As a
			// shutter: the target stays the gate itself, the kick from 3 (jump kick), no door pass.
			if (teOn && !teShutter && teDoor == 5 && (navKey >> 8) == 29) teShutter = true;
			// 11/14 (user): Diesel Town area 1 Door#15 is a gate too. Log (08:35): all 8 there at f 44531, opened at 47771
			// (54 s) - as a door the target was 3 past it (-27.2, -16.3) and they mostly stood pushing there (a75 10); it
			// opened only after a few running jump kicks.
			if (teOn && !teShutter && teDoor == 15 && (navKey >> 8) == 1) teShutter = true;
			// 11/14 (user): area 4 Door#45 is handled as a gate too (the target is the gate itself, jump kick from 3).
			if (teOn && !teShutter && teDoor == 45 && (navKey >> 8) == 4) teShutter = true;
			// 11/14 (user): area 6 Door#16 needs the gate broken - hard-coded as a gate. The game sets no "done" bit when
			// it is passed (0x40 comes only after the next room), so it alternates: 240 frames as a gate (target the
			// gate, running jump kicks from 3), then 150 frames walking through it (a6d16 below: the landing spot, then
			// straight down the steps). Within 1.5 of the passTune spot it counts as passed (passTune also runs for it).
			const bool a6gate = teOn && !teShutter && teDoor == 16 && (navKey >> 8) == 6;
			{
				static UINT32 a6T0 = 0;
				if (!a6gate) a6T0 = 0;
				else
				{
					// 11/18 (user): by the door's own flag instead of the 240 / 150 frame turns: a gate (kick it) until it is
					// broken, then the way through (landing spot, down the steps, passTune).
					(void) a6T0;
					if (!SpikeoutA6D16Broken(ram)) teShutter = true;
				}
			}
			// 11/18 (user): area 40 D#13/14 the same way - a gate (target it, running jump kicks from 3, the stall kick
			// anywhere within 8) until broken, then a door: through it along its normal (the door pass).
			if (teOn && !teShutter && (teDoor == 13 || teDoor == 14) && (navKey >> 8) == 40 && !SpikeoutA40Broken(ram)) teShutter = true;
			// Area 76 S#47 hard-coded (11/10): once broken (shutter 0x00040000) the game warps the players past it and
			// puts the shutter back (flags 20100000, no shine) and the gate wall back solid - and the area stays 76. The
			// table then fell back to S#47 (cond 0x0200 still in arflg) and the twin wall #946 never went off, so the
			// gate-wall test missed it: the bots went back to S#47 for ever. Seen broken once = passed for this visit.
			if ((navKey >> 8) == 76 && !SpikeoutGatePassedCam(74.0f, -19.0f))
			{
				UINT32 sw = *(const UINT32 *) &ram[0x104514] & 0x7FFFFF;
				if (sw >= 0x10000 && sw < 0x700000 && ram[(sw + 0x10) ^ 3] > 47 && ram[(sw + 0x10) ^ 3] <= 96 &&
				    (*(const UINT32 *) &ram[sw + 0x18 + 47 * 0x1C] & 0x00040000u))
				{
					g_cpPassed.push_back(std::make_pair(74.0f, -19.0f));
					SpikeoutGateNote(g_ppcTraceFrame, "[GATE] node %u: area 76 Shutter#47 broken -> passed (hard-coded), back to normal search\n", node);
				}
			}
			// Gate wall gone (11/10): a shutter row's target is a gate wall (0x10000 with A / B bits). When every such wall
			// within 2.5 of it is off (0x80000000 disabled, or not solid for players), the gate is broken -> passed, never
			// the target again in this area. For gates inside an area that change neither camar nor arflg (area 76's
			// S#47). (A plain "8 past it" test was tried first and dropped: the bots may come from the other side.)
			if (teOn && teShutter && !SpikeoutGatePassedCam(tex, tez) && SpikeoutGateWallOpen(ram, tex, tez))
			{
				g_cpPassed.push_back(std::make_pair(tex, tez));
				SpikeoutGateNote(g_ppcTraceFrame, "[GATE] node %u: the gate wall at (%.1f,%.1f) in area %u is gone\n", node, tex, tez, navKey >> 8);
			}
			if (teOn && SpikeoutGatePassedCam(tex, tez)) teOn = false;   // went through it already (camera changed)
			// 12/06 (owner): area 30 after the last marathon point (g_a30GatePri) - the gate comes first, enemies or not
			const bool a30Pri = g_a30GatePri && (navKey >> 8) == 30;
			if (teOn && !a30Pri && (teCond == 0 || !g_teLit) && (found || g_ppcTraceFrame - noEnemySince < 60)) teOn = false;
			if (teOn && !(teDoor == 16 && (navKey >> 8) == 6) && !((navKey >> 8) == 30 && g_a30GatePri))   // 12/29: these two have their own way there
			{
				static SpkOtherFloor st = { 1e9f, 1e9f, 0.0f, -1, 0 };
				const float gy = SpkGateFloor(ram, tex, tez); float qx, qz;
				teOther = SpkGoalOtherFloor(ram, px, py, pz, tex, tez, gy, AI_HEIGHT_GAP, st, &qx, &qz);
				if (teOther) { goX = qx; goZ = qz; goY = gy; }
			}
			// Doors are gone THROUGH, not into: aiming at the doorway centre turned the bot round as soon as it crossed
			// it (and dashed it back from 3 units on). The door's own normal (ROM def; else the way it came in, latched
			// within 6 units) gives the far side: the target is 3 units past the centre. The door is done only when the
			// game says so (door work passed bit or the arflg done bits) - no position-based "passed" any more.
			{
				static unsigned dArea = ~0u; static int nPassed = 0; static float passX[8], passZ[8];
				static float appX = 0.0f, appZ = 0.0f, appCX = 1e9f, appCZ = 1e9f, appSide = 0.0f, appHalf = 1.5f;
				unsigned curArea = navKey >> 8;
				g_teDoorCx = g_teDoorCz = 1e9f;
				if (curArea != dArea) { dArea = curArea; nPassed = 0; appCX = appCZ = 1e9f; g_passNextArea = ~0u; }
				g_passNextOn = false;
				// Hard-coded "gone through" spots (from 01's waypoints): a bot within r of the spot counts the door as
				// passed for this area visit. Area 6 Door#16: the game doesn't flag it and its table position is off -
				// the bots stood at the real way through for minutes, still aiming at the table spot (11/08).
				if (teOn && (!teShutter || a6gate))
				{
					// nx,nz: where to head on after it, until the next exit lights (the game sets the bit for it only
					// once someone gets further in).
					static const struct { UINT8 area; UINT8 id; float x, z, r, nx, nz; } passTune[] =
					{
						{ 6, 16, 18.797f, 14.994f, 1.5f, 9.0f, 23.8f },   // then on to Door#11/#12
					};
					for (unsigned k = 0; k < sizeof(passTune) / sizeof(passTune[0]); k++)
					{
						if (passTune[k].area != curArea || passTune[k].id != (UINT8) teDoor) continue;
						float qx = px - passTune[k].x, qz = pz - passTune[k].z;
						// 11/14 (user): past Door#16 is a one-way drop (landing Rob y ~5 -> floor below ~1): anywhere on the
						// floor below it counts as passed too - there is no way back up to the gate.
						const bool belowA6 = curArea == 6 && teDoor == 16 && py < 3.5f && px > 14.0f && px < 24.0f && pz > 12.5f && pz < 20.0f;
						if ((qx * qx + qz * qz < passTune[k].r * passTune[k].r || belowA6) && nPassed < 8)
						{
							passX[nPassed] = tex; passZ[nPassed] = tez; nPassed++;
							g_passNextArea = curArea; g_passNextX = passTune[k].nx; g_passNextZ = passTune[k].nz;
						}
					}
				}
				if (teOn && (!teShutter || a6gate))
				{
					for (int k = 0; k < nPassed; k++)
						if ((passX[k] - tex) * (passX[k] - tex) + (passZ[k] - tez) * (passZ[k] - tez) < 1.0f) teOn = false;
				}
				if (teOn && !teShutter && !teOther)
				{
					float cdx = tex - px, cdz = tez - pz, cd = sqrtf(cdx * cdx + cdz * cdz);
					bool sameDoor = (appCX - tex) * (appCX - tex) + (appCZ - tez) * (appCZ - tez) < 1.0f;
					// (Opera area 29 Door#5 is a gate, not a door: handled as a shutter, above - 11/14.)
					if (!sameDoor && cd < 6.0f && cd > 0.3f)
					{
						appCX = tex; appCZ = tez; appX = cdx / cd; appZ = cdz / cd; sameDoor = true; appSide = -cd;
						float dwid = teDoor ? SpikeoutDoorWidth(ram, (unsigned) teDoor) : 0.0f;
						appHalf = (dwid > 0.5f ? dwid : 2.0f) + 0.8f;   // lateral tolerance: whole width (double doors) + body
						// Through the door means along its normal, not along the way we came (11/08: area 5 Door#43 is
						// approached side-on - walking along its face counted as "passed" and the bot never went through).
						float nx, nz;
						if (teDoor && SpikeoutDoorNormal(ram, (unsigned) teDoor, &nx, &nz))
						{
							if (nx * cdx + nz * cdz < 0.0f) { nx = -nx; nz = -nz; }   // pointing from our side to the far side
							appX = nx; appZ = nz;
						}
					}
					if (sameDoor)
					{
						// "Passed" is left to the game (11/08): the door work bit 0x04000000 / 0x400 (SpikeoutDoorPassed) and
						// the arflg done bits, both checked in SpikeoutTableExit. Going by our own position marked a door
						// done after walking along its face (area 5 Door#43). Until the game says so, keep aiming through.
						g_teDoorCx = appCX; g_teDoorCz = appCZ;
						tex += appX * 3.0f; tez += appZ * 3.0f;   // aim through it
						// 11/13: no door pass (straight through + running jump kick) for a door with no real leaf (width under
						// 0.5): its normal means nothing. Area 6 Door#16 (width 0): the pass pushed along x into the wall for
						// ~1.5 min; each time it timed out, the floor path took the bots through to +z within 2s.
						float lnx, lnz;   // readable def (SpikeoutDoorWidth also gives 0 for an unreadable one: keep the pass then)
						bool leafless = teDoor && SpikeoutDoorNormal(ram, (unsigned) teDoor, &lnx, &lnz) && SpikeoutDoorWidth(ram, (unsigned) teDoor) < 0.5f;
						if (!leafless && (appCX - px) * (appCX - px) + (appCZ - pz) * (appCZ - pz) < 16.0f) SpikeoutDoorPassReq(appCX, appCZ, appX, appZ);
					}
				}
			}
			if (teOther) { tex = goX; tez = goZ; }
			if (!teOn && g_passNextArea == (navKey >> 8)) g_passNextOn = true;   // past a hard-coded spot: head on (below)
			// Stuck at the gate: pushed 10s and the area flags haven't moved (the gate won't open yet - the script still
			// wants a wave cleared): fight whoever is around for 15s, then try the gate again.
			static UINT32 gStallF = 0, gFightUntil = 0, gStallFlg = ~0u, gStallKey = ~0u;
			if (teOn)
			{
				float sdx = tex - px, sdz = tez - pz;
				bool atGate = sdx * sdx + sdz * sdz < 9.0f && !teOther;
				if (a30Pri) { gStallF = g_ppcTraceFrame; gFightUntil = 0; }   // 12/06: area 30 gate first - no fighting breaks
				else if (g_ppcTraceFrame < gFightUntil) { gStallF = g_ppcTraceFrame; if (found) teOn = false; }   // fighting a while
				else if (!atGate || arflg != gStallFlg || navKey != gStallKey) { gStallF = g_ppcTraceFrame; gStallFlg = arflg; gStallKey = navKey; }
				else if (g_ppcTraceFrame - gStallF >= 600) { gFightUntil = g_ppcTraceFrame + 900; if (found) teOn = false; }
			}
			else gStallF = g_ppcTraceFrame;
			bool teStallKick = false;                                 // stuck short of the exit: kick it where we are
			// 11/14 (user: "a6 D#16 won't open again"): the door code aimed 3 past the table centre along the door's
			// +-x normal, (21.15, 12.0) - behind a wall. Stuck short of it the stall kick ran its 10 s of running jump
			// kicks there (a75 41-43, all 8, f 32010-32790), and only after it the floor path took them through on
			// the +z side in 2 s. Aim straight at the real way through (the passTune spot) and never stall-kick here.
			const bool a6d16 = teOn && !teShutter && teDoor == 16 && (navKey >> 8) == 6;
			// 11/14 (2nd): aiming at the passTune spot itself failed - it is down the steps from the landing (Rob y 5),
			// and an exit goal's height is "our level", so the floor grid found no way (wn 5, 30 s+ at 19-21, 10-11).
			// Now: the floor path only to the landing spot in front of it (19.35, 11.2; same level), then straight
			// (no path search) along the line that worked (19.35, 11.2) -> (18.2, 15.0); within 1.5 of the passTune
			// spot the door counts as passed and the bots head on to (9.0, 23.8) as before.
			bool a6d16Direct = false;
			if (a6d16)
			{
				const float lx = 19.35f, lz = 11.2f;
				const float dl = (px - lx) * (px - lx) + (pz - lz) * (pz - lz);
				if (dl < 16.0f && (pz > 12.5f || (pz > 11.0f && fabsf(px - 18.9f) < 1.2f))) { tex = 18.2f; tez = 15.0f; a6d16Direct = true; }   // in the doorway / past it: down the steps
				else if (dl < 1.0f) { tex = 18.2f; tez = 15.0f; a6d16Direct = true; }           // on the landing spot
				else { tex = lx; tez = lz; a6d16Direct = dl < 6.25f; }                           // walk up to it (straight in the last 2.5)
			}
			// 12/06 (owner, log 12:57: after the last marathon point the bots went back down and ran between floor-path points
			// below the landing, never reaching Door#42 at (16.2, 0) up on it): area 30, Route3 DIRECT, gate first (g_a30GatePri) -
			// below: to marathon point 3 (25.70, -0.07; the foot of the way up), on the way up: to point 4 (20.08, -0.24), on the
			// landing (height over 6, or within 1.5 of point 4): straight through Door#42 to (13.2, 0.0) - no path search.
			bool a30Straight = false;
			if (teOn && !teShutter && teDoor == 42 && (navKey >> 8) == 30 && g_spikeoutAIRoute3 == 1 && g_a30GatePri)
			{
				const float p3x = 25.696f, p3z = -0.071f, p4x = 20.081f, p4z = -0.241f;
				const float d3 = (px - p3x) * (px - p3x) + (pz - p3z) * (pz - p3z), d4 = (px - p4x) * (px - p4x) + (pz - p4z) * (pz - p4z);
				if (py > 6.0f || d4 < 2.25f) { tex = 13.2f; tez = 0.0f; a30Straight = true; }
				else if (py > 3.2f || d3 < 2.25f) { tex = p4x; tez = p4z; }
				else { tex = p3x; tez = p3z; }
			}
			if (teOn)
			{
				float ddx = tex - px, ddz = tez - pz;
				tePush = ddx * ddx + ddz * ddz < (teShutter ? 9.0f : 30.25f);   // doors: within 5.5 of the far-side point = at the doorway
				// Can't get there: going for the gate, within 8 of it, no enemy near, but hardly moving (< 0.3 in 1s) -
				// its own wall, a step or someone in the way. Start the gate kick right where we are, for up to 10s or
				// until the area flags move (gate opened); then walk at it again.
				static UINT32 tsCheckF = 0, tsPushUntil = 0, tsFlg = ~0u; static float tsX = 0, tsZ = 0, tsGx = 1e9f, tsGz = 1e9f;
				bool stallPush = false;
				if (fabsf(tsGx - tex) > 1.0f || fabsf(tsGz - tez) > 1.0f) { tsGx = tex; tsGz = tez; tsPushUntil = 0; tsCheckF = g_ppcTraceFrame; tsX = px; tsZ = pz; }
				if (g_ppcTraceFrame < tsPushUntil)
				{
					if (arflg != tsFlg) tsPushUntil = 0;
					else stallPush = true;
				}
				else if ((!tePush || !teShutter) && ddx * ddx + ddz * ddz < 64.0f && !(found && bestd < 64.0f) &&
				         (teShutter || g_teDoorCx > 1e8f || (g_teDoorCx - px) * (g_teDoorCx - px) + (g_teDoorCz - pz) * (g_teDoorCz - pz) < 9.0f))   // doors: also while going through - but only at the door (within 3): stuck behind another wall, kicking there did nothing for minutes (area 6 Door#16, 11/08)
				{
					if (g_ppcTraceFrame - tsCheckF >= 60)
					{
						float mx = px - tsX, mz = pz - tsZ;
						if (mx * mx + mz * mz < 0.09f) { tsPushUntil = g_ppcTraceFrame + 600; tsFlg = arflg; stallPush = true; }
						tsCheckF = g_ppcTraceFrame; tsX = px; tsZ = pz;
					}
				}
				else { tsCheckF = g_ppcTraceFrame; tsX = px; tsZ = pz; }
				if (a6d16) stallPush = false;
				if (teOther) { tePush = stallPush = false; tsPushUntil = 0; }   // 12/29: not at it yet - it is on another floor
				if (stallPush) tePush = true;
				teStallKick = stallPush;
				if (!(a75On && g_aiLogA75 >= 2)) g_aiLogA75 = stallPush ? 11 : (tePush ? 10 : 9);   // a75= in ai.txt: 9 going to the table exit, 10 at it, 11 stuck short of it: kicking there
			}
			// BotCanOpenGate=0 (11/21, owner): a gate to break (table shutter / door handled as a gate, a shutter from game
			// memory) is not taken - the bot fights as usual, and with no enemy waits 3.5 short of it (gateHold, below).
			// A broken gate is no longer teShutter / found by the memory search, so the way on is taken as before.
			bool gateHold = false; float ghX = 0.0f, ghZ = 0.0f;
			if (!g_spikeoutBotCanOpenGate)
			{
				if (teOn && teShutter) { gateHold = true; ghX = tex; ghZ = tez; teOn = false; }
				if (mgOn && (mgKind == 1 || mgKind == 3)) { if (!gateHold) { gateHold = true; ghX = gtx; ghZ = gtz; } mgOn = false; }
				wpkIdx = -1;   // recorded jump-kick spots = where gates are kicked
				teStallKick = false;   // a door stuck shut is not kicked open either (walking into it still opens it)
			}
			bool goTarget = false;                                   // 12/29: on the way to our target to fight it (the dash attack may come)
			bool enemyWalk = false;                                  // walking up to an enemy (within 4): no random/stuck high jump
			g_aiLogPy = py;
			// 11/25 (owner, 2nd): the back grab. Our target is not after us (its Rob +0x32E4 is not ours) and we are not within 90
			// degrees either side of its front (its +0x2A against its angle to us, +0x3260 + 2 x our object) -> go round to within
			// 15 degrees of its back (a point on a circle round it, at most 0.6 rad a step toward its back, radius 1.3-2.5), and
			// once there walk straight into it (no Shift, no dash) - the grab. a75 = 129 going round, 128 walking in.
			// Its back in the world: the angle table is in yang units (65536 = 360 deg) with the same zero for every entry, so the
			// world angle of its facing = the world angle to us + (its +0x2A - its angle to us), turned the way the yang units
			// turn in the world (s_yangSign, learned once from two other Robs in our own table: +1 = the same way as atan2(z, x)).
			// Not learned yet: no going round, straight in as soon as we are behind it within 15 degrees.
			static int s_yangSign = 0;
			bool bhGrab = false, bhIn = false; float bhX = px, bhZ = pz;
			const unsigned myObj = ram[(rob + 0x72) ^ 3];
			if (!s_yangSign && myObj < 20)
			{
				int oa = -1, ob = -1; float ax = 0, az = 0, bx = 0, bz = 0;
				for (unsigned r2 = 0; r2 < 20 && ob < 0; r2++)
				{
					const UINT32 rr = 0x1A0000 + r2 * 0x4000;
					if (rr == rob || !(*(const UINT32 *) &ram[rr] & 1)) continue;
					const unsigned o2 = ram[(rr + 0x72) ^ 3];
					if (o2 >= 20) continue;
					const float vx = *(const float *) &ram[rr + 0x380] - px, vz = *(const float *) &ram[rr + 0x388] - pz;
					if (vx * vx + vz * vz < 0.25f) continue;
					if (oa < 0) { oa = (int) o2; ax = vx; az = vz; } else { ob = (int) o2; bx = vx; bz = vz; }
				}
				if (ob >= 0)
				{
					float dth = atan2f(bz, bx) - atan2f(az, ax);
					while (dth > 3.14159265f) dth -= 6.2831853f; while (dth < -3.14159265f) dth += 6.2831853f;
					const float dy = (float) (INT16) (UINT16) (*(const UINT16 *) &ram[(rob + 0x3260 + 2 * ob) ^ 2] - *(const UINT16 *) &ram[(rob + 0x3260 + 2 * oa) ^ 2]) * (6.2831853f / 65536.0f);
					if (fabsf(dth) > 0.3f && fabsf(dth) < 2.8f && fabsf(fabsf(dy) - fabsf(dth)) < 0.2f)
					{
						s_yangSign = (dy > 0.0f) == (dth > 0.0f) ? 1 : -1;
						printf("[BACK] node %u: yang turns %s atan2(z, x) in the world\n", node, s_yangSign > 0 ? "with" : "against");
					}
				}
			}
			if (found && tSlot >= (int) estart && tSlot < 20 && myObj < 20)
			{
				const UINT32 tr = 0x1A0000 + (unsigned) tSlot * 0x4000;
				const bool onMe = (*(const UINT32 *) &ram[tr + 0x32E4] & 0x7FFFFF) == (rob & 0x7FFFFF);
				const UINT16 itYang = *(const UINT16 *) &ram[(tr + 0x2A) ^ 2], itToMe = *(const UINT16 *) &ram[(tr + 0x3260 + 2 * myObj) ^ 2];
				const INT16 itErr = (INT16) (UINT16) (itYang - itToMe);   // 0 = it faces us, +-0x8000 = its back to us
				if (!kTestBB && !onMe && abs((int) itErr) > 0x4000 && bestd < 16.0f) // not after us, and we are outside its front +-90 degrees; 11/25 (owner): within 4 only (log: rounded from 22 away)
				{
					bhGrab = true;
					bhIn = abs((int) itErr) >= 0x8000 - 0x0AAB;             // within 15 degrees of its back
					if (!bhIn && s_yangSign)
					{
						const float vx = px - ex, vz = pz - ez, d = sqrtf(vx * vx + vz * vz);
						const float aMe = atan2f(vz, vx);                     // world angle from it to us
						const float aBack = aMe + (float) s_yangSign * ((float) itErr * (6.2831853f / 65536.0f) + 3.14159265f);   // its facing + 180
						float df = aBack - aMe;
						while (df > 3.14159265f) df -= 6.2831853f; while (df < -3.14159265f) df += 6.2831853f;
						const float step = df > 0.6f ? 0.6f : df < -0.6f ? -0.6f : df;
						const float R = d < 1.3f ? 1.3f : d > 2.5f ? 2.5f : d;
						bhX = ex + R * cosf(aMe + step); bhZ = ez + R * sinf(aMe + step);
					}
					if (!bhIn && !s_yangSign) bhGrab = false;
				}
			}
			// 11/25 (owner, test): evade mode (no attacks). An enemy after us (its Rob +0x32E4 = ours; live, height within 2)
			// within 2 -> move away from every enemy after us within 4 (the sum of the directions away from them, nearer ones
			// counting more), Shift held, no dash, until none of them is within 4. Enemies not after us are ignored. a75 = 127.
			static bool evOn = false;
			// 12/03 (owner, "the decision is slow: dash in ourselves, no dash attack = a combo; hit after them only when surrounded"):
			// surOn = 2 or more live enemies after us within 3 (off: fewer than 2 within 3.5), same level, not down / lying.
			static bool surOn = false;
			bool evMove = false, evAtkWalk = false, bossBackWalk = false, lowHpWalk = false; int lowBossSl = -1, lowFollowSl = -1;
			// 12/02 (owner, 11th): an ally with an enemy within 3 of it is busy - not one to go behind at low HP.
			auto allyBusy = [&](UINT32 pr) {
				const float ax = *(const float *) &ram[pr + 0x380], az = *(const float *) &ram[pr + 0x388];
				for (unsigned e = estart; e < 20; e++)
				{
					const UINT32 er = 0x1A0000 + e * 0x4000;
					if (!SpkEnemyLive(ram, er)) continue;
					const float qx = *(const float *) &ram[er + 0x380] - ax, qz = *(const float *) &ram[er + 0x388] - az;
					if (qx * qx + qz * qz < 9.0f) return true;
				}
				return false; };
			// 12/02 (owner, 11th): the safe spot - a floor cell on our level within 12 of us (floor 1 to every side) furthest from
			// every live enemy (the nearest one counts); of the best 8, the first with a floor path from us. Kept 30 frames.
			auto safeSpot = [&](float &sx, float &sz) -> bool {
				static UINT32 sF = ~0u; static bool sOk = false; static float sX = 0.0f, sZ = 0.0f;
				// 12/02 (owner, 24th): a spot found is kept until we are there (within 1) or a live enemy is within 3 of it
				// (was re-picked every 30 frames - it flipped between two spots and we stood still). None found: again in 30.
				// 12/02 (owner, 35th): on the way to it but not 1 from where we were 120 frames ago - give it up (it and the
				// cells within 2 of it are left out of the next pick).
				static float stX = 0.0f, stZ = 0.0f, bX = 1e9f, bZ = 1e9f; static UINT32 stF = 0;
				if (sF != ~0u && sOk)
				{
					if ((px - stX) * (px - stX) + (pz - stZ) * (pz - stZ) > 1.0f) { stX = px; stZ = pz; stF = g_ppcTraceFrame; }
					else if (g_ppcTraceFrame - stF >= 120u && (sX - px) * (sX - px) + (sZ - pz) * (sZ - pz) > 1.0f)
					{ bX = sX; bZ = sZ; sOk = false; sF = g_ppcTraceFrame - 30u; stX = px; stZ = pz; stF = g_ppcTraceFrame; }
				}
				if (sF != ~0u && sOk && (sX - px) * (sX - px) + (sZ - pz) * (sZ - pz) > 1.0f)
				{
					bool hot = false;
					for (unsigned e = estart; e < 20 && !hot; e++)
					{
						const UINT32 er = 0x1A0000 + e * 0x4000;
						if (!SpkEnemyLive(ram, er)) continue;
						const float qx = sX - *(const float *) &ram[er + 0x380], qz = sZ - *(const float *) &ram[er + 0x388];
						if (qx * qx + qz * qz < 9.0f) hot = true;
					}
					if (!hot) { sx = sX; sz = sZ; return true; }
				}
				else if (sF != ~0u && !sOk && g_ppcTraceFrame - sF < 30u) { sx = sX; sz = sZ; return false; }
				sF = g_ppcTraceFrame; sOk = false;
				if (!FloorNavBuild(ram)) return false;
				const float myFeet = py - FN_BODY;
				// 12/02 (owner, 27th): HP 100 or less and an ally over HP 100 - the cells within 8 of the ally with the most HP
				// (was within 12 of us).
				float ccx = px, ccz = pz, cr2 = 144.0f;
				if ((short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= kLowHp)
				{
					int bh = kLowHp;
					for (unsigned p2 = 0; p2 < estart && p2 < 8; p2++)
					{
						const UINT32 pr = 0x1A0000 + p2 * 0x4000;
						if (pr == rob || !(*(const UINT32 *) &ram[pr] & 1)) continue;
						const int h = (short) *(const UINT16 *) &ram[(pr + 0x3F02) ^ 2];
						if (h > bh) { bh = h; ccx = *(const float *) &ram[pr + 0x380]; ccz = *(const float *) &ram[pr + 0x388]; cr2 = 64.0f; }
					}
				}
				struct Cand { float sc, x, z, y; }; std::vector<Cand> cs;
				for (size_t n = 0; n < g_fn.y.size(); n++)
				{
					const float y = g_fn.y[n];
					if (fabsf(y - myFeet) > FN_STEP) continue;
					const int c = g_fn.ncell[n]; const float x = FnCx(c), z = FnCz(c);
					if ((x - ccx) * (x - ccx) + (z - ccz) * (z - ccz) > cr2) continue;
					float sc = 1e30f;
					for (unsigned e = estart; e < 20; e++)
					{
						const UINT32 er = 0x1A0000 + e * 0x4000;
						if (!SpkEnemyLive(ram, er)) continue;
						const float qx = x - *(const float *) &ram[er + 0x380], qz = z - *(const float *) &ram[er + 0x388];
						float d = qx * qx + qz * qz;
						if (ram[(er + 0x73) ^ 3] >= 4 && d < 25.0f) { sc = -1.0f; break; }   // 12/02 (owner, 35th): not within 5 of a boss
						if (ram[(er + 0x73) ^ 3] >= 4) d *= 0.25f;   // 12/02 (owner, 25th): a boss counts as twice as near
						if (d < sc) sc = d;
					}
					bool ok = true;
					static const float sdx[4] = { 1, -1, 0, 0 }, sdz[4] = { 0, 0, 1, -1 };
					for (int k = 0; k < 4 && ok; k++)
					{
						const int q = FnNodeAt(x + sdx[k], z + sdz[k], y + 0.4f - FN_STEP, false);
						if (q < 0 || fabsf(g_fn.y[q] - y) > 0.3f) ok = false;
					}
					if (ok && sc >= 0.0f && (x - bX) * (x - bX) + (z - bZ) * (z - bZ) >= 4.0f) cs.push_back({ sc, x, z, y });   // 12/02 (owner, 35th)
				}
				std::sort(cs.begin(), cs.end(), [](const Cand &u, const Cand &v) { return u.sc > v.sc; });
				for (size_t i = 0; i < cs.size() && i < 8 && !sOk; i++)
				{
					float tx2, tz2; bool jp;
					(void) tx2; (void) tz2; (void) jp;
					const int rr = SpkFnReach(ram, px, py, pz, cs[i].x, cs[i].y, cs[i].z);
					if (rr < 0) break;
					if (rr == 1) { sOk = true; sX = cs[i].x; sZ = cs[i].z; }
				}
				sx = sX; sz = sZ; return sOk; };
			// 12/02 (owner, 25th): on the way to a safe spot - a live enemy within 3 of us: dash (not only further than 6)
			auto enemyIn3 = [&]() -> bool {
				for (unsigned e = estart; e < 20; e++)
				{
					const UINT32 er = 0x1A0000 + e * 0x4000;
					if (!SpkEnemyLive(ram, er)) continue;
					const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
					if (qx * qx + qz * qz < 9.0f) return true;
				}
				return false; };
			// 12/02 (owner, 26th): evading (127 / 153) and a live enemy after us within 1 (grab range): away from it (them),
			// a dash 5 out (Shift let go), any HP.
			auto evCloseDash = [&]() -> bool {
				float ax = 0.0f, az = 0.0f; bool any = false;
				for (unsigned e = estart; e < 20; e++)
				{
					const UINT32 er = 0x1A0000 + e * 0x4000;
					if (!SpkEnemyLive(ram, er) || (*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) != (rob & 0x7FFFFF)) continue;
					const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz, q = qx * qx + qz * qz;
					if (q >= 1.0f) continue;
					any = true;
					if (q > 1e-6f) { ax -= qx / q; az -= qz / q; }
				}
				if (!any) return false;
				float l = sqrtf(ax * ax + az * az);

				if (l < 1e-4f) return false;
				tx = px + ax / l * 5.0f; tz = pz + az / l * 5.0f; dashMode = 1;
				evMove = false; evAtkWalk = false;
				return true; };
			bool lowSafe = false;                                     // 11/25: the evade is what we do this frame (the chain below)
			bool piyoGo = false;                                     // 11/25: walking into a dizzy boss (the grab) this frame
			float evX = 0.0f, evZ = 0.0f;
			SpkAtkTrackTick(ram, estart);
			bool evAtk = false; float evAX = 0.0f, evAZ = 0.0f;           // 12/01 (owner): evading and an enemy after us within 3 is attacking (ATK)
			{
				int nSur = 0; const float surR2 = surOn ? 12.25f : 9.0f;
				int n4 = 0, nOther = 0; float nd = 1e30f, nx = 0.0f, nz = 0.0f;   // 11/25 (owner): n4 = enemies after us within 5 (same level)
				for (unsigned e = estart; e < 20; e++)
				{
					const UINT32 er = 0x1A0000 + e * 0x4000;
					if (!SpkEnemyLive(ram, er)) continue;
					if ((*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) != (rob & 0x7FFFFF)) continue;   // not after us: ignored
					if (bhGrab && (int) e == tSlot) continue;                                              // the target we are behind: grabbed, not run from
					if (fabsf(*(const float *) &ram[er + 0x384] - py) > 2.0f) continue;                       // another level
					const float ox = *(const float *) &ram[er + 0x380] - px, oz = *(const float *) &ram[er + 0x388] - pz, d2 = ox * ox + oz * oz;
					if (d2 >= 25.0f) continue;   // 11/25 (owner): within 5 (was 4)
					n4++;
					if (d2 < surR2 && !(*(const UINT32 *) &ram[er + 0x44] & 0x00028000u)) nSur++;
					if ((int) e != tSlot && d2 < 4.0f) nOther++;   // 12/02 (owner): within 2 (was 3)        // 11/25: one after us other than our target; 12/01 (owner): within 3 (was 2)
					if (d2 > 1e-6f && d2 < 4.0f && !(*(const UINT32 *) &ram[er + 0x44] & 0x00020800u)) { evX -= ox / d2; evZ -= oz / d2; }   // 12/02 (owner): within 2 (was 3), not from a dizzy (PIYO 0x800) or DOWN (0x20000) one   // away from it, 1/d weight (unit vector / d); 12/01 (owner): those within 3 (was 2)
					if (d2 < nd) { nd = d2; nx = ox; nz = oz; }
					if (d2 < 9.0f && !g_flBack[e] && ((*(const UINT32 *) &ram[er + 0x44] & 0x00800000u) || (!kTestBB && SpkEnemyAtkSoon(ram, er)) || SpkFryCombo(ram, e))) { evAtk = true;   /* 12/03: or about to */ if (d2 > 1e-6f) { evAX -= ox / d2; evAZ -= oz / d2; } else { evAX -= 1.0f; } }   // 12/01: attacking (ATK) within 3: away from it
				}
				surOn = nSur >= 2;
				// 11/25 (owner, 2nd): also by our target (within 2) with another one after us within 2: evade, no b-b
				{ const bool tgtNear = found && bestd < 4.0f && !heightChase;   // 12/02 (owner): our target within 2 (was 3)   // 12/01 (owner): our target within 3 (was 2) - another one after us within 3 makes us evade
				  const bool tgtIn3 = found && bestd < 4.0f && !heightChase;   // 12/02 (owner): stays while the target is within 2 (was 3)   // 11/25 (owner): out once the target is further than 3
				  evOn = evOn ? tgtIn3 : (tgtNear && nOther >= 1); (void) n4; }   // in: target within 2 + another after us within 2
				//   // 11/25 (owner): two or more after us within 5 - in; none / only one left - out
				if (kNewEv) evOn = false;                        // SpkFleeOnly instead
				if (grabbing || grabbed || g_selfInv) evOn = false;   // 12/02 (owner, a): no evading while invincible after getting up
				// 11/25 (owner): the evade forces a combo (12/02: any of them, was B+C - B = combo 2; g_aiForceC2) when (a) it has run 180 frames without ending (the
				// evade is ended then), or (b) it has ended 3 times within 180 frames. Ending (b) counts only the evade's own ends.
				{
					static bool evPrev = false; static UINT32 evStartF = 0, evEnds[3] = { 0, 0, 0 }; static int evEndN = 0;
					if (evOn && !evPrev) evStartF = g_ppcTraceFrame;
					if (evOn && g_ppcTraceFrame - evStartF >= 180u) { evOn = false; g_aiForceC2 = true; evPrev = false; evEndN = 0; g_aiAfterEv = false; }   // (a)
					else
					{
						if (evPrev && !evOn && !grabbing && !grabbed)
						{
							g_aiAfterEv = true;
							evEnds[evEndN % 3] = g_ppcTraceFrame; evEndN++;
							if (evEndN >= 3 && g_ppcTraceFrame - evEnds[evEndN % 3] <= 180u) { g_aiForceC2 = true; g_aiAfterEv = false; evEndN = 0; }   // (b): the 3rd end within 180 frames of the 1st
						}
						if (evOn) g_aiAfterEv = false;
						evPrev = evOn;
					}
				}
				float l = sqrtf(evX * evX + evZ * evZ);
				if (l < 1e-4f) { evX = -nx; evZ = -nz; l = sqrtf(evX * evX + evZ * evZ); }   // they cancel out: away from the nearest
				if (l > 1e-4f) { evX /= l; evZ /= l; } else { evX = 1.0f; evZ = 0.0f; }
			}
			if (g_a38Mv)                                             // 11/29 (owner): area 38 (RYUJI)
			{
				mode = 2; if (prevMode != 2) fstate = 0;
				tx = g_a38X; tz = g_a38Z; followMode = 1;
				dashMode = g_a38Mv == 1;
				g_aiLogA75 = 191;
			}
			else if (g_marOn)                                        // 11/26 (owner): area 40 marathon - to the next waypoint
			{
				mode = 2; if (prevMode != 2) fstate = 0;
				tx = g_marX; tz = g_marZ; followMode = 1;
				dashMode = (g_marX - px) * (g_marX - px) + (g_marZ - pz) * (g_marZ - pz) > 16.0f;
				g_aiLogA75 = 190;
				if (g_stkPh == 1) g_aiLogA75 = 197;                  // 12/03 (owner): stuck avoidance
				else if (g_stkPh == 2) { mode = 0; dashMode = 0; g_aiLogA75 = 198; }   // waiting there
			}
			else if (evOn && evAtk)                                  // 12/01 (owner): evading and an enemy after us within 3 attacks (ATK): first of
			{                                                        // all, a dash away from the attackers (Shift let go, 5 out)
				mode = 2; if (prevMode != 2) fstate = 0;
				const float al = sqrtf(evAX * evAX + evAZ * evAZ);
				const float ux = al > 1e-4f ? evAX / al : evX, uz = al > 1e-4f ? evAZ / al : evZ;
				tx = px + ux * 3.0f; tz = pz + uz * 3.0f; followMode = 1; dashMode = 0;   // 12/02 (owner, from the logs): Shift held, walking 3 out (was a dash 5 out)
				evMove = true; evAtkWalk = true;
				g_aiLogA75 = 153;
				// 12/02 (owner, 23rd): HP 150 or less and 2+ live enemies after us within 3 (same level within 2.65) - a dash 5 out
				// instead (Shift let go).
				if ((short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= kLowHp150)
				{
					const float my = *(const float *) &ram[rob + 0x384];
					int nOn = 0;
					for (unsigned e = estart; e < 20; e++)
					{
						const UINT32 er = 0x1A0000 + e * 0x4000;
						if (!SpkEnemyLive(ram, er) || (*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) != (rob & 0x7FFFFF)) continue;
						const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
						if (qx * qx + qz * qz < 9.0f && fabsf(*(const float *) &ram[er + 0x384] - my) <= 2.65f) nOn++;
					}
					if (nOn >= 2)
					{
						tx = px + ux * 5.0f; tz = pz + uz * 5.0f; dashMode = 1;
						evMove = false; evAtkWalk = false;
						g_aiLogA75 = 179;
					}
				}
			}
			else if (a75On && (!found || g_aiLogA75 >= 2))           // in Area 75 start room: exit room first; otherwise if no enemies, head to Area 75 gate
			{
				mode = 2; if (prevMode != 2) fstate = 0;
				tx = a75x; tz = a75z; followMode = 1;
				if (a75Push) { fstate = 0; stucks = 0; gatePush = 1; if (g_aiLogA75 == 6 && g_spikeoutBotCanOpenGate) { jkWant = true; jkGx = a75x; jkGz = a75z; } }   // jump-kick only the exit shutter
			}
			// An exit is lit (going to / opening the gate): no enemy is focused on the way (11/08) - before, any enemy
			// within 8 pulled the bots off the gate. If the gate won't open because the script wants a wave cleared,
			// the gate stall above (10s) switches teOn off for 15s and they fight.
			else if (teOn)                                           // the script's exit: through it / break it
			{
				mode = 2; if (prevMode != 2) fstate = 0;
				tx = tex; tz = tez; followMode = 1;
				// Shutters are broken: kick from 3 units. Doors are just gone through (most open as a player walks
				// in) - kick one only when stuck at it (it needs hitting, or something is in the way).
				bool kick = tePush && (teShutter || teStallKick);
				dashMode = !kick;                                 // dash there / through
				if (kick) { fstate = 0; stucks = 0; gatePush = 1; jkWant = true; jkGx = tex; jkGz = tez; }
			}
			// 11/25 (owner, 6th: "no b-b, it evades"): the target within 1 comes before the evade - right behind it (back 15
			// degrees): walk into it (the grab); else stand by it, face it, b-b. The evade runs only for what is further than 1.
			// 11/25 (owner): our target is a boss that is dizzy (mot_kind piyo 0x00000800): go to it and walk straight into it
			// (the grab) - no Shift, no attack; a dash only while it is more than 4 away. a75 = 145.
			// 12/02 (owner): at a dizzy boss, a coin once per approach: 50% the grab above (a75 145); 50% to it the same way, then
			// (within 2) face it within 15 degrees (its own facing ignored), Shift + C held 180 frames, let go (a75 158 / 159 / 160).
			// The face / hold / let-go part runs to its end even when the boss is no longer dizzy (stops on a grab / hold / death).
			else if ((short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > kLowHp &&   // 12/02 (owner): not at HP 150 or less
			         ((g_pgMode == 2 && g_pgPh >= 1 && !grabbing && !grabbed) ||
			         (found && tSlot >= (int) estart && tSlot < 20 && !heightChase && !grabbing && !grabbed &&
			         ram[(0x1A0000 + (unsigned) tSlot * 0x4000 + 0x73) ^ 3] >= 4 &&
			         (*(const UINT32 *) &ram[0x1A0000 + (unsigned) tSlot * 0x4000 + 0x44] & 0x00000800u))))
			{
				mode = 2; if (prevMode != 2) fstate = 0;
				if (g_pgPh == 0 && (g_pgMode == 0 || g_pgSlot != tSlot))
				{
					static UINT32 pgRng = 0x6B43A9B5u;
					pgRng = pgRng * 1103515245u + 12345u + node + g_ppcTraceFrame;
					g_pgMode = (!kTestBB && ((pgRng >> 16) & 1u)) ? 2 : 1; g_pgSlot = tSlot;
					SpikeoutGateNote(g_ppcTraceFrame, "[PIYO] node %u: dizzy boss E%d - %s\n", node, tSlot, g_pgMode == 1 ? "grab" : "C charge");
				}
				const UINT32 pbr = 0x1A0000 + (unsigned) (g_pgSlot >= 0 ? g_pgSlot : 0) * 0x4000;
				const float pbx = *(const float *) &ram[pbr + 0x380], pbz = *(const float *) &ram[pbr + 0x388];
				const float pdx = pbx - px, pdz = pbz - pz, pd2 = pdx * pdx + pdz * pdz;
				if (g_pgMode == 2 && g_pgPh == 0 && pd2 < 4.0f) { g_pgPh = 1; g_pgF = g_ppcTraceFrame; }
				if (g_pgMode == 2 && g_pgPh == 1)
				{
					const unsigned bo = ram[(pbr + 0x72) ^ 3];
					bool facing = false;
					if (bo < 20)
					{
						const INT16 fe = (INT16) (UINT16) (*(const UINT16 *) &ram[(rob + 0x2A) ^ 2] - *(const UINT16 *) &ram[(rob + 0x3260 + 2 * bo) ^ 2]);
						facing = abs((int) fe) <= 0x0AAB;                // 15 degrees
					}
					if (facing || g_ppcTraceFrame - g_pgF >= 45u) { g_pgPh = 2; g_pgF = g_ppcTraceFrame; }
				}
				if (g_pgMode == 2 && g_pgPh == 1)                        // turn to it: the lever towards a point 5 out in its direction
				{
					const float pl = sqrtf(pd2);
					tx = pl > 1e-3f ? px + pdx / pl * 5.0f : pbx; tz = pl > 1e-3f ? pz + pdz / pl * 5.0f : pbz;
					followMode = 1; dashMode = 0; enemyWalk = true; g_aiLogA75 = 158;
				}
				else if (g_pgMode == 2 && g_pgPh >= 2) { tx = px; tz = pz; followMode = 1; dashMode = 0; g_aiLogA75 = g_pgPh == 2 ? 159 : 160; }
				else { tx = ex; tz = ez; followMode = 1; dashMode = bestd > 16.0f; enemyWalk = !dashMode; g_aiLogA75 = 145; }
				piyoGo = true; piyoGoAny = true;
			}
			else if (g_lowGather && !grabbing && !grabbed && !g_selfInv)   // 12/02 (owner, a): not while invincible after getting up         // 12/02 (owner, 13th): everyone low, only grouped enemies -
			{                                                        // all to one safe spot and wait (a75 = 169)
				mode = 2; if (prevMode != 2) fstate = 0;
				tx = g_lowGX; tz = g_lowGZ;
				const float gd = (tx - px) * (tx - px) + (tz - pz) * (tz - pz);
				if (gd < 1.0f) { tx = px; tz = pz; }
				followMode = 1; dashMode = gd > 36.0f || (gd >= 1.0f && enemyIn3()); bossBackWalk = true;
				lowEsc = true; g_aiLogA75 = 169;
			}
			else if ([&]() {                                         // 12/02 (owner): our HP 150 or less and a live boss (class 4+,
				lowBossSl = -1;                                      // not down / getting up / dizzy) within 3 of us: away from the
				if (g_lowTeam >= 0 || g_selfInv) return false;       // 12/02 (owner, 9th): teamed up on one fry (owner, a: nor while invincible after getting up)
				if (grabbing || grabbed || (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > kLowHp) return false;   // nearest one, Shift
				float bd3 = 9.0f;                                    // held, to 3 from it (a75 = 163)
				for (unsigned e = estart; e < 20; e++)
				{
					const UINT32 br = 0x1A0000 + e * 0x4000;
					if (!SpkEnemyLive(ram, br) || (*(const UINT32 *) &ram[br + 0x44] & 0x00038800u)) continue;
					if (!g_veryLow && ram[(br + 0x73) ^ 3] < 3) continue;   // 12/02 (owner, 2nd): class 3+ (12th: any at HP 50 or less)
					if (!g_veryLow && (short) *(const UINT16 *) &ram[(br + 0x3F02) ^ 2] <= 100) continue;   // 12/02 (owner, 10th): not from one with HP 100 or less
					const float qx = *(const float *) &ram[br + 0x380] - px, qz = *(const float *) &ram[br + 0x388] - pz, q = qx * qx + qz * qz;
					if (q < bd3) { bd3 = q; lowBossSl = (int) e; }
				}
				return lowBossSl >= 0; }())
			{
				mode = 2; if (prevMode != 2) fstate = 0;
				const UINT32 br = 0x1A0000 + (unsigned) lowBossSl * 0x4000;
				const float bx = *(const float *) &ram[br + 0x380], bz = *(const float *) &ram[br + 0x388];
				const float vx = px - bx, vz = pz - bz, vl = sqrtf(vx * vx + vz * vz);
				const float ux = vl > 1e-3f ? vx / vl : 1.0f, uz = vl > 1e-3f ? vz / vl : 0.0f;
				tx = bx + ux * 3.0f; tz = bz + uz * 3.0f; followMode = 1; dashMode = 0;
				// 12/02 (owner, 3rd): behind the nearest ally with HP over 150 (a live player, not us) instead - the point 1.5
				// past it, seen from that enemy. Further than 6 from it: dash there (no Shift, a75 = 164); else Shift walk (163).
				// No such ally: 3 from the enemy, as before.
				int al = -1; float ald = 1e30f; bool anyHealthy = false;
				for (unsigned p2 = 0; p2 < estart && p2 < 8; p2++)
				{
					const UINT32 pr = 0x1A0000 + p2 * 0x4000;
					if (pr == rob || !(*(const UINT32 *) &ram[pr] & 1) || (short) *(const UINT16 *) &ram[(pr + 0x3F02) ^ 2] <= kLowHp) continue;
					anyHealthy = true;
					if (allyBusy(pr)) continue;          // 12/02 (owner, 11th)
					const float qx = *(const float *) &ram[pr + 0x380] - px, qz = *(const float *) &ram[pr + 0x388] - pz, q = qx * qx + qz * qz;
					if (q < ald) { ald = q; al = (int) p2; }
				}
				if (g_veryLow && anyHealthy) al = -1;    // 12/02 (owner, 17th): HP 50 or less - the safe spot, not behind an ally
				bool farDash = false;
				if (al >= 0)
				{
					const UINT32 pr = 0x1A0000 + (unsigned) al * 0x4000;
					const float axp = *(const float *) &ram[pr + 0x380], azp = *(const float *) &ram[pr + 0x388];
					const float wx = axp - bx, wz = azp - bz, wl = sqrtf(wx * wx + wz * wz);
					tx = axp + (wl > 1e-3f ? wx / wl : ux) * 1.5f; tz = azp + (wl > 1e-3f ? wz / wl : uz) * 1.5f;
					farDash = (tx - px) * (tx - px) + (tz - pz) * (tz - pz) > 36.0f;
				}
				else if (anyHealthy)                     // 12/02 (owner, 11th): every healthy ally busy - the safe spot
				{
					float sx, sz;
					if (safeSpot(sx, sz)) { tx = sx; tz = sz; lowSafe = true; farDash = (tx - px) * (tx - px) + (tz - pz) * (tz - pz) > 36.0f || ((tx - px) * (tx - px) + (tz - pz) * (tz - pz) >= 1.0f && enemyIn3()); }
				}
				// 12/02 (owner, 29th): still only "3 from the enemy" (no ally to get behind, no safe spot) and an ally over HP 100:
				// to the ally with the most HP instead - the point 1.5 past it, seen from that enemy (a75 = 182). Further than 6,
				// or an enemy within 3: dash.
				bool toAlly = false;
				if (al < 0 && !lowSafe)
				{
					int bh = kLowHp, hb = -1;
					for (unsigned p2 = 0; p2 < estart && p2 < 8; p2++)
					{
						const UINT32 pr = 0x1A0000 + p2 * 0x4000;
						if (pr == rob || !(*(const UINT32 *) &ram[pr] & 1)) continue;
						const int h = (short) *(const UINT16 *) &ram[(pr + 0x3F02) ^ 2];
						if (h > bh) { bh = h; hb = (int) p2; }
					}
					if (hb >= 0)
					{
						const UINT32 pr = 0x1A0000 + (unsigned) hb * 0x4000;
						const float axp = *(const float *) &ram[pr + 0x380], azp = *(const float *) &ram[pr + 0x388];
						const float wx = axp - bx, wz = azp - bz, wl = sqrtf(wx * wx + wz * wz);
						tx = axp + (wl > 1e-3f ? wx / wl : ux) * 1.5f; tz = azp + (wl > 1e-3f ? wz / wl : uz) * 1.5f;
						const float gd = (tx - px) * (tx - px) + (tz - pz) * (tz - pz);
						farDash = gd > 36.0f || (gd >= 1.0f && enemyIn3()) ||
						          (gd >= 1.0f && (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= 50);   // 12/02 (owner, 36th): HP 50 or less - always a dash
						toAlly = true;
					}
				}
				if (toAlly && !g_vlDash)
				{
					if (farDash) dashMode = 1; else { evMove = true; lowHpWalk = true; g_aiToAlly = true; }
					bossBackWalk = true; g_aiLogA75 = 182;
				}
				else if (g_vlDash) { dashMode = 1; bossBackWalk = true; g_aiLogA75 = 175; }   // 12/02 (owner, 15th)
				else if (farDash) { dashMode = 1; bossBackWalk = true; g_aiLogA75 = lowSafe ? 168 : 164; }
				else
				{
					evMove = true; bossBackWalk = true; lowHpWalk = true;
					g_aiLogA75 = lowSafe ? 168 : 163;
				}
				lowEsc = true;
			}
			else if ([&]() {                                         // 12/02 (owner): HP 150 or less - no going for an enemy: behind
				lowFollowSl = -1;                                    // the nearest ally with HP over 150 (1.5 past it, seen from our
				if (g_lowTeam >= 0 || g_selfInv) return false;       // 12/02 (owner, 9th): teamed up on one fry (owner, a: nor while invincible after getting up)
				if (grabbing || grabbed || (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > kLowHp) return false;   // target / nearest
				if (found && bestd < 6.25f && !heightChase && !g_veryLow) return false;   // enemy); an enemy within 2.5 is fought as usual (not at HP 50 or less)
				float ald = 1e30f; bool anyHealthy = false;
				for (unsigned p2 = 0; p2 < estart && p2 < 8; p2++)
				{
					const UINT32 pr = 0x1A0000 + p2 * 0x4000;
					if (pr == rob || !(*(const UINT32 *) &ram[pr] & 1) || (short) *(const UINT16 *) &ram[(pr + 0x3F02) ^ 2] <= kLowHp) continue;
					anyHealthy = true;
					if (allyBusy(pr)) continue;          // 12/02 (owner, 11th)
					const float qx = *(const float *) &ram[pr + 0x380] - px, qz = *(const float *) &ram[pr + 0x388] - pz, q = qx * qx + qz * qz;
					if (q < ald) { ald = q; lowFollowSl = (int) p2; }
				}
				if (g_veryLow && anyHealthy) lowFollowSl = -1;   // 12/02 (owner, 17th): HP 50 or less - the safe spot
				if (lowFollowSl < 0 && anyHealthy) { float sx, sz; if (safeSpot(sx, sz)) { lowSafe = true; return true; } }
				return lowFollowSl >= 0; }())
			{
				mode = 2; if (prevMode != 2) fstate = 0;
				if (lowSafe)                             // 12/02 (owner, 11th): every healthy ally busy - to the safe spot and wait
				{
					float sx = px, sz = pz; safeSpot(sx, sz);
					tx = sx; tz = sz;
					const float gd = (tx - px) * (tx - px) + (tz - pz) * (tz - pz);
					if (gd < 1.0f) { tx = px; tz = pz; }
					followMode = 1; dashMode = gd > 36.0f || (gd >= 1.0f && enemyIn3()); bossBackWalk = true;
					lowEsc = true; g_aiLogA75 = 168;
				}
				else {
				const UINT32 pr = 0x1A0000 + (unsigned) lowFollowSl * 0x4000;
				const float axp = *(const float *) &ram[pr + 0x380], azp = *(const float *) &ram[pr + 0x388];
				float rx = found ? ex : px, rz = found ? ez : pz;         // seen from our target (none: from where we are)
				const float wx = axp - rx, wz = azp - rz, wl = sqrtf(wx * wx + wz * wz);
				tx = axp + (wl > 1e-3f ? wx / wl : 0.0f) * 1.5f; tz = azp + (wl > 1e-3f ? wz / wl : 0.0f) * 1.5f;
				const float gd = (tx - px) * (tx - px) + (tz - pz) * (tz - pz);
				if (gd < 1.0f) { tx = px; tz = pz; }                     // there: stand
				followMode = 1; dashMode = gd > 36.0f; bossBackWalk = true;
				lowEsc = true; g_aiLogA75 = 165;
				}
			}
			else if (!g_a38On && g_lureRole == 1 && g_lureBoss >= 0 && !grabbing && !grabbed && !g_helpLow)   // 12/02 (owner): taking our boss to the lure point -
			{                                                        // walk there (no buttons); the boss further than 4: wait for it
				mode = 2; if (prevMode != 2) fstate = 0;
				const UINT32 br = 0x1A0000 + (unsigned) g_lureBoss * 0x4000;
				const float qx = *(const float *) &ram[br + 0x380] - px, qz = *(const float *) &ram[br + 0x388] - pz;
				if (qx * qx + qz * qz > 16.0f) { tx = px; tz = pz; g_aiLogA75 = 167; }
				else { tx = g_lureX; tz = g_lureZ; g_aiLogA75 = 166; }
				followMode = 1; dashMode = 0; bossBackWalk = true;
			}
			else if ([&]() {                                         // 12/02 (owner, from the logs): a boss target nearer than 1 -
				static bool bkOn = false;                            // back off to 1.5, Shift held (a75 = 162). Not in a hold / held,
				bool ok = !kNewEv &&   /* 12/03 (owner, test): a grab needs the lever at it, no Shift, down to ~0.95 - this took us back out right before it */
				          found && tSlot >= (int) estart && tSlot < 20 && !heightChase && !grabbing && !grabbed && !g_aiBossDownWait && g_ppcTraceFrame >= g_cntPunUntil;   // 12/03: not while hitting after its attack
				if (ok)                                              // not with it down / getting up / dizzy
				{
					const UINT32 br = 0x1A0000 + (unsigned) tSlot * 0x4000;
					ok = ram[(br + 0x73) ^ 3] >= 4 && !(*(const UINT32 *) &ram[br + 0x44] & 0x00038800u);
				}
				if (!ok) bkOn = false;
				else if (bestd < 1.0f) bkOn = true;
				else if (bestd >= 2.25f) bkOn = false;
				return bkOn; }())
			{
				mode = 2; if (prevMode != 2) fstate = 0;
				const float bl = sqrtf(bestd);
				const float ux = bl > 1e-3f ? (px - ex) / bl : 1.0f, uz = bl > 1e-3f ? (pz - ez) / bl : 0.0f;
				tx = ex + ux * 1.5f; tz = ez + uz * 1.5f; followMode = 1; dashMode = 0;
				evMove = true; bossBackWalk = true;
				g_aiLogA75 = 162;
			}
			else if (bhGrab && bhIn && bestd < atkR2 && !heightChase) // 11/25: within 1 and right behind it: straight into it (the grab)
			{
				mode = 2; if (prevMode != 2) fstate = 0;
				tx = ex; tz = ez; followMode = 1; dashMode = 0; g_aiLogA75 = 128;
			}
			else if (found && bestd < 6.25f && !heightChase && !evOn) // 12/02 (owner, 3rd): within 2.5. 12/02 (owner "too far"): back to atkR2 = 2. 12/01 (owner): within 3 (was atkR2 = 2). 11/17: atkR2 (was near2). 1. Enemy is close: engage and attack (same level); 11/25: not when evading
			{
				tx = ex; tz = ez; mode = 1; attack = 1;
			}
			else if (evOn)                                           // 11/25 (owner, test): evade - away from the enemies after us
			{
				mode = 2; if (prevMode != 2) fstate = 0;
				tx = px + evX * 3.0f; tz = pz + evZ * 3.0f; followMode = 1; dashMode = 0;
				evMove = true;
			}
			else if (bhGrab && !heightChase)                         // 11/25 (owner): the back grab - round to its back, then walk into it
			{
				mode = 2; if (prevMode != 2) fstate = 0;
				followMode = 1; dashMode = 0;                            // no dash (and no Shift) all the way
				if (bhIn) { tx = ex; tz = ez; g_aiLogA75 = 128; }       // within 15 degrees of its back: straight into it (the grab)
				else { tx = bhX; tz = bhZ; g_aiLogA75 = 129; }          // round to its back first
			}
			else if (found)                                          // 2. Enemy is far: approach enemy (wall avoidance detours around obstacles)
			{
				mode = 2; if (prevMode != 2) fstate = 0;
				tx = ex; tz = ez; followMode = 1; dashMode = bestd > 16.0f; enemyWalk = !dashMode; goTarget = !heightChase;   // more than 4 away: dash at it
			}
			else if (!found && g_aiOtherLevelOnly && [&]() { for (const SpikeoutWaitSpot &w : s_waitSpots) if (w.area == (navKey >> 8)) return true; return false; }())
			{                                                        // 11/11: enemies only above/below: wait at the area's spot
				float wx = px, wz = pz;
				for (const SpikeoutWaitSpot &w : s_waitSpots) if (w.area == (navKey >> 8)) { wx = w.x; wz = w.z; }
				if ((wx - px) * (wx - px) + (wz - pz) * (wz - pz) > 1.0f) { mode = 2; if (prevMode != 2) fstate = 0; tx = wx; tz = wz; followMode = 1; }
				else { mode = 0; if (prevMode != 0) fstate = 0; }
				g_aiLogA75 = 60;
			}
			else if (gateHold && !found)                             // BotCanOpenGate=0: wait 3.5 short of the gate for a player to break it
			{
				float ax = px - ghX, az = pz - ghZ, al = sqrtf(ax * ax + az * az);
				if (al < 0.01f) { ax = 1.0f; az = 0.0f; al = 1.0f; }
				float wx = ghX + ax / al * 3.5f, wz = ghZ + az / al * 3.5f;
				if (al > 4.5f) { mode = 2; if (prevMode != 2) fstate = 0; tx = wx; tz = wz; followMode = 1; dashMode = al > 8.0f; }
				else { mode = 0; if (prevMode != 0) fstate = 0; }
				g_aiLogA75 = 70;
			}
			else if (mgOn)                                           // 3. No enemies: head to target door / shutter gate in game memory
			{
				mode = 2; if (prevMode != 2) fstate = 0;
				float dgx = gtx - px, dgz = gtz - pz, dg = dgx * dgx + dgz * dgz;
				if (mgOther) { tx = moX; tz = moZ; followMode = 1; }  // 12/29: on another floor - up / down to it first
				else if (dg < 9.0f)                                       // within 3 units of gate/door: push through (doors), Beat only to break shutters
				{
					fstate = 0; stucks = 0; gatePush = 1;
					tx = gwx; tz = gwz; followMode = 1;
					if (mgKind == 1 || mgKind == 3) { jkWant = true; jkGx = gtx; jkGz = gtz; }
				}
				else
				{
					tx = gtx; tz = gtz; followMode = 1;
				}
			}
			else if (!found && wpkIdx >= 0)                          // a recorded jump-kick spot in this area: go there and kick
			{
				mode = 2; if (prevMode != 2) fstate = 0;
				float wx = g_wpk[wpkIdx].x, wz = g_wpk[wpkIdx].z;
				tx = wx; tz = wz; followMode = 1; dashMode = 1; g_aiLogA75 = 50;
				if ((wx - px) * (wx - px) + (wz - pz) * (wz - pz) < 36.0f) { fstate = 0; stucks = 0; gatePush = 1; jkWant = true; jkGx = wx; jkGz = wz; }
			}
			else if (g_passNextOn && (g_passNextX - px) * (g_passNextX - px) + (g_passNextZ - pz) * (g_passNextZ - pz) > 4.0f)   // past a hard-coded spot: on to the next exit
			{
				mode = 2; if (prevMode != 2) fstate = 0;
				tx = g_passNextX; tz = g_passNextZ; followMode = 1;
			}
			else { mode = 0; if (prevMode != 0) fstate = 0; }
			// 11/13 (b): standing idle (mode 0) for 3s while an enemy is alive anywhere - e.g. the only ones left are on
			// another level (excluded above), and with every cabinet a bot nobody moved on: go for the nearest live
			// enemy anyway, the floor grid finding the way up / down (its feet height is the goal). a75=105.
			{
				static UINT32 idleSince = 0; static bool idleWas = false;
				if (mode != 0 || g_stkPh == 2) idleWas = false;   // 12/03: not while waiting out a stuck enemy
				else
				{
					if (!idleWas) { idleWas = true; idleSince = g_ppcTraceFrame; }
					if (g_ppcTraceFrame - idleSince >= 180)
					{
						float bd = 1e30f; int be = -1;
						for (unsigned e2 = estart; e2 < 20; e2++)
						{
							UINT32 er = 0x1A0000 + e2 * 0x4000;
							if (!SpkEnemyLive(ram, er)) continue;
							if (SpkA75Skip(ram, estart, (int) e2)) continue;   // 11/15: area 75 start room (12/03: PYTHON first)
							float ox = *(const float *) &ram[er + 0x380] - px, oz = *(const float *) &ram[er + 0x388] - pz;
							if (ox * ox + oz * oz < bd) { bd = ox * ox + oz * oz; be = (int) e2; }
						}
						if (be >= 0)
						{
							UINT32 er = 0x1A0000 + (unsigned) be * 0x4000;
							ex = *(const float *) &ram[er + 0x380]; ez = *(const float *) &ram[er + 0x388];
							found = 1; tSlot = be; bestd = bd;
							mode = 2; fstate = 0; tx = ex; tz = ez; followMode = 1; dashMode = bd > 16.0f;
							g_aiLogA75 = 105;
						}
					}
				}
			}
			int ehp = tSlot >= 0 ? (short) *(const UINT16 *) &ram[(0x1A0000 + (unsigned) tSlot * 0x4000 + 0x3F02) ^ 2] : 0;
			g_aiLogEhp = tSlot >= 0 ? ehp : -1;
			// 11/15 (user): area 27 (0x1B) - the enemies spawn on a ledge above the corridor behind a wall (no jumping up) and drop
			// down from it; bots standing there kept them up. Keep out of 5 around the spawn point (the middle of where the stuck
			// enemies paced on the ledge: x -41.1..-39.3, z -33.0..-31.4). Inside it: straight out to 5.7 (a75 = 111). A walk
			// target inside it: moved to the edge (5.3) on our side (a75 = 112) - so a bot chasing an enemy still up there waits
			// at the edge for it to drop.
			const unsigned koArea = ram[0x10402D ^ 3];
			if ((koArea == 6 || koArea == 27 || koArea == 40 || koArea == 41 || koArea == 47 || koArea == 87) && !teOn && !(*(const UINT32 *) &ram[rob + 0x48] & 0x00300000u))
			{
				// 11/15 (user): every spawn point of the area - the generator points the area's init script sets (group 2 command
				// 0x29 -> table 0xB74C4, 16 bytes each: x, y, z floats, direction; the generator 0x5AC7C picks one, 0x5AE98..). All at
				// y -12; #5-#8 in a row at z -34.25 (#7/#8 either side of where the bots stuck), #0-#4 at z -52..-54.
				// Inside one or more: away from all of them (sum of the outward directions, 3 ahead; a75 = 111). A walk target
				// inside one: moved to that circle's edge (5.3) on our side, up to 3 passes for neighbouring circles (a75 = 112).
				// 11/15 (user): + area 47, the last waypoint (8p\waypoints.txt 10:34: -38.973, -76.923).
				// 11/15 (user): a 4th value = the radius of that circle (left out = 5).
				static const float s_koPts[][4] = {
					{ 27, -24.25f, -53.75f }, { 27, -46.25f, -52.25f }, { 27, -29.75f, -52.25f }, { 27, -19.75f, -52.25f }, { 27, -29.75f, -53.75f },
					{ 27, -18.75f, -34.25f }, { 27, -27.75f, -34.25f }, { 27, -38.25f, -34.25f }, { 27, -43.75f, -34.25f },
					{ 27, -40.739f, -36.874f, 3.0f },   // 12/05 (owner): the last waypoint (waypoints.txt 12/05 11:05), radius 3
					{ 47, -38.973f, -76.923f },
					{ 41, -38.973f, -76.923f },   // 11/15: area 41 = the same room as 47 (same scripts)
					// 11/15 (user): area 40 = the same room as 27 (other scripts; its generator table 0xBCB98 holds all 9 of 27's
					// points): all 16 of its points.
					{ 40, -24.25f, -53.75f }, { 40, -40.25f, -14.75f }, { 40, -48.25f, -14.75f }, { 40, -48.25f, -32.25f },
					{ 40, -29.75f, -32.25f }, { 40, -18.75f, -34.25f }, { 40, -27.75f, -34.25f }, { 40, -38.25f, -34.25f },
					{ 40, -43.75f, -34.25f }, { 40, -46.25f, -52.25f }, { 40, -29.75f, -52.25f }, { 40, -19.75f, -52.25f },
					{ 40, -29.75f, -53.75f }, { 40, -28.25f, -14.75f }, { 40, -22.75f, -14.75f }, { 40, -19.25f, -32.75f },
					// 11/15 (user): Diesel area 6, generator points #10 / #11 (init 0xAA6AC, y 1.0), radius 3.
					{ 6, 30.4f, 17.8f, 2.0f }, { 6, 30.4f, 29.8f, 2.0f },   // 11/15: radius 3 -> 2
					// 11/21 (user): area 87 (PHOENIX's map, AREA 4) - generators #8 / #9 (table 0xD6084) use spawn points #6 / #7
					// (table 0xD63A0, y 0.0). Their 2nd enemy (3-4 players only) cannot come out there (also on the real machine);
					// the bots walked into the wall at it and stuck. Radius 2, as area 6.
					{ 87, -45.0f, 50.0f, 2.0f }, { 87, -56.0f, 38.0f, 2.0f },
				};
				float s_a27Spawn[32][2], s_koR[32]; unsigned NSP = 0;
				for (unsigned c = 0; c < sizeof(s_koPts) / sizeof(s_koPts[0]) && NSP < 32; c++)
					if ((unsigned) s_koPts[c][0] == koArea) { s_a27Spawn[NSP][0] = s_koPts[c][1]; s_a27Spawn[NSP][1] = s_koPts[c][2]; s_koR[NSP] = s_koPts[c][3] > 0.0f ? s_koPts[c][3] : 2.0f; NSP++; }   // 11/15 (user): every circle radius 2 (was 5)
				float ox = 0.0f, oz = 0.0f; bool in = false;
				for (unsigned c = 0; c < NSP; c++)
				{
					const float SR = s_koR[c];
					float bx = px - s_a27Spawn[c][0], bz = pz - s_a27Spawn[c][1], bl = sqrtf(bx * bx + bz * bz);
					if (bl >= SR) continue;
					in = true;
					if (bl < 0.1f) { bx = 0.0f; bz = -1.0f; bl = 1.0f; }
					ox += bx / bl * (SR - bl + 0.5f); oz += bz / bl * (SR - bl + 0.5f);   // deeper in: stronger push
				}
				if (in)
				{
					float ol = sqrtf(ox * ox + oz * oz);
					if (ol < 0.01f) { ox = 0.0f; oz = -1.0f; ol = 1.0f; }
					mode = 2; if (prevMode != 2) fstate = 0;
					tx = px + ox / ol * 3.0f; tz = pz + oz / ol * 3.0f; followMode = 1; dashMode = 0;
					attack = 0; enemyWalk = false; g_aiLogA75 = 111;
				}
				else if (mode == 2)
					for (int pass = 0; pass < 3; pass++)
					{
						bool moved = false;
						for (unsigned c = 0; c < NSP; c++)
						{
							const float SCX = s_a27Spawn[c][0], SCZ = s_a27Spawn[c][1], SR = s_koR[c];
							float gx = tx - SCX, gz = tz - SCZ;
							if (gx * gx + gz * gz >= SR * SR) continue;
							float bx = px - SCX, bz = pz - SCZ, bl = sqrtf(bx * bx + bz * bz);
							if (bl < 0.1f) { bx = 0.0f; bz = -1.0f; bl = 1.0f; }
							tx = SCX + bx / bl * (SR + 0.3f); tz = SCZ + bz / bl * (SR + 0.3f);
							enemyWalk = false; g_aiLogA75 = 112; moved = true;
						}
						if (!moved) break;
					}
			}
			// 11/13: OFF (AI_ITEM_SEEK) - a bot headed for an item another cabinet took, and then stood there doing nothing.
			// 11/14 (user): back ON with new rules - HP items when own HP is below max (avoided when it is full), SP items
			// when no enemy is being fought, time / invincible items always; anything else on the floor (chairs etc. -
			// no pickup bits) is left alone. Standing within 1.2 of the item for 30 frames without getting it (taken by
			// someone else, or out of reach): leave it for 10 s.
			const bool AI_ITEM_SEEK = true;
			// 11/12 item seek: own HP under half -> walk over the nearest HP item on the floor (within 12, same level)
			// before anything else here (the area-53 climb and the area-44 route below still win). Area objects
			// 0x1F4000 + i*0xBC (count *(0x10411C)+0x10); pickable (0x3A1B0): flags 0x10000000, not 0x00020000
			// (held by +0x57), 0x8 or 0x00400000, timer +0x52 (signed) <= 0x3C0; picked within 1.0 across and 1.0
			// in Rob y. Type = def(+4)+0x21: 0x01 HP 1/4, 0x10 HP 1/2, 0x20 HP 1/8. Max HP: halfword 0x106280.
			// The same item for 6 s without getting it: leave it for 10 s.
			{
				static int seekIdx = -1; static UINT32 seekSince = 0; static int skipIdx = -1; static UINT32 skipUntil = 0;
				static unsigned seekArea = ~0u;
				unsigned curArea = ram[0x10402D ^ 3];
				if (curArea != seekArea) { seekArea = curArea; seekIdx = -1; skipIdx = -1; }
				int hpMe = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2];
				int hpMax = *(const UINT16 *) &ram[0x106280 ^ 2];
				int best = -1; float bestD = 144.0f, bix = 0.0f, biz = 0.0f;
				UINT32 mgr = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
				// which pickup bits we go for: 0x31 HP (own HP below max), 0x04 SP (no enemy being fought), 0x02 time and
				// 0x08 invincible (always)
				// 11/18 (user): heading for the open gate / lit exit (teOn): only HP / SP items (by the rules below) - the time
				// and invincibility items are left, and so are the things to hold (below).
				UINT8 wantBits = teOn ? 0x00 : 0x0A;
				// 11/17 (user, 2nd): HP items when own HP is under half of the max (was: under the max); SP items when own
				// SP stock (Rob +0x3F25, 5 at most - 0x5444C) is 4 or less. Both go before anything else; picked up (by us
				// or anyone) -> the item is gone and the target pick takes over again. Otherwise they are walked round (below).
				if (hpMe > 0 && hpMax > 0 && hpMe * 2 < hpMax) wantBits |= 0x31;
				if (ram[(rob + 0x3F25) ^ 3] <= 4) wantBits |= 0x04;
				static UINT32 nearSince = 0; static int nearIdx = -1;
				// 12/02 (owner): items / weapons only with no live enemy within 2 of us
				bool foe2 = false;
				for (unsigned e2 = estart; e2 < 20 && !foe2; e2++)
				{
					const UINT32 er2 = 0x1A0000 + e2 * 0x4000;
					if (!SpkEnemyLive(ram, er2)) continue;
					const float qx = *(const float *) &ram[er2 + 0x380] - px, qz = *(const float *) &ram[er2 + 0x388] - pz;
					if (qx * qx + qz * qz < 4.0f) foe2 = true;
				}
				if (AI_ITEM_SEEK && !foe2 && !g_marOn && !g_a38Mv && !(evOn && evAtk) && hpMe > 0 && mgr >= 0x100000 && mgr < 0x7FF000)   // 11/26: not in the marathon
				{
					int cnt = *(const UINT16 *) &ram[(mgr + 0x10) ^ 2];
					if (cnt > 0x106) cnt = 0x106;
					for (int i = 0; i < cnt; i++)
					{
						UINT32 o = 0x1F4000 + (UINT32) i * 0xBC;
						UINT32 fl = *(const UINT32 *) &ram[o];
						if (!(fl & 0x10000000) || (fl & 0x00020000) || !(fl & 0x00400008)) continue;
						if ((short) *(const UINT16 *) &ram[(o + 0x52) ^ 2] > 0x3C0) continue;
						if (i == skipIdx && g_ppcTraceFrame < skipUntil) continue;
						const UINT8 *dp = SpikeoutMapPtr((*(const UINT32 *) &ram[o + 4] + 0x21) & ~3u, 4);
						if (!dp || !(dp[((*(const UINT32 *) &ram[o + 4] + 0x21) & 3) ^ 3] & wantBits)) continue;
						float ix = *(const float *) &ram[o + 0x2C], iy = *(const float *) &ram[o + 0x30], iz = *(const float *) &ram[o + 0x34];
						if (fabsf(iy - py) > 1.5f) continue;
						float d = (ix - px) * (ix - px) + (iz - pz) * (iz - pz);
						if (d < bestD) { bestD = d; best = i; bix = ix; biz = iz; }
					}
				}
				g_aiItemSeek = false;
				if (best < 0) seekIdx = -1;
				else
				{
					if (best != seekIdx) { seekIdx = best; seekSince = g_ppcTraceFrame; }
					else if (g_ppcTraceFrame - seekSince > 360) { skipIdx = best; skipUntil = g_ppcTraceFrame + 600; seekIdx = -1; }
					// 11/14: at it (within 1.2) for 30 frames and still not ours: give it up for 10 s
					if (seekIdx >= 0 && bestD < 1.44f)
					{
						if (nearIdx != seekIdx) { nearIdx = seekIdx; nearSince = g_ppcTraceFrame; }
						else if (g_ppcTraceFrame - nearSince > 30) { skipIdx = seekIdx; skipUntil = g_ppcTraceFrame + 600; seekIdx = -1; nearIdx = -1; }
					}
					else nearIdx = -1;
					if (seekIdx >= 0)
					{
						mode = 2; if (prevMode != 2) fstate = 0;
						tx = bix; tz = biz; followMode = 1; dashMode = bestD > 16.0f;
						attack = 0; gatePush = 0; gateMash = 0; jkWant = false;
						enemyWalk = false; g_aiLogA75 = 90;
						g_aiItemSeek = true;
					}
				}
				// 11/17 (user): weapons / things to hold - the 9 defs a human was seen to take (01 itemlog 22:15; #6 =
				// the katana, area 17). On the floor = flags 0x00400000 with none of 0x00020000 (held) / 0x00040000 /
				// 0x00080000 / 0x00100000, no owner (+0x57 = FF). Picked up by B+C standing on it (the human took them
				// from 0.6-1.3). Go for the nearest within 6 (same level) when not holding one, no HP/SP item is wanted
				// and no target within 2.5; within 0.8: B+C (4 on / 8 off, below via g_aiWeaponPress). 4 s without
				// getting it: leave it for 10 s. a75 = 92.
				g_aiWeaponPress = false;
				if (!kTestBB && /* 12/03: B+C never comes out in the B-B only test - it went round the weapons for ever instead of to the enemies */ AI_ITEM_SEEK && !foe2 && seekIdx < 0 && !teOn && !g_marOn && !g_a38Mv && !(evOn && evAtk) && hpMe > kLowHp && mgr >= 0x100000 && mgr < 0x7FF000)   // 11/18: not on the way to the gate; 11/23: nor while guarding
				{
					static const UINT32 s_holdDefs[] = { 0xFFF6F3EC, 0xFFF6F574, 0xFFF6F880, 0xFFF6F904, 0xFFF6FB24,
					                                     0xFFF701C8, 0xFFF7026C, 0xFFF7068C, 0xFFF6FCB4 };
					static int wSeek = -1, wSkip = -1; static UINT32 wSince = 0, wSkipUntil = 0;
					const unsigned mySlotW = (rob - 0x1A0000) / 0x4000;
					int cntW = *(const UINT16 *) &ram[(mgr + 0x10) ^ 2]; if (cntW > 0x106) cntW = 0x106;
					bool holding = false; int bw = -1; float bwd = 36.0f, wx = 0.0f, wz = 0.0f;
					// 11/17 (user, 2nd): everything an enemy dropped too - an object seen held by an enemy (owner +0x57 =
					// slot 8-19) counts as holdable from then on in this area (besides the 9 defs). And the floor test is
					// only "0x00400000 on, held 0x00020000 off, no owner": the dropped katanas carry 0x00100000 / 0x00080000
					// (42508400, 42488400 - 01 itemlog 22:15) and the old test (none of 0x001E0000) never went for them.
					static UINT8 s_enemyHeld[0x106]; static unsigned s_ehArea = ~0u;
					{ const unsigned ar = ram[0x10402D ^ 3]; if (ar != s_ehArea) { s_ehArea = ar; memset(s_enemyHeld, 0, sizeof(s_enemyHeld)); } }
					for (int i = 0; i < cntW; i++)
					{
						UINT32 o = 0x1F4000 + (UINT32) i * 0xBC, fl = *(const UINT32 *) &ram[o], def = *(const UINT32 *) &ram[o + 4];
						const unsigned own = ram[(o + 0x57) ^ 3];
						if (own >= 8 && own < 20) s_enemyHeld[i] = 1;
						bool hold = s_enemyHeld[i] != 0;
						for (UINT32 hd : s_holdDefs) if (!hold && def == hd) { hold = true; break; }
						if (!hold) continue;
						if (own == mySlotW && (fl & 0x00020000u)) { holding = true; break; }
						if (own != 0xFF || !(fl & 0x00400000u) || (fl & 0x00020000u)) continue;
						if (i == wSkip && g_ppcTraceFrame < wSkipUntil) continue;
						float ix = *(const float *) &ram[o + 0x2C], iy = *(const float *) &ram[o + 0x30], iz = *(const float *) &ram[o + 0x34];
						if (fabsf(iy - (py - 1.15f)) > 1.5f) continue;
						float d = (ix - px) * (ix - px) + (iz - pz) * (iz - pz);
						if (d < bwd) { bwd = d; bw = i; wx = ix; wz = iz; }
					}
					if (holding || bw < 0 || (found && bestd < 6.25f)) wSeek = -1;
					else
					{
						if (bw != wSeek) { wSeek = bw; wSince = g_ppcTraceFrame; }
						else if (g_ppcTraceFrame - wSince > 240) { wSkip = bw; wSkipUntil = g_ppcTraceFrame + 600; wSeek = -1; }
						if (wSeek >= 0)
						{
							mode = 2; if (prevMode != 2) fstate = 0;
							tx = wx; tz = wz; followMode = 1; dashMode = bwd > 16.0f;
							attack = 0; gatePush = 0; gateMash = 0; jkWant = false;
							enemyWalk = false; g_aiLogA75 = 92;
							if (SpikeoutPickReach(0, wSeek, bwd, wx, wz)) g_aiWeaponPress = true;   // 11/17: was within 0.8
						}
					}
				}
			}
			// Final area (Michael's rooftop, area 53): the enemies never come down, and the floor grid can't find the
			// way back up. Fallen off (Rob y < 5.0; the roof is at ~7.9): follow the recorded route up (waypoints
			// 11/08) and ignore everything else until back on the roof (y > 7.4) or at the last point.
			bool wpClimb = false;
			{
				static const float wp53[][3] = {   // x, Rob y, z
					// 11/25 (owner): the area 53 lines of ../waypoints.txt (was -63.179 1.180 -15.377 / -82.385 6.347 -14.525 /
					// -83.036 6.326 0.382 / -72.050 6.330 -0.097).
					{ -59.244f, 1.160f, -11.685f },
					{ -62.569f, 1.160f, -16.037f },
					{ -80.198f, 6.238f, -13.098f },
					{ -82.583f, 6.219f,   0.116f },
					{ -65.256f, 7.862f,   0.074f },
				};
				const int nWp = (int) (sizeof(wp53) / sizeof(wp53[0]));
				static int wpIdx = -1;
				static float jdx = 0.0f, jdz = 0.0f;
				if (ram[0x10402D ^ 3] != 53 || (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= 0) { wpIdx = -1; g_wpJumpUntil = 0; }
				else if (g_ppcTraceFrame < g_wpJumpUntil)
				{
					// The big jump from the last point: keep dashing the way we came in (#2 -> #3) with Jump held.
					mode = 2; tx = px + jdx * 3.0f; tz = pz + jdz * 3.0f; followMode = 1; dashMode = 1;
					attack = 0; gatePush = 0; gateMash = 0;
					wpClimb = true; enemyWalk = false; g_aiLogA75 = 30;
				}
				else
				{
					if (wpIdx < 0 && py < 5.0f)
					{
						wpIdx = 0;                                    // on the ground: from the foot of the route
					}
					if (wpIdx >= 0 && py > 7.4f) wpIdx = -1;          // back on the roof
					// Fell off the route again (more than 1.5 below the point we last reached): start over from #0.
					if (wpIdx > 0 && py < wp53[wpIdx - 1][1] - 1.5f) wpIdx = 0;
					if (wpIdx >= 0)
					{
						// Reached = within 1.2 across AND at its height (within 1.5): from the ground, standing under a
						// point on the upper level (the last one is right above where it falls) is not reaching it (11/08).
						float dx = wp53[wpIdx][0] - px, dz = wp53[wpIdx][2] - pz;
						if (wpIdx == nWp - 1)
						{
							// The last point is reached dashing, at whatever height: big jump from there (dash + Jump,
							// 20 frames) up onto the roof. Still below afterwards: the route starts over from #0.
							// 11/10: jump anywhere inside the box of 6 points recorded around the last point (x -72.88..-71.05,
							// z -2.15..2.02) instead of within 1.2 of it.
							if (px >= -72.88f && px <= -71.05f && pz >= -2.15f && pz <= 2.02f)
							{
								float ix = wp53[wpIdx][0] - wp53[wpIdx - 1][0], iz = wp53[wpIdx][2] - wp53[wpIdx - 1][2], il = sqrtf(ix * ix + iz * iz);
								jdx = il > 0.01f ? ix / il : 0.0f; jdz = il > 0.01f ? iz / il : 0.0f;
								g_wpJumpUntil = g_ppcTraceFrame + 20; wpIdx = -1;
								mode = 2; tx = px + jdx * 3.0f; tz = pz + jdz * 3.0f; followMode = 1; dashMode = 1;
								attack = 0; gatePush = 0; gateMash = 0;
								wpClimb = true; enemyWalk = false; g_aiLogA75 = 30;
							}
						}
						else if (dx * dx + dz * dz < 1.44f && fabsf(py - wp53[wpIdx][1]) < 1.5f) wpIdx++;
					}
					if (wpIdx >= 0)
					{
						mode = 2; if (prevMode != 2) fstate = 0;
						tx = wp53[wpIdx][0]; tz = wp53[wpIdx][2]; followMode = 1; dashMode = 1;
						attack = 0; gatePush = 0; gateMash = 0;
						wpClimb = true; enemyWalk = false; g_aiLogA75 = 20 + wpIdx;
					}
				}
			}
			// Mall area 44 hidden route to the heavy door D#5 (see g_r44). Only while the exit pick is D#5.
			{
				static int rIdx = -1; static UINT32 rBeatF = 0; static unsigned rArea = ~0u;
				unsigned curA = navKey >> 8;
				if (curA != rArea) { rArea = curA; rIdx = -1; }
				if (curA != 44 || !teOn || teDoor != 5 || g_r44.empty() || wpClimb) rIdx = -1;
				else
				{
					const float dcx = -19.99f, dcz = 3.09f;   // Door#11/#12 doorway centre
					int nR = (int) g_r44.size(), beatAt = -1; float bb = 9.0f;
					for (int k = 0; k < nR; k++)
					{
						float d = (g_r44[k].x - dcx) * (g_r44[k].x - dcx) + (g_r44[k].z - dcz) * (g_r44[k].z - dcz);
						if (d < bb) { bb = d; beatAt = k; }
					}
					if (rIdx < 0)
					{
						// start from the nearest point (a bot that is already past part of the route does not go back)
						float bd = 1e30f; rIdx = 0;
						for (int k = 0; k < nR; k++)
						{
							float d = (g_r44[k].x - px) * (g_r44[k].x - px) + (g_r44[k].z - pz) * (g_r44[k].z - pz);
							if (d < bd) { bd = d; rIdx = k; }
						}
						rBeatF = 0;
					}
					if (rIdx < nR)
					{
						float dx = g_r44[rIdx].x - px, dz = g_r44[rIdx].z - pz;
						bool at = dx * dx + dz * dz < 1.44f;
						mode = 2; if (prevMode != 2) fstate = 0;
						tx = g_r44[rIdx].x; tz = g_r44[rIdx].z; followMode = 1; dashMode = 1;
						attack = 0; gatePush = 0; gateMash = 0;
						wpClimb = true; enemyWalk = false; g_aiLogA75 = 60 + rIdx;
						if (rIdx == beatAt && (at || rBeatF))   // once beating, stay on it (pushing at the doors moves us off the point)
						{
							// at the doors: face them and Beat (4 on / 20 off) until one of them is held open, or 4s
							if (!rBeatF) rBeatF = g_ppcTraceFrame ? g_ppcTraceFrame : 1;
							bool open = false;
							UINT32 dw = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
							if (dw >= 0x10000 && dw < 0x700000)
								for (unsigned di = 11; di <= 12; di++)
									if (*(const UINT32 *) &ram[dw + 0x7EC + di * 0x18] & 0x00000400) open = true;
							unsigned be = g_ppcTraceFrame - rBeatF;
							tx = dcx; tz = dcz; dashMode = 0; gatePush = 1; fstate = 0; stucks = 0;
							r44Beat = (be % 24) < 4;
							g_aiLogA75 = 59;
							if ((open && be >= 30) || be > 240) { rIdx++; rBeatF = 0; r44Beat = false; }
						}
						else if (at) rIdx++;
					}
					// past the last point: the normal exit code takes over (jump kick at D#5)
				}
			}
			bool doorPass = false;
			{
				// Door pass, kept simple (11/08): go straight through the doorway (centre + 2 along its normal, dashing);
				// stuck (under 0.3 further through in 1s) -> kick / punch for 72f (one Charge+Jump / Beat round), then
				// push on again. Through = 1.2 past the centre; the door being done is still the game's flags.
				// 6s without getting through -> give it up for 3s (the path search takes us round to it again).
				static bool dpOn = false; static float dCx = 0, dCz = 0, dNx = 0, dNz = 0; static UINT32 dStart = 0, dBlockUntil = 0;
				if ((g_dpReqF == g_ppcTraceFrame || g_dpReqF + 1 == g_ppcTraceFrame) && g_ppcTraceFrame >= dBlockUntil)
				{
					float ddx = g_dpReqCx - dCx, ddz = g_dpReqCz - dCz;
					if (!dpOn || ddx * ddx + ddz * ddz > 1.0f) { dpOn = true; dStart = g_ppcTraceFrame; }
					dCx = g_dpReqCx; dCz = g_dpReqCz; dNx = g_dpReqNx; dNz = g_dpReqNz;
				}
				if (dpOn)
				{
					float side = (px - dCx) * dNx + (pz - dCz) * dNz;              // < 0: still on our side
					if (side > 1.2f || mode != 2 || wpClimb) dpOn = false;          // through / other business
					else if (g_ppcTraceFrame - dStart > 600) { dpOn = false; dBlockUntil = g_ppcTraceFrame + 180; }
					if (dpOn)
					{
						tx = dCx + dNx * 2.0f; tz = dCz + dNz * 2.0f; dashMode = 1;
						jkWant = true; jkGx = dCx; jkGz = dCz; jkNx = dNx; jkNz = dNz;   // every door: running big jump kick through it
						followMode = 1; gatePush = 1; attack = 0; fstate = 0;   // no escape turns in front of the door
						doorPass = true; g_aiLogWn = 9;
					}
				}
			}
			// Running big jump kick (11/08, every gate and door): back off to 3.2 in front of it (walk), dash at it, Jump
			// once the dash is going and we are within 2.2 (or after 1.5s), Beat in the air (jump frames 8-11), land,
			// again while still wanted. Direction: the door's normal, else bot -> gate latched at the start of each try.
			// ai.txt / steer.txt a75 = 41 back off, 42 run, 43 in the air.
			{
				static int jkSt = 0; static UINT32 jkF = 0; static float gX = 0, gZ = 0, nX = 0, nZ = 0;
				static int jkSpot = -1; static UINT32 jkSpotFlg = 0;
				static float jkY0 = 0.0f; static UINT32 jkLandF = 0; static bool jkLanded = false;   // 12/06 (owner): B-B right after the landing
				if (jkWant)
				{
					// (a) a recorded spot within 6 of the gate / door being kicked: kick at the spot instead
					int sp = -1; float bd = 36.0f;
					for (size_t k = 0; k < g_wpk.size(); k++)
					{
						if (g_wpk[k].area != (navKey >> 8) || g_wpkDone[k] || SpkWpkKeepOut(g_wpk[k])) continue;
						float d = (g_wpk[k].x - jkGx) * (g_wpk[k].x - jkGx) + (g_wpk[k].z - jkGz) * (g_wpk[k].z - jkGz);
						if (d < bd) { bd = d; sp = (int) k; }
					}
					if (sp >= 0)
					{
						jkGx = g_wpk[sp].x; jkGz = g_wpk[sp].z;
						if (sp != jkSpot) { jkSpot = sp; jkSpotFlg = arflg; }
						else if (arflg != jkSpotFlg) { g_wpkDone[sp] = true; jkSpot = -1; }   // something happened: this spot is done
					}
					else jkSpot = -1;
				}
				else jkSpot = -1;
				if (!jkWant || mode != 2 || wpClimb) jkSt = 0;
				else
				{
					if (jkSt == 0 || (jkGx - gX) * (jkGx - gX) + (jkGz - gZ) * (jkGz - gZ) > 1.0f)
					{
						gX = jkGx; gZ = jkGz; nX = jkNx; nZ = jkNz;
						if (nX * nX + nZ * nZ < 0.25f) { nX = gX - px; nZ = gZ - pz; }
						float nl = sqrtf(nX * nX + nZ * nZ); if (nl < 0.01f) { nX = 1.0f; nZ = 0.0f; nl = 1.0f; }
						nX /= nl; nZ /= nl;
						float along = (gX - px) * nX + (gZ - pz) * nZ;
						jkSt = along < 2.5f ? 1 : 2; jkF = g_ppcTraceFrame;
					}
					unsigned je = g_ppcTraceFrame - jkF;
					if (jkSt == 1)
					{
						float bx = gX - nX * 3.2f, bz = gZ - nZ * 3.2f;
						tx = bx; tz = bz; dashMode = 0;
						if ((bx - px) * (bx - px) + (bz - pz) * (bz - pz) < 0.36f || je > 90) { jkSt = 2; jkF = g_ppcTraceFrame; }
					}
					else if (jkSt == 2)
					{
						tx = gX + nX * 2.0f; tz = gZ + nZ * 2.0f; dashMode = 1;
						float along = (gX - px) * nX + (gZ - pz) * nZ;
						if ((je >= 12 && along < 2.2f) || je > 90)
						{
							jkSt = 3; jkF = g_ppcTraceFrame; jkY0 = py; jkLanded = false;
							// the kick: remember the gate and the camera, for "passed = the camera changed"
							UINT32 kc = *(const UINT32 *) &ram[0x104150] & 0x7FFFFF;
							g_cpKx = gX; g_cpKz = gZ; g_cpKicked = true; g_cpBx = px; g_cpBz = pz;
							g_cpCam = ((unsigned) ram[(kc + 0xC0) ^ 3] << 8) | ram[(kc + 0xC1) ^ 3];
						}
					}
					else
					{
						tx = gX + nX * 2.0f; tz = gZ + nZ * 2.0f; dashMode = 1;
						jkJump = je < 20; jkBeat = je >= 8 && je < 12;
						// 12/06 (owner: "big jump kick, then B-B right away"): landed = back at the take-off height (from frame 16;
						// at the latest frame 45), then B-B (Beat 4 frames, 4 off, Beat 4 frames - as combo 8), then a new try
						if (!jkLanded && je >= 16 && (fabsf(py - jkY0) < 0.15f || je >= 45)) { jkLanded = true; jkLandF = g_ppcTraceFrame; }
						if (jkLanded)
						{
							const unsigned le = g_ppcTraceFrame - jkLandF;
							if (le < 4 || (le >= 8 && le < 12)) jkBeat = true;
							if (le >= 16) jkSt = 0;
						}
					}
					followMode = 1; gatePush = 1; gateMash = 0; attack = 0; fstate = 0; stucks = 0;
					g_aiLogA75 = 40 + jkSt;
				}
			}
			bool navPoint = false;   // 11/13 (a): (tx,tz) is a point on the way (floor / wall path), not the goal itself
			float navGoalX = 0.0f, navGoalZ = 0.0f;   // 11/13: the goal behind that point (for the dash heading)
			// If a closed non-gate door (e.g. a start-room door) is right in front of us while walking, steer to its
			// center and push/Beat through it; otherwise, if an active wall segment in RAM (0x106168) blocks the straight
			// line to (tx,tz), steer around the nearer wall endpoint so the bot doesn't get stuck on walls when heading to gates.
			// 11/13 swing door between us and the goal, doorway within 2.5: always the door pass (straight through along its
			// normal) - picked up next frame by the door pass block above, which then holds until 1.2 through.
			if (AI_SWING_DOOR_PASS && followMode && mode == 2 && !gatePush && !wpClimb && !doorPass)
			{
				float sdx, sdz, sdnx, sdnz;
				if (SpikeoutSwingDoorAhead(ram, px, py, pz, tx, tz, 2.5f, &sdx, &sdz, &sdnx, &sdnz))
					SpikeoutDoorPassReq(sdx, sdz, sdnx, sdnz);
			}
			if (followMode && !gatePush && !wpClimb && !doorPass && !(a6d16Direct && tx == tex && tz == tez) && !(a30Straight && tx == tex && tz == tez))
			{
				float bdx = tx, bdz = tz; bool bPush = false;
				if (SpikeoutBlockingDoor(ram, px, py, pz, tx, tz, &bdx, &bdz, &bPush))
				{
					tx = bdx; tz = bdz;
					if (bPush) { fstate = 0; stucks = 0; gatePush = 1; }   // doors open by walking into them: no Beat
				}
				else
				{
					float nwx = tx, nwz = tz, awx = tx, awz = tz;
					// goal height: the enemy's / P1's Rob y when heading for them, else unknown (= our level)
					float ty = NAN;
					if (found && tSlot >= 0 && tSlot < 20 && tx == ex && tz == ez) ty = *(const float *) &ram[0x1A0000 + (unsigned) tSlot * 0x4000 + 0x384] - FN_ENEMY_BODY;
					else if (p1active && tx == p1x && tz == p1z) ty = *(const float *) &ram[p1 + 0x384] - FN_BODY;   // (ty = the goal's feet)
					else if (teOther && tx == goX && tz == goZ) ty = goY;   // 12/29: a gate / exit on another floor
					else if (mgOther && tx == moX && tz == moZ) ty = moY;
					bool fnJump = false;
					int fn = SpikeoutFloorNav(ram, px, py, pz, tx, ty, tz, &nwx, &nwz, &fnJump);
					// Path method held for 0.5s once picked (11/08): the floor grid finding / not finding a way flipped
					// from frame to frame, and each method sent the bot a different way (back and forth).
					float wnvx = tx, wnvz = tz;
					bool okF = (fn == 1);
					// 12/03 (owner, t): searched only when it can be used (no floor path, or we are on it and its 0.5 s is not over);
					// was every frame, also under a good floor path
					static int held = 0; static UINT32 heldUntil = 0;
					bool okW = (!okF || (held == 6 && g_ppcTraceFrame < heldUntil)) && SpikeoutWallNav(ram, px, py, pz, tx, tz, &wnvx, &wnvz);
					bool doorP = !okF && !okW && fn == 2 && [&]() -> bool {
						// No way round on the floor grid and a door within 4: it's that door in the way (closed) -
						// go to its doorway and through it along its normal; walking into most doors opens them,
						// and the stall kick takes care of the rest (11/08).
						float dcx, dcz, dnx, dnz; UINT32 dflg;
						int did = SpikeoutNearestDoor(ram, px, py, pz, tx, tz, 4.0f, &dcx, &dcz, &dnx, &dnz, &dflg);
						g_stDoorId = did; g_stDoorFlg = did ? dflg : 0;
						if (!did) { g_stDoorD = -1.0f; return false; }
						float side = (px - dcx) * dnx + (pz - dcz) * dnz;       // < 0: still on our side of it
						g_stDoorD = side;
						if (side > 0.8f) return false;                          // already through
						float lat = fabsf((px - dcx) * dnz - (pz - dcz) * dnx); // off the doorway centre line
						if (lat > 0.6f && side < -0.5f) { tx = dcx - dnx * 0.8f; tz = dcz - dnz * 0.8f; }   // line up in front of it
						else { tx = dcx + dnx * 2.5f; tz = dcz + dnz * 2.5f; fstate = 0; stucks = 0; gatePush = 1; }   // push through
						SpikeoutDoorPassReq(dcx, dcz, dnx, dnz);
						g_aiLogWn = 7;
						return true; }();
					if (!doorP)
					{
						static UINT32 awCommitUntil = 0; static float awCgx = 1e9f, awCgz = 1e9f;
						// Wall-slide commitment: kept up to 3s for the same goal; dropped when stuck (the side didn't work).
						if (g_ppcTraceFrame >= awCommitUntil || (awCgx - tx) * (awCgx - tx) + (awCgz - tz) * (awCgz - tz) > 4.0f || stucks >= 2)
						{ g_awCommitWp = 0; g_awCommitEnd = -1; }
						bool okA = false;
						if ((!okF && !okW) || (held == 5 && g_ppcTraceFrame < heldUntil))
						{
							okA = SpikeoutAvoidWall(ram, px, py, pz, tx, tz, &awx, &awz);
							if (okA && (g_awCommitWp == 0 || g_awCommitWp != g_awLastWp))
							{ g_awCommitWp = g_awLastWp; g_awCommitEnd = g_awLastEnd; awCommitUntil = g_ppcTraceFrame + 180; awCgx = tx; awCgz = tz; }
						}
						int pick = okF ? 4 : (okW ? 6 : (okA ? 5 : 0));
						if (g_ppcTraceFrame < heldUntil && pick != held)
						{
							if (held == 4 && okF) pick = 4;
							else if (held == 6 && okW) pick = 6;
							else if (held == 5 && okA) pick = 5;
						}
						if (pick != held) { held = pick; heldUntil = g_ppcTraceFrame + 30; }   // 0.5s
						float goalX = tx, goalZ = tz;
						if (pick == 4) { tx = nwx; tz = nwz; g_aiLogWn = 4; if (fnJump) floorJumpReq = true; }   // 3D path on the floor grid
						else if (pick == 6) { tx = wnvx; tz = wnvz; if (fn == 2) g_aiLogWn = 6; }               // the 2D path round the walls
						else if (pick == 5) { tx = awx; tz = awz; if (fn == 2) g_aiLogWn = 5; if (g_awLastPush) { g_aiLogWn = 8; g_awPushFrame = g_ppcTraceFrame; SpikeoutDoorPassReq(g_awPushCx, g_awPushCz, g_awPushNx, g_awPushNz); } }   // slide round the nearest wall (committed end) / 8: into a door wall
						navPoint = (tx != goalX || tz != goalZ) && (goalX - px) * (goalX - px) + (goalZ - pz) * (goalZ - pz) > 1.0f;
						// 11/13: hold the point on the way for 30 frames while the goal stays put (within 2) and the target is the
						// same. The next point flipped between two places (the farthest point in sight coming and going, the path
						// rebuilt round the other side when the enemy moved a cell, the wall end swapping) and every flip re-did the
						// dash - the left / right dashing. A new point at once when: reached (0.75), stuck since, the goal moved
						// 2+, the target changed, or no point on the way now.
						{
							static float nhX = 0.0f, nhZ = 0.0f, nhGx = 1e9f, nhGz = 1e9f; static UINT32 nhUntil = 0, nhF = 0; static int nhTgt = -2;
							if (navPoint)
							{
								navGoalX = goalX; navGoalZ = goalZ;
								float gmx = goalX - nhGx, gmz = goalZ - nhGz, hdx = nhX - px, hdz = nhZ - pz;
								bool keep = g_ppcTraceFrame < nhUntil && gmx * gmx + gmz * gmz < 4.0f && tSlot == nhTgt &&
								            hdx * hdx + hdz * hdz > 0.5625f && lastStuckF < nhF;
								if (keep) { tx = nhX; tz = nhZ; }
								else { nhX = tx; nhZ = tz; nhGx = goalX; nhGz = goalZ; nhTgt = tSlot; nhF = g_ppcTraceFrame; nhUntil = g_ppcTraceFrame + 30; }
							}
							else nhUntil = 0;
						}
					}
				}
			}
			else if (!doorPass) g_aiLogWn = 0;
			if (followMode && !doorPass && !evMove && !bhGrab) dashMode = 1;          // every move is a dash (11/08), except a door pass / evading / walking into a grab (set there)
			// An ally right in front (within 0.8, less than 45 degrees off our way): veer 45 degrees to the side away
			// from it, so we don't run into it (bots running into each other kept grabbing each other).
			if (followMode && !gatePush)
			{
				float mdx = tx - px, mdz = tz - pz, ml = sqrtf(mdx * mdx + mdz * mdz);
				if (ml > 0.05f)
				{
					float ux = mdx / ml, uz = mdz / ml, side = 0.0f;
					for (unsigned q = 0; q < estart && q < 8; q++)
					{
						if (q == node - 1) continue;
						UINT32 qr = 0x1A0000 + q * 0x4000;
						if (!(*(const UINT32 *) &ram[qr] & 1) || (short) *(const UINT16 *) &ram[(qr + 0x3F02) ^ 2] <= 0) continue;
						float ax = *(const float *) &ram[qr + 0x380] - px, az = *(const float *) &ram[qr + 0x388] - pz, ad = sqrtf(ax * ax + az * az);
						if (ad < 0.05f || ad > 0.8f) continue;
						if ((ax * ux + az * uz) / ad < 0.7071f) continue;   // not in front
						side = (ux * az - uz * ax) > 0 ? -1.0f : 1.0f;     // ally left of our way: veer right, and the other way round
						break;
					}
					if (side != 0.0f)
					{
						float c = 0.7071f, sn = 0.7071f * side;
						float rx = mdx * c - mdz * sn, rz = mdx * sn + mdz * c;
						tx = px + rx; tz = pz + rz;
					}
				}
			}
			// 11/14 (user): own HP full - keep off HP items on the floor (picked up within 1.0 across / 1.0 in height):
			// one within 1.6 ahead (less than 60 degrees off our way), same level -> veer 60 degrees away from it.
			if (followMode && !gatePush)
			{
				int hpF = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2], hpFM = *(const UINT16 *) &ram[0x106280 ^ 2];
				UINT32 mg = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
				float mdx = tx - px, mdz = tz - pz, ml = sqrtf(mdx * mdx + mdz * mdz);
				// 11/17 (user): walk round HP items when own HP is half or more (was: full), and SP items when the SP stock is
				// full (5).
				const UINT8 avoidBits = (UINT8) ((hpF > 0 && hpFM > 0 && hpF * 2 >= hpFM ? 0x31 : 0) | (ram[(rob + 0x3F25) ^ 3] >= 5 ? 0x04 : 0));
				if (avoidBits && !g_aiItemSeek && ml > 0.05f && mg >= 0x100000 && mg < 0x7FF000)
				{
					float ux = mdx / ml, uz = mdz / ml, side = 0.0f, myYf = *(const float *) &ram[rob + 0x384];
					int cnt = *(const UINT16 *) &ram[(mg + 0x10) ^ 2]; if (cnt > 0x106) cnt = 0x106;
					for (int i = 0; i < cnt && side == 0.0f; i++)
					{
						UINT32 o = 0x1F4000 + (UINT32) i * 0xBC, fl = *(const UINT32 *) &ram[o];
						if (!(fl & 0x10000000) || (fl & 0x00020000) || !(fl & 0x00400008)) continue;
						const UINT8 *dp = SpikeoutMapPtr((*(const UINT32 *) &ram[o + 4] + 0x21) & ~3u, 4);
						if (!dp || !(dp[((*(const UINT32 *) &ram[o + 4] + 0x21) & 3) ^ 3] & avoidBits)) continue;
						float ax = *(const float *) &ram[o + 0x2C] - px, az = *(const float *) &ram[o + 0x34] - pz, ad = sqrtf(ax * ax + az * az);
						if (ad < 0.05f || ad > 1.6f || fabsf(*(const float *) &ram[o + 0x30] - myYf) > 1.5f) continue;
						if ((ax * ux + az * uz) / ad < 0.5f) continue;     // not ahead
						side = (ux * az - uz * ax) > 0 ? -1.0f : 1.0f;    // item left of our way: veer right, and the other way round
					}
					if (side != 0.0f)
					{
						float c = 0.5f, sn = 0.8660f * side;
						float rx = mdx * c - mdz * sn, rz = mdx * sn + mdz * c;
						tx = px + rx; tz = pz + rz;
					}
				}
			}
			g_aiLogTx = tx; g_aiLogTz = tz;
			float dx = tx - px, dz = tz - pz;
			if (fstate == 3 && followMode) { dx = 5.0f * cosf(escA); dz = 5.0f * sinf(escA); }   // random escape heading
			else if (fstate == 1 && followMode)               // along the wall: turn 45, then 90 degrees
			{
				float c = stucks <= 1 ? 0.7071f : 0.0f, s = (stucks <= 1 ? 0.7071f : 1.0f) * side;
				float rx = dx * c - dz * s, rz = dx * s + dz * c;
				dx = rx; dz = rz;
			}
			// Camera-relative steering: the stick is screen/camera-relative, so project the world
			// direction onto the camera's forward/right axes (derived from interest - position, which
			// rotates with the camera). fa_camera: pos +0x10/+0x18 (x/z), interest +0x404/+0x40C (x/z). Read
			// its base from the pointer at 0x104150: the 8-player patch grows fa_player, moving it by 0x80.
			UINT32 cam = *(const UINT32 *) &ram[0x104150] & 0x7FFFFF;
			float camx = *(const float *) &ram[cam + 0x10], camz = *(const float *) &ram[cam + 0x18];
			float itrx = *(const float *) &ram[cam + 0x404], itrz = *(const float *) &ram[cam + 0x40C];
			float fx = itrx - camx, fz = itrz - camz;        // camera forward (world, horizontal)
			float m = fx * fx + fz * fz;
			{
				float camy = *(const float *) &ram[cam + 0x14], itry = *(const float *) &ram[cam + 0x408];
				g_stCamY = camy; g_stCamM = sqrtf(m); g_stCamPitch = atan2f(itry - camy, g_stCamM) * 57.29578f;
			}
			if (m > 1e-3f) { float inv = 1.0f / sqrtf(m); fx *= inv; fz *= inv; }
			else { fx = 0.0f; fz = 1.0f; }                   // fallback: calibration had forward = +z
			float fwd = dx * fx + dz * fz;                   // component along camera forward
			float rgt = dx * (-fz) + dz * fx;                // along camera right (= UP x90; calib: RIGHT=-x)
			g_stValid = true; g_stFx = fx; g_stFz = fz; g_stDx = dx; g_stDz = dz; g_stTx = tx; g_stTz = tz;
			g_fleeGate = g_spikeoutBotCanOpenGate && !attack && (jkWant || gateMash || r44Beat);   // 12/03 (owner): gates as the ini says
			g_stFstate = fstate; g_stStucks = stucks; g_stMode = mode; g_stGate = gatePush | (gateMash << 1); g_stDash = dashMode;
			const UINT8 CHG = 0x02, SHIFT = 0x04, JUMP = 0x08;
			const float TWO_PI = 6.2831853f;
			float faceErr = 0.0f;   // how far the enemy is off our facing (radians, 0..pi); only meaningful when fcKnown
			bool fcKnown = false;
			// 11/17 (user): from the game's own table, not learned. 02-04 logs: fcOk never came true (fe -1 all game,
			// a75 122 never) - the bot never turned before a combo since 11/10. Every Rob, players too, keeps the
			// direction to each other Rob at +0x3260 + 2 x obj (obj = that Rob's +0x72), in yang units (dump: = the
			// angle from positions + 180 deg); the game compares its own +0x2A with it (0x247C0, +-0x3000). Facing the
			// target: the signed 16-bit difference is 0 (dump: enemies facing their player 0-18 deg).
			if (found && tSlot >= 0 && tSlot < 20)
			{
				const UINT32 tRob = 0x1A0000 + (unsigned) tSlot * 0x4000;
				const unsigned tObj = ram[(tRob + 0x72) ^ 3];
				if (tObj < 20 && tRob != rob)
				{
					const UINT16 tAng = *(const UINT16 *) &ram[(rob + 0x3260 + 2 * tObj) ^ 2];
					const UINT16 myYang = *(const UINT16 *) &ram[(rob + 0x2A) ^ 2];
					faceErr = fabsf((float) (INT16) (UINT16) (myYang - tAng)) * (TWO_PI / 65536.0f);
					fcKnown = true;
				}
			}
			// 11/25 (owner): the attacks (combos, specials, throws, grabs) are gone. In attack range the bot only turns to
			// its target: the lever toward it while it is 30+ degrees off our facing and we can act (testAim); else it stands.
			// Own action (Rob +0x38), high byte: 00 a move playing, 04 jump, 06 down / getting up, 07 lying, 08-0A hit = busy.
			const UINT32 myAct = *(const UINT32 *) &ram[rob + 0x38];
			const unsigned myCat = myAct >> 24;
			const bool myBusy = (myAct != 0 && myCat == 0x00) || myCat == 0x04 || (myCat >= 0x06 && myCat <= 0x0A);
			g_stMyAct = myAct; g_stFaceErr = (fcKnown && found) ? faceErr * 57.29578f : -1.0f;
			const bool testAim = attack && found && !myBusy && fcKnown && faceErr >= AI_FACE30;
			// 11/25 (owner, 12th): the attack of before today (11/17-11/24, the attack-0 test) back in place of the b-b:
			// state 0 - a combo (0 1 2 5 6 8 at random; a boss: half of them 6; holding a thing: 50% 20 b-b-b, 50% 21 B+C throw). From
			//   its first B, 20 frames: the target's HP down / reeling (yarare 0x00004000) / guarding (0x00040000) = it landed -> state 2,
			//   nothing -> state 1.
			// state 1 - Shift + the lever away from the target, until it is 2.6+ away or 60 frames (at least 8); no target: back to 0.
			// state 2 - another one after us within 2.0: combo 2 first; then one of 0 10%, 1 20%, 19 50%, 16 10%, 17 10%; then state 0.
			// A combo runs to its end, but is dropped when an attack (a B press / a C let-go) has not landed in 20 frames (not 16-18),
			// or when the target is 60+ degrees off our facing (not 5-7's first 10 frames). Within 1.5 of the target no Shift (not
			// 16-18). It starts only when we face the target (30 deg), can act, the target is not down / invincible, and not in a hold,
			// the grab-in, a grab special or the evade.
			int &cbPat = g_aiCbPat; static UINT32 cbStart = 0, cbRng = 0x2545F491u;
			static UINT32 cbForcedUntil = 0;   // 11/25: the forced B+C - B (evade) is not dropped for facing
			bool cbMove = false, cbShift = false; UINT8 cbButtons = 0;
			const bool specRun = g_ppcTraceFrame + 120u < g_aiSpecNext;            // a grab special running (its 60 frames)
			bool tgtInvul = false;
			if (found && tSlot >= 0 && tSlot < 20)
			{
				const UINT32 tr2 = 0x1A0000 + (unsigned) tSlot * 0x4000;
				const UINT32 tk = *(const UINT32 *) &ram[tr2 + 0x44];
				// 11/25 (owner): invincible = mot_kind muteki (0x1, EnemyHud MUT) - was the +0x3F22 timer
				// 11/25 (owner): a downed target (down / down_pose) no longer counts - only MUT stops the attacks
				tgtInvul = (tk & 0x00000001u) != 0;
			}
			if (grabbing || grabbed || specRun || g_ppcTraceFrame < g_flmUntil) cbPat = -1;   // 12/03: nor while dodging a flame
			// state 1: out after 2.6 / 60 frames (at least 8), an item walk, or no target
			if (g_aiBotSt == 1 && g_aiItemSeek) { g_aiBotSt = 0; g_aiBotStF = g_ppcTraceFrame; }
			if (g_aiBotSt == 1)
			{
				const unsigned be = g_ppcTraceFrame - g_aiBotStF;
				if (!found || (be >= 8 && bestd >= (kNewEv ? 3.24f : 6.76f)) || be >= 60) { g_aiBotSt = 0; g_aiBotStF = g_ppcTraceFrame; }
			}
			// the target came round us (60+ degrees off) - drop the combo (not 5-7 in their first 10 frames)
			if (cbPat >= 0 && cbPat <= 8 && g_ppcTraceFrame >= cbForcedUntil && fcKnown && found && faceErr > 1.05f && !(cbPat >= 5 && cbPat <= 7 && g_ppcTraceFrame - cbStart < 10u)) cbPat = -1;
			// 11/25 (owner, 13th): the dash stop / the dash attack (from before today) - the first frame in range (attack) while
			// moving at dash speed (0.095+ a frame; a walk is 0.05-0.09, a dash 0.10-0.12): 20% B+C 4 frames (lever kept), else
			// Shift alone 4 frames. No combo starts in those 4 frames.
			static float dsX = 0.0f, dsZ = 0.0f, dsV = 0.0f; static UINT32 dsF = 0, dsStopUntil = 0, dsAtkUntil = 0, dsRng = 0x2545F491u; static bool dsPrevAtk = false; static int ds3Mode = 0; static UINT32 ds3F = 0; static bool ds3Prev = false;
			if (g_ppcTraceFrame != dsF)                       // called several times a frame: once
			{
				const float mx = px - dsX, mz = pz - dsZ;
				dsV = (dsF + 1 == g_ppcTraceFrame) ? sqrtf(mx * mx + mz * mz) : 0.0f;
				dsX = px; dsZ = pz; dsF = g_ppcTraceFrame;
				if (attack && !dsPrevAtk && dsV >= 0.095f)
				{
					if (surOn && !kNewEv) dsStopUntil = g_ppcTraceFrame + 4;   // 12/03 (owner): not surrounded - no stop, on to 1.5 and a combo (B at dash speed is the usual first B)
					cbPat = -1;
				}
				dsPrevAtk = attack != 0;
				// 12/29 (owner): the dash attack's draw at 3.5 (was at the attack range, 2.5): once as we come within it at dash speed,
				// 20% (12/01) lever + B+C 4 frames; else on at it.
				static bool dsPrev35 = false;
				const bool in35 = found && bestd < 12.25f && (goTarget || attack);
				if (in35 && !dsPrev35 && dsV >= 0.095f)
				{
					dsRng = dsRng * 1103515245u + 12345u + node;
					if (!kTestBB && !tgtInvul && !SpikeoutHolding(ram, rob) && ((dsRng >> 16) % 100u) < 20u) { dsAtkUntil = g_ppcTraceFrame + 4; cbPat = -1; }
				}
				dsPrev35 = in35;
				// 11/30 (owner): entering 3 at dash speed - decide once: 20% keep dashing at the target (then the dash attack
				// at 2, above), 80% the lever neutral (the dash ends). Neutral lasts until we have stopped (0.03 a frame) or
				// 15 frames; keep-dashing until we are in range (2), out of 3 again, or 40 frames.
				const bool in3 = found && bestd < 12.25f && !heightChase;   // 12/29 (owner): 3.5 (was 3)
				if (in3 && !ds3Prev && !attack && dsV >= 0.095f)
				{
					dsRng = dsRng * 1103515245u + 12345u + node;
					ds3Mode = (kNewEv || !surOn || ((dsRng >> 16) % 100u) < 20u) ? 1 : 2;   /* 12/03 (owner): not surrounded - always on at it */ ds3F = g_ppcTraceFrame;
				}
				if (ds3Mode == 1 && (attack || !in3 || g_ppcTraceFrame - ds3F >= 40)) ds3Mode = 0;
				if (ds3Mode == 2 && (dsV < 0.03f || g_ppcTraceFrame - ds3F >= 15)) ds3Mode = 0;
				ds3Prev = in3;
			}
			const bool dashStop = attack && g_ppcTraceFrame < dsStopUntil && !grabbing && !grabbed;
			const bool dashAtk = (attack || goTarget) && g_ppcTraceFrame < dsAtkUntil && !grabbing && !grabbed;
			// 12/02 (owner, 21st): which list now - a boss target: the boss list; 2+ live enemies within 3 of us: the grouped list;
			// else the fry list (for our character).
			auto SpkComboPickNow = [&](UINT32 rnd) -> int {
				if (kTestBB) return 8;
				const int chr = (int) ram[(rob + 0x3F00) ^ 3];
				const bool tBoss = found && tSlot >= (int) estart && tSlot < 20 && ram[(0x1A0000 + (unsigned) tSlot * 0x4000 + 0x73) ^ 3] >= 4;
				if (tBoss) return SpkComboPick(chr, 1, rnd);
				unsigned nNear = 0;
				for (unsigned e2 = estart; e2 < 20; e2++)
				{
					const UINT32 er = 0x1A0000 + e2 * 0x4000;
					if (!SpkEnemyLive(ram, er)) continue;
					const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
					if (qx * qx + qz * qz < 9.0f) nNear++;
				}
				return nNear >= 2 ? SpkComboPickCrowd(chr, rnd) : SpkComboPick(chr, 0, rnd); };   // 12/10: grouped = 50 % B+C - B
			// 12/03 (owner, "evade by a hair, then hit"): cntMode -
			// 2 back: an enemy after us attacks or is about to (SpkEnemyAtkSoon) and we are inside that attack's reach (from where it
			//   began, s_atkTab, + 0.1) - Shift + the lever away from it, only until outside (a75 = 193). 4 hold: outside our target's reach by
			//   less than 1, no combo running - Shift, no lever, no closing in (a75 = 194).
			// 3 in: our target's last attack is over (ATK off, no B / C left in its input) and the rest of its recovery is enough for the
			//   way in + 8 frames - straight at it (a75 = 195); within 1.2 and facing it: a combo (recovery 40+: one that starts with B+C /
			//   B+J / C+J, else BBBCC).
			// 1 judge (owner, 2nd: "stood still a lot"; was waiting at 1.75 for up to 115 frames): within 1.5 of a target after us -
			//   Shift held, facing it (a75 = 192) until 15 frames in attack range have passed with no attack input from it, then we
			//   attack. The 15 run while closing in too (5). A target not after us: attacked at once.
			// 6 leave: another enemy (not our target; whoever it is after) comes at us near the target - away from it and from the
			//   target (a75 = 199), see below.
			// Not with two after us (the evade), in holds, specials, the marathon, RYUJI ONLY, a dizzy boss, holding a thing, invincible
			// after getting up, or while our own move plays.
			// 12/03 (owner): 1-4 and 6 only when surrounded (surOn); else the combo at once, from 1.5.
			// 12/03 (owner, from the owner's own play): out of an attack sideways, not straight back - with Shift round the attacker
			// (cntSl), 2-2.5 away, until 90 degrees off its front (then it is no danger until back under 70, and we go in). Hits of
			// all the runs per 1000 frames within 2.2 of an attacker: 0-30 degrees 15.9, 30-60 7.4, 60-90 5.0, 90+ 3.9 (a75 = 204).
			int cntMode = 0, cntSl = -1; float cntX = 0.0f, cntZ = 0.0f;
			static bool cntOff[20] = { false };
			const bool cntAllowed = !grabbing && !grabbed && !specRun && !evOn && !g_selfInv && !g_a38Mv && !g_marOn && !piyoGo && !SpikeoutHolding(ram, rob);
			{
				static int cwSlot = -1; static UINT32 cwStart = 0, cwLast = 0;
				const bool tOk = found && tSlot >= (int) estart && tSlot < 20 && !heightChase;
				const UINT32 tr3 = tOk ? 0x1A0000 + (unsigned) tSlot * 0x4000 : 0;
				const UINT32 tk3 = tOk ? *(const UINT32 *) &ram[tr3 + 0x44] : 0;
				const bool tOnMe = tOk && (*(const UINT32 *) &ram[tr3 + 0x32E4] & 0x7FFFFF) == (rob & 0x7FFFFF);
				const float td = sqrtf(bestd);
				if (cbPat >= 0) cwSlot = -1;
				if (cntAllowed && surOn && !kNewEv && !myBusy)   // 12/03 (owner, test): stepping back (2) and holding outside (4) with one enemy too
				{
					float worst = -1e9f, tIn = -1e9f; int wSl = -1;   // tIn: our target's
					for (unsigned e = estart; e < 20; e++)
					{
						const UINT32 er = 0x1A0000 + e * 0x4000;
						if (!SpkEnemyLive(ram, er) || (*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) != (rob & 0x7FFFFF)) continue;
						if (fabsf(*(const float *) &ram[er + 0x384] - py) > 2.0f || (*(const UINT32 *) &ram[er + 0x48] & 0x00300000u)) continue;
						if (g_flBack[e]) continue;   // 12/03 (owner): its flame, and we are behind it
						const bool on = g_atkTrk[e].on;
						const bool cmb = SpkFryCombo(ram, e);   // 12/03 (owner): between two hits of a small fry's combo
						if (!on && !cmb && (kTestBB || !SpkEnemyAtkSoon(ram, er))) { cntOff[e] = false; continue; }
						{
							const float yw = (float) (short) *(const UINT16 *) &ram[(er + 0x2A) ^ 2] * (3.14159265f / 32768.0f);
							const float ox = px - *(const float *) &ram[er + 0x380], oz = pz - *(const float *) &ram[er + 0x388], od = sqrtf(ox * ox + oz * oz);
							const float c = od > 1e-3f ? (ox * -sinf(yw) + oz * -cosf(yw)) / od : 1.0f;
							cntOff[e] = c < (cntOff[e] ? 0.342f : 0.0f);              // 70 / 90 degrees off its front
							if (cntOff[e]) continue;
						}
						float reach = kCntReachDef; unsigned rec = 0;
						if (on) SpkAtkLookup(g_atkTrk[e].m, reach, rec);
						const float ax = (on ? g_atkTrk[e].x : *(const float *) &ram[er + 0x380]) - px, az = (on ? g_atkTrk[e].z : *(const float *) &ram[er + 0x388]) - pz;
						const float in = reach + 0.1f - sqrtf(ax * ax + az * az);
						if (in > worst) { worst = in; wSl = (int) e; }
						if ((int) e == tSlot) tIn = in;
					}
					if (wSl >= 0 && (worst > 0.0f || (tOk && tIn > -1.0f && cbPat < 0)))
					{
						const UINT32 er = 0x1A0000 + (unsigned) wSl * 0x4000;
						cntMode = worst > 0.0f ? 2 : 4; cntSl = wSl;
						cntX = px - *(const float *) &ram[er + 0x380]; cntZ = pz - *(const float *) &ram[er + 0x388];
						cwSlot = -1;                                  // it did come: the 15 frames start again
					}
					if (surOn && cntMode != 2 && tOnMe && cbPat < 0 && td < 3.0f && g_atkTrk[tSlot].offF && !(tk3 & 0x00800001u) && !SpkEnemyAtkSoon(ram, tr3) && !SpkFryCombo(ram, (unsigned) tSlot))
					{
						float reach; unsigned rec; SpkAtkLookup(g_atkTrk[tSlot].m, reach, rec);
						const int left = (int) rec - (int) (g_ppcTraceFrame - g_atkTrk[tSlot].offF);
						const int way = td <= 1.2f ? 0 : 4 + (int) ((td - 1.15f) / 0.08f);
						if (way + 8 <= left)
						{
							cntMode = 3; cwSlot = -1; g_cntPunUntil = g_ppcTraceFrame + 2;
							if (g_aiBotSt != 0) { g_aiBotSt = 0; g_aiBotStF = g_ppcTraceFrame; }
							if (td <= 1.2f && fcKnown && faceErr < AI_FACE30)
							{
								static const int strong[5] = { 21, 5, 15, 10, 21 }, quick[5] = { 20, 6, 16, 11, 20 };   // s_cbTab: Spike, White, Linda, Tenshin, Spike II
								int chr = (int) ram[(rob + 0x3F00) ^ 3]; if (chr > 4) chr = 0;
								const bool big = rec >= 40 && left >= 16;
								cbPat = kTestBB ? 8 : kCbBase + (big ? strong[chr] : quick[chr]); cbStart = g_ppcTraceFrame;
								cbForcedUntil = g_ppcTraceFrame + SpkComboLen(cbPat); g_cntPunUntil = cbForcedUntil;
								cntMode = 0;
								SpikeoutGateNote(g_ppcTraceFrame, "[COUNTER] node %u: E%d motion %d recovery %u (%d left) at %.2f - %s\n", node, tSlot, g_atkTrk[tSlot].m, rec, left, td, cbPat >= kCbBase ? s_cbTab[cbPat - kCbBase].name : "BB");
							}
						}
					}
					if (!kNewEv && surOn && cntMode == 0 && attack && tOnMe && cbPat < 0 && g_aiBotSt == 0 && !dashStop && !dashAtk && ds3Mode == 0 && !g_aiForceC2 && !g_aiForceC6 &&
					    !(tk3 & 0x0803C801u) && !(*(const UINT32 *) &ram[tr3 + 0x48] & 0x00300000u))
					{
						if (cwSlot != tSlot || g_ppcTraceFrame - cwLast > 30u) { cwSlot = tSlot; cwStart = g_ppcTraceFrame; }
						cwLast = g_ppcTraceFrame;
						if (td <= 1.5f && g_ppcTraceFrame - cwStart < 15u) cntMode = 1;   // further out: closing in (5) below
					}
				}
				// 6 leave: an enemy other than our target within 2.5 (height within 2, able to act) that walked 0.3+ toward us in the
				// last 15 frames. Until it is 3.5 away or no longer coming, 60 frames at most, then not again for 60 frames (else a
				// chaser would keep us from ever attacking). Not while a combo runs or going in after an attack (3); stepping out of
				// an attack's reach (2) comes first.
				{
					static float hx[20][16], hz[20][16]; static UINT32 hN[20] = { 0 }, hF = 0; static UINT32 lvStart = 0, lvEnd = 0; static bool lvOn = false;
					const bool gap = hF + 1 != g_ppcTraceFrame; hF = g_ppcTraceFrame;
					if (gap) lvOn = false;
					const float lim = lvOn ? 3.5f : 2.5f;
					float ax = 0.0f, az = 0.0f; bool come = false;
					for (unsigned e = 0; e < 20; e++)
					{
						const UINT32 er = 0x1A0000 + e * 0x4000;
						if (gap || e < estart || !SpkEnemyLive(ram, er)) { hN[e] = 0; if (e < estart || !SpkEnemyLive(ram, er)) continue; }
						const float qx = *(const float *) &ram[er + 0x380], qz = *(const float *) &ram[er + 0x388];
						const unsigned i = hN[e] % 16u; const bool full = hN[e] >= 16u;
						const float ox = hx[e][(i + 1) % 16u], oz = hz[e][(i + 1) % 16u];   // 15 frames ago
						hx[e][i] = qx; hz[e][i] = qz; hN[e]++;
						if (!full || (int) e == tSlot) continue;
						if ((*(const UINT32 *) &ram[er + 0x44] & 0x0803C800u) || (*(const UINT32 *) &ram[er + 0x48] & 0x00300000u)) continue;
						if (fabsf(*(const float *) &ram[er + 0x384] - py) > 2.0f) continue;
						const float dx = px - qx, dz = pz - qz, d = sqrtf(dx * dx + dz * dz);
						if (d >= lim || d < 1e-3f) continue;
						if (((qx - ox) * dx + (qz - oz) * dz) / d < 0.3f) continue;
						come = true; ax += dx / (d * d); az += dz / (d * d);
					}
					const bool can = !kNewEv && cntAllowed && surOn && !myBusy && tOk && cbPat < 0 && g_aiBotSt == 0 && !dashStop && !dashAtk && ds3Mode == 0 && !g_aiForceC2 && !g_aiForceC6 && cntMode != 2 && cntMode != 3;
					if (lvOn && (!come || !can || g_ppcTraceFrame - lvStart >= 60u)) { lvOn = false; lvEnd = g_ppcTraceFrame; }
					else if (!lvOn && come && can && attack && (lvEnd == 0 || g_ppcTraceFrame - lvEnd >= 60u)) { lvOn = true; lvStart = g_ppcTraceFrame; }
					if (lvOn)
					{
						const float d = td > 0.3f ? td : 0.3f;
						cntMode = 6; cntX = ax + (px - ex) / (d * d); cntZ = az + (pz - ez) / (d * d);
						if (cntX * cntX + cntZ * cntZ < 0.01f) { cntX = ax; cntZ = az; }   // right between the two: away from the one coming
						cwSlot = -1;
					}
				}
			}
			// 12/03 (owner): our target is stuck after its flame (g_flPun) - dash straight at it (mode 3; the dash taps when further
			// than 2.7 and not at dash speed), within 1.2 and facing it a combo; not facing: on into it (turns us, or the grab).
			// Stepping out of another one's attack (2) comes first; after our B-B the back-off first.
			static UINT32 fpStart = 0, fpLast = 0; static bool fpDash = false; bool fpOn = false;
			if (cntAllowed && !myBusy && found && cbPat < 0 && cntMode != 2 && !(g_aiBotSt == 1 && g_aiBotStF >= g_flOffF[tSlot >= 0 && tSlot < 20 ? tSlot : 0]) && SpkFlamePunish(ram, rob, tSlot))
			{
				if (fpLast + 1 < g_ppcTraceFrame) { fpStart = g_ppcTraceFrame; fpDash = bestd > 7.29f && dsV < 0.095f; }
				fpLast = g_ppcTraceFrame; fpOn = true;
				cntMode = 3; g_aiBotSt = 0; g_aiBotStF = g_ppcTraceFrame;
				if (bestd <= 1.44f && fcKnown && faceErr < AI_FACE30)
				{
					static const int strongF[5] = { 21, 5, 15, 10, 21 };   // as in the counter above
					int chr = (int) ram[(rob + 0x3F00) ^ 3]; if (chr > 4) chr = 0;
					cbPat = kTestBB ? 8 : kCbBase + strongF[chr]; cbStart = g_ppcTraceFrame;
					cbForcedUntil = g_ppcTraceFrame + SpkComboLen(cbPat); cntMode = 0; fpOn = false;
				}
			}
			// 11/25 (owner): B+C - B forced by the evade (g_aiForceC2) - started at once, in or out of range, facing or not.
			if (g_aiForceC2 && found && !grabbing && !grabbed && !specRun)   // 12/02 (owner): any of the combos (was always 2)
			{
				cbRng = cbRng * 1103515245u + 12345u + node;
				g_aiForceC2 = false; cbPat = SpkComboPickNow(cbRng >> 16);   // 12/02 (owner, 21st): from the new list
				if (cbPat < 0) cbPat = 1; cbStart = g_ppcTraceFrame; cbForcedUntil = g_ppcTraceFrame + SpkComboLen(cbPat); g_aiBotSt = 0; g_aiBotStF = g_ppcTraceFrame;
			}
			else if (g_aiForceC2 && !found) g_aiForceC2 = false;
			// 12/01 (owner): combo 6 at the kept downed target's get-up (g_aiForceC6, set at the rise below) - at once, held 64 frames
			if (g_aiForceC6 && found && !grabbing && !grabbed && !specRun) { g_aiForceC6 = false; cbRng = cbRng * 1103515245u + 12345u + node; cbPat = SpkComboPickNow(cbRng >> 16); if (cbPat < 0) cbPat = 6; cbStart = g_ppcTraceFrame; cbForcedUntil = g_ppcTraceFrame + SpkComboLen(cbPat); g_aiBotSt = 0; g_aiBotStF = g_ppcTraceFrame; }
			else if (g_aiForceC6 && !found) g_aiForceC6 = false;
			// 12/03 (owner, from the logs: hits after an attack, started within 1.2, land 77%, the usual ones, started within 2.5, 32%):
			// the usual combo too starts only within 1.5 (first 1.2, then 1.8; from 1.6-2.0 it lands 41-49%, from 1.0-1.2 54%, past 2.2 18%) of the target - further out, straight at it first (no Shift, no buttons,
			// a75 = 196). Not holding a thing; 60 frames of it without getting there: the combo starts from where we are, as before.
			{
				static int siSlot = -1; static UINT32 siStart = 0, siLast = 0;
				// 12/03 (owner, test, 4th): straight in to 1.2 with the lever at it (cntMode 5), then B-B at once (the pick below), facing it or
				// not (the lever turns us). 60 frames without getting there: B-B from where we are.
				static int tgSlot = -1; static UINT32 tgIn = 0, tgLast = 0;
				if (kTestBB && cbPat < 0 && cntMode == 0 && attack && found && tSlot >= 0 && tSlot < 20 && !evOn && !tgtInvul && !myBusy && g_aiBotSt == 0 &&
				    !grabbing && !grabbed && myCat != 0x08 && !specRun &&
				    bestd > ((myCat == 0x0C || myCat == 0x10) ? 2.25f : 1.44f))   // at dash speed from 1.5: 3 frames until the B, 0.1 each
				{
					if (tgSlot != tSlot || g_ppcTraceFrame - tgLast > 30u) { tgSlot = tSlot; tgIn = g_ppcTraceFrame; }
					tgLast = g_ppcTraceFrame;
					if (g_ppcTraceFrame - tgIn < 60u) cntMode = 5;
				}
				if (cbPat >= 0) tgSlot = -1;
				if (!kTestBB && cbPat < 0 && cntMode == 0 && attack && found && !evOn && !tgtInvul && !dashStop && !dashAtk && !myBusy && g_aiBotSt == 0 && !grabbing && !grabbed && !specRun &&
				    bestd > 2.25f && !SpikeoutHolding(ram, rob))
				{
					if (siSlot != tSlot || g_ppcTraceFrame - siLast > 30u) { siSlot = tSlot; siStart = g_ppcTraceFrame; }
					siLast = g_ppcTraceFrame;
					if (g_ppcTraceFrame - siStart < 60u) cntMode = 5;
				}
				if (cbPat >= 0) siSlot = -1;
			}
			// pick a combo
			if (cbPat < 0 && cntMode == 0 && attack && found && !evOn && !tgtInvul && !dashStop && !dashAtk && !myBusy && (kTestBB || !testAim) && g_aiBotSt != 1 && !grabbing && !grabbed && myCat != 0x08 && !specRun)
			{
				cbRng = cbRng * 1103515245u + 12345u + node;
				static UINT32 st2For = 0; static int st2Step = 0;
				if (g_aiBotSt == 2)
				{
					if (st2For != g_aiBotStF) { st2For = g_aiBotStF; st2Step = 0; }   // a new state 2
					if (st2Step == 0)
					{
						bool onMe2 = false;
						for (unsigned e2 = estart; e2 < 20 && !onMe2; e2++)
						{
							if ((int) e2 == tSlot) continue;
							const UINT32 er = 0x1A0000 + e2 * 0x4000;
							if (!SpkEnemyLive(ram, er)) continue;
							if ((*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) != (rob & 0x7FFFFF)) continue;
							const float ox = *(const float *) &ram[er + 0x380] - px, oz = *(const float *) &ram[er + 0x388] - pz;
							if (ox * ox + oz * oz < 4.0f) onMe2 = true;
						}
						st2Step = 1;
						if (onMe2 && ((cbRng >> 9) % 100u) < 50u) cbPat = 2;   // 12/10 (owner): another enemy on us - B+C - B 50 % (was always); else the list below
					}
					if (cbPat < 0 && st2Step == 1)
					{
						const unsigned r = (cbRng >> 16) % 100u;
						cbPat = r < 10 ? 0 : r < 30 ? 1 : r < 80 ? 19 : r < 90 ? 16 : 17;
						st2Step = 2;
					}
					else if (cbPat < 0 && st2Step == 2) { g_aiBotSt = 0; g_aiBotStF = g_ppcTraceFrame; st2Step = 0; }
				}
				if (cbPat < 0 && g_aiBotSt == 0)                  // state 0 - 12/02 (owner, 21st): the new lists
				{
					cbPat = SpkComboPickNow(cbRng >> 16);
					if (cbPat < 0) cbPat = 1;
				}
				if (cbPat >= 0 && g_aiAfterEv) g_aiAfterEv = false;   // 12/02 (owner, 21st): the after-evade pick is the new list too   // 12/02 (owner): after the evade, one of 1 5 6 16 17 19 (was 50% combo 2)   // 11/25 (owner): after the evade, 50% B+C - B
				if (!kTestBB && cbPat >= 0 && SpikeoutHolding(ram, rob)) cbPat = ((cbRng >> 12) % 10u) < 5u ? 21 : 20;   // holding a thing: b-b-b / throw
				if (cbPat >= 0) { cbStart = g_ppcTraceFrame; if (kTestBB) cbForcedUntil = g_ppcTraceFrame + 16u; }   // test: not dropped for facing
			}
			// play it
			if (cbPat >= 0)
			{
				// 12/03 (owner): a dash has a recovery when it ends - Shift cancels it, then we can attack at once. B-B out of a dash (0C)
				// or its slide (10): one frame of Shift with the lever at the target, B from the next one on (log: free 2-3 frames after
				// the Shift, the B gets there right then).
				static UINT32 shLast = 0;
				if (kTestBB && cbPat == 8 && cbStart == g_ppcTraceFrame && shLast != g_ppcTraceFrame && (myCat == 0x0C || myCat == 0x10))
				{
					cbStart = shLast = g_ppcTraceFrame + 1; if (cbForcedUntil >= g_ppcTraceFrame) cbForcedUntil++;
				}
				cbShift = cbStart == g_ppcTraceFrame + 1;
				const unsigned e = cbShift ? 0u : g_ppcTraceFrame - cbStart, tap = e / 8, ph = e % 8;
				const unsigned wait = 10u, after = cbPat == 6 ? 30u : 10u;
				const unsigned len = cbPat == 20 ? 24u : cbPat == 21 ? 6u : cbPat <= 1 ? 48u : cbPat == 19 ? 40u : cbPat == 2 ? 28u :
				                     (cbPat == 5 || cbPat == 6) ? wait + 24 + after + (cbPat == 6 ? 0u : 10u) : cbPat == 8 ? 16u :
				                     (cbPat >= 16 && cbPat <= 18) ? 92u + 24u * (unsigned) (cbPat - 16) : 30u;
				if (cbPat >= kCbBase) { if (e >= SpkComboLen(cbPat)) cbPat = -1; else { cbButtons = SpkComboButtons(cbPat, e); cbMove = true; } }   // 12/02 (owner, 21st)
				else if (e >= len) cbPat = -1;
				else if (cbPat <= 1) { if (ph < 4) cbButtons = (cbPat == 1 && tap >= 3) ? CHG : BEAT; }
				else if (cbPat == 20) { if (ph < 4 && tap < 3) cbButtons = BEAT; }
				else if (cbPat == 21) { if (e < 6) cbButtons = BEAT | CHG; }
				else if (cbPat == 19) { if (ph < 4) cbButtons = tap >= 3 ? CHG : BEAT; }
				else if (cbPat == 2) { if (e < 6) cbButtons = BEAT | CHG; else if (e >= 14 && e < 18) cbButtons = BEAT; }
				else if (cbPat == 5 || cbPat == 6)
				{
					if (e < wait + 24 + after) cbButtons = CHG;
					if (e < wait) cbButtons |= SHIFT;
					if (e >= wait && e < wait + 24 && ((e - wait) % 8) < 4) cbButtons |= BEAT;
				}
				else if (cbPat == 8) { if (ph < 4 && tap <= 1) cbButtons = BEAT; }
				else if (cbPat >= 16 && cbPat <= 18)
				{
					// Shift + C held, the lever toward the target; b-b pairs (b 4f, 8f apart) 1 / 2 times from frame 10, 24f a pair; C
					// let go once we can act again after the last b (at most 60f), then 10f of nothing.
					static UINT32 st2RelE = 0xFFFFFFFFu;
					const unsigned pairs = (unsigned) (cbPat - 15);
					const unsigned lastB = 22u + 24u * (pairs - 1);
					if (e == 0) st2RelE = 0xFFFFFFFFu;
					if (st2RelE == 0xFFFFFFFFu && e >= lastB && (!myBusy || e >= lastB + 60)) st2RelE = e;
					cbMove = st2RelE == 0xFFFFFFFFu;
					if (st2RelE == 0xFFFFFFFFu) cbButtons = CHG | SHIFT;
					else if (e >= st2RelE + 10) cbPat = -1;
					if (e >= 10 && e < 10 + 24 * pairs) { const unsigned pe2 = (e - 10) % 24; if (pe2 < 4 || (pe2 >= 8 && pe2 < 12)) cbButtons |= BEAT; }
				}
				if (cbPat == 0 || cbPat == 1 || cbPat == 2 || cbPat == 5 || cbPat == 6 || cbPat == 8) cbMove = true;   // these move toward it
			}
			// an attack that does not land: dropped 20 frames after it (a B press / a C let-go), not 16-18
			{
				static UINT8 nhPrev = 0; static bool nhPending = false; static UINT32 nhF = 0; static int nhHp = 0;
				if (cbPat >= 0 && !(cbPat >= 16 && cbPat <= 18) && found && tSlot >= 0 && tSlot < 20)
				{
					const UINT32 nr = 0x1A0000 + (unsigned) tSlot * 0x4000;
					const int nhNow = (short) *(const UINT16 *) &ram[(nr + 0x3F02) ^ 2];
					const UINT32 nk = *(const UINT32 *) &ram[nr + 0x44];
					const bool atk = ((cbButtons & BEAT) && !(nhPrev & BEAT)) || ((nhPrev & CHG) && !(cbButtons & CHG));
					if (atk && !nhPending) { nhPending = true; nhF = g_ppcTraceFrame; nhHp = nhNow; }
					if (nhPending)
					{
						if (nhNow < nhHp || (nk & 0x00044000u)) nhPending = false;
						else if (g_ppcTraceFrame - nhF >= 20) { cbPat = -1; cbButtons = 0; nhPending = false; g_aiLogA75 = 106; }
					}
				}
				else nhPending = false;
				nhPrev = cbButtons;
			}
			// state 0: did the first B land? -> state 2 / state 1
			{
				static UINT8 bsPrev = 0; static bool bsPend = false; static UINT32 bsF = 0; static int bsHp = 0, bsSlot = -1;
				if (!kTestBB && g_aiBotSt != 1)
				{
					const bool st0Pat = cbPat == 0 || cbPat == 1 || cbPat == 2 || cbPat == 5 || cbPat == 6 || cbPat == 8;
					if ((cbButtons & BEAT) && !(bsPrev & BEAT) && g_aiBotSt == 0 && st0Pat && found && tSlot >= 0 && tSlot < 20 && !bsPend)
					{
						bsPend = true; bsF = g_ppcTraceFrame; bsSlot = tSlot;
						bsHp = (short) *(const UINT16 *) &ram[(0x1A0000 + (unsigned) tSlot * 0x4000 + 0x3F02) ^ 2];
					}
					if (bsPend)
					{
						const UINT32 br = 0x1A0000 + (unsigned) bsSlot * 0x4000;
						const int bHp = (short) *(const UINT16 *) &ram[(br + 0x3F02) ^ 2];
						const UINT32 bk = *(const UINT32 *) &ram[br + 0x44];
						if (bHp < bsHp || (bk & 0x00044000u)) { bsPend = false; g_aiBotSt = 2; g_aiBotStF = g_ppcTraceFrame; }
						else if (g_ppcTraceFrame - bsF >= 20) { bsPend = false; g_aiBotSt = 1; g_aiBotStF = g_ppcTraceFrame; cbPat = -1; cbButtons = 0; }
					}
				}
				else bsPend = false;
				bsPrev = cbButtons;
			}
			// 12/03 (owner, test): the B-B is over (played out or dropped) - back off to 1.8, landed or not
			if (kTestBB)
			{
				static bool bbRun = false;
				if (cbPat == 8) bbRun = true;
				else if (bbRun)
				{
					bbRun = false;
					bool onMe = false;                                        // 3rd: only with an enemy after us within 3 (height within 2, not down / lying)
					for (unsigned e2 = estart; e2 < 20 && !onMe; e2++)
					{
						const UINT32 er = 0x1A0000 + e2 * 0x4000;
						if (!SpkEnemyLive(ram, er) || (*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) != (rob & 0x7FFFFF)) continue;
						if ((*(const UINT32 *) &ram[er + 0x44] & 0x00028000u) || fabsf(*(const float *) &ram[er + 0x384] - py) > 2.0f) continue;
						const float ox = *(const float *) &ram[er + 0x380] - px, oz = *(const float *) &ram[er + 0x388] - pz;
						if (ox * ox + oz * oz < 9.0f) onMe = true;
					}
					if (onMe && found && !grabbing && !grabbed) { g_aiBotSt = 1; g_aiBotStF = g_ppcTraceFrame; }
				}
			}
			UINT8 buttons = 0;
			// At a gate, every 72 frames: big jump kick = Charge + Jump held 30 frames, then Beat (frames 30-34, still
			// holding); then a kick (Beat). Some gates sit a little high for standing hits. The stick keeps pushing.
			if (jkBeat) buttons |= BEAT;                     // running big jump kick: the kick in the air
			if (r44Beat && g_spikeoutBotCanOpenGate) buttons |= BEAT;   // area 44 hidden route: Beat Door#11/#12 (not with BotCanOpenGate=0)
			if (gateMash)
			{
				const unsigned GATE_HOLD = 30, GATE_CYCLE = 72;
				unsigned gph = g_ppcTraceFrame % GATE_CYCLE;
				if (gph < GATE_HOLD + 4) buttons |= CHG | JUMP;
				if (gph >= GATE_HOLD && gph < GATE_HOLD + 4) buttons |= BEAT;
				else if (gph >= GATE_HOLD + 22 && gph < GATE_HOLD + 26) buttons |= BEAT;
			}
			float th = followMode ? 0.38f * sqrtf(dx * dx + dz * dz) : dead;   // follow: nearest of the 8 directions
			if (th < dead) th = dead;
			// 11/13 (a): a point on the way within 0.5 (the floor path's next cell right by us) fell inside the dead zone -
			// no lever at all, and the bot stood there for 400+ frames (steer.txt: mode 2, wn 4, bits 00). Keep pushing.
			if (navPoint && followMode) { th = 0.38f * sqrtf(dx * dx + dz * dz); if (th < 0.05f) th = 0.05f; }
			if (gatePush) th = 0.1f;                         // gate: keep pushing right up to it
			if (testAim) { th = 0.38f * sqrtf(dx * dx + dz * dz); if (th < 0.05f) th = 0.05f; }   // nearest of the 8 directions to the enemy
			// 11/25 (owner): no attacks - in attack range the lever is used only to turn to it (testAim), no walking up to it.
			if (!attack || testAim)
			{
				if (fwd >  th) bits |= UP; else if (fwd < -th) bits |= DOWN;
				if (rgt >  th) bits |= RIGHT; else if (rgt < -th) bits |= LEFT;
			}
			// Dash (far enemy, the exit): lever toward it, neutral, then toward it held (tap - release - hold).
			// The tap/release is redone when the lever turns away (no direction in common with the held one).
			bool dashEarly = false;
			const unsigned DASH_JUMP_F = 45;                   // jump once the dash has run this long (0.75s)
			{
				// release 3f - tap 3f - release 3f - hold. The first release makes the tap a fresh press even when the
				// stick was already held that way (walking): without it the game saw no tap and we only walked.
				// Still walking (0.05-0.09 per frame; a dash is 0.10-0.12, under 0.05 = blocked) 0.5s into the hold:
				// the dash didn't take - do it again (at most every 0.5s).
				static UINT8 dashDir = 0; static UINT32 dashF = 0, dashChkF = 0; static float dashX = 0, dashZ = 0;
				static float dashHx = 0.0f, dashHz = 0.0f;   // world heading of the running dash (unit)
				static UINT32 rsF = 0; static UINT8 rsDir = 0;   // 11/21: long-dash reset (below), 0 = not running
				static UINT32 rs2F = 0;                          // 11/22: the dash after the 1st reset started here; 15 frames on, the 2nd reset (0 = none)
				static UINT32 rsChgUntil = 0;                    // 11/22 (3rd): C held through the reset until the new dash's start is done
				static UINT32 rsDashF = 0;                       // 11/22 (7th): dashF of a dash started by a reset (its own release 2 - tap 3 - release 4)
				UINT8 dir = bits & DIRS;
				if (dashMode && dir && fstate == 0)
				{
					// A real turn is judged on the WORLD heading, not on the lever bits (11/11): the lever is camera-relative,
					// so when the camera switches (camar / camsar flipping as the bot runs) the same world way becomes another
					// lever direction - that used to restart the dash (release - tap - release) every switch and the bot
					// dashed left / right over and over. Within 60 degrees of the dash heading: same dash, new lever only.
					// 11/13: on a path, judge the dash (turn / distance) by the GOAL, not by the point on the way - those points
					// shift sideways round corners; the lever still goes for the point.
					float hdx0 = navPoint ? navGoalX - px : dx, hdz0 = navPoint ? navGoalZ - pz : dz;
					float hl = sqrtf(hdx0 * hdx0 + hdz0 * hdz0), hx = hl > 1e-4f ? hdx0 / hl : 0.0f, hz = hl > 1e-4f ? hdz0 / hl : 0.0f;
					bool sameWay = dashDir && (hx * dashHx + hz * dashHz) > 0.5f;
					// No new dash start (11/11): within 3 of the target (a dash there overshoots, the bot turns back and dashes
					// again - most of the left/right dashing in steer.txt: the target had not changed, it was just close), or
					// less than 20 frames after the last start. The lever is still held, so a running dash goes on and a
					// walk stays a walk; the "still walking after 0.5s" check below dashes again later if needed.
					static UINT32 dashStartF = 0;               // last real dash start (the 20-frame spacing)
					bool canStart = hl >= 3.0f && g_ppcTraceFrame - dashStartF >= 20;
					bool turned = !(dir & dashDir) && !sameWay;
					if (turned && canStart) { dashDir = dir; dashF = dashStartF = g_ppcTraceFrame; dashChkF = 0; }   // a real turn: dash again
					else
					{
						// A turn we don't dash on: just hold the lever the new way. Skip whatever is left of the last start's
						// release - tap - release (it would tap the new way = a dash after all) by jumping to its hold phase.
						if (turned && g_ppcTraceFrame - dashF < 9) dashF = g_ppcTraceFrame - 9;
						dashDir = dir;                          // same way (diagonal step, or the camera turned), or no new start: keep going
					}
					if (hl > 1e-4f) { dashHx = hx; dashHz = hz; }   // follow gradual turns
					unsigned de = g_ppcTraceFrame - dashF;
					// 11/21 (user): a far enemy (target further than 4) and the dash held 120 frames or more (5th: was 180): Shift
					// alone 6 frames, then the lever the other way 6 frames, then a new dash straight at the enemy (the usual release - tap -
					// release - hold). a75 = 181. (3rd: was a dash the other way, held, then Shift.)
					// 11/22 (user, 2nd): the same thing twice - Shift 6, the other way 6, the dash at it again; 15 frames into
					// that dash: Shift 6, the other way 6, the dash at it again (was: Shift / other way twice in a row).
					// 11/22 (user, 4th-6th): C held from the 1st reset's Shift on, all through both resets and dashes. Twice only.
					// 11/22 (user, 7th - the human's timing, inputlog 00 16:26): Shift + C 4, the other way 4 (C held), the new dash
					// release 2 - tap 3 - release 4, run 26 (the 2nd reset on the new dash's frame 35), C let go on the 2nd new
					// dash's frame 50.
					// 12/29 (owner): switched off for the time being (true = on again)
					static const bool kLongDashReset = false;
					const bool rsSecond = !rsF && rs2F && g_ppcTraceFrame - rs2F >= 35u;
					if (rsSecond || (kLongDashReset && !kTestBB && !rsF && !rs2F && found && bestd > 16.0f && de >= 9u + 120u))
					{
						rsF = g_ppcTraceFrame ? g_ppcTraceFrame : 1;
						rsDir = (UINT8) (((dashDir & UP) ? DOWN : 0) | ((dashDir & DOWN) ? UP : 0) | ((dashDir & LEFT) ? RIGHT : 0) | ((dashDir & RIGHT) ? LEFT : 0));
						if (rsSecond) rs2F = 0xFFFFFFFFu;            // the 2nd one runs: no 3rd
					}
					if (rsF)
					{
						const unsigned rf = g_ppcTraceFrame - rsF;
						bits &= ~DIRS;
						bits |= CHG;                                   // 11/22 (3rd/4th): C held with Shift and the other-way lever
						if (rf < 4u) bits |= SHIFT;                    // Shift (and C) 4 frames (7th: was 6)
						else bits |= rsDir;                            // the lever the other way 4 frames (7th: was 6)
						g_aiLogA75 = 181;
						if (rf >= 7u)                                  // then the dash at it again
						{
							rsF = 0; dashF = dashStartF = g_ppcTraceFrame; dashChkF = 0; rsDashF = dashF;
							// 11/22 (6th/7th): C never let go in between - after the 1st reset it stays held into the 2nd (which starts
							// on the new dash's frame 35); after the 2nd it is let go on the new dash's frame 50.
							rsChgUntil = g_ppcTraceFrame + (rs2F ? 50u : 35u);
							rs2F = rs2F ? 0u : (g_ppcTraceFrame ? g_ppcTraceFrame : 1u);   // after the 1st: the 2nd in 15 frames; after the 2nd: done
						}
						de = 0; dashEarly = true;
					}
					else
					{
						if (dashF == rsDashF ? (de < 2 || (de >= 5 && de < 9)) : (de < 3 || (de >= 6 && de < 9))) bits &= ~DIRS;   // the releases around the tap (after a reset: 2 / tap 3 / 4)
						if (g_ppcTraceFrame < rsChgUntil) { bits |= CHG; g_aiLogA75 = 181; }   // 11/22 (3rd): C let go once the new dash is going
					}
					if (de < DASH_JUMP_F) dashEarly = true;     // dash still getting going: no jump yet
					if (de == 9) { dashChkF = g_ppcTraceFrame; dashX = px; dashZ = pz; }   // hold starts: measure from here
					else if (dashChkF && g_ppcTraceFrame - dashChkF >= 30)
					{
						float mx = px - dashX, mz = pz - dashZ, v = sqrtf(mx * mx + mz * mz) / (float) (g_ppcTraceFrame - dashChkF);
						if (v >= 0.05f && v < 0.09f && hl >= 3.0f) { dashF = dashStartF = g_ppcTraceFrame; dashChkF = 0; }   // walking (not close to it): dash again
						else { dashChkF = g_ppcTraceFrame; dashX = px; dashZ = pz; }
					}
				}
				else { dashDir = 0; rsF = 0; rs2F = 0; rsChgUntil = 0; rsDashF = 0; }
			}
			prevPressed = ((bits & DIRS) && !attack);
			prevMode = mode;
			bits |= buttons;
			// Step check every 12 frames while the lever is held (11/08): moved less than 0.2 and a step (a wall whose top is
			// 0.25..3.0 above our feet) right ahead the way we want to go -> high jump. The 30-frame stuck window above
			// kept restarting whenever the dash released the lever, so steps were rarely jumped.
			bool stepNow = false;
			{
				static float sjX = 0.0f, sjZ = 0.0f; static UINT32 sjF = 0;
				if (followMode && !gatePush && !attack && (bits & DIRS))
				{
					if (sjF == 0) { sjF = g_ppcTraceFrame; sjX = px; sjZ = pz; }
					else if (g_ppcTraceFrame - sjF >= 12)
					{
						float mx = px - sjX, mz = pz - sjZ;
						if (mx * mx + mz * mz < 0.04f && SpikeoutStepAhead(ram, px, *(const float *) &ram[rob + 0x384] - FN_BODY, pz, dx, dz)) stepNow = true;
						sjF = g_ppcTraceFrame; sjX = px; sjZ = pz;
					}
				}
				else sjF = 0;
			}
			// High jump (held 20f): once a dash gets going, or when stuck at a step (wall data says jumpable)
			if (followMode && !gatePush && (bits & DIRS) && g_ppcTraceFrame >= jumpUntil &&
			    ((stepJumpReq && !dashEarly) || stepNow || (floorJumpReq && g_ppcTraceFrame >= floorJumpNext)))   // no random / after-dash jumps
			{
				jumpUntil = g_ppcTraceFrame + 20;
				stepJumpReq = false;
				if (floorJumpReq) floorJumpNext = g_ppcTraceFrame + 40;
			}
			if (!followMode) stepJumpReq = false;
			// Steps the bots can't walk up: a high jump (held 20f) while within 2 of one, again every 40f while there.
			// Places from 01's waypoints. Only while moving (lever held).
			{
				struct JumpSpot { UINT8 area; float x, z, r; };
				static const JumpSpot spots[] =
				{
					{ 51, -44.305f, 0.090f, 2.0f },   // OPERA area 51: the step before Shutter#36/#37 (11/07)
				};
				static UINT32 spotNext = 0;
				unsigned curArea = ram[0x10402D ^ 3];
				for (const JumpSpot &js : spots)
				{
					float jdx = js.x - px, jdz = js.z - pz;
					if (SPIKEOUT_HAND_TUNED && js.area == curArea && followMode && (bits & DIRS) && jdx * jdx + jdz * jdz < js.r * js.r && g_ppcTraceFrame >= spotNext)
					{
						jumpUntil = g_ppcTraceFrame + 20; spotNext = g_ppcTraceFrame + 40;
					}
				}
			}
			if (gatePush) jumpUntil = 0;
			if (jkJump) bits |= JUMP;                         // running big jump kick: the jump
			if (g_ppcTraceFrame < jumpUntil) bits |= JUMP;
			if (g_ppcTraceFrame < g_wpJumpUntil) bits |= JUMP;   // area 53: big jump at the route's last point
			if (g_awPushFrame == g_ppcTraceFrame) bits |= 0x04;   // pushing into a door wall: hold Shift (11/08)
			if (testAim) g_aiLogA75 = 122;                     // 11/25: in attack range, turning to it (no attacks)
			// 11/17 (user, log 21:44): HP items were still picked up at half HP or more (20 of 37) - the walk-round above only
			// works while heading somewhere and the item is ahead; in a fight the bot stood or stepped onto them (picked
			// within 1.0). Now: an item we don't want (HP items at half HP or more, SP items at SP 5) within 1.3 of us, same
			// level -> step straight away from it (lever only, the combo dropped) until it is 1.3+ away. Not while going for
			// an item, grabbing or held. a75 = 91.
			if (g_aiWeaponPress && !grabbing && !grabbed)   // 11/17: on a weapon - pick it up: B+C, 4 on / 8 off, lever kept
			{
				bits &= ~0x0F;   // 4th: keep the lever (walking at it), only the buttons go
				if ((g_ppcTraceFrame % 12) < 4) { bits &= ~DIRS; bits |= DOWN | BEAT | CHG; }   // 11/18: on it: lever down + B+C
				g_aiLogA75 = 93;
			}
			else if (!g_aiItemSeek && !grabbing && !grabbed)
			{
				const int hpA = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2], hpAM = *(const UINT16 *) &ram[0x106280 ^ 2];
				const UINT8 awayBits = (UINT8) ((hpA > 0 && hpAM > 0 && hpA * 2 >= hpAM ? 0x31 : 0) | (ram[(rob + 0x3F25) ^ 3] >= 5 ? 0x04 : 0));
				const UINT32 mgA = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
				if (awayBits && hpA > 0 && mgA >= 0x100000 && mgA < 0x7FF000)
				{
					const float myYa = *(const float *) &ram[rob + 0x384];
					int cntA = *(const UINT16 *) &ram[(mgA + 0x10) ^ 2]; if (cntA > 0x106) cntA = 0x106;
					float bd = 1.69f, ax = 0.0f, az = 0.0f; bool itNear = false;
					for (int i = 0; i < cntA; i++)
					{
						UINT32 o = 0x1F4000 + (UINT32) i * 0xBC, fl = *(const UINT32 *) &ram[o];
						if (!(fl & 0x10000000) || (fl & 0x00020000) || !(fl & 0x00400008)) continue;
						const UINT8 *dp = SpikeoutMapPtr((*(const UINT32 *) &ram[o + 4] + 0x21) & ~3u, 4);
						if (!dp || !(dp[((*(const UINT32 *) &ram[o + 4] + 0x21) & 3) ^ 3] & awayBits)) continue;
						if (fabsf(*(const float *) &ram[o + 0x30] - myYa) > 1.5f) continue;
						float ix = *(const float *) &ram[o + 0x2C] - px, iz = *(const float *) &ram[o + 0x34] - pz, d = ix * ix + iz * iz;
						if (d < bd) { bd = d; ax = ix; az = iz; itNear = true; }
					}
					if (itNear)
					{
						float vx = -ax, vz = -az, vl = sqrtf(vx * vx + vz * vz);
						if (vl < 0.05f) { vx = -g_stFx; vz = -g_stFz; vl = 1.0f; }   // right on it: back off along the camera
						const float cfx = g_stFx, cfz = g_stFz, f2 = vx * cfx + vz * cfz, r2 = vx * (-cfz) + vz * cfx;
						const float th = 0.38f * vl;
						bits &= ~(DIRS | 0x0F);
						if (f2 > th) bits |= UP; else if (f2 < -th) bits |= DOWN;
						if (r2 > th) bits |= RIGHT; else if (r2 < -th) bits |= LEFT;
						if (!(bits & DIRS)) bits |= DOWN;
						g_aiLogA75 = 91;
					}
				}
			}
			// 11/17 (user): area 83 is a bonus stage (only area 83, though its map is used elsewhere too) - no attack works
			// there. Things lie on the floor: B+C on one picks it up, B+C again throws it at whoever we face. So here:
			// no normal attack at all; empty-handed -> to the nearest thing on the floor (flags 0x00400000, not held
			// 0x00020000, no owner, no pickup-item bits) and B+C on it (4 on / 8 off, a75 94); holding one -> turn to the
			// nearest live enemy (+-30 degrees, the game's own direction table +0x3260 vs our +0x2A), walk up to 4 of it,
			// then B+C once (a75 95), at most every 30 frames. Straight lines (open arena), lever camera-relative.
			if (ram[0x10402D ^ 3] == 83 && !grabbing && !grabbed)
			{
				const unsigned mySlot83 = (rob - 0x1A0000) / 0x4000;
				UINT32 mg83 = *(const UINT32 *) &ram[0x10411C] & 0x7FFFFF;
				bool holding83 = false; int bo = -1; float bod = 1e30f, ox83 = 0.0f, oz83 = 0.0f;
				if (mg83 >= 0x100000 && mg83 < 0x7FF000)
				{
					int c83 = *(const UINT16 *) &ram[(mg83 + 0x10) ^ 2]; if (c83 > 0x106) c83 = 0x106;
					for (int i = 0; i < c83; i++)
					{
						UINT32 o = 0x1F4000 + (UINT32) i * 0xBC, fl = *(const UINT32 *) &ram[o];
						const unsigned own = ram[(o + 0x57) ^ 3];
						if (own == mySlot83 && (fl & 0x00020000u)) { holding83 = true; break; }
						if (own != 0xFF || !(fl & 0x00400000u) || (fl & 0x00020000u)) continue;
						const UINT8 *dp = SpikeoutMapPtr((*(const UINT32 *) &ram[o + 4] + 0x21) & ~3u, 4);
						if (dp && dp[((*(const UINT32 *) &ram[o + 4] + 0x21) & 3) ^ 3]) continue;   // HP / SP / ... items: the item seek's
						float ix = *(const float *) &ram[o + 0x2C] - px, iz = *(const float *) &ram[o + 0x34] - pz, d = ix * ix + iz * iz;
						if (fabsf(*(const float *) &ram[o + 0x30] - (py - 1.15f)) > 1.5f) continue;
						if (d < bod) { bod = d; bo = i; ox83 = ix; oz83 = iz; }
					}
				}
				auto lever83 = [&](float vx, float vz) {
					const float vl = sqrtf(vx * vx + vz * vz); if (vl < 1e-3f) return;
					const float fx2 = g_stFx, fz2 = g_stFz, f2 = vx * fx2 + vz * fz2, r2 = vx * (-fz2) + vz * fx2, th = 0.38f * vl;
					if (f2 > th) bits |= UP; else if (f2 < -th) bits |= DOWN;
					if (r2 > th) bits |= RIGHT; else if (r2 < -th) bits |= LEFT;
				};
				if (!g_aiItemSeek)
				{
					bits &= ~(DIRS | 0x0F);
					if (!holding83)
					{
						if (bo >= 0)
						{
							// 4th: lever on it all the way in; 11/18: on it (1.3) the press frames are lever down + B+C
							if (SpikeoutPickReach(1, bo, bod, px + ox83, pz + oz83) && !myBusy && (g_ppcTraceFrame % 12) < 4) bits |= DOWN | BEAT | CHG;
							else lever83(ox83, oz83);
							g_aiLogA75 = 94;
						}
					}
					else
					{
						int be = -1; float bed = 1e30f, exx = 0.0f, ezz = 0.0f;
						for (unsigned e2 = estart; e2 < 20; e2++)
						{
							UINT32 er = 0x1A0000 + e2 * 0x4000;
							if (!SpkEnemyLive(ram, er)) continue;
							float vx = *(const float *) &ram[er + 0x380] - px, vz = *(const float *) &ram[er + 0x388] - pz, d = vx * vx + vz * vz;
							if (d < bed) { bed = d; be = (int) e2; exx = vx; ezz = vz; }
						}
						if (be >= 0)
						{
							const unsigned tObj83 = ram[(0x1A0000 + (unsigned) be * 0x4000 + 0x72) ^ 3];
							float fe83 = 0.0f;
							if (tObj83 < 20)
							{
								const UINT16 tA = *(const UINT16 *) &ram[(rob + 0x3260 + 2 * tObj83) ^ 2], myY = *(const UINT16 *) &ram[(rob + 0x2A) ^ 2];
								fe83 = fabsf((float) (INT16) (UINT16) (myY - tA)) * (6.2831853f / 65536.0f);
							}
							static UINT32 thrF = 0;
							if (bed > 16.0f || fe83 >= 0.5236f) lever83(exx, ezz);   // walk up / turn to it
							else if (!myBusy && g_ppcTraceFrame - thrF >= 30) thrF = g_ppcTraceFrame;
							if (g_ppcTraceFrame - thrF < 4) bits |= BEAT | CHG;
							g_aiLogA75 = 95;
						}
					}
				}
			}
			if (g_a38Mv == 1 || g_a38Mv == 4) { bits &= ~0x07; g_aiLogA75 = 191; a38Bits = bits; }   // 11/29: area 38, dash / walk (no B / C / Shift; jumps kept)
			else if (g_a38Mv == 6) { bits = g_a38Btn; g_aiLogA75 = 191; a38Bits = bits; }          // 11/29: area 38, lever neutral + the script's button
			else if (g_a38Mv == 7) { bits = (UINT8) ((bits & DIRS) | g_a38Btn); g_aiLogA75 = 191; a38Bits = bits; }   // 11/29: area 38, the lever kept + the script's button
			if (evMove)                                         // 11/25 (owner, test): evade mode - Shift held, no buttons
			{
				bits &= ~0x0F;
				bits |= SHIFT;
				g_aiLogA75 = evAtkWalk ? 153 : g_aiToAlly ? 182 : lowHpWalk ? 163 : bossBackWalk ? 162 : 127;   // 12/02: 153 = walking away from an attacker (Shift)
			}
			// 11/25 (owner, 12th): the combos of state 0 / 2 and the back-off of state 1 (applied over the moves above).
			if (bossBackWalk) cbPat = -1;                        // 12/02: backing off a boss - no combo
			if (piyoGo) { cbPat = -1; if (g_aiBotSt == 1) { g_aiBotSt = 0; g_aiBotStF = g_ppcTraceFrame; } }   // 11/25: a dizzy boss - no combo / back-off
			if (cbPat >= 0 || g_aiBotSt == 1)
			{
				bits &= ~(DIRS | 0x0F);
				const float vx = ex - px, vz = ez - pz, tf = vx * fx + vz * fz, tr = vx * (-fz) + vz * fx;
				float th2 = 0.38f * sqrtf(vx * vx + vz * vz); if (th2 < 0.05f) th2 = 0.05f;
				if (g_aiBotSt == 1 && found)                     // state 1: Shift + the lever away from the target
				{
					// 12/03 (owner): not straight back - back and to the side (45 degrees), left or right, the one without enemies: the one
					// whose point 1.5 out is further from the nearest other enemy (none within 4 of either: any). Picked once per back-off;
					// a wall or a drop there: the other side; both shut: straight back.
					static UINT32 bkFor = 0; static float bkSd = 1.0f;
					const float bl = sqrtf(vx * vx + vz * vz) + 1e-4f, ax = -vx / bl, az = -vz / bl;   // away from it
					auto bkDir = [&](float sd, float &dx, float &dz) { dx = (ax - az * sd) * 0.7071f; dz = (az + ax * sd) * 0.7071f; };
					if (bkFor != g_aiBotStF)
					{
						bkFor = g_aiBotStF;
						float nd[2] = { 16.0f, 16.0f };
						for (int k = 0; k < 2; k++)
						{
							float dx, dz; bkDir(k ? -1.0f : 1.0f, dx, dz);
							for (unsigned e2 = estart; e2 < 20; e2++)
							{
								const UINT32 er = 0x1A0000 + e2 * 0x4000;
								if ((int) e2 == tSlot || !SpkEnemyLive(ram, er) || fabsf(*(const float *) &ram[er + 0x384] - py) > 2.0f) continue;
								const float ox = *(const float *) &ram[er + 0x380] - (px + dx * 1.5f), oz = *(const float *) &ram[er + 0x388] - (pz + dz * 1.5f);
								if (ox * ox + oz * oz < nd[k]) nd[k] = ox * ox + oz * oz;
							}
						}
						cbRng = cbRng * 1103515245u + 12345u + node;
						bkSd = nd[0] > nd[1] ? 1.0f : nd[0] < nd[1] ? -1.0f : ((cbRng >> 16) & 1u) ? 1.0f : -1.0f;
					}
					float bx = ax, bz = az;
					{
						const bool bFn = FloorNavBuild(ram); const float bFeet = py - FN_BODY;
						for (int k = 0; k < 2; k++)
						{
							float dx, dz; const float sd = k ? -bkSd : bkSd; bkDir(sd, dx, dz);
							if (bFn)
							{
								if (FnSegBlocked(ram, px, pz, px + dx, pz + dz, bFeet, FN_PAD)) continue;
								const int fn = SpikeoutFloorUnder(ram, px + dx, pz + dz, bFeet);
								if (fn >= 0 && fabsf(g_fn.y[fn] - bFeet) > FN_STEP * 2.0f) continue;
							}
							bx = dx; bz = dz; bkSd = sd; break;
						}
					}
					const float bf = bx * fx + bz * fz, br = bx * (-fz) + bz * fx;
					if (bf > 0.38f) bits |= UP; else if (bf < -0.38f) bits |= DOWN;
					if (br > 0.38f) bits |= RIGHT; else if (br < -0.38f) bits |= LEFT;
					bits |= SHIFT;
					g_aiLogA75 = 124;
				}
				else
				{
					if (cbMove && found)                          // the patterns that move: the lever toward the target
					{
						if (tf > th2) bits |= UP; else if (tf < -th2) bits |= DOWN;
						if (tr > th2) bits |= RIGHT; else if (tr < -th2) bits |= LEFT;
					}
					UINT8 b = cbButtons;
					if (found && bestd < 2.25f && !(cbPat >= 16 && cbPat <= 18)) b &= ~SHIFT;   // within 1.5: no Shift (not 16-18)
					if (cbShift) b = SHIFT;                       // out of the dash
					bits |= b;
					g_aiLogA75 = g_aiBotSt == 2 ? 125 : 123;
				}
			}
			// 12/03 (owner, test, 4th): between two B-Bs (a move still playing, nothing else to do) the lever stays at the target too, no Shift (a75 = 209)
			if (kTestBB && cbPat < 0 && cntMode == 0 && attack && found && !evOn && !tgtInvul && g_aiBotSt == 0 && !grabbing && !grabbed && myCat != 0x08 && !specRun)
			{
				const float vx = ex - px, vz = ez - pz, tf = vx * fx + vz * fz, tr = vx * (-fz) + vz * fx, th = 0.38f * sqrtf(bestd);
				bits &= ~(DIRS | 0x0F);
				if (tf > th) bits |= UP; else if (tf < -th) bits |= DOWN;
				if (tr > th) bits |= RIGHT; else if (tr < -th) bits |= LEFT;
				g_aiLogA75 = 209;
			}
			// 12/03 (owner): closing in to 1.5 for the usual combo (cntMode 5)
			if (cntMode == 5 && cbPat < 0)
			{
				const float vx = ex - px, vz = ez - pz, tf = vx * fx + vz * fz, tr = vx * (-fz) + vz * fx, th = 0.38f * sqrtf(bestd);
				bits &= ~(DIRS | 0x0F);
				if (tf > th) bits |= UP; else if (tf < -th) bits |= DOWN;
				if (tr > th) bits |= RIGHT; else if (tr < -th) bits |= LEFT;
				static UINT32 slF = 0;                                        // sliding out of a dash on the way in: Shift for a frame ends it
				if (kNewEv && myCat == 0x10 && (slF == g_ppcTraceFrame || g_ppcTraceFrame - slF > 4u)) { slF = g_ppcTraceFrame; bits |= SHIFT; }
				g_aiLogA75 = 196;
			}
			// 12/03 (owner): judging within 1.5 of it (cntMode 1, 15 frames at most), Shift held
			if (cntMode == 1 && cbPat < 0 && !testAim)
			{
				bits &= ~(DIRS | 0x0F); bits |= SHIFT;
				g_aiLogA75 = 192;
			}
			// 11/25 (owner, 13th, from before today): the first frame in range while moving at dash speed: 80% Shift alone 4 frames
			// (the dash stopped, a75 = 120), 20% B+C 4 frames with the lever kept (the dash attack, a75 = 132; not holding a thing
			// or with the target down / invincible).
			if (ds3Mode == 1 && !dashAtk && !dashStop)          // 11/30: keep dashing at the target (lever at it)
			{
				const float vx = ex - px, vz = ez - pz;
				const float fwd = vx * g_stFx + vz * g_stFz, rgt = vx * (-g_stFz) + vz * g_stFx, th = 0.38f * sqrtf(vx * vx + vz * vz);
				UINT8 lv = 0;
				if (fwd > th) lv |= UP; else if (fwd < -th) lv |= DOWN;
				if (rgt > th) lv |= RIGHT; else if (rgt < -th) lv |= LEFT;
				if (lv) { bits = (UINT8) ((bits & ~DIRS) | lv); ds3Lever = lv; }
				g_aiLogA75 = 148;
			}
			else if (ds3Mode == 2 && !dashAtk && !dashStop)     // 11/30: the lever neutral
			{
				bits &= ~DIRS; ds3Lever = 0xFF; g_aiLogA75 = 149;
			}
			if (dashAtk)
			{
				// 11/30 (owner): "the dash attack does not come out" - the logs had B+C with the lever neutral (the in-range
				// steering lets go of it, which ends the dash). Now the lever is pushed at the target (camera-relative 8 ways)
				// with B+C, and it is put back over everything at the end (dashAtkBits).
				const float vx = ex - px, vz = ez - pz;
				const float fwd = vx * g_stFx + vz * g_stFz, rgt = vx * (-g_stFz) + vz * g_stFx, th = 0.38f * sqrtf(vx * vx + vz * vz);
				UINT8 lv = 0;
				if (fwd > th) lv |= UP; else if (fwd < -th) lv |= DOWN;
				if (rgt > th) lv |= RIGHT; else if (rgt < -th) lv |= LEFT;
				bits = (UINT8) ((lv ? lv : (bits & DIRS)) | BEAT | CHG);
				dashAtkBits = bits; g_aiLogA75 = 132;
			}
			else if (dashStop) { bits &= ~(DIRS | 0x0F); bits |= SHIFT; g_aiLogA75 = 120; }
			// 11/25 (owner): the target down and in the air (mot_kind down 0x00020000 + air 0x08000000, not muteki) within 2:
			// b-b repeated (B 3 frames on, 3 off) for as long as it stays so, no combo. Any height. Not in a hold / grab special.
			// The lever is left as it is. a75 = 137.
			{
				bool jug = false;
				if (!kTestBB && found && tSlot >= (int) estart && tSlot < 20 && bestd < AI_ENG_IN2 && !grabbing && !grabbed && !specRun)
				{
					const UINT32 jk = *(const UINT32 *) &ram[0x1A0000 + (unsigned) tSlot * 0x4000 + 0x44];
					jug = (jk & 0x00020000u) && (jk & 0x08000000u) && !(jk & 0x00000001u);
				}
				static UINT32 jugF = 0; static bool jugPrev = false;
				// 11/30 (owner): at the start of each b-b round, 10%: C+J held 30 frames, let go, 15 frames later B (15 frames),
				// then the b-b rounds again (a75 = 147). Off as soon as the target is no longer down in the air.
				static bool jugSp = false; static UINT32 jugSpF = 0;
				if (jug && !jugPrev) { jugF = g_ppcTraceFrame; jugSp = false; }
				jugPrev = jug;
				if (!jug) jugSp = false;
				if (jug)
				{
					bits &= ~0x0F; cbPat = -1;
					if (!jugSp && (g_ppcTraceFrame - jugF) % 35u == 0u && (rand() % 100) < 10) { jugSp = true; jugSpF = g_ppcTraceFrame; }
					if (jugSp)
					{
						const UINT32 e = g_ppcTraceFrame - jugSpF;
						if (e < 30u) bits |= CHG | JUMP;                 // C+J 30 frames
						else if (e >= 45u && e < 60u) bits |= BEAT;      // let go 15, then B 15
						if (e >= 59u) { jugSp = false; jugF = g_ppcTraceFrame + 1; }   // the b-b rounds again
						g_aiLogA75 = 147;
					}
					else
					{
						const unsigned jp = (g_ppcTraceFrame - jugF) % 35u; if (jp < 5u || (jp >= 15u && jp < 20u)) bits |= BEAT;   // 11/25: b(5)-(10)-b(5)-(15), 35 frames a round
						g_aiLogA75 = 137;
					}
				}
			}
			// 11/25 (owner): the downed target we kept (g_aiDnKeep) gets up (rise 0x00010000) - see the 12/01 note below.
			{
				bool rise = false, riseOnMe = false;
				if (found && tSlot >= (int) estart && tSlot < 20)
				{
					const UINT32 rr = 0x1A0000 + (unsigned) tSlot * 0x4000;
					rise = (*(const UINT32 *) &ram[rr + 0x44] & 0x00010000u) && SpkEnemyLive(ram, rr);
					// 11/25 (owner, 3rd): only one within 2 of us that is after us (its +0x32E4 is our Rob) starts the C hold
					riseOnMe = bestd < 4.0f && (*(const UINT32 *) &ram[rr + 0x32E4] & 0x7FFFFF) == (rob & 0x7FFFFF);
				}
				// 12/01 (owner): the C + Shift charge (a75 138 / 146 / 139) is gone - at the first rise frame (kept downed target,
				// within 2, after us) combo 6 starts (g_aiForceC6, next frame). Once a rise; a new rise can start it again.
				static bool rcPrev = false;
				const bool can = !grabbing && !grabbed && !specRun;
				const bool go = rise && riseOnMe && g_aiDnKeep && can;
				if (go && !rcPrev) { g_aiForceC6 = true; g_aiLogA75 = 138; }
				rcPrev = rise;
			}
			// 11/25 (owner, from before today): holding a thing and our target within 10: B+C (6 frames) = throw it, facing it
			// (within 30 degrees, when the facing is known). At most every 30 frames. Not in a grab special, a hold, or the bonus
			// stage (area 83 has its own throws). a75 = 95.
			{
				static UINT32 thrUntil = 0, thrNext = 0;
				const int hpT = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2];
				if (!kTestBB && found && bestd < 100.0f && hpT > 0 && !grabbing && !grabbed && !specRun && ram[0x10402D ^ 3] != 83 &&
				    g_ppcTraceFrame >= thrNext && (!fcKnown || faceErr < AI_FACE30) && SpikeoutHolding(ram, rob))
				{ thrUntil = g_ppcTraceFrame + 6; thrNext = g_ppcTraceFrame + 30; cbPat = -1; }
				if (g_ppcTraceFrame < thrUntil) { bits &= ~0x0F; bits |= BEAT | CHG; g_aiLogA75 = 95; }
			}
			// 11/25 (owner, 12 boss): the charge from behind a boss (from before today, 11/21-11/24). Our target is a boss
			// (class 4+), alive, within 2.5, same level (1.5 in y); we face it within 15 degrees (own angle Rob +0x2A vs the angle
			// to its object, +0x3260 + 2 * obj) and are outside its front 90 degrees each side (its angle +0x2A vs its angle to us);
			// it is not down / invincible (mot_kind 0x00028001, +0x3F22) / dizzy (0x00000800). Shift + C held 60 frames,
			// the lever toward it while further than 1 (a75 = 170), then let go (10 frames, a75 = 172). 30 frames between.
			// It turns to us (we are in its front 90 degrees) while C is held: C let go that frame, done (a75 = 173).
			// Not grabbing / held / in a grab special.
			{
				static UINT32 bcF = 0, bcEnd = 0; static int bcSlot = -1; static bool bcOn = false;
				const int hpB = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2];
				const unsigned BC_HOLD = 60u;
				if (!kTestBB && !bcOn && !g_aiRiseHold && found && tSlot >= (int) estart && tSlot < 20 && !grabbing && !grabbed && !specRun && hpB > kLowHp &&   // 12/02 (owner): not at HP 150 or less (was > 0)
				    bestd < 6.25f && g_ppcTraceFrame - bcEnd >= 30u)
				{
					const UINT32 br = 0x1A0000 + (unsigned) tSlot * 0x4000;
					const UINT32 bk = *(const UINT32 *) &ram[br + 0x44];
					const bool bBoss = ram[(br + 0x73) ^ 3] >= 4 && SpkEnemyLive(ram, br);
					const bool level = fabsf(*(const float *) &ram[br + 0x384] - *(const float *) &ram[rob + 0x384]) < 1.5f;
					float myErr = 3.2f, backErr = 0.0f;
					const unsigned bo = ram[(br + 0x72) ^ 3], mo = ram[(rob + 0x72) ^ 3];
					if (bo < 20) { const UINT16 tA = *(const UINT16 *) &ram[(rob + 0x3260 + 2 * bo) ^ 2], myA = *(const UINT16 *) &ram[(rob + 0x2A) ^ 2];
					               myErr = fabsf((float) (INT16) (UINT16) (myA - tA)) * (6.2831853f / 65536.0f); }
					if (mo < 20) { const UINT16 uA = *(const UINT16 *) &ram[(br + 0x3260 + 2 * mo) ^ 2], bA = *(const UINT16 *) &ram[(br + 0x2A) ^ 2];
					               backErr = fabsf((float) (INT16) (UINT16) (bA - uA)) * (6.2831853f / 65536.0f); }
					if (bBoss && level && myErr < 0.2618f && backErr > 1.5708f &&
					    !(bk & 0x00028801u))   // 11/25 (owner): invincible = MUT (mot_kind 0x1) only, the +0x3F22 timer not looked at
					{ bcOn = true; bcF = g_ppcTraceFrame; bcSlot = tSlot; }
				}
				if (bcOn && (g_ppcTraceFrame < g_aiBossDashUntil || grabbing || grabbed || specRun || hpB <= 0 || tSlot != bcSlot)) { bcOn = false; bcEnd = g_ppcTraceFrame; }
				if (bcOn && bcSlot >= 0 && g_ppcTraceFrame - bcF < BC_HOLD)   // it turned to us: let go now
				{
					const UINT32 tr = 0x1A0000 + (unsigned) bcSlot * 0x4000;
					const unsigned mo = ram[(rob + 0x72) ^ 3];
					if (mo < 20)
					{
						const UINT16 uA = *(const UINT16 *) &ram[(tr + 0x3260 + 2 * mo) ^ 2], bA = *(const UINT16 *) &ram[(tr + 0x2A) ^ 2];
						if (fabsf((float) (INT16) (UINT16) (bA - uA)) * (6.2831853f / 65536.0f) <= 1.5708f)
						{
							bcOn = false; bcEnd = g_ppcTraceFrame;
							bits &= ~(DIRS | 0x0F); cbPat = -1; g_aiLogA75 = 173;
						}
					}
				}
				if (bcOn)
				{
					const unsigned be = g_ppcTraceFrame - bcF;
					bits &= ~(DIRS | 0x0F); cbPat = -1;
					if (be < BC_HOLD)
					{
						bits |= CHG | SHIFT; g_aiLogA75 = 170;
						if (bestd > 1.0f && bcSlot >= 0)
						{
							const UINT32 tr = 0x1A0000 + (unsigned) bcSlot * 0x4000;
							const float vx = *(const float *) &ram[tr + 0x380] - px, vz = *(const float *) &ram[tr + 0x388] - pz;
							const float fw = vx * fx + vz * fz, rg = vx * (-fz) + vz * fx, th = 0.38f * sqrtf(vx * vx + vz * vz);
							UINT8 tw = 0;
							if (fw > th) tw |= UP; else if (fw < -th) tw |= DOWN;
							if (rg > th) tw |= RIGHT; else if (rg < -th) tw |= LEFT;
							bits |= tw ? tw : UP;
						}
					}
					else if (be < BC_HOLD + 10u) g_aiLogA75 = 172;   // let go: the charge attack comes out
					else { bcOn = false; bcEnd = g_ppcTraceFrame; }
				}
			}
			// 11/25 (owner): a boss after us (its +0x32E4 is our Rob; any distance) turns MUT (muteki 0x1) or ATK (attack 0x00800000):
			// go round it, dashing (no Shift, no buttons; it replaces the dash straight away). The side is picked once at the start:
			//   1. the side we are on - the shorter way round to its back (its facing from +0x2A against its angle to us,
			//      +0x3260 + 2 * our object, turned into the world with s_yangSign as for the back grab);
			//   2. right in front of it (within 15 degrees): the side with fewer other enemies within 3 of us;
			//   3. still even (or s_yangSign not learned): by node (odd + / even -, atan2 turns);
			//   4. a wall one step ahead on that side (SpikeoutAvoidWall) and none on the other: the other side.
			// Every frame the lever goes to the point 0.6 rad further round on a circle round it, radius max(distance, 3); the
			// dash taps first (3 off, 3 on, 3 off, then held). Ends after 30 frames, at its back (150+ degrees off its front), once
			// its ATK and MUT are both off (from frame 9), or in a hold / held. a75 = 140 (+), 141 (-). Stops the charge from behind.
			{
				static UINT32 bdF = 0, bdUntil = 0; static int bdSlot = -1, bdDir = 1; static bool bdPrevAtk[20] = { false };
				bool startD = false; int atkBoss = -1;
				for (unsigned e = estart; e < 20; e++)
				{
					const UINT32 er = 0x1A0000 + e * 0x4000;
					bool atkNow = false;
					if (SpkEnemyLive(ram, er) && ram[(er + 0x73) ^ 3] >= 4 &&
					    (*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) == (rob & 0x7FFFFF))
						atkNow = (*(const UINT32 *) &ram[er + 0x44] & (cntAllowed ? 0x00000001u : 0x00800001u)) != 0 || (!kNewEv && !cntAllowed && SpkEnemyAtkSoon(ram, er));   /* 12/03 (owner): its attacks are stepped back from only as far as they reach (cntMode), MUT as before */   // MUT or ATK (11/25), 12/03 (owner): or about to attack
					if (atkNow && !bdPrevAtk[e] && atkBoss < 0)
					{
						const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
						if (qx * qx + qz * qz < 16.0f && !lowEsc && !g_selfInv) atkBoss = (int) e;   // 12/02 (owner): within 3 only (12/02 owner, 28th: 4), not while getting away at low HP
					}
					bdPrevAtk[e] = atkNow;
				}
				if (!kNewEv && atkBoss >= 0 && !grabbing && !grabbed && g_ppcTraceFrame >= bdUntil) startD = true;   // test: SpkEvadeAll instead
				const unsigned myObjB = ram[(rob + 0x72) ^ 3];
				if (startD)
				{
					bdF = g_ppcTraceFrame; bdUntil = g_ppcTraceFrame + 30; bdSlot = atkBoss;
					const UINT32 br = 0x1A0000 + (unsigned) bdSlot * 0x4000;
					const float bx = *(const float *) &ram[br + 0x380], bz = *(const float *) &ram[br + 0x388];
					const float aMe = atan2f(pz - bz, px - bx);
					int dir = 0;
					if (s_yangSign && myObjB < 20)
					{
						const INT16 itErr = (INT16) (UINT16) (*(const UINT16 *) &ram[(br + 0x2A) ^ 2] - *(const UINT16 *) &ram[(br + 0x3260 + 2 * myObjB) ^ 2]);
						if (abs((int) itErr) >= 0x0AAB)                       // 1. the shorter way to its back
						{
							float df = (float) s_yangSign * ((float) itErr * (6.2831853f / 65536.0f) + 3.14159265f);
							while (df > 3.14159265f) df -= 6.2831853f; while (df < -3.14159265f) df += 6.2831853f;
							dir = df > 0.0f ? 1 : -1;
						}
					}
					if (dir == 0)                                           // 2. in front: fewer enemies within 3 of us
					{
						int nPos = 0, nNeg = 0;
						for (unsigned e = estart; e < 20; e++)
						{
							if ((int) e == bdSlot) continue;
							const UINT32 er = 0x1A0000 + e * 0x4000;
							if (!SpkEnemyLive(ram, er)) continue;
							const float ox = *(const float *) &ram[er + 0x380], oz = *(const float *) &ram[er + 0x388];
							if ((ox - px) * (ox - px) + (oz - pz) * (oz - pz) >= 9.0f) continue;
							float da = atan2f(oz - bz, ox - bx) - aMe;
							while (da > 3.14159265f) da -= 6.2831853f; while (da < -3.14159265f) da += 6.2831853f;
							if (da > 0.0f) nPos++; else nNeg++;
						}
						if (nPos != nNeg) dir = nPos < nNeg ? 1 : -1;
						else dir = (node & 1) ? 1 : -1;                     // 3. by node
					}
					{                                                       // 4. a wall one step ahead on that side only: the other
						const float dd = sqrtf((px - bx) * (px - bx) + (pz - bz) * (pz - bz)), R = dd > 3.0f ? dd : 3.0f;
						float awx = 0.0f, awz = 0.0f;
						const bool wA = SpikeoutAvoidWall(ram, px, py, pz, bx + R * cosf(aMe + 0.6f * dir), bz + R * sinf(aMe + 0.6f * dir), &awx, &awz);
						const bool wB = SpikeoutAvoidWall(ram, px, py, pz, bx + R * cosf(aMe - 0.6f * dir), bz + R * sinf(aMe - 0.6f * dir), &awx, &awz);
						if (wA && !wB) dir = -dir;
					}
					bdDir = dir;
				}
				if (g_ppcTraceFrame < bdUntil && (grabbing || grabbed || g_selfInv)) bdUntil = 0;   // 12/02 (owner, a): not while invincible after getting up
				if (g_ppcTraceFrame < bdUntil && bdSlot >= 0)
				{
					const UINT32 br = 0x1A0000 + (unsigned) bdSlot * 0x4000;
					const unsigned de = g_ppcTraceFrame - bdF;
					const UINT32 bk = *(const UINT32 *) &ram[br + 0x44];
					bool atBack = false;
					if (myObjB < 20)
					{
						const INT16 itErr = (INT16) (UINT16) (*(const UINT16 *) &ram[(br + 0x2A) ^ 2] - *(const UINT16 *) &ram[(br + 0x3260 + 2 * myObjB) ^ 2]);
						atBack = abs((int) itErr) >= 0x8000 - 0x1555;      // within 30 degrees of its back
					}
					const bool alive = SpkEnemyLive(ram, br);
					const float bx2 = *(const float *) &ram[br + 0x380] - px, bz2 = *(const float *) &ram[br + 0x388] - pz;
					(void) atBack;   // 12/02 (owner): no longer going round it - ends at 3 from it instead of at its back
					if (!alive || bx2 * bx2 + bz2 * bz2 >= 25.0f || ((kTestBB || de >= 9) && !(bk & 0x00800001u) && (kTestBB || !SpkEnemyAtkSoon(ram, br)))) bdUntil = 0;   // 12/02 (owner, 28th): to 5 (was 3)
				}
				g_aiBossDashUntil = bdUntil;
				if (g_ppcTraceFrame < bdUntil && bdSlot >= 0)
				{
					const UINT32 br = 0x1A0000 + (unsigned) bdSlot * 0x4000;
					const float bx = *(const float *) &ram[br + 0x380], bz = *(const float *) &ram[br + 0x388];
					const float a = atan2f(pz - bz, px - bx);   // 12/02 (owner): straight away from it to 3 (was round it, 0.6 rad on)
					const float vx = bx + 5.0f * cosf(a) - px, vz = bz + 5.0f * sinf(a) - pz;   // 12/02 (owner, 28th): 5 out
					const float fw = vx * fx + vz * fz, rg = vx * (-fz) + vz * fx, th = 0.38f * sqrtf(vx * vx + vz * vz);
					UINT8 aw = 0;
					if (fw > th) aw |= UP; else if (fw < -th) aw |= DOWN;
					if (rg > th) aw |= RIGHT; else if (rg < -th) aw |= LEFT;
					if (!aw) aw = DOWN;
					const unsigned de = g_ppcTraceFrame - bdF;
					bits &= ~(DIRS | 0x0F); cbPat = -1;
					(void) de; bits |= aw | SHIFT;   // 12/02 (owner, from the logs): round it walking with Shift held (was the dash taps 3 off / 3 on / 3 off, held)
					g_aiLogA75 = bdDir > 0 ? 140 : 141;
				}
			}
			// 12/03 (owner): stepping back out of the attack's reach (2), holding outside it (4), going in after it (3). Over the moves
			// above, under the downed boss / holds / specials below.
			if (((cntMode >= 2 && cntMode <= 4) || cntMode == 6) && g_ppcTraceFrame >= g_aiBossDashUntil)
			{
				float vx = 0.0f, vz = 0.0f; bool circ = false;
				// round it: the side we are already on (the shorter way off its front), kept while it lasts; within 10 degrees of its
				// front the side with fewer enemies. Not into a wall, a drop or another standing enemy; both sides shut: as before.
				if ((cntMode == 2 || cntMode == 4) && cntSl >= 0)
				{
					static int cSl = -1; static float cSd = 1.0f; static UINT32 cF = 0;
					const UINT32 er = 0x1A0000 + (unsigned) cntSl * 0x4000;
					const float qx = *(const float *) &ram[er + 0x380], qz = *(const float *) &ram[er + 0x388];
					const float yw = (float) (short) *(const UINT16 *) &ram[(er + 0x2A) ^ 2] * (3.14159265f / 32768.0f), efx = -sinf(yw), efz = -cosf(yw);
					const float ox = px - qx, oz = pz - qz, d = sqrtf(ox * ox + oz * oz) + 1e-4f;
					const bool cFn = FloorNavBuild(ram); const float cFeet = py - FN_BODY;
					if (cSl != cntSl || g_ppcTraceFrame - cF > 10u)                  // a new one: which side (+1: from its front x towards z)
					{
						const float cr = (efx * oz - efz * ox) / d;
						if (fabsf(cr) >= 0.174f) cSd = cr > 0.0f ? 1.0f : -1.0f;
						else
						{
							int nP = 0, nM = 0;
							for (unsigned e = estart; e < 20; e++)
							{
								const UINT32 e2 = 0x1A0000 + e * 0x4000;
								if ((int) e == cntSl || !SpkEnemyLive(ram, e2)) continue;
								const float wx = *(const float *) &ram[e2 + 0x380] - px, wz = *(const float *) &ram[e2 + 0x388] - pz;
								if (wx * wx + wz * wz >= 16.0f) continue;
								if (ox * wz - oz * wx > 0.0f) nP++; else nM++;
							}
							cSd = nP != nM ? (nP < nM ? 1.0f : -1.0f) : (node & 1) ? 1.0f : -1.0f;
						}
						cSl = cntSl;
					}
					cF = g_ppcTraceFrame;
					const float w = d < 2.0f ? 0.6f : 0.0f;                           // nearer than 2: outwards too
					for (int k = 0; k < 2 && !circ; k++)
					{
						const float sd = k ? -cSd : cSd;
						float dx = (-oz * sd + ox * w) / d, dz = (ox * sd + oz * w) / d; const float l = sqrtf(dx * dx + dz * dz); dx /= l; dz /= l;
						const float gx = px + dx, gz = pz + dz; float wx = 0.0f, wz = 0.0f; bool blocked;
						if (cFn)
						{
							blocked = FnSegBlocked(ram, px, pz, gx, gz, cFeet, FN_PAD);
							if (!blocked) { const int fn = SpikeoutFloorUnder(ram, gx, gz, cFeet); blocked = fn >= 0 && fabsf(g_fn.y[fn] - cFeet) > FN_STEP * 2.0f; }
						}
						else blocked = SpikeoutAvoidWall(ram, px, py, pz, gx, gz, &wx, &wz);
						for (unsigned e = estart; e < 20 && !blocked; e++)
						{
							const UINT32 e2 = 0x1A0000 + e * 0x4000;
							if ((int) e == cntSl || !SpkEnemyLive(ram, e2) || (*(const UINT32 *) &ram[e2 + 0x44] & 0x00028000u)) continue;
							const float ux = *(const float *) &ram[e2 + 0x380] - gx, uz = *(const float *) &ram[e2 + 0x388] - gz;
							if (ux * ux + uz * uz < 1.0f && fabsf(*(const float *) &ram[e2 + 0x384] - py) < 2.0f) blocked = true;
						}
						if (!blocked) { circ = true; vx = dx; vz = dz; cSd = sd; }
					}
				}
				if (circ) {}
				else if (cntMode == 3) { vx = ex - px; vz = ez - pz; }
				else if (cntMode == 2 || cntMode == 4 || cntMode == 6)   // 12/03 (owner: not one frame of waiting): 4 no longer stands when it can not go round
				{
					float l = sqrtf(cntX * cntX + cntZ * cntZ);
					if (l < 1e-4f) { cntX = 1.0f; cntZ = 0.0f; l = 1.0f; }
					const float a0 = atan2f(cntZ, cntX);
					static const float turn[5] = { 0.0f, 0.7854f, -0.7854f, 1.5708f, -1.5708f };   // a wall behind: the first free side
					float a = a0;
					// 12/03: the walls on the line itself and the drops (SpikeoutAvoidWall skips walls this near the goal)
					const bool cFn = FloorNavBuild(ram); const float cFeet = py - FN_BODY;
					for (int k = 0; k < 5; k++)
					{
						const float gx = px + cosf(a0 + turn[k]), gz = pz + sinf(a0 + turn[k]);
						float wx = 0.0f, wz = 0.0f; bool blocked;
						if (cFn)
						{
							blocked = FnSegBlocked(ram, px, pz, gx, gz, cFeet, FN_PAD);
							if (!blocked) { const int fn = SpikeoutFloorUnder(ram, gx, gz, cFeet); blocked = fn >= 0 && fabsf(g_fn.y[fn] - cFeet) > FN_STEP * 2.0f; }
						}
						else blocked = SpikeoutAvoidWall(ram, px, py, pz, gx, gz, &wx, &wz);
						if (!blocked) { a = a0 + turn[k]; break; }
					}
					vx = cosf(a); vz = sinf(a);
				}
				bits &= ~(DIRS | 0x0F); cbPat = -1;
				ds3Mode = 0; ds3Lever = 0; dashAtkBits = 0;   // 12/03: the dash at it (its lever is put back at the end) ends here
				const float tf = vx * fx + vz * fz, tr = vx * (-fz) + vz * fx, th = 0.38f * sqrtf(vx * vx + vz * vz);
				if (tf > th) bits |= UP; else if (tf < -th) bits |= DOWN;
				if (tr > th) bits |= RIGHT; else if (tr < -th) bits |= LEFT;
				if (fpOn && fpDash) { const UINT32 de = g_ppcTraceFrame - fpStart; if (de < 3 || (de >= 6 && de < 9)) bits &= ~DIRS; }   // the dash taps
				if (cntMode != 3 && cntMode != 6) bits |= SHIFT;   // 6: running
				g_aiLogA75 = circ ? 204 : cntMode == 6 ? 199 : cntMode == 2 ? 193 : cntMode == 4 ? 194 : 195;
			}
			// 11/25 (owner): our downed boss (g_aiBossDownSlot, see the target search). Waiting for it (no other enemy within 2):
			// stand - no lever, no buttons (a75 = 142). It starts getting up (rise 0x00010000) while we were waiting: dash straight
			// away from it 30 frames, no Shift, no buttons - the lever away: 3 off, 3 on, 3 off, then held (a75 = 143); its get-up
			// is nearly always MUT. Not in a hold / held. It wins over the going round (above) and stops the charge from behind.
			{
				static UINT32 rdF = 0, rdUntil = 0; static int rdSlot = -1; static bool rdPrevRise = false, rdWasWait = false;
				bool riseNow = false;
				if (g_aiBossDownSlot >= 0)
					riseNow = (*(const UINT32 *) &ram[0x1A0000 + (unsigned) g_aiBossDownSlot * 0x4000 + 0x44] & 0x00010000u) != 0;
				if (riseNow && !rdPrevRise && rdWasWait && !grabbing && !grabbed) { rdF = g_ppcTraceFrame; rdUntil = g_ppcTraceFrame + 30; rdSlot = g_aiBossDownSlot; }
				rdPrevRise = riseNow;
				rdWasWait = g_aiBossDownWait;
				if (g_ppcTraceFrame < rdUntil && (grabbing || grabbed)) rdUntil = 0;
				if (g_ppcTraceFrame < rdUntil && rdSlot >= 0)
				{
					if (rdUntil > g_aiBossDashUntil) g_aiBossDashUntil = rdUntil;
					const UINT32 br = 0x1A0000 + (unsigned) rdSlot * 0x4000;
					const float vx = px - *(const float *) &ram[br + 0x380], vz = pz - *(const float *) &ram[br + 0x388];   // away from it
					const float fw = vx * fx + vz * fz, rg = vx * (-fz) + vz * fx, th = 0.38f * sqrtf(vx * vx + vz * vz);
					UINT8 aw = 0;
					if (fw > th) aw |= UP; else if (fw < -th) aw |= DOWN;
					if (rg > th) aw |= RIGHT; else if (rg < -th) aw |= LEFT;
					if (!aw) aw = DOWN;
					const unsigned de = g_ppcTraceFrame - rdF;
					bits &= ~(DIRS | 0x0F); cbPat = -1;
					if ((de >= 3 && de < 6) || de >= 9) bits |= aw;
					g_aiLogA75 = 143;
				}
				else if (g_aiBossDownWait && found && tSlot == g_aiBossDownSlot && !grabbing && !grabbed &&   // 12/29: on our floor; on another one: the usual way to it (floor path, stairs)
				         fabsf(*(const float *) &ram[0x1A0000 + (unsigned) tSlot * 0x4000 + 0x1ACC] - *(const float *) &ram[rob + 0x1ACC]) <= AI_HEIGHT_GAP)
				{
					// 11/25 (owner, 2nd): once each time we start waiting on it: Shift held, the lever once round clockwise (right,
					// down, left, up, 6 frames each, after 2 frames of Shift alone) + B on the up (its frames 2-5), then Shift let
					// go (a75 = 144); after that stand (a75 = 142).
					// 12/29 (owner): not at the start of the wait but once we are there (within 2.3, where the going round starts).
					static int wtSlot = -1; static UINT32 wtF = 0, wtLastF = 0; static bool wtThere = false;
					if (wtSlot != g_aiBossDownSlot || g_ppcTraceFrame - wtLastF > 2u) { wtSlot = g_aiBossDownSlot; wtThere = false; }
					if (!wtThere && (px - ex) * (px - ex) + (pz - ez) * (pz - ez) <= 2.3f * 2.3f) { wtThere = true; wtF = g_ppcTraceFrame; }
					wtLastF = g_ppcTraceFrame;
					const unsigned TN = 2u, TD = 3u, TR = TN + 4u * TD;   // 12/02 (owner): 3 frames each (was 6)
					static const UINT8 RW[4] = { 0x40 /*RIGHT*/, 0x10 /*DOWN*/, 0x80 /*LEFT*/, 0x20 /*UP*/ };
					const unsigned e = wtThere ? g_ppcTraceFrame - wtF : TR;
					const UINT8 ownWay = bits & DIRS;   // 12/29: the AI's own way to it (round walls)
					bits &= ~(DIRS | 0x0F); cbPat = -1;
					if (e < TR)
					{
						bits |= SHIFT;
						if (e >= TN)
						{
							const unsigned r = e - TN;
							bits |= RW[r / TD];
							if (r >= 3u * TD) bits |= BEAT;   // 12/02 (owner): B with the up (all its 3 frames)
						}
						g_aiLogA75 = 144;
					}
					else
					{
						// 12/03 (owner: it just stood there): not standing any more - further than 2.3 (12/29; was 2.8): walk up to it; nearer: Shift round it,
						// 2 away (12/29 the owner; was 2.3 - nothing hits it while it lies). The other way round at a wall or a drop; both shut: away from it. a75 = 208.
						static float wSd = 1.0f;
						const float ox = px - ex, oz = pz - ez, d = sqrtf(ox * ox + oz * oz) + 1e-4f;
						const bool wFn = FloorNavBuild(ram); const float wFeet = py - FN_BODY;
						const float w = d < 1.9f ? 0.5f : d > 2.1f ? -0.5f : 0.0f;
						bool go = false; float vx = 0.0f, vz = 0.0f;
						for (int k = 0; k < 2 && !go; k++)
						{
							const float sd = k ? -wSd : wSd;
							vx = d > 2.3f ? -ox / d : (-oz * sd + ox * w) / d; vz = d > 2.3f ? -oz / d : (ox * sd + oz * w) / d;
							go = true;
							if (wFn)
							{
								go = !FnSegBlocked(ram, px, pz, px + vx, pz + vz, wFeet, FN_PAD);
								if (go) { const int fn = SpikeoutFloorUnder(ram, px + vx, pz + vz, wFeet); go = fn < 0 || fabsf(g_fn.y[fn] - wFeet) <= FN_STEP * 2.0f; }
							}
							if (go) wSd = sd;
						}
						const bool own = !go && d > 2.3f && ownWay;                  // 12/29: a wall on the straight way to it - the AI's own way there
						if (!go) { vx = ox / d; vz = oz / d; }                       // both ways shut: away from it, no standing
						if (own) bits |= ownWay;
						else
						{
							const float tf = vx * fx + vz * fz, tr = vx * (-fz) + vz * fx, th = 0.38f * sqrtf(vx * vx + vz * vz);
							if (tf > th) bits |= UP; else if (tf < -th) bits |= DOWN;
							if (tr > th) bits |= RIGHT; else if (tr < -th) bits |= LEFT;
							if (d <= 2.3f) bits |= SHIFT;
						}
						g_aiLogA75 = 208;
					}
				}
			}
			// 11/25 (owner): the old grab handling brought back (from before the 11/25 reset) - its specials (grabSpecial, above):
			// B+C+J mashed 60 frames (4 on / 4 off), again 3 s after the start at the earliest.
			{
				static UINT32 specUntil = 0;
				const int hpNow = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2];
				if (grabSpecial && hpNow > 0 && g_ppcTraceFrame >= g_aiSpecNext) { specUntil = g_ppcTraceFrame + 60; g_aiSpecNext = g_ppcTraceFrame + 180; g_aiSpecOkUntil = g_ppcTraceFrame + 64; }
				if (g_ppcTraceFrame < specUntil) { bits &= ~0x0F; if (((specUntil - g_ppcTraceFrame) % 8u) >= 4u) bits |= BEAT | CHG | JUMP; }
			}
			// Grabs (11/10, 2nd try): dashing away did nothing - a bot holding an ally (04) kept 02 for good, both
			// "dashing". Held: mash out - the lever round the 4 ways (4 frames each) and Beat 4 on / 4 off. Holding an
			// ally: let go with a throw - lever forward + Beat 4 on / 4 off.
			static UINT32 bhF = 0; static bool bhPrev = false;
			if (grabBossHold && !bhPrev) bhF = g_ppcTraceFrame;   // 11/21: a boss's hold on us just started
			bhPrev = grabBossHold;
			if (grabEsc)
			{
				const UINT8 DIRS4[4] = { UP, RIGHT, DOWN, LEFT };
				bits &= ~(DIRS | 0x0F);
				if (grabBossHold)
				{
					// 11/21 (user): held by a boss - the lever round clockwise (right, down, left, up), 6 frames a way (the
					// timing of the other lever turns), after 2 frames neutral, on and on until the hold ends. No buttons.
					static const UINT8 CWB[4] = { RIGHT, DOWN, LEFT, UP };
					const unsigned be = g_ppcTraceFrame - bhF;
					if (be >= 2u) bits |= CWB[((be - 2u) / 6u) & 3u];
				}
				else if (grabbed)
				{
					bits |= DIRS4[(g_ppcTraceFrame >> 2) & 3];
					if ((g_ppcTraceFrame & 7) < 4) bits |= BEAT;
				}
				else
				{
					// 11/17 (user): holding an ally - lever left, down, right, up (4 frames each) with Beat on the up, round
					// and round until we let go (was: lever forward + Beat 4 on / 4 off).
					const UINT8 ROT4[4] = { LEFT, DOWN, RIGHT, UP };
					const unsigned st = (g_ppcTraceFrame >> 2) & 3;
					bits |= ROT4[st];
					if (st == 3) bits |= BEAT;
				}
				g_aiLogA75 = grabbed ? 71 : 72;
			}
			// Holding an enemy (11/10): Beat twice (knees, 12 frames apart), then from frame 28 a throw - the lever toward
			// another live enemy (the nearest to us, to bowl it over), or forward if there is none - with Beat 4 on / 8
			// off until the hold ends.
			// 11/12 back grab: the grab motion (Rob +0x3C at the hold) tells the side - 1118 front, 749 from behind
			// (mot_kind2 usiro_nage 0x2000), 1287/1289 the sides (grablog.txt). Not from behind: Charge 20 frames (goes
			// round to its back); now from behind: Jump 20 frames, then Beat (4 on / 8 off). The back-hold moves after
			// the jump keep usiro_nage but may drop tsukami, so the sequence runs on while usiro_nage stays (up to 90 f).
			// Still not from behind after the Charge: the old knees + throw.
			{
				static UINT32 gkStart = 0, gkLast = 0; static UINT8 gkDir = 0;
				static int gkPh = 0; static UINT32 gkPhF = 0;   // 1 charging, 2 back: jump, 3 back: beat, 4 knees + throw
				static bool gkSide = false;                     // 11/17: this hold started from a side (C instead of B-B-C)
				int gkMot = (short) *(const UINT16 *) &ram[(rob + 0x3C) ^ 2];
				bool gkBack = gkMot == 749 || (myK2 & 0x00002000u) != 0;
				// 11/13: the lever must stay neutral from the grab until the jump is done. Going round to its back can drop
				// the hold flag for a moment (or put an ally nearer than the enemy): the normal steering then pushed the
				// lever at the enemy and spoilt it. So once a hold has started, keep it (all neutral here) while we hold
				// anyone / usiro_nage is up, or for 20 frames after that; the jump phase always runs its full 40 frames.
				static UINT32 gkSeenF = 0;
				if (grabEnemy || gkBack) gkSeenF = g_ppcTraceFrame;
				// 11/17 (log 15:01): the hold flag drops while the knee plays (own action 0800045E -> 080007B2 / 07B4, the
				// whole hold is action group 08), so the hold was given up 20 frames later - before the C of B-B-C at 24 -
				// and the normal steering (Shift + lever away) ran on while we still held it. A hold we are in keeps going
				// while our own action stays in group 08 (up to the 240-frame cap below).
				if ((*(const UINT32 *) &ram[rob + 0x38] >> 24) == 0x08 && g_ppcTraceFrame - gkLast <= 1 && gkPh >= 1 && gkPh <= 3) gkSeenF = g_ppcTraceFrame;
				bool gkCont = ((gkPh >= 1 && gkPh <= 3) || gkPh == 5) && g_ppcTraceFrame - gkLast <= 1 && g_ppcTraceFrame - gkPhF < 240;
				// 11/14 (user): Linda's special for a BOSS held from the FRONT (mot 1118) - a human's input recorded with InputLog
				// on 00 (inputlog.txt, the 07:42 session, f=278-503, 226 frames, chr 2, area 4), buttons only, lever neutral.
				// Played to the end even when the hold is over (the recording goes on into the moves after it).
				struct GkRun { UINT8 n; UINT8 btn; };
				// 11/14 re-recorded (user: the timing is tight - same frames): inputlog.txt 09:42, grab (mot 1118) at f=2708,
				// played from THAT frame (frame 0 = the first frame of mot 1118, tracked below) to f=2841 (134 frames):
				// B B B (the 3rd with C held), C, C+J (with B), release C. (The 07:42 recording started 12 frames late.)
				// 11/30 (user): Linda holding ANY enemy from the front (mot 1118), frame 0 = the first frame of 1118, lever
				// neutral: 30 -, B 8, 14 -, B 7, 18 -, B 8, 19 -, C 60, C+B+J 8, C 44, release C (00 inputlog f=6252-6444).
				static const GkRun s_lindaBoss[] = {
					{ 30, 0 }, { 8, BEAT }, { 14, 0 }, { 7, BEAT }, { 18, 0 }, { 8, BEAT }, { 19, 0 },
					{ 60, CHG }, { 8, BEAT | CHG | JUMP }, { 44, CHG }, { 1, 0 },
				};
				const unsigned LINDA_BOSS_LEN = 217;   // 11/30: the runs above (C released at 216)
				static int gkPrevMot = -1; static UINT32 gk1118F = 0;   // the frame our motion turned 1118 (the grab)
				if (gkMot == 1118 && gkPrevMot != 1118) gk1118F = g_ppcTraceFrame;
				gkPrevMot = gkMot;
				bool gkLinda = gkPh == 6 && g_ppcTraceFrame - gkLast <= 1 && g_ppcTraceFrame - gkPhF < LINDA_BOSS_LEN;
				bool gkOn = !g_lindaSeqOn && (gkLinda || (!grabSpecial && (grabEnemy || (gkCont && (gkPh == 2 || grabbing || gkBack || (gkPh != 3 && g_ppcTraceFrame - gkSeenF < 20) ||
				                                               (gkPh == 3 && g_ppcTraceFrame - gkPhF < 80))))));   // after the jump: over as soon as the hold is (11/17: but the jump - up to its top and the C there, 80 frames - always)
				if (gkOn)
				{
					// 11/17 (user, log 17:09): the throw failed, we landed, took it from behind again (0800020D -> 02ED,
					// motion 749) and stood there for 250-650 frames - still "after the jump" (76), lever only, no J. Back
					// at a back hold more than 10 frames after the jump (the jump itself is motion 2416): a new hold.
					if (gkPh == 3 && g_ppcTraceFrame - gkPhF > 10 && gkMot == 749) gkLast = 0;
					if (g_ppcTraceFrame - gkLast > 1)   // a new hold (11/13: the input is read several times a frame - the same frame is the same hold, not a new one)
					{
						gkStart = g_ppcTraceFrame; gkDir = 0; gkPh = gkMot == 749 ? 2 : 1; gkPhF = g_ppcTraceFrame;
						gkSide = gkMot == 1287 || gkMot == 1289;   // 11/17: held from a side (grablog.txt motions)
						// Linda (Rob +0x3F00 = 2) holding a boss (class Rob +0x73 >= 4) from the front: her special instead
						bool bossHeld = grabEnemy && grabIdx >= 0 && (unsigned) grabIdx >= (unsigned) pcnt && ram[(0x1A0000 + (unsigned) grabIdx * 0x4000 + 0x73) ^ 3] >= 4;
						(void) bossHeld;   // 11/14 (user): not only bosses any more - any enemy held from the front
						if (false)   // 11/30: Linda's front hold moved to the end of SpikeoutAIInputBits (runs before / over every other hold handling)
						{
							gkPh = 6;
							if (g_ppcTraceFrame - gk1118F < 30) gkPhF = gk1118F;   // count from the frame the grab motion started
						}
					}
					gkLast = g_ppcTraceFrame;
					bits &= ~(DIRS | 0x0F);
					unsigned pe = g_ppcTraceFrame - gkPhF;
					// 11/13 (new logic): not 749 -> mash Charge (3 on / 3 off, lever neutral) to go round to its back;
					// 749 -> mash Jump (3 on / 3 off) until we jump (own mot_kind jump 0x00080000, or the motion leaves 749),
					// at most 60 frames; jumped -> Beat (4 on / 8 off). Lever neutral all the way (DIRS cleared above).
					UINT32 gkMyK1 = *(const UINT32 *) &ram[rob + 0x44];
					if (gkPh == 1)
					{
						// 11/17 (user): held from the front (or a side): B, B, C - 12 frames apart, 4 frames each (the old knee
						// timing) - then wait; once it is a back hold (749) -> Jump (phase 2), then C (phase 3). Not round to
						// its back 20 frames after the C: B, B, C again. (Was: Charge x3, then Beat with the lever in - phase 5.)
						// 11/17 (user, 2nd): held from a side: C alone (4 frames) to go round to its back, then Jump, C. Not round
						// 20 frames after the C: C again.
						// 11/17 (log 16:30): going round to its back takes ~50 frames (own action 0800046B from the front,
						// 08000215 / 08000211 from a side). B-B-C / C started again in it (48 / 24 frames) and that C, read at
						// the back hold (749), made a different move (0800 02FB, motion 763) - the J never came. While going
						// round: nothing pressed, and the count held just after the C so it does not start again.
						const UINT32 gkAct = *(const UINT32 *) &ram[rob + 0x38];
						const int gkCh = SBSetIdx((rob - 0x1A0000) >> 14, ram[(rob + 0x3F00) ^ 3]);
						const bool gkBBB = gkCh == 7 || gkCh == 15;
						const bool gkRound = gkAct == 0x0800046Bu || gkAct == 0x08000215u || gkAct == 0x08000211u;
						if (gkMot == 749) { gkPh = 2; gkPhF = g_ppcTraceFrame; pe = 0; }
						else if (gkRound) { pe = gkSide ? 4 : 28; gkPhF = g_ppcTraceFrame - pe; }   // hands off (a75 74 / 80 stays)
						else if (gkSide) { if (pe < 4) bits |= CHG; else if (pe >= 24) { gkPhF = g_ppcTraceFrame; pe = 0; } }
						else if (gkBBB)
						{
							// 12/29 (owner): Shenlong and Akemi: B, B, B - 12 frames apart, 4 frames each - and that is all: no C, not again
							if (pe < 28 && (pe % 12) < 4) bits |= BEAT;
							else if (pe >= 28 && !grabbing && (gkAct >> 24) != 0x08) { gkPh = 0; gkLast = 0; }   // out of the hold: the usual moves at once
						}
						else if (pe < 4 || (pe >= 12 && pe < 16)) bits |= BEAT;
						else if (pe >= 24 && pe < 28) bits |= CHG;
						else if (pe >= 48) { gkPhF = g_ppcTraceFrame; pe = 0; }   // B, B, C again
					}
					if (gkPh == 2)
					{
						// 11/17 (user): the J came too early (back hold from a side, and from the start) - wait 8 frames after the
						// back hold (749), then hold J down until we jump (was: J 3 on / 3 off from the first frame). At most 60
						// frames of J (68 in all).
						const unsigned GK_J_WAIT = 8;
						if ((gkMyK1 & 0x00080000u) || (gkMot != 749 && pe > 0) || pe >= GK_J_WAIT + 60) { gkPh = 3; gkPhF = g_ppcTraceFrame; pe = 0; }
						else if (pe >= GK_J_WAIT) bits |= JUMP;
					}
					// 11/17 (user): after the jump, C once - 4 frames. 3rd (user): the move comes out only near the top of the
					// jump, not once on the way down. Log 16:42: the jump (0800 0970, motion 2416) sinks for 8 frames, rises
					// from ~10, tops out at ~36-40 (+1.0), lands ~70; C at 4 (on the ground) and at 29-32 (still rising) were
					// read (chg 4) but did nothing. So: our height (Rob +0x384) - once it has risen 0.5+ and stops rising
					// (not above the highest so far), C for 4 frames. No top found: no C.
					static float gkY0 = 0.0f, gkYmax = 0.0f; static UINT32 gkCF = 0, gkYF = 0;
					if (gkPh == 3)
					{
						const float gkY = *(const float *) &ram[rob + 0x384];
						if (pe == 0) { gkY0 = gkY; gkYmax = gkY; gkCF = 0; gkYF = g_ppcTraceFrame; }
						else if (gkYF != g_ppcTraceFrame)          // once a frame (read several times a frame)
						{
							gkYF = g_ppcTraceFrame;
							if (!gkCF && gkYmax > gkY0 + 0.5f && gkY <= gkYmax) gkCF = g_ppcTraceFrame;   // stopped rising: the top
							if (gkY > gkYmax) gkYmax = gkY;
						}
						// 11/17 (user, 5th; human InputLog on 00, 17:18, 7 throws): after J the jump is motion 2416; the human
						// started B or C 9-17 frames into it, every 8-9 frames, and the throw (motion 2564) came at 22-26 -
						// one C at 29+ (or at the top, 38+) was too late. So: C 4 on / 4 off from frame 8 until the throw
						// (2564) or frame 40. The top found above (gkCF) is no longer used for the C.
						(void) gkCF;
						static bool gkThrown = false;
						if (pe == 0) gkThrown = false;
						if (gkMot == 2564) gkThrown = true;
						// 12/03 (owner): B mashed after the jump, else there is no throw (was C, until frame 40). 4 on / 4 off until the throw or landing (~70).
						if (!gkThrown && pe >= 8 && pe < 70 && ((pe - 8) % 8) < 4) bits |= BEAT;
						// 11/17 (user, 4th): the C at the top throws the enemy we hold - the lever may have to say which way.
						// Lever held all through the jump (12/03 owner's order, 2nd): away from the nearest ally, however far (followed
						// until the throw) > no ally: toward the nearest other enemy within 2 > a random one of the 8 ways (world direction, picked once per jump; camera-relative each frame).
						static UINT32 gkTwF = 0; static float gkTwX = 0.0f, gkTwZ = 1.0f; static UINT32 gkTwRng = 0x9E3779B9u;
						if (gkTwF != gkPhF || !gkThrown)
						{
							const bool gkTwNew = gkTwF != gkPhF;
							gkTwF = gkPhF;
							// 1: the nearest ally (player slots, alive, not us), the other way.
							// 2: no ally - the nearest other live enemy; the one we hold (mot_kind2 Rob +0x48 held 0x00100000) is skipped.
							auto nearest = [&](unsigned from, unsigned to, bool skipHeld, float d2, float &vx, float &vz)
							{
								bool got = false;
								for (unsigned s2 = from; s2 < to; s2++)
								{
									const UINT32 ar = 0x1A0000 + s2 * 0x4000;
									if (ar == rob || !(*(const UINT32 *) &ram[ar] & 1) || (short) *(const UINT16 *) &ram[(ar + 0x3F02) ^ 2] <= 0) continue;
									if (skipHeld && (*(const UINT32 *) &ram[ar + 0x48] & 0x00100000u)) continue;
									const float ox = *(const float *) &ram[ar + 0x380] - px, oz = *(const float *) &ram[ar + 0x388] - pz;
									const float q = ox * ox + oz * oz;
									if (q < d2 && q > 1e-4f) { d2 = q; vx = ox; vz = oz; got = true; }
								}
								if (got) { const float inv = 1.0f / sqrtf(d2); vx *= inv; vz *= inv; }
								return got;
							};
							float vx = 0.0f, vz = 0.0f;
							if (nearest(0, estart, false, 1e30f, vx, vz)) { gkTwX = -vx; gkTwZ = -vz; }
							else if (!gkTwNew) {}                                              // enemy / random: picked once per jump
							else if (nearest(estart, 20, true, 4.0f, vx, vz)) { gkTwX = vx; gkTwZ = vz; }   // 12/02 (owner): within 2
							else
							{
								gkTwRng = gkTwRng * 1103515245u + 12345u + node;
								const float a = (float) ((gkTwRng >> 16) & 7) * 0.7853982f;
								gkTwX = sinf(a); gkTwZ = cosf(a);
							}
						}
						if (*(const UINT32 *) &ram[rob + 0x38] != 0x0800020Du)   // not while taking it from behind again (grab-in)
						{
							float fx = g_stFx, fz = g_stFz, fwd = gkTwX * fx + gkTwZ * fz, rgt = gkTwX * (-fz) + gkTwZ * fx;
							const float th = 0.38f;
							if (fwd > th) bits |= UP; else if (fwd < -th) bits |= DOWN;
							if (rgt > th) bits |= RIGHT; else if (rgt < -th) bits |= LEFT;
						}
					}
					static int gkEnemy = -1;                       // the enemy we hold (Rob index), for the lever in the Beat phase
					if (grabEnemy && grabIdx >= 0) gkEnemy = grabIdx;
					// 11/13: after the jump (phase 3) nothing - the game lets go of it by itself on landing; all neutral until
					// the hold is over. Phase 5 (Charge x3 did not get round to its back): Beat with the lever in - toward the
					// enemy we hold (camera-relative 8 ways), forward if we lost track of it.
					if (gkPh == 5)
					{
						UINT8 lv = 0;
						if (gkEnemy >= 0)
						{
							UINT32 er = 0x1A0000 + (unsigned) gkEnemy * 0x4000;
							float vx = *(const float *) &ram[er + 0x380] - px, vz = *(const float *) &ram[er + 0x388] - pz;
							float fx = g_stFx, fz = g_stFz, fwd = vx * fx + vz * fz, rgt = vx * (-fz) + vz * fx;
							float th = 0.38f * sqrtf(vx * vx + vz * vz);
							if (fwd > th) lv |= UP; else if (fwd < -th) lv |= DOWN;
							if (rgt > th) lv |= RIGHT; else if (rgt < -th) lv |= LEFT;
						}
						bits |= lv ? lv : UP;
						if ((pe % 6) < 3) bits |= BEAT;                   // 11/13: Beat mashed (3 on / 3 off), lever in
					}
					if (gkPh == 6)                                    // Linda, boss held from the front: the recorded input
					{
						// 11/30 (user): the motion 2063 check (C to a back hold) was tried and taken out again - always the runs.
						unsigned le = pe;
						for (const GkRun &r : s_lindaBoss) { if (le < r.n) { bits |= r.btn; break; } le -= r.n; }
					}
					// 12/02 (owner, 32nd): HP 150 or less, holding an enemy (before the jump: phase 1 / 2) and another live enemy
					// (not the held one) within 2 attacking (mot_kind 0x00800000): let go at once - the let-go we use for an
					// ally (lever left, down, right, up 4 frames each, B on the up) - instead of the B-B-C / jump (a75 = 186).
					bool gkQuit = false;
					// 12/02 (owner, 36th): HP 100 or less - let go at once whatever is round us.
					if ((gkPh == 1 || gkPh == 2) && (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= kLowHp) gkQuit = true;
					if (!gkQuit && (gkPh == 1 || gkPh == 2) && (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= kLowHp150)
						for (unsigned e2 = estart; e2 < 20 && !gkQuit; e2++)
						{
							const UINT32 er = 0x1A0000 + e2 * 0x4000;
							if (!SpkEnemyLive(ram, er) || (*(const UINT32 *) &ram[er + 0x48] & 0x00100000u)) continue;   // the held one
							if (!(*(const UINT32 *) &ram[er + 0x44] & 0x00800000u) && !SpkEnemyAtkSoon(ram, er)) continue;   // 12/03 (owner): or about to
							const float ox = *(const float *) &ram[er + 0x380] - px, oz = *(const float *) &ram[er + 0x388] - pz;
							if (ox * ox + oz * oz < 4.0f) gkQuit = true;
						}
					if (gkQuit)
					{
						const UINT8 ROT4q[4] = { LEFT, DOWN, RIGHT, UP };
						const unsigned st = (g_ppcTraceFrame >> 2) & 3;
						bits &= ~(DIRS | 0x0F);
						bits |= ROT4q[st];
						if (st == 3) bits |= BEAT;
					}
					g_aiLogA75 = (gkPh == 1 && gkSide) ? 80 : 73 + gkPh;   // 80 side: C (11/17), 74 B-B-C (11/17; was charging), 75 back: jump, 76 after the jump (11/17: C once), 77 knees + throw (unused), 78 Beat + lever (11/17: no longer entered), 79 Linda's boss special
					if (gkQuit) g_aiLogA75 = 186;
				}
				if (gkOn && gkPh == 4)
				{
					unsigned ge = g_ppcTraceFrame - gkStart;
					if (ge < 4 || (ge >= 12 && ge < 16)) bits |= BEAT;                 // knee, knee
					else if (ge >= 28)
					{
						if (!gkDir)
						{
							float bd2 = 1e30f, vx = 0.0f, vz = 0.0f;
							for (unsigned e2 = pcnt; e2 < 20; e2++)
							{
								if ((int) e2 == grabIdx) continue;
								UINT32 er = 0x1A0000 + e2 * 0x4000;
								if (!SpkEnemyLive(ram, er)) continue;
								float ox = *(const float *) &ram[er + 0x380] - px, oz = *(const float *) &ram[er + 0x388] - pz;
								if (ox * ox + oz * oz < bd2) { bd2 = ox * ox + oz * oz; vx = ox; vz = oz; }
							}
							if (bd2 < 400.0f)   // another enemy within 20: throw that way
							{
								float fx = g_stFx, fz = g_stFz, fwd = vx * fx + vz * fz, rgt = vx * (-fz) + vz * fx;
								float th = 0.38f * sqrtf(vx * vx + vz * vz);
								if (fwd > th) gkDir |= UP; else if (fwd < -th) gkDir |= DOWN;
								if (rgt > th) gkDir |= RIGHT; else if (rgt < -th) gkDir |= LEFT;
							}
							if (!gkDir) gkDir = UP;
						}
						bits |= gkDir;
						if (((ge - 28) % 12) < 4) bits |= BEAT;
					}
				}
				// 11/17 (user, test): Linda's recorded hold and the knees + throw stay off; the B-B-C / Jump / C hold above is on.
				if (true && gkOn && (gkPh == 4 || gkPh == 6)) bits &= ~(DIRS | 0x0F);
				// 11/17 (user; log 15:14): the grab-in (own action group 08 - 0800045A front, 02C8 / 02C6 side, 020D back,
				// 0977 ally - about 15 frames before the hold flag comes up): nothing pressed and the combo dropped. A B of
				// the b b b b b b still running there started the knees one early, and the C of B-B-C landed on the 3rd knee
				// (07B6, which sends the enemy flying) instead of going round. The boss escape (101) also pushed the lever
				// and Jump there. Not while the grab handling (gkOn) or a grab escape / ally throw (grabEsc) is running.
				if (!gkOn && !grabEsc && !grabSpecial && (*(const UINT32 *) &ram[rob + 0x38] >> 24) == 0x08)   // 11/21: not over a special
				{
					bits &= ~(DIRS | 0x0F);
					g_aiLogA75 = 81;   // grab-in: hands off
				}
			}
			// 11/18 (user): an HP item taken (going for one within the last 30 frames) and our HP went up: stop searching -
			// lever right, down, left, up (4 frames each) with B on the up, then 60 frames with nothing pressed. a75 = 133
			// (the lever round) / 134 (standing).
			{
				// 11/18 (user, 2nd): also after letting go of an ally we held: lever left, down, right, up with B on the up, then
				// 60 frames still (a75 = 135 / 136).
				// 11/18 (user, 5th): the HP-item turn is gone. Let go of an ally WE held: left, down, right, up + B; an ally
				// that held US let go: right, down, left, up + B (heldAlly 1 / 2).
				static int hpPrevT = -1; static UINT32 hpSeekF = 0, tauntF = 0; static bool tauntOn = false, tauntAlly = false; static int heldAlly = 0, tauntKind = 0;
				static int heldAllySlot = -1, tauntAllySlot = -1;   // 11/22: the ally of the hold (the lever away from it after)
				const int hpN = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2];
				(void) hpSeekF;
				if (heldAlly && !grabbing && !grabbed && hpN > 0) { tauntOn = true; tauntAlly = true; tauntKind = heldAlly; tauntF = g_ppcTraceFrame; tauntAllySlot = heldAllySlot; }
				heldAlly = (grabbing && grabAlly) ? 1 : (grabbed && grabAlly) ? 2 : 0;
				if (heldAlly && grabIdx >= 0 && grabIdx < 8) heldAllySlot = grabIdx;
				hpPrevT = hpN;
				if (tauntOn)
				{
					// 11/18 (user, 2nd): the move did not come out - the lever went round too fast (4 frames a way). Now 2 frames
					// neutral, 6 frames each way, B for 4 frames from the 3rd frame of the up; then 10 frames still (was 60).
					// After letting go of an ally: 10 frames' wait first.
					// 11/18 (3rd): a 10-frame wait first for both (the HP item too).
					// 11/18 (4th, user): an enemy within 2.5 (live, same level) during the wait -> no turn, fight (it ends); after
					// the turn: one within 2.5 -> fight at once, none -> 6 frames still (was 10).
					// 11/22 (user, 2nd): after the round + B (the "thank you" emote) and its 6 frames still, the lever away from the
					// ally of the hold for 60 frames - no Shift (in the emote the lever only turns us). An enemy within 2.5 cuts only
					// the wait.
					const unsigned TW = 10u, TN = 2u, TD = 6u, TR = TN + 4u * TD, TSTILL = 6u, TS = TSTILL + 60u;
					const unsigned e = g_ppcTraceFrame - tauntF;
					bool near25 = false;
					{
						const float myYt = *(const float *) &ram[rob + 0x384];
						for (unsigned e5 = estart; e5 < 20 && !near25; e5++)
						{
							UINT32 er = 0x1A0000 + e5 * 0x4000;
							if (!SpkEnemyLive(ram, er)) continue;
							float ox = *(const float *) &ram[er + 0x380] - px, oz = *(const float *) &ram[er + 0x388] - pz;
							if (ox * ox + oz * oz < 6.25f && fabsf(*(const float *) &ram[er + 0x384] - myYt) < 1.5f) near25 = true;
						}
					}
					if (e >= TW + TR + TS || hpN <= 0 || grabbed || grabbing || (near25 && e < TW)) tauntOn = false;
					else
					{
						static const UINT8 R4[4] = { 0x40 /*RIGHT*/, 0x10 /*DOWN*/, 0x80 /*LEFT*/, 0x20 /*UP*/ };
						static const UINT8 L4[4] = { 0x80 /*LEFT*/, 0x10 /*DOWN*/, 0x40 /*RIGHT*/, 0x20 /*UP*/ };
						bits &= ~(DIRS | 0x0F);
						const bool turning = e >= TW + TN && e < TW + TR;
						if (turning)
						{
							const unsigned r = e - TW - TN;
							bits |= (tauntKind == 1 ? L4 : R4)[r / TD];
							if (r >= 3u * TD + 2u && r < 3u * TD + 6u) bits |= BEAT;
						}
						else if (e >= TW + TR + TSTILL && tauntAllySlot >= 0)   // 11/22: 6 frames still, then the lever away from the ally, 60 frames
						{
							const UINT32 ar = 0x1A0000 + (unsigned) tauntAllySlot * 0x4000;
							const float ax = px - *(const float *) &ram[ar + 0x380], az = pz - *(const float *) &ram[ar + 0x388];
							const float fw = ax * g_stFx + az * g_stFz, rg = ax * (-g_stFz) + az * g_stFx, th = 0.38f * sqrtf(ax * ax + az * az);
							UINT8 aw = 0;
							if (fw > th) aw |= UP; else if (fw < -th) aw |= DOWN;
							if (rg > th) aw |= RIGHT; else if (rg < -th) aw |= LEFT;
							bits |= aw ? aw : DOWN;
						}
						g_aiLogA75 = tauntKind == 1 ? (e < TW + TR ? 135 : 136) : (e < TW + TR ? 133 : 134);   // 133/134 now: let go BY an ally
					}
				}
			}
		}
	}
	if (g_a38Mv && (pflags & 1)) { bits = a38Bits; g_aiLogA75 = 191; }   // 11/29: area 38 - nothing else changes the script's input
	else if (g_a38NoHit && (pflags & 1)) { bits &= (UINT8) ~0x03; dashAtkBits = 0; }          // 11/29: area 38, fighting RYUJI with a small fry close - no B / C
	if (dashAtkBits && (pflags & 1)) { bits = dashAtkBits; g_aiLogA75 = 132; }   // 11/30 (owner): the dash attack first
	else if (ds3Lever && (pflags & 1)) { bits = (UINT8) ((bits & 0x0F) | (ds3Lever == 0xFF ? 0 : ds3Lever)); }   // 11/30: in 3 at dash speed
	// 12/02 (owner): the dizzy boss C charge - Shift + C held 180 frames, then 6 frames with nothing (the release), then done
	{
		const bool pgAbort = !(pflags & 1) || (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= kLowHp ||   /* 12/02 (owner): stop at HP 150 or less (was <= 0) */
		                     (*(const UINT32 *) &ram[rob + 0x48] & 0x00300000u);   // dead / holding / held
		if (g_pgMode == 2 && g_pgPh >= 1 && pgAbort) { g_pgMode = 0; g_pgPh = 0; g_pgSlot = -1; }
		else if (g_pgMode == 2 && g_pgPh == 2)
		{
			// 12/02 (owner, 2nd): 120 frames (was 180). Then: the boss still dizzy -> let go here; not dizzy (any more) ->
			// Shift let go, C kept, a dash towards it (the lever: 3 off, 3 on, 3 off, held) until within 1.5 or 30 frames, then let go.
			if (g_ppcTraceFrame - g_pgF >= 120u)
			{
				const bool stillDizzy = g_pgSlot >= 0 && (*(const UINT32 *) &ram[0x1A0000 + (unsigned) g_pgSlot * 0x4000 + 0x44] & 0x00000800u);
				g_pgPh = stillDizzy ? 3 : 4; g_pgF = g_ppcTraceFrame;
				if (stillDizzy) { bits = 0; g_aiLogA75 = 160; }
			}
			else { bits = 0x04 | 0x02; g_aiLogA75 = 159; }      // Shift + C, lever neutral
		}
		if (g_pgMode == 2 && g_pgPh == 4 && !pgAbort)
		{
			const UINT32 br = 0x1A0000 + (unsigned) (g_pgSlot >= 0 ? g_pgSlot : 0) * 0x4000;
			const float rpx = *(const float *) &ram[rob + 0x380], rpz = *(const float *) &ram[rob + 0x388];
			const float vx = *(const float *) &ram[br + 0x380] - rpx, vz = *(const float *) &ram[br + 0x388] - rpz, vl = sqrtf(vx * vx + vz * vz);
			const unsigned de = g_ppcTraceFrame - g_pgF;
			if (vl < 1.5f || de >= 30u) { g_pgPh = 3; g_pgF = g_ppcTraceFrame; bits = 0; g_aiLogA75 = 160; }
			else
			{
				const float cfx = g_stFx, cfz = g_stFz, fw = vx * cfx + vz * cfz, rg = vx * (-cfz) + vz * cfx, th = 0.38f * vl;
				UINT8 tw = 0;
				if (fw > th) tw |= 0x20; else if (fw < -th) tw |= 0x10;   // UP / DOWN
				if (rg > th) tw |= 0x40; else if (rg < -th) tw |= 0x80;   // RIGHT / LEFT
				if (!tw) tw = 0x20;
				bits = 0x02;                                            // C kept, no Shift
				if ((de >= 3 && de < 6) || de >= 9) bits |= tw;
				g_aiLogA75 = 161;
			}
		}
		else if (g_pgMode == 2 && g_pgPh == 3)
		{
			bits = 0; g_aiLogA75 = 160;
			if (g_ppcTraceFrame - g_pgF >= 6u) { g_pgMode = 0; g_pgPh = 0; g_pgSlot = -1; }
		}
		// a grab-coin (or a charge not started) is dropped once the boss is not our dizzy target any more (the next approach rolls again)
		if (g_pgPh == 0 && g_pgMode != 0 && !piyoGoAny) { g_pgMode = 0; g_pgSlot = -1; }
	}
	// 12/02 (owner, 17th): 3+ live enemies within 3 of us (height within 1.5, feet to feet) - the special (B+C+J mashed 60
	// frames, 4 on / 4 off, the lever as it is), again 3 s after the start at the earliest (the grab specials' clock).
	// Not in a hold / held (the grab specials are there), not dead. a75 = 176.
	{
		static UINT32 cspUntil = 0;
		static UINT32 dkStart = ~0u, dkNext = 0; static UINT8 dkLv = 0;
		const bool alive = (pflags & 1) && (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > kLowHp;   // 12/02 (owner, 18th / 22nd): not at HP 100 or less (getting away first)
		const bool haveSp = !kTestBB && !g_a38On /* 12/05: only RYUJI is hit */ && ram[(rob + 0x3F25) ^ 3] > 0;   // 12/02 (owner, 22nd): no SP - no special (a dash kick instead)
		const bool allySp = SpkAllySpNear(ram, rob);   // 12/02 (owner): an ally near using SP - no special of ours
		// 12/02 (owner, Ⓤ): when our HP last went down (the special only within 30 frames of a hit)
		static int cspHpLast = -1; static UINT32 cspHitF = 0;
		{
			const int hpNow = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2];
			if (cspHpLast >= 0 && hpNow < cspHpLast) cspHitF = g_ppcTraceFrame;
			cspHpLast = hpNow;
		}
		if (!alive || (*(const UINT32 *) &ram[rob + 0x48] & 0x00300000u)) { cspUntil = 0; dkStart = ~0u; }
		else
		{
			if (g_a38On) cspUntil = 0;                                        // 12/05: RYUJI / SENCHO only - it hits everyone round us
			if (!kTestBB && !g_a38On && g_ppcTraceFrame >= cspUntil && g_ppcTraceFrame >= g_aiSpecNext)   // 12/03: the B-B only test - no special here either
			{
				const float myFeet = *(const float *) &ram[rob + 0x384] - 1.15f;
				unsigned nc = 0;
				for (unsigned e = (unsigned) pcnt; e < 20; e++)
				{
					const UINT32 er = 0x1A0000 + e * 0x4000;
					if (!SpkEnemyLive(ram, er)) continue;
					const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
					if (qx * qx + qz * qz < 9.0f && fabsf(*(const float *) &ram[er + 0x384] - 0.25f - myFeet) <= 1.5f) nc++;
				}
				bool anyBoss = false;                    // 12/02 (owner, 20th): no boss out - only 10% of the time (a miss waits 3 s too)
				for (unsigned e = (unsigned) pcnt; e < 20 && !anyBoss; e++)
				{
					const UINT32 er = 0x1A0000 + e * 0x4000;
					if (SpkEnemyLive(ram, er) && ram[(er + 0x73) ^ 3] >= 4) anyBoss = true;
				}
				bool bossAtk = false;                    // 12/03 (owner): a dash away only from a boss's attack (ATK now or about to), within 3; small fry: Shift
				for (unsigned e = (unsigned) pcnt; e < 20 && !bossAtk; e++)
				{
					const UINT32 er = 0x1A0000 + e * 0x4000;
					if (!SpkEnemyLive(ram, er) || ram[(er + 0x73) ^ 3] < 4) continue;
					const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
					if (qx * qx + qz * qz < 9.0f && ((*(const UINT32 *) &ram[er + 0x44] & 0x00800000u) || SpkEnemyAtkSoon(ram, er))) bossAtk = true;
				}
				if (kNewEv && !haveSp) nc = 0;                    // SpkFleeOnly instead
				if (!kNewEv && nc >= 3 && !haveSp && bossAtk)
				{
					// 12/02 (owner, 22nd): no SP - a dash (camera-relative 8 ways; lever 3 neutral, 3 on, 3 neutral, then held),
					// again 3 s after at the earliest. a75 = 177. 12/02 (owner, 24th): away from the live enemies within 3 (nearer
					// ones count more), no B (was a dash kick at the nearest enemy).
					if (dkStart == ~0u && g_ppcTraceFrame >= dkNext)
					{
						float nx = 0.0f, nz = 0.0f;
						for (unsigned e = (unsigned) pcnt; e < 20; e++)
						{
							const UINT32 er = 0x1A0000 + e * 0x4000;
							if (!SpkEnemyLive(ram, er)) continue;
							const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz, q = qx * qx + qz * qz;
							if (q >= 9.0f || q < 1e-6f) continue;
							nx -= qx / q; nz -= qz / q;
						}
						const float fwd = nx * g_stFx + nz * g_stFz, rgt = nx * (-g_stFz) + nz * g_stFx, th = 0.38f * sqrtf(nx * nx + nz * nz);
						UINT8 lv = 0;
						if (fwd > th) lv |= 0x20; else if (fwd < -th) lv |= 0x10;
						if (rgt > th) lv |= 0x40; else if (rgt < -th) lv |= 0x80;
						if (lv) { dkLv = lv; dkStart = g_ppcTraceFrame; dkNext = g_ppcTraceFrame + 180;
							SpikeoutGateNote(g_ppcTraceFrame, "[CROWDSP] node %u: %u enemies within 3, no SP - dash away\n", node, nc); }
					}
					nc = 0;
				}
				// 12/02 (owner, Ⓢ / Ⓤ): the special needs 4+ enemies within 3 and a hit on us in the last 30 frames
				if (nc >= 3 && (nc < 4 || g_ppcTraceFrame - cspHitF > 30u)) nc = 0;
				if (nc >= 3 && allySp) nc = 0;   // 12/02 (owner): an ally near is using SP - hold ours back
				if (nc >= 3 && !anyBoss && (rand() % 100) >= 10) { g_aiSpecNext = g_ppcTraceFrame + 180; nc = 0; }
				if (nc >= 3)
				{
					cspUntil = g_ppcTraceFrame + 60; g_aiSpecNext = g_ppcTraceFrame + 180; g_aiSpecOkUntil = g_ppcTraceFrame + 64;
					SpikeoutGateNote(g_ppcTraceFrame, "[CROWDSP] node %u: %u enemies within 3 - special\n", node, nc);
				}
			}
			if (dkStart != ~0u)
			{
				const unsigned de = g_ppcTraceFrame - dkStart;
				if (de >= 24u) dkStart = ~0u;
				else
				{
					UINT8 b = 0;
					if ((de >= 3 && de < 6) || de >= 9) b |= dkLv;
					bits = b; g_aiLogA75 = 177;
				}
			}
			if (g_ppcTraceFrame < cspUntil)
			{
				bits &= (UINT8) ~0x0F;
				if (((cspUntil - g_ppcTraceFrame) % 8u) >= 4u) bits |= 0x01 | 0x02 | 0x08;
				g_aiLogA75 = 176;
			}
		}
	}
	// 12/02 (owner): a dizzy boss (mot_kind piyo 0x00000800) wakes up invincible at the next hit that is not a grab - so no
	// B / C near one (it turns the dizzy into a counter-attack): with a live dizzy boss within 3, Beat and Charge are let go,
	// unless we hold someone (the throw) or it is our C-charge on that boss (g_pgMode 2, the hold / let-go).
	{
		const bool holding = (*(const UINT32 *) &ram[rob + 0x48] & 0x00300000u) != 0;   // holding or held (the escape mash)
		const bool myCharge = g_pgMode == 2 && g_pgPh >= 2;
		if ((pflags & 1) && !holding && !myCharge && g_aiLogA75 != 76 && (bits & 0x03))   // 76: the B of the jump throw (the hold flag may drop in the jump)
		{
			const unsigned pcD = ram[0x10065A ^ 3];
			const unsigned esD = (pcD >= 1 && pcD <= 8) ? pcD : 4;
			bool piyoNear = false;
			for (unsigned e = esD; e < 20 && !piyoNear; e++)
			{
				const UINT32 er = 0x1A0000 + e * 0x4000;
				if (!SpkEnemyLive(ram, er) || ram[(er + 0x73) ^ 3] < 4 || !(*(const UINT32 *) &ram[er + 0x44] & 0x00000800u)) continue;
				const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
				if (qx * qx + qz * qz < 9.0f) piyoNear = true;
			}
			if (piyoNear) { bits &= (UINT8) ~0x03; g_aiLogA75 = 187; }
		}
	}
	// 12/03 (owner: no throw after the jump from a back hold): the hold flag (+0x48) is off in that jump, so the two dodges below took
	// its B and lever away (log: 201 over 76, ten jumps without the throw). Our action group 08 = the whole hold, the jump (08000970) and the throw.
	const bool inHold = g_aiLogA75 == 76 || ram[(rob + 0x38) ^ 3] == 0x08;
	// 12/03 (owner): out of every attack's range, first of all
	SpkAtkTrackTick(ram, (pcnt >= 1 && pcnt <= 8) ? (unsigned) pcnt : 4u);   // every frame, in a hold too
	if (kNewEv && (pflags & 1) && (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > 0 && g_aiLogA75 != 176 && !g_a38Mv && !inHold)
		SpkFleeOnly(ram, rob, (pcnt >= 1 && pcnt <= 8) ? (unsigned) pcnt : 4u, node, bits);
	// 12/03 (owner): RYUJI's script too (21% of our damage in 1.5% of the time) - while it dashes away (1) or goes to the dizzy one (4), an
	// attack of an enemy after us that reaches us is evaded first (210 / 211), then the script again at once. Its holds (6, 7) stay as they are.
	const bool a38Ev = g_a38Mv == 0 || g_a38Mv == 1 || g_a38Mv == 4;
	if (kNewEv && (pflags & 1) && (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > 0 && g_aiLogA75 != 176 && g_a38Mv && a38Ev && !inHold)
		SpkEvadeAll(ram, rob, (pcnt >= 1 && pcnt <= 8) ? (unsigned) pcnt : 4u, node, bits);
	// 12/03 (owner): the wide dodge of a flamethrower - over everything before it but the special (176) and the holds of area 38's script
	if ((pflags & 1) && (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > 0 && g_aiLogA75 != 176 && a38Ev && !inHold)
		SpkFlameDodge(ram, rob, (pcnt >= 1 && pcnt <= 8) ? (unsigned) pcnt : 4u, node, bits);
	// 12/03 (owner): a boss presses B+C / B+C+S - a small jump away from it, over the same things
	if ((pflags & 1) && (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > 0 && g_aiLogA75 != 176 && a38Ev && !inHold)
		SpkGrabJump(ram, rob, (pcnt >= 1 && pcnt <= 8) ? (unsigned) pcnt : 4u, node, bits);
	if (kTestBB && (pflags & 1) && (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > 0 && !(*(const UINT32 *) &ram[rob + 0x48] & 0x00300000u) && !inHold && !g_fleeGate && g_fleeBBF != g_ppcTraceFrame)
		bits &= (UINT8) ~0x03;   // 12/03 (owner): every attack is off but that b-b, the throw out of a hold and a gate (only held by an enemy: B / C to get free)
	// 12/02 (owner, 23rd): HP 100 or less (not 0), SP left, and an enemy that targets us within 1.5 (height within 1.5, feet
	// to feet) - the special appeal for its long invincibility (an exception to the no-special-at-low-HP rule): the lever
	// round clockwise (right, down, left, up, 3 frames each), B+C+J from the up for 6 frames. Again 3 s after the start at
	// the earliest (the specials' clock). Not in a hold / held. Over everything before it. a75 = 178.
	{
		static UINT32 apStart = ~0u;
		const int hpA = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2];
		const bool okA = (pflags & 1) && hpA > 0 && !(*(const UINT32 *) &ram[rob + 0x48] & 0x00300000u);
		if (!okA) apStart = ~0u;
		else
		{
			if (!kTestBB && apStart == ~0u && hpA <= kLowHp && ram[(rob + 0x3F25) ^ 3] > 0 && g_ppcTraceFrame >= g_aiSpecNext && !SpkAllySpNear(ram, rob))
			{
				const float myFeet = *(const float *) &ram[rob + 0x384] - 1.15f;
				bool apNear = false;
				for (unsigned e = (unsigned) pcnt; e < 20 && !apNear; e++)
				{
					const UINT32 er = 0x1A0000 + e * 0x4000;
					if (!SpkEnemyLive(ram, er)) continue;
					if ((*(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF) != (rob & 0x7FFFFF)) continue;
					const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
					if (qx * qx + qz * qz < 2.25f && fabsf(*(const float *) &ram[er + 0x384] - 0.25f - myFeet) <= 1.5f) apNear = true;
				}
				if (apNear)
				{
					apStart = g_ppcTraceFrame; g_aiSpecNext = g_ppcTraceFrame + 180; g_aiSpecOkUntil = g_ppcTraceFrame + 20;
					SpikeoutGateNote(g_ppcTraceFrame, "[APPEAL] node %u: HP %d, an enemy on us within 1.5 - special appeal\n", node, hpA);
				}
			}
			if (apStart != ~0u)
			{
				const unsigned ae = g_ppcTraceFrame - apStart;
				if (ae >= 15u) apStart = ~0u;
				else
				{
					static const UINT8 CW[4] = { 0x40, 0x10, 0x80, 0x20 };   // right, down, left, up
					UINT8 b = CW[ae < 12 ? ae / 3 : 3];
					if (ae >= 9) b |= 0x01 | 0x02 | 0x08;
					bits = b; g_aiLogA75 = 178;
				}
			}
		}
	}
	// 11/30 (user): Linda holding an ENEMY from the front (motion 1118) - takes priority over all the other hold handling
	// (the normal hold code ran first and Shift + lever came out, no B), so it is put over everything here. Frame 0 = the
	// first frame of 1118, lever neutral: 6 -, B 8, 14 -, B 7, 18 -, B 8, 19 -, C 60, C+B+J 8, C 44, release C. Played to
	// the end even when the hold is over; once per hold. The partner = the nearest Rob within 2 that is held (mot_kind2
	// tsukamare 0x00100000); an enemy = slot >= the player count.
	{
		struct LsRun { UINT8 n; UINT8 btn; };
		const UINT8 LB = 0x01, LC = 0x02, LJ = 0x08;
		static const LsRun s_lindaFront[] = {
			{ 6, 0 }, { 8, LB }, { 14, 0 }, { 7, LB }, { 18, 0 }, { 8, LB }, { 19, 0 },
			{ 60, LC }, { 8, LB | LC | LJ }, { 44, LC }, { 1, 0 },
		};
		const unsigned LS_LEN = 193;
		static bool lsRun = false; static UINT32 lsStart = 0, lsLast = 0, ls1118F = 0, lsUsed = 0xFFFFFFFFu; static int lsPrevMot = -1, lsHp = 0;
		const int lsHpNow = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2];
		const UINT32 now = g_ppcTraceFrame;
		const int lsMot = (short) *(const UINT16 *) &ram[(rob + 0x3C) ^ 2];
		const bool linda = (pflags & 1) && ram[(rob + 0x3F00) ^ 3] == 2;
		if (lsMot == 1118 && lsPrevMot != 1118) ls1118F = now;
		lsPrevMot = lsMot;
		if (lsRun && now - lsLast > 1) lsRun = false;                    // not called for a while (left the stage etc.)
		if (lsRun && now - lsStart >= LS_LEN) lsRun = false;              // done
		if (!kTestBB && !lsRun && linda && lsMot == 1118 && ls1118F != lsUsed)
		{
			float lb2 = 4.0f; int li = -1;
			for (unsigned r = 0; r < 20; r++)
			{
				UINT32 rb = 0x1A0000 + r * 0x4000; if (rb == rob) continue;
				if (!(*(const UINT32 *) &ram[rb + 0x48] & 0x00100000u)) continue;
				float ox = *(const float *) &ram[rb + 0x380] - px, oz = *(const float *) &ram[rb + 0x388] - pz;
				float d2 = ox * ox + oz * oz;
				if (d2 < lb2) { lb2 = d2; li = (int) r; }
			}
			// 11/30 (owner, 2nd): only when the one we hold is a BOSS (class Rob +0x73 >= 4)
			// 12/02 (owner, 14th): and only at HP over 100 with no other live enemy within 3 of us
			bool lsSafe = lsHpNow > kLowHp;
			for (unsigned e = (unsigned) pcnt; e < 20 && lsSafe && li >= 0; e++)
			{
				if ((int) e == li) continue;
				const UINT32 er = 0x1A0000 + e * 0x4000;
				if (!SpkEnemyLive(ram, er)) continue;
				const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz;
				if (qx * qx + qz * qz < 9.0f) lsSafe = false;
			}
			if (li >= 0 && (unsigned) li >= (unsigned) pcnt && ram[(0x1A0000 + (unsigned) li * 0x4000 + 0x73) ^ 3] >= 4 && lsSafe)
			{
				lsRun = true; lsUsed = ls1118F; lsHp = lsHpNow;
				lsStart = (now - ls1118F < 30) ? ls1118F : now;
			}
		}
		if (lsRun && lsHpNow < lsHp)                                      // 12/02 (owner, 14th): hit on the way - stop it
		{
			SpikeoutGateNote(now, "[LINDA] node %u: hit during the front-hold sequence (HP %d -> %d) - stopped\n", node, lsHp, lsHpNow);
			lsRun = false;
		}
		if (lsRun && linda)
		{
			unsigned le = now - lsStart; UINT8 b = 0;
			for (const LsRun &r : s_lindaFront) { if (le < r.n) { b = r.btn; break; } le -= r.n; }
			bits = b; lsLast = now; g_aiLogA75 = 79;
		}
		else lsRun = false;
		g_lindaSeqOn = lsRun;
	}
	// 12/05 (owner: only RYUJI / SENCHO is attacked): the last word - no B / C with another enemy close or in the way, nor on the run. A C that
	// is held stays held (letting go of it is an attack). Not in a hold (the script's buttons) nor held (getting free).
	{
		static UINT8 a38Prev = 0;
		if (g_a38On && (pflags & 1) && (g_a38NoHit || g_a38Mv == 1 || g_a38Mv == 4) && !g_lindaSeqOn && !inHold && !(*(const UINT32 *) &ram[rob + 0x48] & 0x00300000u))
		{
			bits &= (UINT8) ~0x03;
			if (*(const UINT16 *) &ram[(rob + 0x224E) ^ 2] && (a38Prev & 0x02)) bits |= 0x02;
		}
		a38Prev = bits;
	}
	if (g_spikeoutAILog && g_stValid)
	{
		static FILE *sf = NULL; static long sfBytes = 0; static float lpx = 0, lpz = 0; static UINT32 lastF = ~0u;
		if (!sf) sf = fopen("steer.txt", "w");
		float cx = *(const float *) &ram[rob + 0x380], cz = *(const float *) &ram[rob + 0x388];
		if (sf && sfBytes < 80L * 1024 * 1024 && g_ppcTraceFrame != lastF)   // called several times a frame: once
		{
			// cam=(camera forward x,z) want=(world dir x,z) tgt=(steer point) bits=lever/buttons mv=(move this frame)
			int n = fprintf(sf, "f=%u p=(%.2f,%.2f) y=%.2f cam=(%.3f,%.3f) want=(%.2f,%.2f) tgt=(%.2f,%.2f) bits=%02X mv=(%.3f,%.3f) mode=%d fs=%d st=%d gate=%d dash=%d a75=%d wn=%d key=%04X arflg=%03X door=%d dflg=%08X dside=%.2f wflg=%08X wlen=%.2f cy=%.2f m=%.3f pit=%.1f onme=%d mya=%08X fe=%.0f chg=%u cdec=%u ck=%d\n",
			                g_ppcTraceFrame, cx, cz, g_aiLogPy, g_stFx, g_stFz, g_stDx, g_stDz, g_stTx, g_stTz, bits, cx - lpx, cz - lpz,
			                g_stMode, g_stFstate, g_stStucks, g_stGate, g_stDash, g_aiLogA75, g_aiLogWn, g_aiLogNavKey, g_aiLogArflg, g_stDoorId, g_stDoorFlg, g_stDoorD, g_awLastFlg, g_awLastLen, g_stCamY, g_stCamM, g_stCamPitch, g_aiTgtOnMe ? 1 : 0,
			                g_stMyAct, g_stFaceErr,
			                // 11/17 charge (ROM debug table 0x98DC0 / 0x24B24): chg = frames Charge held (Rob +0x224E, 0 when not),
			                // cdec = how long it was held at the last release (+0x226A), ck = mot_kind2 charge (+0x48 bit 0x20000000).
			                // Levels per character: +0x1E74 1st 15 (Linda 20), +0x1E72 2nd 45 (50), +0x1E70 peak 80 (90), +0x1E84 cancel 170 (180).
			                (unsigned) *(const UINT16 *) &ram[(rob + 0x224E) ^ 2], (unsigned) *(const UINT16 *) &ram[(rob + 0x226A) ^ 2],
			                (*(const UINT32 *) &ram[rob + 0x48] & 0x20000000u) ? 1 : 0);
			g_stDoorId = 0; g_stDoorFlg = 0; g_stDoorD = -1.0f;
			if (n > 0) sfBytes += n;
			if ((g_ppcTraceFrame & 63) == 0) fflush(sf);
		}
		if (g_ppcTraceFrame != lastF) { lpx = cx; lpz = cz; lastF = g_ppcTraceFrame; }
		g_stValid = false;
	}
	bool wantsStart = SpikeoutAIWantsStart(ram);
	// 11/14 (user): starting - no lever. On the
	// character select of a NEW session (started from the attract; own link state 0x140104 = 2), AIChar picks the
	// character: L L U U always lands on Spike (top left); Spike -> right Linda, down Tenshin; Linda -> down White.
	// Taps 4 on / 4 off from 30 frames into the screen, then Beat; Beat again once a second if it did not take.
	bool selDone = true;
	// 11/14 fix: run on the select screen itself (own link state 2) too - with all 8 cabinets bots nobody "wants to
	// start" (no linked human cabinet has started), the session is started by hand, and the lever never moved.
	const bool onSelect = ram[0x140104 ^ 3] == 2;
	{
		static bool newSession = false; static UINT32 selT0 = 0;
		// 12/31 (owner: "link ORIGINAL: random at the start, the same one on a continue", as SOLO): one of all 18 (without sbchars.pak of
		// the game's four), picked once a game - a bot that comes back into the same game after its time ran out stays who it was
		static int randChr = -1;               // set * 4 + body
		if (!onSelect && (SpikeoutAttract(ram) || ram[0x140104 ^ 3] == 1) && !SpikeoutAnyStarted(ram)) randChr = -1;
#ifndef SPK_AI_COPY
		if (onSelect && newSession && randChr < 0 && g_spikeoutAIChar < 0 && g_spikeoutAIRandSel)
		{
			// rand() is never seeded here (the same on all 8 processes): mix the clock, node and frame instead
			uint32_t x = (uint32_t) time(NULL) ^ ((uint32_t) ram[0x10065B ^ 3] * 2654435761u) ^ (g_ppcTraceFrame * 40503u);
			for (int k = 0; k < 3; k++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; if (!x) x = 1; }
			randChr = (int) ((x >> 8) % (g_sbChars ? 18 : 4));
			if (randChr == 17) randChr = 19;   // (Junior is 16, Akemi 19)
			g_sbBotPick = randChr >> 2;
		}
#endif
		const int pickBody = g_spikeoutAIChar >= 0 ? g_spikeoutAIChar : randChr >= 0 ? (randChr & 3) : -1;
		if (SpikeoutAttract(ram) || ram[0x140104 ^ 3] == 1) newSession = true;   // seen the title / attract: the next select is a new session's
		if (wantsStart || onSelect)
		{
			bits &= (UINT8) ~0xF0;
			if (ram[0x140104 ^ 3] == 2 && newSession && pickBody >= 0)
			{
				if (!selT0) selT0 = g_ppcTraceFrame ? g_ppcTraceFrame : 1;
				UINT8 seq[6]; int n = 0;
				seq[n++] = LEFT; seq[n++] = LEFT; seq[n++] = UP; seq[n++] = UP;   // -> Spike
				if (pickBody == 2) seq[n++] = RIGHT;                      // Linda
				else if (pickBody == 3) seq[n++] = DOWN;                  // Tenshin
				else if (pickBody == 1) { seq[n++] = RIGHT; seq[n++] = DOWN; }   // White (Linda, then down)
				unsigned t = g_ppcTraceFrame - selT0;
				if (t < 30u + 8u * (unsigned) n)
				{
					selDone = false;
					if (t >= 30 && ((t - 30) % 8) < 4) bits |= seq[(t - 30) / 8];
				}
				else
				{
					unsigned c = t - (30u + 8u * (unsigned) n);         // first Beat 10 frames after the last tap's slot
					selDone = false;
					if (c >= 10 && ((c - 10) % 60) < 4) bits |= BEAT;
				}
			}
			else if (ram[0x140104 ^ 3] == 2 && !newSession)
			{
				// a continue's select: the same character (12/31 owner; it was LEFT 0-3 times at random). Beat 10 frames after
				// the first 30, again once a second if it did not take.
				if (!selT0) selT0 = g_ppcTraceFrame ? g_ppcTraceFrame : 1;
				unsigned t = g_ppcTraceFrame - selT0;
				selDone = false;
				if (t >= 40 && ((t - 40) % 60) < 4) bits |= BEAT;
			}
			else selT0 = 0;
		}
		else
		{
			selT0 = 0;
			if (SpikeoutInStage(ram)) newSession = false;
		}
	}
	// 11/15 (user: still fixed before the lever): on a continue the own link state stays 4 (charsel.txt) - the select
	// screen can't be told from the state. So a continue runs on time, one attempt per 300 frames: coin at 0-3 and
	// Start at 20-23 (input code, g_aiContT0), Beat at 90 (12/31 owner: no lever, the same character) - and no once-a-second Beat meanwhile (it confirmed the character ~20 frames after Start).
	{
		static UINT32 contT0 = 0;
		const bool contMode = wantsStart && !SpikeoutAttract(ram) && !onSelect;
		if (contMode)
		{
			if (!contT0 || g_ppcTraceFrame - contT0 >= 300)
			{
				contT0 = g_ppcTraceFrame ? g_ppcTraceFrame : 1;
			}
			const unsigned t = g_ppcTraceFrame - contT0, tb = 90u;
			bits &= (UINT8) ~0xF0;
			if (t >= tb && t < tb + 4) bits |= BEAT;
			selDone = false;
		}
		else contT0 = 0;
		g_aiContT0 = contT0;
	}
	if ((wantsStart || onSelect) && selDone && (g_ppcTraceFrame % 60) >= 40 && (g_ppcTraceFrame % 60) < 44) bits |= BEAT;   // confirm character select
	// 11/15: charsel.txt (AIPlayerLog=1) - the own link state, wantsStart and the lever / Beat bits on every change
	// while starting / continuing / selecting: to see what the continue's select screen really looks like.
	if (g_spikeoutAILog)
	{
		static FILE *cf = NULL; static unsigned lastKey = ~0u;
		const unsigned ls = ram[0x140104 ^ 3];
		const unsigned key = ls | (wantsStart ? 0x100u : 0u) | (onSelect ? 0x200u : 0u) | ((unsigned) (bits & (0xF0 | BEAT)) << 16);
		if ((wantsStart || onSelect || ls != (lastKey & 0xFF)) && key != lastKey)
		{
			if (!cf) cf = fopen("charsel.txt", "w");
			if (cf) { fprintf(cf, "f=%u ls=%u want=%d sel=%d gmode=%u hp=%d bits=%02X\n", g_ppcTraceFrame, ls, wantsStart ? 1 : 0, onSelect ? 1 : 0,
			                   (unsigned) ram[0x10402C ^ 3], (int) (short) *(const UINT16 *) &ram[(0x1A0000 + (ram[0x10065B ^ 3] - 1u) * 0x4000 + 0x3F02) ^ 2], bits); fflush(cf); }
			lastKey = key;
		}
	}
	if (g_spikeoutWallView)
	{
		// 11/17 (user): walls round the bot (within 15), can't pass = thick, can be got over = thin (Main.cpp).
		std::vector<float> wb;
		float cam6[6] = { 0 };
		UINT32 cam = *(const UINT32 *) &ram[0x104150] & 0x7FFFFF;
		UINT32 wt = WnWallList(ram);
		if (cam >= 0x100000 && cam < 0x7FF000 && wt)
		{
			for (int k = 0; k < 3; k++) { cam6[k] = *(const float *) &ram[cam + 0x10 + 4 * k]; cam6[3 + k] = *(const float *) &ram[cam + 0x404 + 4 * k]; }
			const float mx = *(const float *) &ram[rob + 0x380], my = *(const float *) &ram[rob + 0x384], mz = *(const float *) &ram[rob + 0x388];
			const float feet = my - 1.15f;
			for (unsigned wid = 0; wid < 4096 && wt + (wid + 1) * 4 <= 0x800000; wid++)
			{
				UINT32 wp = *(const UINT32 *) &ram[wt + wid * 4];
				if (wp == 0xFFFFFFFFu) break;
				wp &= 0x7FFFFF;
				if (wp < 0x10000 || wp + 0x2C > 0x800000) break;
				const UINT32 wflg = *(const UINT32 *) &ram[wp];
				if (wflg & 0x80000000u) continue;                             // disabled
				float x0 = *(const float *) &ram[wp + 0x0C], y0 = *(const float *) &ram[wp + 0x10], z0 = *(const float *) &ram[wp + 0x14];
				float x1 = *(const float *) &ram[wp + 0x18], y1 = *(const float *) &ram[wp + 0x1C], z1 = *(const float *) &ram[wp + 0x20];
				float h0 = *(const float *) &ram[wp + 0x24], h1 = *(const float *) &ram[wp + 0x28];
				if (!(x0 == x0) || !(z0 == z0) || !(x1 == x1) || !(z1 == z1) || !(y0 == y0) || !(y1 == y1) || !(h0 == h0) || !(h1 == h1)) continue;
				if (fabsf(x0) > 2000.0f || fabsf(z0) > 2000.0f || fabsf(x1) > 2000.0f || fabsf(z1) > 2000.0f) continue;
				// near us: the closest point of the segment within 15
				float sx = x1 - x0, sz = z1 - z0, sl2 = sx * sx + sz * sz, t = 0.0f;
				if (sl2 > 1e-6f) { t = ((mx - x0) * sx + (mz - z0) * sz) / sl2; if (t < 0) t = 0; if (t > 1) t = 1; }
				float qx = x0 + sx * t - mx, qz = z0 + sz * t - mz;
				if (qx * qx + qz * qz > 225.0f) continue;
				const float top = (y0 + h0 > y1 + h1) ? y0 + h0 : y1 + h1, bot = y0 < y1 ? y0 : y1;
				if (top < feet - 1.0f || bot > feet + 3.0f) continue;          // another level
				const bool pass = SpkWallOpen(ram, wflg) || top - feet <= 2.3f;
				wb.insert(wb.end(), { x0, y0, z0, x1, y1, z1, y0 + h0, y1 + h1, pass ? 1.0f : 0.0f });
			}
		}
		std::lock_guard<std::mutex> lk(g_spkWallMx);
		g_spkWallBuf.swap(wb);
		for (int k = 0; k < 6; k++) g_spkWallCam[k] = cam6[k];
		g_spkWallF = g_ppcTraceFrame;
	}
	if (g_spikeoutAITargetMarker)
	{
		SpikeoutMarker mk = g_spkMarker;
		mk.f = g_ppcTraceFrame; mk.on = 0;
		if (found && tSlot >= (int) estart && tSlot < 20)
		{
			UINT32 tr = 0x1A0000 + (unsigned) (kTestBB && g_fleeTgtF == g_ppcTraceFrame && g_fleeTgt >= 0 ? g_fleeTgt : tSlot) * 0x4000;
			UINT32 cam = *(const UINT32 *) &ram[0x104150] & 0x7FFFFF;
			UINT32 fp = *(const UINT32 *) &ram[0x104114] & 0x7FFFFF;
			unsigned mySlot = (rob - 0x1A0000) / 0x4000;
			for (int k = 0; k < 3; k++)
			{
				mk.cam[k] = *(const float *) &ram[cam + 0x10 + 4 * k];
				mk.itr[k] = *(const float *) &ram[cam + 0x404 + 4 * k];
				mk.me[k] = *(const float *) &ram[rob + 0x380 + 4 * k];
				mk.tg[k] = *(const float *) &ram[tr + 0x380 + 4 * k];
			}
			mk.me[1] += 0.3f; mk.tg[1] += 0.3f;   // 11/15: 1.2 -> 0.9 -> 0.3 (user: lower, much lower)
			mk.colour = (fp >= 0x100000 && fp < 0x7FF000 && mySlot < 8) ? (ram[(fp + 0xA0 + mySlot) ^ 3] & 7u) : mySlot & 7u;
			mk.on = (cam >= 0x100000 && cam < 0x7FF000) ? 1 : 0;
		}
		g_spkMarker = mk;
	}
	if (g_spikeoutAILog && (fr % (g_spikeoutAICalib ? 6u : 30u)) == 0)
	{
		static FILE *af = NULL; if (!af) af = fopen("ai.txt", "w");
		float npd = -1.0f; int nps = -1;                       // nearest other player (pd=, ps= in ai.txt)
		{
			float mx = *(const float *) &ram[rob + 0x380], mz = *(const float *) &ram[rob + 0x388];
			for (unsigned q = 0; q < 8; q++)
			{
				if (q == node - 1) continue;
				UINT32 qr = 0x1A0000 + q * 0x4000;
				if (!(*(const UINT32 *) &ram[qr] & 1)) continue;
				float dx = *(const float *) &ram[qr + 0x380] - mx, dz = *(const float *) &ram[qr + 0x388] - mz, d = sqrtf(dx * dx + dz * dz);
				if (npd < 0 || d < npd) { npd = d; nps = (int) q; }
			}
		}
		if (af) { fprintf(af, "f=%u mode=%d ph=%u node=%u cnt=%u px=%.2f pz=%.2f nact=%d near=(%.2f,%.2f) d=%.2f bits=%02X start=%d mask=%08X gmode=%u hp=%d sp=%u key=%04X tgt=(%.2f,%.2f) enemy=%d ehp=%d arflg=%03X dy=%.2f a75=%d wn=%d mg=%d(%.1f,%.1f) act=%08X mot=%d enf=%08X step=%u cls=%u name=%d csc=%06X waza=%u ingame=%08X own=%08X tok1=%08X py=%.2f myact=%08X mymot=%d mykind=%u pd=%.2f ps=%d\n",
		          g_ppcTraceFrame, mode, phase, node, pcnt, px, pz, nact, ex, ez, found ? bestd : -1.0f, bits, wantsStart ? 1 : 0,
		          *(const UINT32 *) &ram[0x14002C], (unsigned) ram[0x10402C ^ 3], (int) (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2],
		          (unsigned) ram[(rob + 0x3F25) ^ 3],   /* 12/02 (owner, 24th): SP */
		          g_aiLogNavKey, g_aiLogTx, g_aiLogTz, g_aiLogTarget, g_aiLogEhp, g_aiLogArflg, g_aiLogDy, g_aiLogA75, g_aiLogWn, g_aiLogMemGate, g_aiLogMgX, g_aiLogMgZ,
		          tSlot >= 0 ? *(const UINT32 *) &ram[0x1A0000 + (unsigned) tSlot * 0x4000 + 0x38] : 0u,                     // target Rob: action
		          tSlot >= 0 ? (int) (short) *(const UINT16 *) &ram[(0x1A0000 + (unsigned) tSlot * 0x4000 + 0x3C) ^ 2] : -1,    // mot_num
		          tSlot >= 0 ? *(const UINT32 *) &ram[0x1A0000 + (unsigned) tSlot * 0x4000 + 0x4C] : 0u,                     // en_flag
		          tSlot >= 0 ? (unsigned) ram[(0x1A0000 + (unsigned) tSlot * 0x4000 + 0x6C) ^ 3] : 0u,                       // step
		          tSlot >= 0 ? (unsigned) ram[(0x1A0000 + (unsigned) tSlot * 0x4000 + 0x73) ^ 3] : 0u,                       // class
		          tSlot >= 0 ? (int) (short) *(const UINT16 *) &ram[(0x1A0000 + (unsigned) tSlot * 0x4000 + 0x15C) ^ 2] : -1,   // name (enemy kind)
		          tSlot >= 0 ? *(const UINT32 *) &ram[0x1A0000 + (unsigned) tSlot * 0x4000 + 0x2280] & 0xFFFFFF : 0u,        // CPU AI script
		          tSlot >= 0 ? (unsigned) *(const UINT16 *) &ram[(0x1A0000 + (unsigned) tSlot * 0x4000 + 0x227A) ^ 2] : 0u,  // AI technique
		          *(const UINT32 *) &ram[0x140128],
		          *(const UINT32 *) &ram[(*(const UINT32 *) &ram[0x140004] & 0x7FFFFF) + 0x14],     // link struct group id: own, node 1
		          *(const UINT32 *) &ram[(*(const UINT32 *) &ram[0x14000C] & 0x7FFFFF) + 0x14],
		          g_aiLogPy, *(const UINT32 *) &ram[rob + 0x38], (int) *(const UINT32 *) &ram[rob + 0x3C], (unsigned) *(const UINT32 *) &ram[rob + 0x44],
		          npd, nps);
			// 11/15 (user): who each live enemy is after and its flags. et= the slot of the Rob at its +0x32E4 (written by
			// 0x53F18; -1 = not a player Rob), etp= +0x325F (player number byte), ey= Rob y, ef= +0x00 flags, ek= +0x44
			// mot_kind, ek2= +0x48 mot_kind2, inv= +0x3F22 invincible timer. First the target (tSlot), then every live
			// enemy as E[slot](x,z,y,et,ef,ek,hp).
			auto etSlot = [&](UINT32 er) -> int {
				UINT32 t = *(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF;
				return (t >= 0x1A0000 && t < 0x1A0000 + 20 * 0x4000 && (t & 0x3FFF) == 0) ? (int) ((t - 0x1A0000) / 0x4000) : -1;
			};
			if (tSlot >= 0 && tSlot < 20)
			{
				UINT32 er = 0x1A0000 + (unsigned) tSlot * 0x4000;
				fprintf(af, "    T et=%d etp=%u ey=%.2f ef=%08X ek=%08X ek2=%08X inv=%u myslot=%u\n", etSlot(er), (unsigned) ram[(er + 0x325F) ^ 3],
				        *(const float *) &ram[er + 0x384], *(const UINT32 *) &ram[er], *(const UINT32 *) &ram[er + 0x44], *(const UINT32 *) &ram[er + 0x48],
				        (unsigned) *(const UINT16 *) &ram[(er + 0x3F22) ^ 2], node - 1);
			}
			fprintf(af, "    E");
			for (unsigned e2 = estart; e2 < 20; e2++)
			{
				UINT32 er = 0x1A0000 + e2 * 0x4000;
				int hp = (short) *(const UINT16 *) &ram[(er + 0x3F02) ^ 2];
				if (!(*(const UINT32 *) &ram[er] & 1) || hp <= 0) continue;
				fprintf(af, " E%u(%.1f,%.1f,%.2f,%d,%08X,%08X,%d)", e2, *(const float *) &ram[er + 0x380], *(const float *) &ram[er + 0x388],
				        *(const float *) &ram[er + 0x384], etSlot(er), *(const UINT32 *) &ram[er], *(const UINT32 *) &ram[er + 0x44], hp);
			}
			fprintf(af, "\n");
			fflush(af); }
	}
	// 11/17 (user): enemyact.txt (AIPlayerLog=1) - what each live enemy's own AI decided, to check it against what it does.
	// Read from ROM 11/17: the enemy think rules (0x70C00..0x72300) compare Rob +0x64 (distance to its target, sqrt of
	// the smallest +0x3288[obj] squared distance, written by 0x53FC8; +0x16C = the previous one) and start an action
	// (0x65370): the action number at +0x22C2, its input steps copied from the ROM table 0x8C08C to +0x227C.. (pad bits as
	// a player's: B 01 C 02 S 04 J 08 down 10 up/forward 20 right 40 left 80; FF ends) and +0x227A = the step now (FF done).
	// One line per change of an enemy's action / step / attack bit (mot_kind 0x00800000), at most once per frame.
	if (g_spikeoutAILog)
	{
		static FILE *eaf = NULL; static UINT32 eaLastF = 0xFFFFFFFFu;
		static UINT16 eaAct[20]; static UINT8 eaStep[20], eaAtk[20], eaLive[20];
		if (g_ppcTraceFrame != eaLastF)
		{
			eaLastF = g_ppcTraceFrame;
			if (!eaf) eaf = fopen("enemyact.txt", "w");
			for (unsigned e2 = estart; e2 < 20 && eaf; e2++)
			{
				UINT32 er = 0x1A0000 + e2 * 0x4000;
				int hp = (short) *(const UINT16 *) &ram[(er + 0x3F02) ^ 2];
				if (!(*(const UINT32 *) &ram[er] & 1) || hp <= 0) { eaLive[e2] = 0; continue; }
				UINT16 act = *(const UINT16 *) &ram[(er + 0x22C2) ^ 2];
				UINT8 step = ram[(er + 0x227A) ^ 3];
				UINT32 ek = *(const UINT32 *) &ram[er + 0x44];
				UINT8 atk = (ek & 0x00800000u) ? 1 : 0;
				if (eaLive[e2] && act == eaAct[e2] && step == eaStep[e2] && atk == eaAtk[e2]) continue;
				eaLive[e2] = 1; eaAct[e2] = act; eaStep[e2] = step; eaAtk[e2] = atk;
				UINT32 t = *(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF;
				int et = (t >= 0x1A0000 && t < 0x1A0000 + 20 * 0x4000 && (t & 0x3FFF) == 0) ? (int) ((t - 0x1A0000) / 0x4000) : -1;
				fprintf(eaf, "f=%u E%u act=%02X step=%02X seq=", g_ppcTraceFrame, e2, (unsigned) act, (unsigned) step);
				for (unsigned k = 0; k < 16; k++)
				{
					UINT8 v = ram[(er + 0x227C + k) ^ 3];
					if (v == 0xFF) break;
					fprintf(eaf, "%s%02X", k ? "," : "", (unsigned) v);
				}
				fprintf(eaf, " d=%.2f dprev=%.2f et=%d atk=%u mot=%d ek=%08X cls=%u hp=%d me=%u\n",
				        *(const float *) &ram[er + 0x64], *(const float *) &ram[er + 0x16C], et, (unsigned) atk,
				        (int) (short) *(const UINT16 *) &ram[(er + 0x3C) ^ 2], ek, (unsigned) ram[(er + 0x73) ^ 3], hp, node - 1);
			}
			if (eaf) fflush(eaf);
		}
	}
	return bits;
}
