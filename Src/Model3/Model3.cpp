/**
 ** Supermodel
 ** A Sega Model 3 Arcade Emulator.
 ** Copyright 2003-2026 The Supermodel Team
 **
 ** This file is part of Supermodel.
 **
 ** Supermodel is free software: you can redistribute it and/or modify it under
 ** the terms of the GNU General Public License as published by the Free
 ** Software Foundation, either version 3 of the License, or (at your option)
 ** any later version.
 **
 ** Supermodel is distributed in the hope that it will be useful, but WITHOUT
 ** ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 ** FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 ** more details.
 **
 ** You should have received a copy of the GNU General Public License along
 ** with Supermodel.  If not, see <http://www.gnu.org/licenses/>.
 **/

/*
 * Model3.cpp
 *
 * Implementation of the CModel3 class: a complete Model 3 machine.
 *
 * To-Do List
 * ----------
 *  - Save state format has changed slightly. No longer need dmaUnknownRegister
 *    in Real3D.cpp and security board-related variable was added to Model 3
 *    state. PowerPC timing variables have changed. Before 0.3a release,
 *    important to change format version #.
 *  - Remove FLIPENDIAN32() macros and have little endian devices flip data
 *    around themselves. Bus standard should be big endian.
 *  - ROM sets should probably be handled with a class that manages ROM
 *    loading, the game list, as well as ROM patching
 *  - Wrap up CPU emulation inside a class.
 *  - Update the to-do list! I forgot lots of other stuff here :)
 *
 * PowerPC Address Map (may be slightly out of date/incomplete)
 * -------------------
 * 00000000-007FFFFF  RAM
 * 84000000-8400003F  Real3D Status Registers
 * 88000000-88000007  Real3D Command Port
 * 8C000000-8C3FFFFF  Real3D Culling RAM (Low)
 * 8E000000-8E0FFFFF  Real3D Culling RAM (High)
 * 90000000-9000000B  Real3D VROM Texture Port
 * 94000000-940FFFFF  Real3D Texture FIFO
 * 98000000-980FFFFF  Real3D Polygon RAM
 * C0000000-C000FFFF  Netboard Shared RAM (Step 1.5+)
 * C0010000-C00101FF  Netboard Registers (Step 1.5+)
 * C0020000-C002FFFF  Netboard Program RAM (Step 1.5+)
 * C0000000-C00000FF  SCSI (Step 1.x)
 * C1000000-C10000FF  SCSI (Step 1.x) (Lost World expects it here)
 * C2000000-C20000FF  Real3D DMA (Step 2.x)
 * F0040000-F004003F  Input (Controls) Registers
 * F0080000-F0080007  Sound Board Registers
 * F00C0000-F00DFFFF  Backup RAM
 * F0100000-F010003F  System Registers
 * F0140000-F014003F  Real-Time Clock
 * F0180000-F019FFFF  Security Board RAM
 * F01A0000-F01A003F  Security Board Registers
 * F0800CF8-F0800CFF  MPC105 CONFIG_ADDR (Step 1.x)
 * F0C00CF8-F0800CFF  MPC105 CONFIG_DATA (Step 1.x)
 * F1000000-F10F7FFF  Tile Generator Pattern Table
 * F10F8000-F10FFFFF  Tile Generator Name Table
 * F1100000-F111FFFF  Tile Generator Palette
 * F1180000-F11800FF  Tile Generator Registers
 * F8FFF000-F8FFF0FF  MPC105 (Step 1.x) or MPC106 (Step 2.x) Registers
 * F9000000-F90000FF  NCR 53C810 Registers (Step 1.x?)
 * FEC00000-FEDFFFFF  MPC106 CONFIG_ADDR (Step 2.x)
 * FEE00000-FEFFFFFF  MPC106 CONFIG_DATA (Step 2.x)
 * FF000000-FF7FFFFF  Banked CROM (CROMxx)
 * FF800000-FFFFFFFF  Fixed CROM
 *
 * Endianness
 * ----------
 * We assume a little endian machine and so for speed, PowerPC RAM and ROM
 * regions are byte reversed, which means that aligned words can be read and
 * written without any conversion. Problems arise when the PowerPC accesses
 * little endian devices, like the tile generator, MPC10x, or Real3D. Then, the
 * access must be carried out carefully one byte at a time or by manually byte
 * reversing first (because the PowerPC will already have byte reversed it).
 *
 * System Registers
 * ----------------
 *
 * F0100014: IRQ Enable
 *   7   6   5   4   3   2   1   0
 * +---+---+---+---+---+---+---+---+
 * | ? |SND| ? |NET|VGP|VDP|VBL|VD0|
 * +---+---+---+---+---+---+---+---+
 *    SND   SCSP (sound)
 *    NET   Network
 *    VGP   GP done (geometry processing)
 *    VDP   DP done (display processing)
 *    VBL   VBlank start
 *    VD0   Unknown video-related
 *    0 = Disable, 1 = Enable
 *
 * Game Buttons
 * ------------
 *
 * For further information, see ReadInputs().
 *
 * Offset 0x04, bank 0:
 *
 *    7   6   5   4   3   2   1   0
 *  +---+---+---+---+---+---+---+---+
 *  | ? | ? |ST2|ST1|SVA|TSA|CN2|CN1|
 *  +---+---+---+---+---+---+---+---+
 *    CNx   Coin 1, Coin 2
 *    TSA   Test Button A
 *    SVA   Service Button A
 *    STx   Start 1, Start 2
 *
 * Offset 0x04, bank 1:
 *
 *    7   6   5   4   3   2   1   0
 *  +---+---+---+---+---+---+---+---+
 *  |TSB|SVB|EEP| ? | ? | ? | ? | ? |
 *  +---+---+---+---+---+---+---+---+
 *    EEP   Mapped to EEPROM (values written here are ignored)
 *    SVB   Service Button B
 *    TSB   Test Button B
 *
 * Offset 0x08:
 *
 *    7   6   5   4   3   2   1   0
 *  +---+---+---+---+---+---+---+---+
 *  |G27|G26|G25|G24|G23|G22|G21|G20|
 *  +---+---+---+---+---+---+---+---+
 *    G2x   Game-specific
 *
 * Offset 0x0C:
 *
 *    7   6   5   4   3   2   1   0
 *  +---+---+---+---+---+---+---+---+
 *  |G37|G36|G35|G34|G33|G32|G31|G30|
 *  +---+---+---+---+---+---+---+---+
 *    G3x   Game-specific
 *
 * Game-specific buttons:
 *
 *  Scud Race:
 *    G27   ---
 *    G26   Shift 2 when combined w/ G25, Shift 1 when combined w/ G24
 *    G25   Shift 4
 *    G24   Shift 3
 *    G23   VR4 Green
 *    G22   VR3 Yellow
 *    G21   VR2 Blue
 *    G20   VR1 Red
 *
 *  Virtua Fighter 3, Fighting Vipers 2:
 *    G27   Right
 *    G26   Left
 *    G25   Down
 *    G24   Up
 *    G23   Punch
 *    G22   Kick
 *    G21   Guard
 *    G20   Escape (VF3 only)
 *
 *  Sega Rally 2:
 *    G21   Hand Brake
 *    G20   View Change
 *
 *  Lost World, LA Machineguns:
 *    G20   Gun trigger
 *
 *  Star Wars Trilogy:
 *    G20   Event button
 *    G25   Trigger
 *
 *  Virtual On 2:
 *    G27   Left Lever Left
 *    G26   Left Lever Right
 *    G25   Left Lever Up
 *    G24   Left Lever Down
 *    G23   ---
 *    G22   ---
 *    G21   Left Turbo
 *    G20   Left Shot Trigger
 *    G37   Right Lever Left
 *    G36   Right Lever Right
 *    G35   Right Lever Up
 *    G34   Right Lever Down
 *    G33   ---
 *    G32   ---
 *    G31   Right Turbo
 *    G30   Right Shot Trigger
 *
 * Misc. Notes
 * -----------
 *
 * daytona2:
 *  - Base address of program in CROM: 0x600000
 *  - 0x10019E is the location in RAM which contains link type.
 *  - Region menu can be accessed by entering test mode, holding start, and
 *    pressing: green, green, blue, yellow, red, yellow, blue
 *   (VR4,4,2,3,1,3,2).
 *
 * magtruck:
 *    Found a way to unlock region in Magical truck
 *    If Midi data port returns 0, magtruck is locked to japan region
 *    if Midi data port returns 1, magtruck region can be changed to export, usa, australian
 *    We decided to make a rom patch instead of introducing a specific config to allow the region to be set
 *    Reminder : to change region in magtruck, use the region menu code
 *               enter Service menu with Test, then Start P1, Start P1, Service, Start P1, Service, Test (default keys : 6 then 1 1 5 1 5 6)
 *    note : rom patch is active by default, comment the patch in games.xml if you want Japan region
 *
 */

#include <unordered_map>
#include "Arena.h"
#include "Model3/SBPack.h"
#include "DevEnv.h"
#include "Model3.h"
#include "SBTeam.h"

#include <chrono>
#include <system_error>

#include <new>
#include <cstdio>
#include <cstdarg>   // va_list for SpikeoutGateNote (11/18)
#include <cmath>   // sqrtf for the AI-player camera-relative steering
#include <cstdlib>
#include <cstring>
#include <chrono>   // 11/23 AIProfile
#include <ctime>   // wall-clock stamp in p1_state.txt (shared between the 8 emulator processes)
#include "Supermodel.h"
#include "BillBoard.h"
#include "DriveBoard/JoystickBoard.h"
#include "DriveBoard/SkiBoard.h"
#include "DriveBoard/WheelBoard.h"
#include "Game.h"
#include "ROMSet.h"
#include "Model3/NetBoard.h"
#include "Model3/SimNetBoard.h"
#include "SDLIncludes.h"
#include "Model3/Spikeout8Link.h"
#include "Model3/Spikeout8Credit.h"
#include "Stream/Satellite.h"
#include "Network/Netlink.h"   // (is our clone a NETLINK player?)
#include "OSD/Audio.h"
#include "OSD/Video.h"
#include "Util/Format.h"
#include "Util/ByteSwap.h"
#include <functional>
#include <set>
#include <iostream>
#include <algorithm>
#include <mutex>
#include <string>

// WatchWrite: also append log lines to watch.txt so capture does not depend on
// the console. Opened lazily on first watched write.
static FILE *g_watchFile = nullptr;
#define WLOG(...) do { printf(__VA_ARGS__); if (!g_watchFile) g_watchFile = fopen("watch.txt", "w"); if (g_watchFile) { fprintf(g_watchFile, __VA_ARGS__); fflush(g_watchFile); } } while (0)

// TaskArrayLog: log every RAM access to the player task arrays [fa_player+0x10, fa_player+0x50)
// with the accessing PC, to find every accessor empirically. fa_player = *(0x104114) & 0x7FFFFF.
bool g_taskArrayLog = false;
static FILE *g_taskLogFile = nullptr;
static unsigned char g_taskSeen[0x20000];  // dedup by PC>>2 (PC < 0x80000); log each accessor once
#define TASKLOG(A, ISW, SZ) do { if (g_taskArrayLog && (A) < 0x00800000) { \
    UINT32 _fp = (*(UINT32 *) &ram[0x104114]) & 0x7FFFFF; \
    if ((A) >= _fp+0x10 && (A) < _fp+0x50) { \
      UINT32 _pc = ppc_get_pc(); unsigned _k = (_pc>>2) & 0x1FFFF; \
      if (!g_taskSeen[_k]) { g_taskSeen[_k] = 1; \
        if (!g_taskLogFile) g_taskLogFile = fopen("tasklog.txt", "w"); \
        if (g_taskLogFile) { fprintf(g_taskLogFile, "%c%d PC=%08X off=0x%02X\n", (ISW)?'W':'R', (SZ), _pc, (unsigned)((A)-_fp)); fflush(g_taskLogFile); } \
      } } } } while (0)

// Spikeout 8-player task-array shadow (emulator-side fix for the 4-entry task arrays).
// The game's per-player task arrays live at fa_player+0x10/+0x20/+0x30/+0x40 with only 4 entries
// each (0x10 apart), so players 5-8 (indices 4-7) overrun into the next array. We leave indices 0-3
// in native RAM untouched (4-player behaviour byte-identical) and redirect indices 4-7 to this shadow,
// keyed on the accessing instruction (PC -> which array). fa_player = *(0x104114) & 0x7FFFFF.
bool g_spikeofe8task = false;
static bool g_spikeoutIdleLog = false;   // 11/13 IdleSkipLog=1 -> idlelog.txt
// 11/27 Headless (Main.cpp sets it): the tile generator's 2D layers are not drawn line by line (about 19% of the
// PPC thread). Nothing in the game reads them; only the window (and the satellite HUD, never headless) uses them.
bool g_skipTileDraw = false;

// Spikeout AI player (prototype): when AIPlayer=1, this cabinet's local player (node 0x10065B)
// is driven by a simple heuristic instead of the human controls - it steers toward the nearest
// active enemy and presses Beat in range, so cabinets 02-04 can be bots in a link game. The
// generated input replaces the human bits in ReadInputs(0x08); the net board shares it like any
// player input, so no ROM change and no desync. Robs: 0x1A0000+slot*0x4000, pos floats at +0x380
// (x) / +0x388 (z), active = flags(+0x00) bit0; players are slots 0-7, enemies 8+.
extern int g_atkLog, g_atkHp[8];   // 12/03 AtkLog (defined at AtkLogUpdate)
static bool g_spikeoutP1Invincible = false; // P1Invincible=1: keep player 1 invincible, to record waypoints (must be set on every cabinet)
static float g_spikeoutJumpMul = 1.0f;       // 11/26 PlayerJumpMul=X (1.0-6.0): players jump X times as high (must be the same on every cabinet)
static bool g_spikeoutSpikeJr = false;      // 11/23 SpikeJr=1: players who picked Spike play Spike Jr (character 4; must be set on every cabinet)
static UINT8 g_spikeoutJrChar = 4;          // 11/27 (owner, for one test): SpikeJrChar = the character Spike becomes (4 Jr, 33 NORAH)
static UINT8 g_spikeoutForceCharP1 = 0;     // 11/27 (owner, one test): ForceCharP1 = N - the owner's cheat, player 1 Rob +0x3F00 word = (N << 24) | 450 every frame
// 12/11 (owner) FriendlyAttack=1: players 0-3 and 4-7 are two sides - their attacks hit the other side's players, and the
// bots take the other side's players as enemies. (8-link only; every cabinet must have the same setting.)
// The game's attack target mask (Rob +0x1BDC, one bit per slot, slot 0 = the top bit; 0x26EB0) of a player is
// 0x00FFFFFF with the 8-link patches (slots 8-31); the cave at 0x1420 adds 0x0F000000 (slots 4-7) for slots 0-3 and
// 0xF0000000 (slots 0-3) for slots 4-7. The player-player pairs of the collision loop (0x272B8) went through 0x27384, which
// passes only when one of the two has Rob +0x48 bit 0x10000000 - they go straight to the pair test 0x273A4 now
// 12/11 (owner) GreatTyphoon=1: "more enemies whatever the link count" - the enemy lists as with a full cabinet. Each
// enemy entry has a player-count mask (generator entries +0xE, list records +0x24; bit n-1 = n players); the game tests
// it with its player count (r13-0x1E80, the popcount of the in-game mask, 0x6DA2C) and skips the entry when its bit is
// off. These three reads become 4, so every count gets the 4-player enemies. (Boss HP and the rest keep the real count.)
static const Spikeout8LinkPatch s_fullListPatch[] =
{
	{ 0x5AD6C, 0x886DE180, 0x38600004 },   // generator entry: lbz r3,-0x1e80(r13) -> li r3,4
	{ 0x5CF6C, 0x88CDE180, 0x38C00004 },   // list record:     lbz r6,-0x1e80(r13) -> li r6,4
	{ 0x5D11C, 0x88CDE180, 0x38C00004 },   // list record:     lbz r6,-0x1e80(r13) -> li r6,4
};
static const Spikeout8LinkPatch s_friendlyPatch[] =
{
	{ 0x01420, 0x00000000, 0x3CE00100 },   // lis r7,0x0100
	{ 0x01424, 0x00000000, 0x38E7FFFF },   // addi r7,r7,-1        0x00FFFFFF: slots 8-31 (as before)
	{ 0x01428, 0x00000000, 0x880E0072 },   // lbz r0,0x72(r14)     the attacker's slot
	{ 0x0142C, 0x00000000, 0x28000004 },   // cmplwi r0,4
	{ 0x01430, 0x00000000, 0x41800014 },   // blt 0x1444
	{ 0x01434, 0x00000000, 0x28000008 },   // cmplwi r0,8
	{ 0x01438, 0x00000000, 0x40800010 },   // bge 0x1448
	{ 0x0143C, 0x00000000, 0x64E7F000 },   // oris r7,r7,0xF000    slots 4-7: + slots 0-3
	{ 0x01440, 0x00000000, 0x48000008 },   // b 0x1448
	{ 0x01444, 0x00000000, 0x64E70F00 },   // oris r7,r7,0x0F00    slots 0-3: + slots 4-7
	{ 0x01448, 0x00000000, 0x48025B34 },   // b 0x26F7C            (stw r7,0x1BDC(r14))
	{ 0x26EF0, 0x3CE00100, 0x4BFDA530 },   // b 0x1420             the player's mask (was the 8-link lis r7,0x0100)
	{ 0x26F28, 0x3CE00100, 0x4BFDA4F8 },   // b 0x1420             the player's special-attack mask
	{ 0x272B8, 0x408200CD, 0x408200ED },   // bnel 0x273A4         player-player pairs: the pair test (was bnel 0x27384)
};
// 12/26 (owner: "a hit on every other player", "only when the arena is on") FriendlyAttack=2: everybody against everybody - the
// mask of a player (slots 0-7) is all slots but its own. The rest as s_friendlyPatch.
static const Spikeout8LinkPatch s_friendlyAllPatch[] =
{
	{ 0x01420, 0x00000000, 0x3CE00100 },   // lis r7,0x0100
	{ 0x01424, 0x00000000, 0x38E7FFFF },   // addi r7,r7,-1        0x00FFFFFF: slots 8-31 (as before)
	{ 0x01428, 0x00000000, 0x880E0072 },   // lbz r0,0x72(r14)     the attacker's slot
	{ 0x0142C, 0x00000000, 0x28000008 },   // cmplwi r0,8
	{ 0x01430, 0x00000000, 0x40800010 },   // bge 0x1440
	{ 0x01434, 0x00000000, 0x3CE08000 },   // lis r7,0x8000
	{ 0x01438, 0x00000000, 0x7CE70430 },   // srw r7,r7,r0         its own bit
	{ 0x0143C, 0x00000000, 0x7CE738F8 },   // nor r7,r7,r7         all the others
	{ 0x01440, 0x00000000, 0x48025B3C },   // b 0x26F7C            (stw r7,0x1BDC(r14))
	{ 0x26EF0, 0x3CE00100, 0x4BFDA530 },   // b 0x1420
	{ 0x26F28, 0x3CE00100, 0x4BFDA4F8 },   // b 0x1420
	{ 0x272B8, 0x408200CD, 0x408200ED },   // bnel 0x273A4
};
static bool g_spikeoutFriendly = false;
static bool g_spikeoutFriendlyAll = false;
static bool g_spikeoutTimerStop = false;    // 11/17 TimerStop=1: hold the countdown timers at 99 with 4 or fewer players too (5+ always hold; must be set on every cabinet)
static bool g_spikeoutAI = false;
#include <atomic>
extern std::atomic<bool> g_streamHumanJoined;   // Stream/SessionServer.cpp (P4): a streaming client has taken this slot (SV-11)
extern std::atomic<uint64_t> g_streamHumanLeftMs;   // 12/05: when that player left (0 = still here)
// 12/05 (owner): a STREAM / REMOTE / NETLINK slot with a bot (launcher BOT, AIPlayer = 1): the bot plays while nobody is
// connected, a player who connects takes over (same character, from where it is), 3 s after the player left the bot plays
// again. (P4: the bot stopped for good at the first player.)
static bool SpkHumanHere()
{
	if (!g_streamHumanJoined.load()) return false;
	const uint64_t left = g_streamHumanLeftMs.load();
	if (!left) return true;
	const uint64_t now = (uint64_t) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
	if (now - left < 3000) return true;
	g_streamHumanJoined.store(false);
	printf("[Bot] The player left 3 s ago: the bot plays again\n");
	return false;
}
// 12/05 (owner): our player's name for the name tags - in our own link record (+0x23C "NAM1", +0x240.. 128 bytes UTF-8;
// the game never reads +0x230..+0x2FF), so every cabinet, the satellite and the netlink clients get it. Main.cpp sets it:
// a stream / netlink player's Discord name while connected, a LOCAL cabinet's ini PlayerName (or "P<slot>").
static std::mutex s_linkNameMx;
static std::string s_linkName;
static std::atomic<bool> s_linkNameClient{ false };   // 12/05: a netlink client (lobby NETLINK slot) writes its own name too
// 12/11 (owner: the Discord icon on the name tag): our player's Discord avatar in our own link record +0x2DC..+0x2F4 (25
// bytes: +0 user ID, 8 bytes big-endian; +8 avatar hash, 16 bytes; +24 flags: 1 set, 2 has a hash, 4 animated "a_", 8 the
// server avatar). Main.cpp builds it; a new name clears it (a stream player is somebody else)
static uint8_t s_linkAv[25];
void SpikeoutSetPlayerName(const std::string &name)
{
	std::lock_guard<std::mutex> lk(s_linkNameMx);
	s_linkName = name.substr(0, 127);
	memset(s_linkAv, 0, sizeof(s_linkAv));
}
void SpikeoutSetPlayerAvatar(const uint8_t av[25])
{
	std::lock_guard<std::mutex> lk(s_linkNameMx);
	memcpy(s_linkAv, av, sizeof(s_linkAv));
}
void SpikeoutSetNetlinkClientName(const std::string &name)
{
	SpikeoutSetPlayerName(name);
	s_linkNameClient = !name.empty();
}
static float g_nameTagHeight = 0.6f;   // ini NameTagHeight (12/05 owner: "a bit higher" 0.4 -> 0.6): the top of the head, this far above the Rob's position (y up; 12/05 measured: 0.4 = the hair); the tag goes a few pixels above it on the screen (Main.cpp)
static int g_spikeoutAIChar = -1;   // AIChar (11/14): the character a bot picks on a new session's select screen - 0 Spike,
                                    // 1 White, 2 Linda, 3 Tenshin (or the names); -1 / empty = whatever the cursor is on
// 12/20 (owner: "8 characters on the select screen, in link play too"): SBChars - Spikers Battle's Gorn, Alberto, Hikaru and
// Fengli drawn on Spikeout's Spike, White, Linda and Tenshin (their bones and moves). On the character select Shift switches
// this cabinet between the two (the renderer shows the pick at once); Beat picks as before. The choice goes into our own link
// record +0x2F8 ("SB" 0x5342 in the high half, 1 = Spikers Battle; the game never reads +0x230..+0x2FF), so every linked
// cabinet draws that player the same; g_sbSlot[slot] is the result for the renderer (New3D.cpp, which tells the slot by
// the costume's texture offset). A bot takes AIChar gorn / alberto / hikaru / fengli (or 4-7).
bool g_sbChars = false;
const UINT8 *g_sbCrom = nullptr;	// 12/29: the game's own CROM, banks from 0x800000 (New3D.cpp: Akemi's textures)
static UINT8 s_sbOwn = 0;
static int s_sbOwnLoad = -1;	// 12/27: the published set of a state just loaded (SpikeoutSBCharsTick)
static bool s_sbOwnKeep = false;	// 12/27: who plays came with a state: a bot keeps that set until its next select / continue
static bool s_sbLoaded = false;	// 12/25: a state was loaded - the players' flags count at once (SpikeoutSBCharsTick)
static int g_sbBotPick = 0;
// 12/25 (owner: after a state load on the select the lever did nothing): the select's own state (Sel8Input), kept in the save state
static bool s_sel8New = false;	// 12/22 (owner: on the second continue the lever did nothing): set when a select (or a continue) starts
static bool s_sel8Done = false;	// decided: the lever no longer moves the cursor
static int s_sel8Kind = 0, s_sel8Snd = -1;	// 1 the select, 2 a continue, 0 none; the cell the move sound was last for
static int s_sel8Load = 0;	// a loaded state's, for the next start of Sel8Input: 0 none, else (cell + 1) | decided << 8
static bool g_sbForceAll = false;	// SBForceAll=1 (dev): every slot drawn as Spikers Battle
volatile UINT8 g_sbColour[8] = {};	// 12/21: the players' costume colours 0-7, for the renderer (texture banks 6-9)
volatile INT16 g_sbHand[8][2] = { { -1, -1 }, { -1, -1 }, { -1, -1 }, { -1, -1 }, { -1, -1 }, { -1, -1 }, { -1, -1 }, { -1, -1 } };	// 12/22: the new characters' hand shapes (SBGripTick): -1 none, else shape | 0x100 pointing hand
volatile UINT8 g_sbSlot[8] = {};
volatile UINT8 g_sbBody[8] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };	// 12/22: the players' bodies 0-3 for the mini map's icons (New3D.cpp); 0xFF = not in play
volatile float g_sbPos[8][3] = {}; volatile int g_sbSelf = 0;	// and their places, and the own slot
volatile int g_sbSelect = -1;	// on the select screen: our own choice (the renderer shows it on every character there); -1 elsewhere
volatile int g_sbHudChar = -1;	// 12/20: the HUD's player (own node) is a Spikers Battle character: its Spikeout body (0 Spike, 1 White, 2 Linda,
				// 3 Tenshin) - TileGen draws partover/hud_face_N / hud_name_N over the face and name tiles; -1 = none
// 12/20: the name of slot s's character when it is a Spikers Battle one (ch = its Spikeout body 0-3), else nullptr
#include "Graphics/AllyList.h"
static const char *SBCharName(unsigned ch, unsigned slot)
{
	static const char *const kSB[4][4] = { { "GORN", "ALBERTO", "HIKARU", "FENGLI" }, { "RUDOLF", "RAPHAEL", "KITTY", "SHENLONG" }, { "CHAMP", "TSUKA", "BULLET", "CLAY" }, { "JUNIOR", "", "", "AKEMI" } };	// 12/22: set 2; 12/29 set 4
	return (slot < 8 && ch <= 3 && g_sbSlot[slot]) ? kSB[(g_sbSlot[slot] - 1) & 3][ch] : nullptr;
}
bool g_spkResetWanted = false;	// 12/27: the main loop resets the game (a new NVRAM has its COMM ID now)
static void SpikeoutSBCharsTick(UINT8 *ram);
extern void SetEffectStage(int stage, int area, bool rain);   // R3DEffects.cpp
static bool Sel8Test(); extern volatile int g_sel8Cell, g_cont8Row; extern volatile bool g_sel8On;
static void SpikeoutSBInput(const UINT8 *ram, UINT8 &data);
// 12/21 (owner: "port the moves"): partover/sbmot_N.bin (N = body 0 Spike/Gorn, 1 White/Alberto, 2 Linda/Hikaru, 3 Tenshin/
// Fengli; made by spkrbtl_work/sb2spk.py) holds Spikers Battle motions converted to Spikeout's motion format, each one standing
// in for a Spikeout motion id and retimed to that motion's length (so the game's timing does not change). They go into an
// empty part of CROM bank 12 (0xFF614000-0xFF7FBFFF, all 0xFF in the ROM; the motions live in that bank) with an own copy
// of the motion table per character. When the game loads the table's address (lwz from 0xFFB00008) while r14 - the object
// being animated - is a player who is a Spikers Battle character, Read32 gives that character's copy instead.
// File: 'SBM1', u32 n, u32 base, u32 len, n x (u32 motion id, u32 p0..p5), then len bytes (big-endian) for 'base'.
// 12/21 (owner: throws): ids 3401... = the thrown one's motions (any object plays them), so the tables are longer than the ROM's
// 3400 entries and table 4 = the ROM's own motions + those, for everybody who is not a Spikers Battle player.
static const UINT32 kSBMotMax = 3500;
// 12/22 (owner: SB's motions for the new four): index = set 2 ? 4 + body : body; [8] = everybody else. The tables moved to the empty fixed
// CROM 0xFF8A0000 (bank 12 holds the motions of both sets: set 1 0xFF620000-0xFF751000, set 2 from 0xFF751000; partover/v2/sbmot_N.bin).
// set 3 (Champ Tsuka Bullet Clay, partover/v3): 8 + body; its motions in the gaps of the others, its hits and tables further on in the empty CROM
static const int kSBSets = 12;
static UINT32 g_sbMotTab[kSBSets + 1] = {};
static UINT8 g_sbMotHas[kSBSets][3401];
static const char *SBSetFile(char *nm, size_t sz, int c, const char *what);
static int SBSetIdx(unsigned slot, unsigned body) { const UINT8 v = slot < 8 ? g_sbSlot[slot] : 0; return body > 3 || !v || v > 4 || (v == 4 && body != 3) ? -1 : (v - 1) * 4 + (int) body; }	// motion id has a Spikers Battle stand-in (for the first-use log line)
// 12/29 (owner: 18 characters): set 4 = Spike Jr. (the game's own character 4, picked as Spike: nothing of ours but the names and pictures)
// and, on Tenshin's body, Akemi (15): the enemy Akemi's model with Shenlong's (7) moves
static const int kSBIdx = 16;
static int SBMovIdx(int idx) { return idx == 15 ? 7 : idx; }	// whose motions, hits and scripts
static std::vector<UINT8> g_sbX;	// the memory at 0xFD000000 (nothing there on the board): Akemi's motion table and what differs in her motions (SBAkemiLoad)
static UINT32 SBXRead(UINT32 addr, int n) { const UINT32 o = addr & 0xFFFFFF; UINT32 v = 0; for (int k = 0; k < n; k++) v = v << 8 | (o + k < g_sbX.size() ? g_sbX[o + k] : 0xFF); return v; }
static const char *SBDataDir() { const char *e = DevEnv("PONMI_SBDIR"); return e && strlen(e) < 200 ? e : "partover"; }	// TEMP 12/21: test data
static const char *SBSetFile(char *nm, size_t sz, int c, const char *what) { snprintf(nm, sz, "%s%s/%s_%d.bin", SBDataDir(), c < 4 ? "" : c < 8 ? "/v2" : c < 12 ? "/v3" : "/v4", what, c & 3); return nm; }	// c = set x 4 + body
static void SBMotLoad(UINT8 *crom)
{
	UINT8 *bank = crom + 0x800000 + 12 * 0x800000;
	for (int i = 0x614000; i < 0x7FC000; i += 0x1000)
		if (bank[i] != 0xFF || bank[i + 0x7FF] != 0xFF) { printf("SB motions: CROM bank 12 is not empty at %X - not used\n", i); return; }
	for (int i = 0x0A0000; i < 0x0A0000 + (kSBSets + 1) * 0x15000; i++)
		if (crom[i] != 0xFF) { printf("SB motions: the fixed CROM is not empty at %X - not used\n", i); return; }
	auto tabOf = [&](int c) { return crom + 0x0A0000 + c * 0x15000; };	// 3500 x 24 = 0x14820 each
	for (int c = 0; c <= kSBSets; c++)
	{
		for (UINT32 i = 0; i < kSBMotMax; i++)	// an id nobody filled in = motion 1
			memcpy(tabOf(c) + i * 24, crom + 0x300010 + (i < 3400 ? i : 0) * 24, 24);
	}
	g_sbMotTab[kSBSets] = 0xFF8A0000 + kSBSets * 0x15000;
	for (int c = 0; c < kSBSets; c++)
	{
		char nm[260]; SBSetFile(nm, sizeof(nm), c, "sbmot");
		FILE *f = SBFile(nm);
		if (!f) continue;
		UINT32 h[4] = {};
		if (fread(h, 4, 4, f) != 4 || h[0] != 0x314D4253 || h[1] > 3400 || h[2] < 0xFF614000 || h[2] + h[3] > 0xFF7FC000) { fclose(f); printf("SB motions: %s is not valid\n", nm); continue; }
		const UINT32 tab = 0xFF8A0000 + c * 0x15000;
		for (UINT32 i = 0; i < h[1]; i++)
		{
			UINT32 e[7];
			if (fread(e, 4, 7, f) != 7) break;
			if (e[0] >= 1 && e[0] <= 3400) { memcpy(tabOf(c) + (e[0] - 1) * 24, &e[1], 24); g_sbMotHas[c][e[0]] = 1; }
			else if (e[0] > 3400 && e[0] <= kSBMotMax)
				for (int k = 0; k <= kSBSets; k++) memcpy(tabOf(k) + (e[0] - 1) * 24, &e[1], 24);
		}
		for (UINT32 j = 0; j < h[3]; j++)
		{
			const int b = fgetc(f);
			if (b < 0) break;
			bank[((h[2] & 0x7FFFFF) + j) ^ 3] = (UINT8) b;
		}
		fclose(f);
		g_sbMotTab[c] = tab;
		// (12/28: and the motion itself, as long as its record: see SBHitLoad, 1725)
		if (c == 2 && g_sbMotHas[c][1725])
		{
			const UINT32 p = (*(const UINT32 *) (tabOf(c) + (1725 - 1) * 24)) & 0x7FFFFF;
			if (p + 2 <= 0x7FC000 && bank[p ^ 3] == (594 >> 8) && bank[(p + 1) ^ 3] == (594 & 0xFF)) { bank[p ^ 3] = 0; bank[(p + 1) ^ 3] = 250; }
		}
		printf("SB motions: set %d body %d, %u motions\n", c / 4 + 1, c & 3, h[1]);
	}
}
// 12/21 (owner: "the rest of the moves too"): Spikeout's move scripts (byte code 0xFFF12000-0xFFF2A000, one block per character) with the
// strings of the four Spikers Battle characters: partover/sbscr_N.bin (spkrbtl_work/sbscript.py) = 'SBC1', u32 n, n x (u32
// address, u32 bytes, data). New code goes to the empty CROM 0xFF88F000 + N * 0x400; the rest are bytes that only a player who
// is that character reads in place of the ROM's (r14 = the player, all through the interpreter).
static std::unordered_map<UINT32, UINT8> g_sbScr[kSBSets];	// 12/24: every set (Raphael has strings of his own too)
static UINT32 g_sbScrLo = 0xFFFFFFFFu, g_sbScrHi = 0;
static void SBScrLoad(UINT8 *crom)
{
	for (int c = 0; c < kSBSets; c++)
	{
		char nm[260]; SBSetFile(nm, sizeof(nm), c, "sbscr");
		FILE *f = SBFile(nm);
		if (!f) continue;
		UINT32 h[2] = {}, e[2];
		if (fread(h, 4, 2, f) == 2 && h[0] == 0x31434253 && h[1] <= 200)
			for (UINT32 i = 0; i < h[1] && fread(e, 4, 2, f) == 2 && e[1] <= 0x400; i++)
				for (UINT32 k = 0; k < e[1]; k++)
				{
					const UINT32 a = e[0] + k; const int b = fgetc(f);
					if (b < 0) break;
					if (a >= 0xFF88F000u && a < 0xFF890000u) crom[(a & 0x7FFFFF) ^ 3] = (UINT8) b;
					else if (a >= 0xFFF12000u && a < 0xFFF2A000u) { g_sbScr[c][a] = (UINT8) b; g_sbScrLo = std::min(g_sbScrLo, a); g_sbScrHi = std::max(g_sbScrHi, a); }
				}
		fclose(f);
	}
}
// n bytes at addr as this player reads them; false = nothing of ours there
// 12/25 (owner: "the satellite goes out of step"): the motions, the hit records and the scripts are read together, always in this order, before
// the first frame runs (or a state is loaded). Each used to be read at its first use: a cabinet that joined in the middle of a fight could read
// the scripts first, their code at 0x08F000 made SBHitLoad say "not empty" and no hit record was used there at all; and the records the state's
// moves point to were not there yet.
static void SBHitLoad(UINT8 *crom);
static void SBAkemiLoad(const UINT8 *crom);
static void SBPreload(UINT8 *crom)
{
	static bool s_loaded = false;
	if (s_loaded) return;
	s_loaded = true;
	SBMotLoad(crom); SBHitLoad(crom); SBScrLoad(crom); SBAkemiLoad(crom);
}
static bool SBScrRead(const UINT8 *ram, UINT8 *crom, UINT32 addr, int n, UINT32 &out)
{
	SBPreload(crom);
	if (addr + n <= g_sbScrLo || addr > g_sbScrHi) return false;
	const UINT32 r14 = ppc_get_gpr(14);
	if (r14 < 0x1A0000 || r14 >= 0x1C0000 || (r14 & 0x3FFF) || !g_sbSlot[(r14 - 0x1A0000) >> 14]) return false;
	const int ch = SBMovIdx(SBSetIdx((r14 - 0x1A0000) >> 14, ram[(r14 + 0x3F00) ^ 3]));
	if (ch < 0 || g_sbScr[ch].empty()) return false;
	bool any = false; UINT32 v = 0;
	for (int k = 0; k < n; k++)
	{
		const auto it = g_sbScr[ch].find(addr + k);
		if (it != g_sbScr[ch].end()) any = true;
		v = v << 8 | (it != g_sbScr[ch].end() ? it->second : crom[((addr + k) & 0x7FFFFF) ^ 3]);
	}
	if (any) out = v;
	return any;
}
// 12/21 (owner: the lose pose when nobody touches the lever for a while): it stands in for the game's warming-up and tired
// motions. The game also starts the warming-up one on the character select and as a stage begins (no wait before it): there the
// player keeps the body's own. Told apart by how long the motion before it - the stance - had lasted (it waits 200 frames or more).
static unsigned s_sbPrevM[8] = {}; static UINT32 s_sbPrevF[8] = {}; static bool s_sbIdleOk[8] = {};
static UINT8 s_sbHeld[8] = {}; static int s_sbCnt[8] = {}; static bool s_sbAlive[8] = {};	// the flags in use (SpikeoutSBCharsTick); saved with the idle poses' clocks
static bool SBIdleMotion(unsigned m) { return m == 1044 || m == 2561 || m == 2486 || m == 751 || m == 3337 || m == 3338; }
static bool SpikeoutInStage(const UINT8 *ram);
static bool g_bjEnemy = false;	// TEMP 12/22
static void SBIdleTick(const UINT8 *ram)	// once a frame
{
	const bool stage = SpikeoutInStage(ram);
	for (unsigned k = 0; k < 8; k++)
	{
		const unsigned m = *(const UINT16 *) &ram[(0x1A003C + k * 0x4000) ^ 2];
		if (m != s_sbPrevM[k] || !stage || ram[(0x1A1E0D + k * 0x4000) ^ 3] == 0) { s_sbPrevM[k] = m; s_sbPrevF[k] = g_ppcTraceFrame; }	// (+0x1E0D 0 = not in play yet: the loading and the map; the stance runs there too)
	}
}
static bool SBIdleLose(unsigned nd)	// node nd (0-7) is in, or just starting, an idle motion: the lose pose?
{
	if (!SBIdleMotion(s_sbPrevM[nd])) s_sbIdleOk[nd] = g_ppcTraceFrame - s_sbPrevF[nd] >= 100;
	return s_sbIdleOk[nd];
}
static UINT32 SBMotTable(const UINT8 *ram, UINT8 *crom)
{
	SBPreload(crom);
	const UINT32 r14 = ppc_get_gpr(14);
	if (r14 < 0x1A0000 || r14 >= 0x1C0000 || (r14 & 0x3FFF)) return g_sbMotTab[kSBSets];	// 8 nodes
	const unsigned nd = (r14 - 0x1A0000) >> 14;
	const int who = SBSetIdx(nd, ram[(r14 + 0x3F00) ^ 3]), ch = SBMovIdx(who);
	if (ch < 0 || !g_sbMotTab[ch]) return g_sbMotTab[kSBSets];
	const unsigned m = *(const UINT16 *) &ram[(r14 + 0x3C) ^ 2];
	static FILE *il = DevEnv("PONMI_IDLELOG") ? fopen("idlelog.txt", "w") : nullptr;	// TEMP 12/21
	if (il && nd == 0 && SBIdleMotion(m)) { static UINT32 l = 0; static unsigned lm = 0; static UINT32 lf = 0; const UINT32 fr = *(const UINT32 *) &ram[r14 + 0x40];
		if (g_ppcTraceFrame > l + 1 || m != lm || g_ppcTraceFrame - lf >= 60) { lf = g_ppcTraceFrame; fprintf(il, "%u m%u prev%u since%u act%08X lose%d |", g_ppcTraceFrame, m, s_sbPrevM[nd], s_sbPrevF[nd], *(const UINT32 *) &ram[r14 + 0x38], (int) SBIdleLose(nd)); for (int q = 0x3C; q < 0x80; q += 4) fprintf(il, " %08X", *(const UINT32 *) &ram[r14 + q]); fprintf(il, " lr %08X\n", ppc_get_lr()); fflush(il); }
		l = g_ppcTraceFrame; lm = m; }
	if (who == 15 && !g_sbX.empty()) return SBIdleMotion(m) && !SBIdleLose(nd) ? 0xFD000000u + kSBMotMax * 24 : 0xFD000000u;
	if (SBIdleMotion(m) && !SBIdleLose(nd)) return g_sbMotTab[kSBSets];
	if (m >= 1 && m <= 3400 && g_sbMotHas[ch][m] == 1) { g_sbMotHas[ch][m] = 2; printf("SB motions: node %u (set index %d) plays Spikeout motion %u as Spikers Battle\n", nd + 1, ch, m); }
	return g_sbMotTab[ch];
}
// 12/21 (owner: "the moves are a mess"): the hit records. Fixed CROM 0xFFAD0000 = one pointer per motion id; record: +14 hit
// start, +16 hit end, +18 end (u16), +20 4, +21 the body part that hits (0x1E/0x1F hands, 0x14/0x15 feet; Spikers Battle has
// the same numbers). A Spikers Battle move in a kick's place would still hit with the foot, so partover/sbhit_N.bin ('SBH1',
// u32 n, n x (u32 motion id, u32 part)) gives the part: a copy of the record with that part goes to an empty (0xFF) piece of
// the fixed CROM (0xFF880000) and the pointer read returns the copy for a player who is a Spikers Battle character.
static UINT32 g_sbHitPtr[kSBSets][3401], g_sbHitNew[100];	// [SBSetIdx]; g_sbHitNew: ids 3401..., the thrown one's records
// 12/28 (owner: "Kitty's B+J is a double jump"): her three (2084-2086, short / middle / long) have no part 0x300 ("jumps by its own motion"),
// so the game's own jump came first and the somersault on top. Every other character's record has one. It is put in behind the hit
// (word 18), as SBCharMaker does it for the others: the frames of Linda's own, moved along with the hit; the rest from Linda's record.
// A pack that has it already stays as it is
static void SBKittyJump(std::vector<UINT8> &r, UINT32 id, const UINT8 *crom)	// r = the record, big-endian
{
	auto w = [&](size_t k) { return r[2 * k] << 8 | r[2 * k + 1]; };
	if (r.size() < 40 || w(6) != 0x200 || w(10) >> 8 != 4 || w(18) != 0x800) return;
	const UINT32 p = *(const UINT32 *) &crom[0x2D0000 + 4 * id];
	if (p < 0xFF800000 || p >= 0xFFFFFF80 || (p & 3)) return;
	UINT8 part[24];
	for (UINT32 k = 0; k < 24; k++) part[k] = crom[((p & 0x7FFFFF) + 36 + k) ^ 3];
	if (part[0] != 3 || part[1] != 0) return;
	const UINT8 from = id == 2084 ? 11 : 10, to = id == 2084 ? 35 : 32;
	part[2] = part[4] = part[6] = 0; part[3] = from; part[5] = part[7] = to;
	r.insert(r.begin() + 36, part, part + 24);
}
// 12/28 (owner: "a special throw on an ally takes the lightning from the thrown one"): the command that takes one special stock away
// (0016, frame 1) stands in the thrower's record for everybody, only Shenlong's (2977) has none and the one he throws (3456) has it.
// It is moved to where it belongs. A pack that has it right already stays as it is
static const UINT8 s_sbStockCmd[8] = { 0x00, 0x16, 0x00, 0x01, 0x01, 0x00, 0x00, 0x00 };
static void SBShenlongStock(std::vector<UINT8> &r, UINT32 id)	// r = the record, big-endian
{
	static const UINT8 head[4] = { 0x08, 0x00, 0x00, 0x00 };	// the commands start behind part 0x800
	size_t at = 0;
	for (size_t k = 12; k + 12 <= r.size() && !at; k += 2)
		if (!memcmp(&r[k], head, 4)) at = k + 4;
	if (!at) return;
	const bool has = !memcmp(&r[at], s_sbStockCmd, 8);
	if (id == 2977 && !has) r.insert(r.begin() + at, s_sbStockCmd, s_sbStockCmd + 8);
	if (id == 3456 && has) r.erase(r.begin() + at, r.begin() + at + 8);
}
// 12/29 (owner: "after B-B-B from the front hold he faces the way he did before it"): Shenlong's and Akemi's third hit (1974) is done turned by
// 135 degrees, and part 0x0700 (turn by this much when the motion is over) was lost on the way from Spikers Battle. The game's own Akemi
// has it in the very same motion (3374), at the same place: behind the hold (word 14). A pack that has it stays as it is.
// The same with Bullet's (2027) and Tsuka's (2072) throw from the back hold: 250 degrees, there behind the camera's part 0x12xx (word 18)
static void SBEndTurn(std::vector<UINT8> &r, UINT32 at, UINT32 angle)	// r = the record, big-endian; at = the word it goes before
{
	auto w = [&](size_t k) { return r[2 * k] << 8 | r[2 * k + 1]; };
	if (r.size() < 2 * at + 2 || w(1) != 0x2000 || w(6) != 0x200 || w(10) >> 8 != 5 || (at == 18 && w(14) >> 8 != 0x12) || w(14) == 0x700 || w(at) == 0x700) return;
	const UINT8 turn[4] = { 0x07, 0x00, (UINT8) (angle >> 8), (UINT8) angle };
	r.insert(r.begin() + 2 * at, turn, turn + 4);
}
static void SBHitLoad(UINT8 *crom)
{
	UINT32 at = 0x080000;
	for (UINT32 i = at; i < at + 0x10000; i++)
		if (crom[i] != 0xFF) { printf("SB hits: the CROM space is not empty at %X - not used\n", i); return; }
	UINT32 lim = 0x08F000;	// set 1 up to the scripts (0x08F000); set 2 after them, 0x090000-0x0A0000 (12/22)
	for (int i = 0x090000; i < 0x0A0000; i++)
		if (crom[i] != 0xFF) { printf("SB hits: the CROM space is not empty at %X - set 2 not used\n", i); lim = 0; break; }
	UINT32 at2 = 0x090000;
	for (int c = 0; c < kSBSets; c++)
	{
		if (c == 4) { if (!lim) break; std::swap(at, at2); lim = 0x0A0000; }
		if (c == 8)	// 12/22 set 3: 0x1C0000-0x1D0000 (after the motion tables)
		{
			at = 0x1C0000; lim = 0x1D0000; bool e = true;
			for (UINT32 i = at; i < lim && e; i++) e = crom[i] == 0xFF;
			if (!e) { printf("SB hits: the CROM space at 1C0000 is not empty - set 3 not used\n"); break; }
		}
		char nm[260]; SBSetFile(nm, sizeof(nm), c, "sbhit");
		FILE *f = SBFile(nm);
		UINT32 h[2] = {}, e[2];
		if (f && fread(h, 4, 2, f) == 2 && h[0] == 0x31484253 && h[1] <= 200)
			for (UINT32 i = 0; i < h[1] && fread(e, 4, 2, f) == 2; i++)
			{
				if (e[0] < 1 || e[0] > 3400) continue;
				const UINT32 p = *(const UINT32 *) &crom[0x2D0000 + 4 * e[0]];
				if (p < 0xFF800000 || p >= 0xFFFFFF80 || (p & 3)) continue;
				// the record's own length: up to the next record (they differ; a cut one made the game run off, 12/21)
				UINT32 end = 0xFFFFFFFF;
				for (UINT32 m = 1; m <= 3400; m++)
				{
					const UINT32 q = *(const UINT32 *) &crom[0x2D0000 + 4 * m];
					if (q > p && q < end) end = q;
				}
				const UINT32 len = (end - p + 3) & ~3u;
				if (end == 0xFFFFFFFF || len > 0x400 || at + len > lim) continue;
				memcpy(crom + at, crom + (p & 0x7FFFFF), len);
				if (crom[(at + 20) ^ 3] != 4) continue;
				crom[(at + 21) ^ 3] = (UINT8) e[1];
				g_sbHitPtr[c][e[0]] = 0xFF800000 + at;
				at += len;
			}
		if (f) fclose(f);
		if ((c & 3) == 3)	// throws: whole records converted from Spikers Battle's (spkrbtl_work/sbthrow.py): partover/sbthr_N.bin = 'SBT1', u32 n,
			for (int c2 = c - 3; c2 <= c; c2++)	// n x (u32 motion id, u32 bytes, big-endian data)
	{
		char nm[260]; SBSetFile(nm, sizeof(nm), c2, "sbthr");
		FILE *f = SBFile(nm);
		if (!f) continue;
		UINT32 h[2] = {}, e[2];
		if (fread(h, 4, 2, f) == 2 && h[0] == 0x31544253 && h[1] <= 200)
			for (UINT32 i = 0; i < h[1] && fread(e, 4, 2, f) == 2; i++)
			{
				if (e[0] < 1 || e[0] > kSBMotMax || e[1] > 0x400 || at + e[1] + 28 > lim) break;
				std::vector<UINT8> rec(e[1]);
				for (UINT8 &x : rec) x = (UINT8) fgetc(f);
				if (c2 == 6 && e[0] >= 2084 && e[0] <= 2086) SBKittyJump(rec, e[0], crom);
				if (c2 == 7 && (e[0] == 2977 || e[0] == 3456)) SBShenlongStock(rec, e[0]);
				if (c2 == 7 && e[0] == 1974) SBEndTurn(rec, 14, 0x6000);
				if ((c2 == 10 && e[0] == 2027) || (c2 == 9 && e[0] == 2072)) SBEndTurn(rec, 18, 0xB1C7);
				// 12/28 (owner: Hikaru's body broke after the pick): her pose there is 594 frames long and from ~500 on her arms, then all of
				// her, are lost. It ends at 250, where she stands straight (the longest of the others is 252); word 9 = the length
				if (c2 == 2 && e[0] == 1725 && rec.size() >= 20 && (rec[18] << 8 | rec[19]) == 594) { rec[18] = 0; rec[19] = 250; }
				e[1] = (UINT32) rec.size();
				for (UINT32 k = 0; k < e[1]; k++) crom[(at + k) ^ 3] = rec[k];
				// 12/26 (owner: "Shenlong's fully charged C hardly hits"): his shoulder charge (2040) hits with Spikers Battle's part 0x37 (chest,
				// waist, thighs), a number past the end of Spikeout's table (0x90878, 0x00-0x36): three stray spheres. 0x34 = Spikeout's
				// own nearest set: chest, both arms, thighs (12 spheres)
				if (c2 == 7 && e[0] == 2040 && e[1] > 22 && crom[(at + 20) ^ 3] == 4 && crom[(at + 21) ^ 3] == 0x37) crom[(at + 21) ^ 3] = 0x34;
				// ... and Champ (c2 8): the jump punch out of the dash and the elbow (part 0x3C: head, chest, waist, one arm) -> 0x35, the smallest
				// set with all of these (both arms); the one he throws with the special, which hits the others (0x38: head, chest, waist, thighs) -> 0x34
				if (c2 == 8 && e[1] > 22 && crom[(at + 20) ^ 3] == 4 && (crom[(at + 21) ^ 3] == 0x3C || crom[(at + 21) ^ 3] == 0x38))
					crom[(at + 21) ^ 3] = crom[(at + 21) ^ 3] == 0x3C ? 0x35 : 0x34;
				// ... and the one Shenlong throws with the special (3456, 0x38 too), here also in the first two of its further windows (0x0D00, 0x0D01)
				if (c2 == 7 && e[0] == 3456 && e[1] > 62)
					for (UINT32 k : { 21u, 42u, 62u }) if (crom[(at + k) ^ 3] == 0x38) crom[(at + k) ^ 3] = 0x34;
				(e[0] <= 3400 ? g_sbHitPtr[c2][e[0]] : g_sbHitNew[e[0] - 3401]) = 0xFF800000 + at;
				at += (e[1] + 3) & ~3u;
			}
		fclose(f);
	}
	}
}
static UINT32 SBHitRead(const UINT8 *ram, UINT8 *crom, UINT32 addr)
{
	SBPreload(crom);
	const unsigned m = (addr - 0xFFAD0000) >> 2;
	const UINT32 pc = ppc_get_pc();	// the four places that look the table up; other reads up here are the records themselves
	if (pc != 0x20628 && pc != 0x20DA4 && pc != 0x21530 && pc != 0x22364) return 0;
	if (m > 3400) return m <= kSBMotMax ? g_sbHitNew[m - 3401] : 0;
	const UINT32 r14 = ppc_get_gpr(14);
	const bool pl = r14 >= 0x1A0000 && r14 < 0x1C0000 && !(r14 & 0x3FFF);
	static FILE *hl = DevEnv("PONMI_HITLOG") ? fopen("hitlog.txt", "w") : nullptr;	// TEMP 12/21: who reads the table
	if (hl) { static UINT32 seen[256]; static int ns = 0; const UINT32 k = ppc_get_pc() | (pl ? 1 : 0); int i = 0; while (i < ns && seen[i] != k) i++; if (i == ns && ns < 256) { seen[ns++] = k; fprintf(hl, "PC %08X LR %08X m %u r14 %08X r15 %08X r13 %08X r3 %08X r31 %08X\n", ppc_get_pc(), ppc_get_lr(), m, r14, ppc_get_gpr(15), ppc_get_gpr(13), ppc_get_gpr(3), ppc_get_gpr(31)); fflush(hl); } }
	if (!pl || m > 3400) return 0;
	const unsigned nd = (r14 - 0x1A0000) >> 14; const int ch = SBMovIdx(SBSetIdx(nd, ram[(r14 + 0x3F00) ^ 3]));
	if (ch >= 0 && SBIdleMotion(m) && !SBIdleLose(nd)) return 0;
	return ch >= 0 ? g_sbHitPtr[ch][m] : 0;
}
// 12/21 (owner: Hikaru's knees and shoulders were missing): each Spikeout character's joint offsets (bone lengths) are
// copied into the player object when it is set up (loop at 0x64680; the lfs at 0x646EC-0x646F4 read 12-byte vectors from
// CROM, r14 = the player object). A Spikers Battle character has its own skeleton, so its parts only meet on it: while
// that copy runs for such a player, the body's vectors are answered from partover/sbskel_N.bin ('BSK1', 22 x vec3 in
// Spikers Battle's order, from its table 0x0C0BAA40). Linda's list starts at 0xFFF2CD7C; Spikeout has 3 extra vectors
// (-1 below) that keep the Spikeout values.
static float g_sbSkel[5][4][22][3];	// [set: 0 the body's own Spikers Battle self, 1 the second four, 2 the third (12/22)][body]
static bool g_sbSkelHas[5][4];
static const int kSBSkelLinda[25] = { 0,1,2,-1,3,4,5,6,7,8,9,10,11,12,13,14,15,16,-1,17,18,19,20,-1,21 };
static void SBSkelLoad()
{
	static bool s_loaded = false;
	if (!s_loaded)
	{
		s_loaded = true;
		for (int v = 0; v < 5; v++)
			for (int c = 0; c < 4; c++)
			{
				char nm[64]; snprintf(nm, sizeof(nm), v == 4 ? "partover/v4/sbskel_%d.bin" : v == 3 ? "partover/v3/sbskel_%d.bin" : v == 2 ? "partover/v2/sbskel_%d.bin" : v ? "partover/sbskel_%d.bin" : "partover/base/sbskel_%d.bin", c);
				if (FILE *f = SBFile(nm))
				{
					UINT32 tag = 0;
					if (fread(&tag, 4, 1, f) == 1 && tag == 0x314B5342 && fread(g_sbSkel[v][c], 4, 66, f) == 66) g_sbSkelHas[v][c] = true;
					fclose(f);
				}
			}
	}
}
// Akemi's motions: Shenlong's (and Tenshin's own where he has none), but her legs are shorter than theirs. A motion has places the body, the
// head, the hands and the feet reach for, in the character's space; they are made smaller by how much shorter her legs are, so she stands on
// the ground in the same pose. Only the numbers of a motion (its sixth pointer) need a copy
static void SBAkemiLoad(const UINT8 *crom)
{
	SBSkelLoad();
	if (!g_sbSkelHas[4][3] || !g_sbSkelHas[2][3] || !g_sbSkelHas[0][3] || !g_sbMotTab[7]) return;
	auto leg = [](int v) { const float (*k)[3] = g_sbSkel[v][3]; return k[14][0] + k[15][0] + k[16][0] - k[17][1]; };
	const float his = leg(4) / leg(2), base = leg(4) / leg(0);
	const UINT8 *bank = crom + 0x800000 + 12 * 0x800000;
	auto R8 = [&](UINT32 a) -> UINT32 { return a >= 0xFF800000u ? crom[(a & 0x7FFFFF) ^ 3] : a >= 0xFF000000u ? bank[(a & 0x7FFFFF) ^ 3] : 0; };
	auto R16 = [&](UINT32 a) { return R8(a) << 8 | R8(a + 1); };
	std::vector<UINT8> out(kSBMotMax * 24 * 2);	// her table, and the body's own for the idle poses
	std::unordered_map<UINT32, UINT32> done;
	auto put32 = [&](size_t o, UINT32 v) { for (int k = 0; k < 4; k++) out[o + k] = (UINT8) (v >> (24 - 8 * k)); };
	int n = 0;
	for (int t = 0; t < 2; t++)
		for (UINT32 id = 1; id <= kSBMotMax; id++)
		{
			// 12/29 (owner: "the stance Hikaru's"): standing is motion 621 on Tenshin's body and 351 on Linda's, hers; walking 2586 and 2132
			const UINT32 hers = t || !g_sbMotTab[2] ? 0 : id == 621 ? 351 : id == 2586 ? 2132 : 0;
			const bool stand = hers && g_sbMotHas[2][hers];
			const UINT8 *e = crom + (((t ? g_sbMotTab[kSBSets] : stand ? g_sbMotTab[2] : g_sbMotTab[7]) + ((stand ? hers : id) - 1) * 24) & 0x7FFFFF);
			UINT32 p[6]; memcpy(p, e, 24);
			const size_t at = (size_t) (t * kSBMotMax + id - 1) * 24;
			for (int k = 0; k < 6; k++) put32(at + 4 * k, p[k]);
			if (id > 3400 || p[1] < 0xFF000000u || p[5] < 0xFF000000u) continue;	// (the thrown one's: as they are)
			const auto it = done.find(p[5]);
			if (it != done.end()) { put32(at + 20, it->second); continue; }
			const float k = stand ? 1.0f : !t && g_sbMotHas[7][id] ? his : base;
			UINT32 a = p[1], cnt = p[2], ty = p[4], v = p[5]; const size_t from = out.size(); bool ok = false;
			for (int b = 0; b < 40; b++, a += 4)
			{
				const UINT32 bone = R16(a), mask = R16(a + 2);
				if (bone == 0xFF) { ok = true; break; }
				if (bone > 40) break;
				const bool reach = bone == 2 || bone == 4 || bone == 9 || bone == 14 || bone == 19 || bone == 24;
				for (int bit = 0; bit < 16; bit++)
				{
					if (!(mask >> bit & 1)) continue;
					const bool place = bone == 0 ? bit >= 3 && bit <= 5 : reach && bit >= 6 && bit <= 8;
					const UINT32 keys = R8(cnt++) + 2;
					for (UINT32 i = 0; i < keys; i++)
						for (UINT32 q = R8(ty + i / 4) >> (6 - 2 * (i % 4)) & 3; q > 0; q--, v += 4)
						{
							UINT32 w = R16(v) << 16 | R16(v + 2); float f; memcpy(&f, &w, 4);
							if (place) f *= k;
							memcpy(&w, &f, 4); out.resize(out.size() + 4); put32(out.size() - 4, w);
						}
					ty += (keys + 3) / 4;
				}
				if (out.size() - from > 0x20000) break;
			}
			if (!ok || out.size() > 0xF00000) { out.resize(from); done[p[5]] = p[5]; continue; }
			done[p[5]] = 0xFD000000u + (UINT32) from; put32(at + 20, done[p[5]]); n++;
		}
	g_sbX.swap(out);
	printf("SB motions: Akemi's, %d of them at %.3f / %.3f, %u bytes\n", n, his, base, (UINT32) g_sbX.size());
}
static bool SBSkelRead(const UINT8 *ram, UINT32 addr, UINT32 *out)
{
	SBSkelLoad();
	const UINT32 pc = ppc_get_pc();
	if (pc < 0x646EC || pc > 0x646F4) return false;
	const UINT32 r14 = ppc_get_gpr(14);
	if (r14 < 0x1A0000 || r14 >= 0x1C0000 || (r14 & 0x3FFF)) return false;
	const unsigned nd = (r14 - 0x1A0000) >> 14;
	if (nd >= 4 && nd >= ram[0x10065A ^ 3]) return false;	// nodes 5-8 only when that many play (enemies come after the players)
	const unsigned v = g_sbSlot[nd] <= 4 ? g_sbSlot[nd] : 0;
	const unsigned ch = ram[(r14 + 0x3F00) ^ 3];
	if (ch > 3 || !g_sbSkelHas[v][ch]) return false;
	// 12/21: the entry is the copy loop's counter (r6) and the component the load's place (every body, any list address)
	// (lists: Spike 0xFFF2C998, White 0xFFF2CADC, Linda 0xFFF2CD64, Tenshin 0xFFF2CEA8; entries 2-4, 6-19, 21-24, 26 are read)
	const unsigned j = ppc_get_gpr(6) - 2, k = (pc - 0x646EC) >> 2;
	(void)addr;
	if (j >= 25 || kSBSkelLinda[j] < 0) return false;
	memcpy(out, &g_sbSkel[v][ch][kSBSkelLinda[j]][k], 4);
	return true;
}
// 12/29 (owner: "Akemi floats a little above the floor", then "the others too"): the game turns every character's joints as if all had the
// same legs, then lifts the hip by how much longer the character's own are: a table by character at 0xFFF6C0F0, 2 floats each, the metres
// (second) and 1 + metres / 1.03 (first). The additional characters had the ones of the bodies they stand on. Theirs are Spikers Battle's
// own (its table by character, 0x3C bytes each, has the four of Spikeout with the same numbers); Akemi stands on Hikaru's bones.
// The player is in r14, at 0x2F554 in r15, at 0x33B20 in r3; at 0x6364C it is asked for the one held (+0x110)
static bool SBTallRead(const UINT8 *ram, UINT32 addr, UINT32 *out)
{
	static const float kTall[3][4] = {
		{ 0.15f, 0.12f, 0.01f, 0.07f },		// Gorn, Alberto, Hikaru, Fengli
		{ 0.11f, 0.19f, 0.13f, 0.11f },		// Rudolf, Raphael, Kitty, Shenlong
		{ 0.079f, 0.079f, 0.08f, 0.07f } };	// Champ, Tsuka, Bullet, Clay
	const UINT32 pc = ppc_get_pc(), body = (addr - 0xFFF6C0F0) >> 3;
	UINT32 r = ppc_get_gpr(pc == 0x2F554 ? 15 : pc == 0x33B20 ? 3 : 14);
	if (pc == 0x6364C && r >= 0x100000 && r < 0x7FC000) r = *(const UINT32 *) &ram[r + 0x110];
	if (r < 0x1A0000 || r >= 0x1C0000 || (r & 0x3FFF)) return false;
	const unsigned nd = (r - 0x1A0000) >> 14;
	if ((nd >= 4 && nd >= ram[0x10065A ^ 3]) || ram[(r + 0x3F00) ^ 3] != body) return false;
	const unsigned set = g_sbSlot[nd];
	if (set < 1 || set > 4 || !g_sbSkelHas[set][body]) return false;
	if (set == 4 && body != 3) return false;
	const float m = set == 4 ? kTall[0][2] : kTall[set - 1][body], v = addr & 4 ? m : 1.0f + m / 1.03f;
	memcpy(out, &v, 4);
	return true;
}
static bool g_spikeoutAIRandSel = true;   // AIrandSel (11/17): 1 = a continue's select picks a character at random (LEFT 0-3
                                          // times), 0 = keep the same one. Only without AIChar (a set AIChar never picks at random)
static bool g_spikeoutAIShift = false;  // AIShift=1: hold Shift next to an enemy (off for now)
static int g_spikeoutAIRoute = -1;       // AIRoute=0..3 (11/10): force the Diesel Town branches - 0 front Mall, 1 back Mall,
                                         // 2 front Shipyard, 3 back Shipyard; -1 (default) = cabinet 02 picks at random
static int g_spikeoutAIRoute3 = -1;      // AIRoute3=0/1 (11/11): area 30's branch - 0 Door#1, 1 Door#42; -1 (default) = 02 picks at random
static int g_spikeoutAIRoute2 = -1;      // AIRoute2=0/1 (11/10): Mall area 39's branch - 0 Shutter#8 (on to 19), 1 Shutter#12
                                         // (A+B gate wall, on to 44); -1 (default) = cabinet 02 picks at random
static bool g_spikeoutGateLog = false;  // GateLog=1: dump area-clear / gate-openable candidate flags to gatelog.txt
// CpicLog=1 (11/15): the game's texture cache ("[CPM]: No idle cpic." stopped 05 at the character select).
// Descriptor 0x1878A0 (+4 first, +6 last entry), table 0x1873C4, 8 bytes per entry: +0 picture id (-1 free),
// +2 part number (the allocator 0x8654 only takes part 0), +4 age (0 kept, 1 used now, >1 idle; it takes the
// oldest part-0 entry with age > 1), +6 flag. cpiclog.txt: a summary line every 60 frames when it changes, the
// whole table every 600 frames, and once the game sits in the error loop (PC 0x86BC / 0x8704) the table,
// registers and stack.
static bool g_spikeoutCpicLog = false;
static void SpikeoutCpicLog(const UINT8 *ram, UINT32 frame)
{
	static FILE *f = NULL; static bool dumped = false; static char last[160] = "";
	if (dumped) return;
	const UINT32 d = 0x1878A0, t = 0x1873C4;
	int first = (short) *(const UINT16 *) &ram[(d + 4) ^ 2], lastE = (short) *(const UINT16 *) &ram[(d + 6) ^ 2];
	if (first < 0 || lastE < first || lastE > 1023) return;
	const UINT32 pc = ppc_get_pc();
	const bool err = (pc == 0x86BC || pc == 0x8704);
	if (!err && (frame % 60) != 0) return;
	if (!f) f = fopen("cpiclog.txt", "w");
	if (!f) return;
	int nFree = 0, nKept = 0, nUsed = 0, nIdle = 0, nIdleHead = 0;
	for (int i = first; i <= lastE; i++)
	{
		const UINT32 a = t + (UINT32) i * 8;
		const int id = (short) *(const UINT16 *) &ram[(a + 0) ^ 2], part = (short) *(const UINT16 *) &ram[(a + 2) ^ 2];
		const int age = (short) *(const UINT16 *) &ram[(a + 4) ^ 2];
		if (id == -1) nFree++;
		else if (age == 0) nKept++; else if (age == 1) nUsed++; else { nIdle++; if (part == 0) nIdleHead++; }
	}
	char s[160];
	snprintf(s, sizeof(s), "entries=%d free=%d kept=%d used=%d idle=%d idleHead=%d ls=%u area=%u mask=%08X",
	         lastE - first + 1, nFree, nKept, nUsed, nIdle, nIdleHead, (unsigned) ram[0x140104 ^ 3], (unsigned) ram[0x10402D ^ 3],
	         *(const UINT32 *) &ram[0x140128]);
	if (err || strcmp(s, last)) { fprintf(f, "f=%u %s\n", frame, s); strcpy(last, s); }
	if (err || (frame % 600) == 0)
	{
		fprintf(f, "%s f=%u\n", err ? "ERROR  [CPM]: No idle cpic / cpic area is NOT full" : "TABLE", frame);
		for (int i = first; i <= lastE; i++)
		{
			const UINT32 a = t + (UINT32) i * 8;
			fprintf(f, " %3d:%4d/%-2d %5d %02X%s", i, (short) *(const UINT16 *) &ram[(a + 0) ^ 2], (short) *(const UINT16 *) &ram[(a + 2) ^ 2],
			        (short) *(const UINT16 *) &ram[(a + 4) ^ 2], (unsigned) ram[(a + 6) ^ 3], ((i - first) % 8) == 7 ? "\n" : "");
		}
		fprintf(f, "\n");
	}
	if (err)
	{
		fprintf(f, "PC=%08X LR=%08X\n", pc, ppc_get_lr());
		for (unsigned r = 0; r < 32; r++) fprintf(f, "r%-2u=%08X%s", r, ppc_get_gpr(r), (r % 8) == 7 ? "\n" : " ");
		fprintf(f, "desc 0x1878A0:");
		for (unsigned k = 0; k < 0x40; k += 4) fprintf(f, " %08X", *(const UINT32 *) &ram[d + k]);
		const UINT32 sp = ppc_get_gpr(1) & 0x7FFFFC;
		fprintf(f, "\nstack %08X:", sp);
		for (unsigned k = 0; k < 0x200 && sp + k < 0x800000; k += 4) fprintf(f, "%s%08X", (k % 32) == 0 ? "\n " : " ", *(const UINT32 *) &ram[sp + k]);
		fprintf(f, "\n");
		dumped = true;
		printf("[CPICLOG] the game stopped on [CPM]: No idle cpic - see cpiclog.txt\n");
	}
	fflush(f);
}
static bool g_spikeoutAILog = false;    // AIPlayerLog=1: dump what the AI sees to ai.txt
static bool g_spikeoutAIProfile = false;   // 11/23 AIProfile=1: aiprof.txt, the AI's cost and the frame rate per 600 frames
static unsigned g_aipFnSearch = 0, g_aipWnSearch = 0, g_aipFnPops = 0;   // 11/23 AIProfile: path searches (not reused) in this period
// 11/18 (user): the gate decisions ("[GATE] ...", console only before) also go to gatelog.txt (AIPlayerLog=1), with
// the frame, so a "passed" taken from a camera zone (camsar) change short of the gate can be seen in the log.
static FILE *g_gateLogF = NULL;
static void SpikeoutGateNote(unsigned frame, const char *fmt, ...)
{
	char buf[512]; va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
	fputs(buf, stdout);
	if (!g_spikeoutAILog) return;
	if (!g_gateLogF) { g_gateLogF = fopen("gatelog.txt", "w"); if (!g_gateLogF) return; }
	fprintf(g_gateLogF, "f=%u %s", frame, buf); fflush(g_gateLogF);
}
// 11/15 AITargetMarker=1 (bot cabinets only, display only - no game RAM touched): a ball in the bot's own colour 1.2
// above its target's Rob, and a thin line from 1.2 above its own Rob to it. Filled here each frame the AI runs; drawn
// over the picture by the OSD (Main.cpp EndFrameVideo) with the game camera and New3D's main viewport.
// 11/15 (user): area 75 start room (before its Door#1 is passed: arflg bit 0x10 at fa_scenario +0x284) - bots only target bosses.
static bool SpikeoutA75BossOnly(const UINT8 *ram)
{
	if (ram[0x10402D ^ 3] != 75) return false;
	UINT32 scen = *(const UINT32 *) &ram[0x10413C] & 0x7FFFFF;
	UINT32 arflg = (scen >= 0x10000 && scen < 0x700000) ? *(const UINT32 *) &ram[scen + 0x284] : 0;
	return !(arflg & 0x10u);
}
// 12/03 (owner): "until within 1 of a boss, then small fry too" (11/24, g_a75Near) is gone - PYTHON first there, see SpkA75Skip.
static bool g_spikeoutAITargetMarker = false;
static bool g_spikeoutSenchoOnly = false;  // 11/30 (owner): ini SenchoOnly = 1 - the same script against KEISER in areas 81 / 82
static bool g_spikeoutRyujiOnly = false;   // 11/29 (owner): ini RyujiOnly = 1 - the RYUJI script in areas 38 / 41 / 47 (same map 0x12); 0 = the usual AI
// BotCanOpenGate=0/1 (11/21, owner; default 1 = as before): 0 = the bots never break a gate (shutters, the doors handled
// as gates, the recorded jump-kick spots, area 44's hidden-route doors). They wait 3.5 short of it until a player
// breaks it; once it is broken they go through as before. Doors that open by walking into them still open.
static bool g_spikeoutBotCanOpenGate = true;
struct SpikeoutMarker { UINT32 f; int on; float cam[3], itr[3], me[3], tg[3]; unsigned colour; };
SpikeoutMarker g_spkMarker = { 0, 0, { 0 }, { 0 }, { 0 }, { 0 }, 0 };
// 11/17 AIWallView=1 (bot cabinets, display only): the walls round the bot, from the live wall list *(*(0x106168)+8)
// (record: +0x00 flags, +0x0C/+0x14 one end x/z, +0x18/+0x20 the other, +0x10/+0x1C bottom y, +0x24/+0x28 height).
// Filled here each frame the AI runs (9 floats a wall: x0 y0 z0 x1 y1 z1 top0 top1 kind; kind 0 = can't pass, 1 =
// can be got over - a step / a jump (top within 2.3 of our feet) or a player-passable wall), drawn by the OSD
// (Main.cpp SpikeoutDrawWalls) with the game camera. The OSD runs on the render thread: hand over under a mutex.
#include <vector>
static bool g_spikeoutWallView = false;
static std::mutex g_spkWallMx;
static std::vector<float> g_spkWallBuf;
static float g_spkWallCam[6] = { 0 };
static UINT32 g_spkWallF = 0;
void SpikeoutWallViewGet(std::vector<float> &out, float *cam6, uint32_t *f)
{
	std::lock_guard<std::mutex> lk(g_spkWallMx);
	out = g_spkWallBuf;
	for (int k = 0; k < 6; k++) cam6[k] = g_spkWallCam[k];
	*f = g_spkWallF;
}
static bool g_spikeoutAICalib = false;  // AICalib=1: cycle UP/DOWN/LEFT/RIGHT to measure the
                                        // stick->world mapping (camera orientation) in ai.txt
// ScenarioLog=1: write each change in fa_scenario to scenario.txt, to learn which values mean enemies
// cleared / gate open. Only while in play. Base by pointer: the 8-player patch moves it. Skips the
// always-running counters (SC_TM1..6 +0x14, sync/synce +0x28C) and stops at a size cap.
static bool g_spikeoutScenarioLog = false;
// area_id 36 = the shared inter-area gate-passage script (every area does Jump36(ret = next area), plays
// the gate-passage sequence, then ReturnFrom36 into the next area). Nothing for the AI to do there.
#define SPIKEOUT_AREA_GATE_PASSAGE 36
// 0x10402C is the stage id (STAGE TABLE at prog 0x8B960), not a play flag: 0 BLANK, 1 SUNSET, 3 BASKET2
// (Diesel Town), 4 DEPART (Roy's Mall), 5 OPERA, 6 SHIPYARD, 7 SPKHOME; 2 and 8-15 are unused / test /
// attract-demo stages. Measured: 7 through the prologue areas 75/86/87, 3 in Diesel Town, 0 around character
// select. The title / attract sequence also shows 6, the same id as the real Shipyard, so 6 only counts as a
// stage when this cabinet is in a game: node 1 and this node both in the link presence mask 0x14002C (MSB =
// node 1; attract shows 0 or a group without node 1). Callers still check the Rob is active.
// A bot that dies drops out of the mask until it continues, so "in a game" is latched while this cabinet's
// own player has been alive in a stage within the last 35s (the 30s continue window + slack).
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

static const UINT8 *SpikeoutMapPtr(UINT32 ptr, UINT32 len);
// ItemLog=1 (11/12): diagnostic for items on the floor (pre-placed and enemy drops). Area objects live at
// 0x1F4000 + i*0xBC, count = halfword *(0x10411C)+0x10. Per object: +0 flags, +4 def pointer (def+0x21 =
// pickup bits: 01 HP1/4, 02 time, 04 SP, 08 invincible, 10 HP1/2, 20 HP1/8), +0x2C/30/34 x/y/z, +0x52 timer,
// +0x57 owner slot. Pickup (0x3A1B0) needs flags 0x10000000, not 0x00020000, and 0x8 or 0x00400000. Writes
// itemlog.txt: an object line when its flags / def / owner change or it moves more than 1.0, and an HP+/SP+
// line when a player's HP (Rob +0x3F02) or special stock (+0x3F25) goes up.
static bool g_spikeoutItemLog = false;
// EnemyClone (12/05, owner; default on, EnemyClone=0 = off; MUST be the same on all cabinets - sent with the host's
// settings): every enemy but a boss makes a copy of itself, at the place it came in - (players in the game - 4) times per
// enemy: 4 or fewer none, 5 once, 6 twice, 7 three times, 8 four times (a copy that is beaten makes the next one, up
// to that count). Players = the in-game mask 0x140128 (as the 5-8 player boss HP caves). Boss = enemy class (Rob
// +0x73) >= 4, or one of the ids the area scripts wait for (SpikeoutEnemyCloneIsBoss). The copy = a spawn
// record made from the beaten enemy: its type / class / id, the most HP it had (seen from its 20th frame on), facing
// 0x8000, no item (+0x18 0), mask 0x0F000000 (as the ROM lists). The area's kill counts (the game's kill routine
// 0x2299C adds 1 to 0x104048, script check 01 01 02, and fa_scenario +0x2D4, 01 01 03) count an enemy once, when the
// last copy of its line is beaten (owner 12/05: "kills >= nn" = nn enemies + all their copies; the 1 of every enemy
// with a copy still to come is taken back), so the next enemies wait for the copies. The thresholds stay as they are.
// 12/05 (owner: "kills >= 26" of 01 01 05 too): 0x104069 (01 01 05; +1 when an enemy's HP reaches 0, 0x52194; reset
// with +0x2D4 when an area starts) is held back / added the same way. 0x104044 (total, 01 01 00) / 0x104046 keep it. (First version, 12/05: only the 16 areas whose start
// enemies come from a queued list - most areas use generators, so the owner saw none.)
// How: fa_scenario (*0x10413C) +0x58..+0x198 is the spawn queue, 8 records of 0x28 (head +0x48, 0 = empty; tail
// +0x198); the game pops one a frame into a free enemy slot (0x5ABB4; slots = mask +0x44, MSB = slot 0, slot s =
// Rob 4+s at 0x1A0000 + Rob*0x4000: x / y / z +0x380.., id +0x15C, class +0x73, type +0x3F00, HP +0x3F02; with no
// free slot the game drops the whole queue). An enemy is looked at from its slot's 20th frame (its first frames still
// show the slot's last enemy); a copy put in is known again by its type / class / id word when it shows up, so it
// carries the count left. A copy goes in only while the queue is empty and at least 3 slots stay free after it
// (8 players: slots 0-3 are players 5-8, see Spikeout8Link.h 0x5ABE4), at the queue's tail (a new enemy reads its
// record a few frames after it was popped, so the last records must stay as they are). Everything is read from the
// game's RAM inside the game's own frame (the hook at 0x5ABB4, below), so every cabinet does the same.
// 12/05 (owner: copies came, but the link went out of step - 01 / 02-05,07,08 / 06): what this keeps between frames
// was in static variables - not in the save state, so a client that loaded the host's state (link start, a join)
// started with none of it while the host still had its own (copies left over from an earlier game, ages...). It is
// all in g_enemyClone now: written to / read from the save state (block "EnemyClone"; a state without it = reset),
// and reset whenever no one is in the game (0x140128 = 0), so every cabinet holds the same.
struct EnemyClonePend { UINT32 w10, w14; float x, y, z; INT32 rem, area; UINT32 rec[10]; INT32 hasRec; UINT32 pic; INT32 age; };
struct EnemyCloneTag { UINT32 w14; INT32 rem, age, area; };
struct EnemyCloneState
{
	INT32 slotRem[16], slotAge[16], slotHp[16]; UINT8 slotDead[16], slotCopy[16]; UINT32 slotWord[16];   // rem -1 not looked at yet, -2 none (boss)
	UINT32 slotFirstWord[16]; float slotPos[16][3];   // where the enemy came in (its first frame showing its own type / class / id)
	UINT32 slotRec[16][10]; INT32 slotHasRec[16];     // the spawn record it came from (12/05: copies come the same way)
	UINT32 seenRec[16][10]; INT32 seenN;              // the last records seen at the queue's head
	EnemyClonePend pend[48]; INT32 pendN;    // copies still to put in
	EnemyCloneTag tag[32]; INT32 tagN;       // copies put in, not seen in a slot yet
	INT32 oweA, oweB; UINT32 lastA, lastB;   // kills to take back (an enemy whose copy is still to come)
	INT32 oweC; UINT32 lastC;               // the same for 0x104069 (script 01 01 05)
	INT32 oweArea;                          // the area the kills above are owed in
	INT32 holdQ;                            // 12/05: game frames the queue has been held (TOO MANY ROB OPEN)
	INT32 give;                              // kills to add (a line whose next copy never came)
	// 12/06 generator copies (SpikeoutGenCopyTick)
	INT32 genN;                              // generators the area's list (02 28 00) set: 1..genN are the script's
	UINT32 lastMask;                         // the generator mask (+0x19C) last frame
	UINT8 copyOf[32];                        // copy generator c: its original + 1 (0 = not a copy)
	UINT8 copyIdx[32];                       // original o: its copy generator (0 = none)
	UINT8 paused[32];                        // copy c held back this frame (too few enemy slots)
	UINT8 wasCopy[32];                       // index c was a copy in this area (its enemies' kills don't count)
	UINT32 lastPtr[32];                      // copy c's list position last frame
	UINT32 sync;                             // game frames seen (calls from 0x5ABB4)
	// 12/06 (owner): a player opened a door (any door, any area) -> the copies go for the rest of the area visit
	INT32 doorArea;                          // the area the snapshot below is of (-1 = none yet)
	UINT32 doorAtEntry[5];                   // doors (1..128) already open / passed when the area began
	INT32 doorStop;                          // a door was opened in this area: no copies, copy enemies beaten
};
static EnemyCloneState g_enemyClone;
static void SpikeoutEnemyCloneReset()
{
	const INT32 genN = g_enemyClone.genN;   // 12/06: the area's generator list can be set while no one is in the game
	memset(&g_enemyClone, 0, sizeof(g_enemyClone));
	for (int s = 0; s < 16; s++) g_enemyClone.slotRem[s] = -1;
	g_enemyClone.genN = genN;
	g_enemyClone.doorArea = -1;
}
// 12/05 (owner: "bosses make no copies" - a boss came back several times, its "HERE COMES THE BOSS" frames ran the game
// out of viewports: PMG ERROR TOO MANY VIEWPORT, 0xCD74, and the game stops there): a boss isn't always class 4+ - e.g.
// area 4's SYLVESTER (id 218) is a class 1 generator entry (HP 80). Boss = class >= 4, or an id an area script waits
// for with "01 00 id" (that enemy beaten), read from every area script (0xA1D24 + area*8): these 112 ids.
static const UINT16 s_enemyCloneBossIds[] = {
		88, 89, 90, 126, 127, 128, 129, 132, 135, 138, 141, 144, 147, 150, 218, 219, 222, 223, 307, 309, 311, 456, 457,
		458, 459, 460, 461, 462, 463, 464, 465, 466, 467, 468, 469, 470, 471, 472, 964, 965, 966, 967, 968, 969, 970, 971,
		972, 973, 1048, 1049, 1050, 1051, 1052, 1053, 1054, 1055, 1056, 1057, 1201, 1202, 1204, 1205, 1206, 1207, 1208,
		1209, 1210, 1211, 1212, 1532, 1533, 1534, 1535, 1536, 1537, 1538, 1539, 1540, 1541, 1586, 1587, 1588, 1589, 1590,
		1591, 1592, 1593, 1594, 1595, 1596, 1597, 1598, 1599, 1600, 1601, 1602, 1603, 1604, 1931, 1932, 1933, 1934, 1935,
		1936, 1937, 1938, 1939, 1940, 1941, 1942, 1946, 1947
};
static bool SpikeoutEnemyCloneIsBoss(UINT32 id, UINT32 cls)
{
	if (cls >= 4) return true;
	for (UINT16 b : s_enemyCloneBossIds) if (b == id) return true;
	return false;
}
static bool g_spikeoutEnemyClone = true;
// 12/11 (owner: "one player: no more enemies from here"): GreatTyphoonFullLists makes the game test the entries with 4,
// so the copies' "skipped entry" check must use 4 too (it used the real count, took back kills of enemies that did come,
// and the area's kill count never got to the script's number)
static bool g_fullListsOn = false;
static bool g_queueHold = false;      // 12/05: the tick holds the spawn queue this frame (the hook gives the routine an empty head)
static bool g_copyFreeKill = false;   // 12/05: the tick listed copies to beat at 0x0F80 (the hook runs the cave 0x0E5C)
// 12/06 (owner: "copy the generators", 1 copy each, their enemies' kills don't count): the game's generators (read at
// 0x5AC7C-0x5B0F4): fa_scenario +0x19C = the running mask (generator g = bit 31-g, g 1..31), +0x19C + 4g = its list
// position (entries of 0x14: +0 HP, +2 type, +3 class, +4 id, +0xB spawn point (0xFF = near a player), +0xE player-count
// mask; the word after an entry: -1 = the end (the generator clears its bit and its position), -2 = go on at the
// pointer after it). A generator puts its next enemy in only when its last one is gone (no slot with fa_enemy +0x27C =
// g, none queued with +0x1D = g) and the spawn point's timer is 0. The script's 02 28 00 fills positions 1..n from a
// list (0x5DD04, hooked to note n), 02 28 01 / 02 sets / clears bits, 02 28 03 clears the mask (stop all).
// A copy = a free generator (above n) given the original's position when the original starts (its bit comes on), with
// any number of players (12/06 owner; first 5+ only); generators with a boss in their list (SpikeoutEnemyCloneIsBoss) get none. The game runs it as its own,
// so its enemies come one at a time with the spawn point timers. The copy stops when the original is stopped by the
// script (bit off, position kept), and ends by itself at its list's end. It is held back (bit off) while fewer than
// 2 enemy slots stay free after the queue. The script's "generators done" check (0x5C448, hooked at 0x5C450) sees an
// original as running while its copy runs or a copy's enemy is alive.
static void SpikeoutGenCopyTick(UINT8 *ram, UINT32 scen, UINT32 head, UINT32 tail, UINT32 ring, UINT32 ringEnd, UINT32 used)
{
	EnemyCloneState &E = g_enemyClone;
	auto w = [ram](UINT32 a) -> UINT32 { return *(const UINT32 *) &ram[a]; };
	auto h = [ram](UINT32 a) -> UINT32 { return *(const UINT16 *) &ram[a ^ 2]; };
	auto bit = [](int g) -> UINT32 { return 0x80000000u >> g; };
	const UINT32 maskA = scen + 0x19C;
	UINT32 mask = w(maskA);
	const unsigned players = (unsigned) __builtin_popcount(w(0x140128));
	if (E.genN <= 0)   // not seen the list being set (a state from before): the last position in use
		for (int g = 31; g >= 1; g--) if (w(maskA + 4 * (UINT32) g) != 0 && !E.copyOf[g]) { E.genN = g; break; }
	// 12/06 (owner: Door#1 / #11 / #12 opened -> no copies; "all door gates"): a door a player opened in this area (the
	// door work entry *(0x10411C) + 0x7EC + id*0x18 gets 0x04000000 gone through / 0x00000400 held open - as
	// SpikeoutDoorPassed; doors already so when the area began don't count) ends the copies for the rest of the visit
	{
		const int areaNow = ram[0x10402D ^ 3];
		const UINT32 dw = w(0x10411C) & 0x7FFFFF;
		unsigned cnt = (dw >= 0x10000 && dw < 0x700000) ? h(dw + 0x800) : 0;
		if (cnt > 128) cnt = 0;
		auto open = [&](unsigned id) { return (w(dw + 0x7EC + id * 0x18) & (0x04000000u | 0x00000400u)) != 0; };
		if (E.doorArea != areaNow)
		{
			E.doorArea = areaNow; E.doorStop = 0;
			// 12/06 (owner: area 29 stuck at 18 of 20 kills): a copy index from the area before is no copy here - the new area's
			// script may use it for its own generator, whose enemies' kills must count. Only copies still running keep it.
			for (int c = 1; c < 32; c++) if (!E.copyOf[c]) E.wasCopy[c] = 0;
			memset(E.doorAtEntry, 0, sizeof(E.doorAtEntry));
			for (unsigned id = 1; id <= cnt; id++) if (open(id)) E.doorAtEntry[id >> 5] |= 1u << (id & 31);
		}
		else if (!E.doorStop)
			for (unsigned id = 1; id <= cnt; id++)
				if (open(id) && !(E.doorAtEntry[id >> 5] & (1u << (id & 31))))
				{
					E.doorStop = 1;
					printf("[GenCopy] area %d Door#%u opened: copies removed\n", areaNow, id);
					break;
				}
	}
	// copies the script took back (its list now reaches them) / that ended or were stopped
	for (int c = 1; c < 32; c++)
	{
		if (!E.copyOf[c]) continue;
		const int o = E.copyOf[c] - 1;
		const UINT32 pc = w(maskA + 4 * (UINT32) c);
		bool drop = false;
		if (c <= E.genN) { drop = true; E.wasCopy[c] = 0; }   // the script's own generator now: leave it alone
		else if (E.doorStop) drop = true;                       // a door was opened (12/06)
		else if (pc == 0) drop = true;                          // its list ended
		else if (!(mask & bit(o)) && w(maskA + 4 * (UINT32) o) != 0) drop = true;   // the original stopped by the script
		if (drop)
		{
			if (c > E.genN) { mask &= ~bit(c); *(UINT32 *) &ram[maskA + 4 * (UINT32) c] = 0; }
			E.copyOf[c] = 0; E.paused[c] = 0; if (E.copyIdx[o] == c) E.copyIdx[o] = 0;
			continue;
		}
		// an entry the generator skipped (not for this player count, 0x5AD74): +0x2D4 / 0x104069 went up - taken back
		if (pc != E.lastPtr[c])
		{
			const UINT32 e = E.lastPtr[c] & 0x7FFFFF;
			const unsigned n = g_fullListsOn ? 4u : ram[0x106180 ^ 3];   // the count the game tests the entry with
			if (e >= 0x10000 && e < 0x7FF000 && n >= 1 && n <= 8 && !((ram[(e + 0xE) ^ 3] >> (n - 1)) & 1)) { E.oweB++; E.oweC++; }
			E.lastPtr[c] = pc;
		}
	}
	// new originals: a bit that came on (1..genN), any player count, no copy yet
	if (players >= 1 && !E.doorStop)   // 12/06 (owner): at any player count (was 5+); none once a door was opened (area 29 too, 12/06)
		for (int o = 1; o < 32 && o <= E.genN; o++)
		{
			if (!(mask & bit(o)) || (E.lastMask & bit(o)) || E.copyIdx[o] || E.copyOf[o]) continue;
			const UINT32 po = w(maskA + 4 * (UINT32) o);
			if (po == 0) continue;
			bool boss = false;
			UINT32 e = po & 0x7FFFFF;
			for (int k = 0; k < 64 && !boss; k++)
			{
				if (e < 0x10000 || e >= 0x7FF000) break;
				if (SpikeoutEnemyCloneIsBoss(h(e + 4), ram[(e + 3) ^ 3])) boss = true;
				const UINT32 nx = w(e + 0x14);
				if (nx == 0xFFFFFFFFu) break;
				e = (nx == 0xFFFFFFFEu) ? (w(e + 0x18) & 0x7FFFFF) : e + 0x14;
			}
			if (boss) continue;
			int c = 31;
			for (; c > E.genN; c--) if (!E.copyOf[c] && !(mask & bit(c)) && w(maskA + 4 * (UINT32) c) == 0) break;
			if (c <= E.genN)   // no position that is 0: any free one above the list
				for (c = 31; c > E.genN; c--) if (!E.copyOf[c] && !(mask & bit(c))) break;
			if (c <= E.genN) continue;   // none free
			*(UINT32 *) &ram[maskA + 4 * (UINT32) c] = po;
			ram[(scen + 0x21F + (UINT32) c) ^ 3] = 0;
			ram[(scen + 0x2B4 + (UINT32) c) ^ 3] = ram[(scen + 0x2B4 + (UINT32) o) ^ 3];
			mask |= bit(c);
			E.copyOf[c] = (UINT8) (o + 1); E.copyIdx[o] = (UINT8) c; E.wasCopy[c] = 1; E.paused[c] = 0; E.lastPtr[c] = po;
			printf("[GenCopy] generator %d started: copy generator %d (%u players)\n", o, c, players);
		}
	// held back while there is no room for their enemy (below)
	int queued = 0;
	if (head >= ring && head < ringEnd && tail >= ring && tail < ringEnd)
	{
		queued = (int) (((tail + (ringEnd - ring) - head) % (ringEnd - ring)) / 0x28);
		if (queued == 0) queued = (int) ((ringEnd - ring) / 0x28);
	}
	const int firstR = (w(0x5ABE4) == 0x4BFA849Cu) ? 4 : 0;
	int freeR = 0;
	for (int s = firstR; s < 16; s++) if (!(used >> (31 - s) & 1)) freeR++;
	// 12/06 (test: area 84, 7 generators + 7 copies for 12 slots - the queue was held again and again): a slot is kept
	// for every running original whose enemy isn't out yet (none in a slot with fa_enemy +0x27C = it, none queued with
	// +0x1D = it), so the originals' enemies always find one
	const UINT32 fe = w(0x104118) & 0x7FFFFF;
	auto enemyOut = [&](int g) -> bool   // generator g's enemy is in a slot (fa_enemy +0x27C) or queued (+0x1D)
	{
		if (fe >= 0x10000 && fe < 0x7FF000)
			for (int s = 0; s < 16; s++) if ((used >> (31 - s) & 1) && ram[(fe + 0x27C + (UINT32) s) ^ 3] == (UINT8) g) return true;
		for (int k = 0; k < queued; k++)
		{
			UINT32 a = head + 0x28 * (UINT32) k; if (a >= ringEnd) a -= ringEnd - ring;
			if (ram[(scen + (a - (w(0x10413C))) + 0x1D) ^ 3] == (UINT8) g) return true;
		}
		return false;
	};
	int waitOrig = 0;
	for (int o = 1; o < 32 && o <= E.genN; o++)
		if ((mask & bit(o)) && !E.copyOf[o] && w(maskA + 4 * (UINT32) o) != 0 && !enemyOut(o)) waitOrig++;
	// 12/06 (owner, screen: "scenario error!! too many to open enemy (enemy_group_control)"): the generators write
	// their enemies into the spawn queue (fa_scenario +0x58, 8 records of 0x28, head +0x48 / tail +0x198) all in one
	// frame, one per generator whose last enemy is gone; when the tail would reach the head (an 8th record) the game
	// prints that (0x5B0F8) and drops that frame's whole batch. So a copy that would put an enemy in (none of its own
	// out) is let run only while there is room for it: 7 - queued - the originals waiting to put theirs in; the same
	// for the enemy slots (free slots - queued - those originals). The rest wait (bit off) for a later frame.
	const int qRoom = (int) ((ringEnd - ring) / 0x28) - 1 - queued - waitOrig;
	const int sRoom = freeR - queued - waitOrig;
	int room = qRoom < sRoom ? qRoom : sRoom;
	for (int c = 1; c < 32; c++)
	{
		if (!E.copyOf[c]) continue;
		bool on;
		if (enemyOut(c)) on = true;   // its enemy is out: it puts nothing in this frame
		else if (room > 0) { on = true; room--; }
		else on = false;
		if (on) { mask |= bit(c); E.paused[c] = 0; }
		else { mask &= ~bit(c); E.paused[c] = 1; }
	}
	*(UINT32 *) &ram[maskA] = mask;
	E.lastMask = mask;
}
// the script's "generators done" check reads the mask here: an original counts as running while its copy runs (or is
// held back) or a copy's enemy is alive (12/06)
static UINT32 SpikeoutGenCopyMaskForCheck(UINT8 *ram, UINT32 scen)
{
	EnemyCloneState &E = g_enemyClone;
	UINT32 m = *(const UINT32 *) &ram[scen + 0x19C];
	const UINT32 fe = *(const UINT32 *) &ram[0x104118] & 0x7FFFFF;
	const UINT32 used = *(const UINT32 *) &ram[scen + 0x44];
	for (int c = 1; c < 32; c++)
	{
		if (!E.copyOf[c]) continue;
		bool on = (m & (0x80000000u >> c)) || E.paused[c];
		if (!on && fe >= 0x10000 && fe < 0x7FF000)
			for (int s = 0; s < 16 && !on; s++) if ((used >> (31 - s) & 1) && ram[(fe + 0x27C + (UINT32) s) ^ 3] == (UINT8) c) on = true;
		if (on) m |= 0x80000000u >> (E.copyOf[c] - 1);
	}
	return m;
}
static void SpikeoutEnemyCloneTick(UINT8 *ram)
{
	EnemyCloneState &E = g_enemyClone;
	auto &s_slotRem = E.slotRem; auto &s_slotAge = E.slotAge; auto &s_slotHp = E.slotHp; auto &s_slotDead = E.slotDead; auto &s_slotCopy = E.slotCopy; auto &s_slotWord = E.slotWord;
	auto &s_pend = E.pend; auto &s_pendN = E.pendN; auto &s_tag = E.tag; auto &s_tagN = E.tagN;
	auto &s_oweA = E.oweA; auto &s_oweB = E.oweB; auto &s_lastA = E.lastA; auto &s_lastB = E.lastB;
	typedef EnemyClonePend Pend; typedef EnemyCloneTag Tag;
	auto w = [ram](UINT32 a) -> UINT32 { return *(const UINT32 *) &ram[a]; };
	auto h = [ram](UINT32 a) -> UINT32 { return *(const UINT16 *) &ram[a ^ 2]; };
	// 12/05 (owner: still out of step; tested on 01-08): run at the screen frame's start, this saw the game at another
	// point of its loop on each cabinet (8 players: a game loop is longer than a screen frame - 01 was half a loop away
	// from 02-08 for the same 0x1000A8), so the copies went in at other moments. It runs from inside the game now: at
	// the entry of the queue routine 0x5ABB4 (once per game frame, the same point on every cabinet; the "sc" put there
	// calls SpikeoutEnemyCloneHook), and ages count those calls.
	const UINT32 step = 1;
	E.sync++;
	if (w(0x140128) == 0) { if (E.pendN || E.tagN || E.oweA || E.oweB || E.oweC || E.lastA || E.lastB || E.lastC || E.slotRem[0] != -1 || E.slotAge[0]) SpikeoutEnemyCloneReset(); return; }
	const UINT32 raw = w(0x10413C), scen = raw & 0x7FFFFF;
	if (scen < 0x10000 || scen > 0x7FF000) return;
	const UINT32 ring = raw + 0x58, ringEnd = raw + 0x198;
	const UINT32 head = w(scen + 0x48), tail = w(scen + 0x198);
	// 12/05 (owner: copies should come at the height the generator puts its enemies): the record at the queue's head is
	// the next enemy (a generator writes its spawn point, the entry move +0, +0x10 and the rest there - see 0x5AF28-0x5B07C);
	// kept, so an enemy's copies are made from the record the enemy itself came from
	if (head >= ring && head < ringEnd && ((head - ring) % 0x28) == 0)
	{
		const UINT32 hq = scen + (head - raw);
		UINT32 rc[10]; for (int o = 0; o < 10; o++) rc[o] = w(hq + 4 * o);
		if (E.seenN == 0 || memcmp(E.seenRec[(E.seenN - 1) & 15], rc, sizeof(rc)) != 0) { memcpy(E.seenRec[E.seenN & 15], rc, sizeof(rc)); E.seenN++; }
	}
	const UINT32 used = w(scen + 0x44);
	const unsigned players = (unsigned) __builtin_popcount(w(0x140128));
	// 12/06 (owner: "copy the generators"): enemies make no copies any more - the generators are copied instead
	// (SpikeoutGenCopyTick, below); this part keeps the kill counts, picture places and queue for their enemies
	const int copies = 0;
	(void) players;
	const int areaNow = ram[0x10402D ^ 3];
	// a copy put in that never showed up in 900 frames (the game dropped its queue): its line ends here - the kill held
	// back for it counts now (only in the same area; after the area changed the count is another one)
	for (int i = 0; i < s_tagN; i++) if ((s_tag[i].age += step > 1000 ? 1000 : (int) step) > 900) { if (s_tag[i].area == areaNow) E.give++; s_tag[i] = s_tag[--s_tagN]; i--; }
	// a copy kept waiting 900 frames (no picture place for it, below): its line ends there, the same way
	for (int i = 0; i < s_pendN; i++) if (++s_pend[i].age > 900) { if (s_pend[i].area == areaNow) E.give++; for (int j = i + 1; j < s_pendN; j++) s_pend[j - 1] = s_pend[j]; s_pendN--; i--; }
	SpikeoutGenCopyTick(ram, scen, head, tail, ring, ringEnd, used);
	// 1. the enemy slots
	for (int s = 0; s < 16; s++)
	{
		if (!(used >> (31 - s) & 1)) { s_slotRem[s] = -1; s_slotAge[s] = 0; s_slotDead[s] = false; continue; }
		const UINT32 rob = 0x1A0000 + (UINT32) (4 + s) * 0x4000;
		const int hp = (INT16) h(rob + 0x3F02);
		if (s_slotAge[s] < 1000) s_slotAge[s] += step > 1000 ? 1000 : (int) step;
		// 12/05 (owner: copies came where the enemy was beaten - make it the usual place): where it came in = its position
		// in the first frame its slot showed its own type / class / id (the slot's first frames still show the last enemy)
		if (s_slotRem[s] == -1)
		{
			const UINT32 word = (UINT32) ram[(rob + 0x3F00) ^ 3] << 24 | (UINT32) ram[(rob + 0x73) ^ 3] << 16 | h(rob + 0x15C);
			if (s_slotAge[s] == 1 || word != E.slotFirstWord[s])
			{
				E.slotFirstWord[s] = word;
				for (int c = 0; c < 3; c++) E.slotPos[s][c] = *(const float *) &ram[rob + 0x380 + 4 * c];
				E.slotHasRec[s] = 0;
				for (int k = 0; k < 16 && k < E.seenN; k++)   // newest first: the record with its type / class / id
				{
					const UINT32 *rc = E.seenRec[(E.seenN - 1 - k) & 15];
					if (rc[5] == word) { memcpy(E.slotRec[s], rc, sizeof(E.slotRec[s])); E.slotHasRec[s] = 1; break; }
				}
			}
		}
		if (s_slotRem[s] == -1 && s_slotAge[s] >= 20 && hp > 0)
		{
			const UINT32 type = ram[(rob + 0x3F00) ^ 3], cls = ram[(rob + 0x73) ^ 3], id = h(rob + 0x15C);
			s_slotWord[s] = type << 24 | cls << 16 | id;
			s_slotHp[s] = hp; s_slotCopy[s] = false;
			const bool boss = SpikeoutEnemyCloneIsBoss(id, cls);
			s_slotRem[s] = boss ? -2 : copies;
			// 12/06: an enemy of a copy generator (fa_enemy +0x27C + slot = the generator it came from)
			{ const UINT32 fe = w(0x104118) & 0x7FFFFF; const unsigned g = (fe >= 0x10000 && fe < 0x7FF000) ? ram[(fe + 0x27C + (UINT32) s) ^ 3] : 0;
			  if (!boss && g >= 1 && g < 32 && (int) g > E.genN && E.wasCopy[g]) s_slotCopy[s] = true; }   // 12/06: never one of the script's own (1..genN)
			if (!boss)
				for (int i = 0; i < s_tagN; i++)
					if (s_tag[i].w14 == s_slotWord[s]) { s_slotRem[s] = s_tag[i].rem; s_slotCopy[s] = true; s_tag[i] = s_tag[--s_tagN]; break; }
		}
		if (s_slotRem[s] < 0 || s_slotDead[s]) continue;
		if (hp > s_slotHp[s]) s_slotHp[s] = hp;
		if (hp > 0) continue;
		s_slotDead[s] = true;
		// 12/06 (owner: copy generators' enemies don't count): its kills are taken back (as below)
		if (s_slotCopy[s] && s_slotRem[s] == 0) { s_oweA++; s_oweB++; E.oweC++; }
		// 12/05 (owner: an area's "kills >= nn" = the nn enemies AND all their copies): a beaten enemy whose copy is still
		// to come doesn't count yet (its kill is taken back); the last one of the line (no copy after it) counts - so the
		// line counts once, when its last copy is beaten. Bosses / 4 or fewer players (no copies) count at once.
		if (s_slotRem[s] > 0 && s_pendN < 48)
		{
			s_oweA++; s_oweB++; E.oweC++;
			Pend &p = s_pend[s_pendN++];
			p.w10 = 0x80000000u | (UINT32) (s_slotHp[s] & 0xFFFF); p.w14 = s_slotWord[s]; p.rem = s_slotRem[s] - 1; p.area = areaNow;
			p.x = E.slotPos[s][0]; p.y = E.slotPos[s][1]; p.z = E.slotPos[s][2];   // where the beaten one came in
			p.hasRec = E.slotHasRec[s]; memcpy(p.rec, E.slotRec[s], sizeof(p.rec)); p.age = 0;
			{ const UINT32 fe = w(0x104118) & 0x7FFFFF; const unsigned k = ram[(rob + 0x734) ^ 3];   // its picture (place 1-5 -> id)
			  p.pic = (k >= 1 && k <= 5 && fe >= 0x10000 && fe < 0x7FF000) ? w(fe + 0x11C + (k - 1) * 8) : 0xFFFFFFFFu; }
			printf("[EnemyClone] id %u beaten, a copy comes (%d more after it, %u players)\n", (unsigned) (p.w14 & 0xFFFF), p.rem, players);
		}
	}
	// 2. the area's kill counts: held back / added. 0x104069 goes up when the beaten enemy's slot is freed (a while after
	// it fell), so what is owed is dropped when the area changes (the new area's counts start from 0).
	// 12/05 (owner: a boss's textures sometimes broke): copies still to put in from the area before are dropped too - an
	// old area's enemy kind coming into the new one takes one of the game's few enemy picture places (fa_enemy +0x11C,
	// 5) that the new area's enemies / boss need
	if (E.oweArea != areaNow) { E.oweA = E.oweB = E.oweC = 0; E.oweArea = areaNow; E.pendN = 0; }
	const UINT32 curA = h(0x104048), curB = ram[(scen + 0x2D4) ^ 3];
	if (curA > s_lastA && s_oweA > 0) { const UINT32 n = std::min<UINT32>((UINT32) s_oweA, curA - s_lastA); *(UINT16 *) &ram[0x104048 ^ 2] = (UINT16) (curA - n); s_oweA -= (int) n; }
	if (curB > s_lastB && s_oweB > 0) { const UINT32 n = std::min<UINT32>((UINT32) s_oweB, curB - s_lastB); ram[(scen + 0x2D4) ^ 3] = (UINT8) (curB - n); s_oweB -= (int) n; }
	const UINT32 curC = ram[0x104069 ^ 3];
	if (curC > E.lastC && E.oweC > 0) { const UINT32 n = std::min<UINT32>((UINT32) E.oweC, curC - E.lastC); ram[0x104069 ^ 3] = (UINT8) (curC - n); E.oweC -= (int) n; }
	if (E.give > 0)
	{
		*(UINT16 *) &ram[0x104048 ^ 2] = (UINT16) std::min<UINT32>(h(0x104048) + (UINT32) E.give, 0xFFFF);
		ram[(scen + 0x2D4) ^ 3] = (UINT8) std::min<UINT32>(ram[(scen + 0x2D4) ^ 3] + (UINT32) E.give, 0xFF);
		ram[0x104069 ^ 3] = (UINT8) std::min<UINT32>(ram[0x104069 ^ 3] + (UINT32) E.give, 0xFF);
		E.give = 0;
	}
	s_lastA = h(0x104048); s_lastB = ram[(scen + 0x2D4) ^ 3]; E.lastC = ram[0x104069 ^ 3];
	// 12/05 (owner: the red boss of area 4 still came with the wrong colours; the owner's state: all 5 picture places
	// held - 4 by enemy kinds whose enemies left were all copies, 1 by the other boss - the boss waiting in the ring with
	// Rob +0x734 = 0): when enemies wait for a picture place and the free places (and those whose users are all falling)
	// are too few, the copies holding a place on their own are beaten (the kind with the fewest first; the game's damage
	// routine 0x225B8 + the fall, as GenStop: the cave at 0x0E5C, list at 0x0F80) - the place frees once they are gone.
	// Beaten this way they make no further copies (their kill counts at once).
	g_copyFreeKill = false;
	{
		const UINT32 fe = w(0x104118) & 0x7FFFFF;
		if (fe >= 0x10000 && fe < 0x7FF000)
		{
			UINT32 ids[5]; int freeP = 0;
			for (int k = 0; k < 5; k++) { ids[k] = w(fe + 0x11C + 8 * k); if (ids[k] == 0xFFFFFFFFu) freeP++; }
			UINT32 wid[32]; int nWait = 0;
			for (int r = 0; r < 32; r++)
			{
				const UINT32 id = w(fe + 0x170 + 8 * r);
				if (id >= 0x80000000u) continue;   // -1 none, -2 dropped
				bool in = false; for (int k = 0; k < 5; k++) if (ids[k] == id) in = true;
				for (int j = 0; j < nWait; j++) if (wid[j] == id) in = true;
				if (!in) wid[nWait++] = id;
			}
			if (nWait > freeP)
			{
				int liveCopy[5] = { 0 }, liveOther[5] = { 0 };
				for (int s2 = 0; s2 < 16; s2++)
				{
					if (!(used >> (31 - s2) & 1)) continue;
					const UINT32 rb = 0x1A0000 + (UINT32) (4 + s2) * 0x4000;
					const UINT32 w0 = w(rb);
					const unsigned k = ram[(rb + 0x734) ^ 3];
					if ((w0 & 3) != 3 || (w0 & 0x04000000u) || (INT16) h(rb + 0x3F02) <= 0 || k < 1 || k > 5) continue;
					if (E.slotCopy[s2] && s_slotRem[s2] != -1) liveCopy[k - 1]++; else liveOther[k - 1]++;
				}
				int need = nWait - freeP;
				for (int k = 0; k < 5; k++) if (ids[k] != 0xFFFFFFFFu && liveCopy[k] == 0 && liveOther[k] == 0) need--;   // freeing already
				int n = 0;
				while (need > 0)
				{
					int best = -1;
					for (int k = 0; k < 5; k++) if (ids[k] != 0xFFFFFFFFu && liveOther[k] == 0 && liveCopy[k] > 0 && (best < 0 || liveCopy[k] < liveCopy[best])) best = k;
					if (best < 0) break;
					for (int s2 = 0; s2 < 16; s2++)
					{
						if (!(used >> (31 - s2) & 1) || !E.slotCopy[s2] || s_slotRem[s2] == -1) continue;
						const UINT32 rb = 0x1A0000 + (UINT32) (4 + s2) * 0x4000;
						const UINT32 w0 = w(rb);
						if ((w0 & 3) != 3 || (w0 & 0x04000000u) || (INT16) h(rb + 0x3F02) <= 0 || ram[(rb + 0x734) ^ 3] != (UINT8) (best + 1)) continue;
						*(UINT32 *) &ram[0x0F80 + 4 * n++] = rb;
						if (s_slotRem[s2] > 0) s_slotRem[s2] = 0;
					}
					printf("[EnemyClone] an enemy waits for a picture place: the copies holding place %d (%d) are beaten\n", best + 1, liveCopy[best]);
					liveCopy[best] = 0; need--;
				}
				*(UINT32 *) &ram[0x0F80 + 4 * n] = 0;
				if (n > 0) g_copyFreeKill = true;
			}
		}
	}
	// 12/06 (owner): a door was opened in this area (SpikeoutGenCopyTick) - the copy generators' enemies still alive are
	// beaten the same way (0x225B8 + the fall); their kills are taken back as usual. One still queued is beaten once it
	// is in a slot and looked at.
	if (E.doorStop)
	{
		int n = 0;
		if (g_copyFreeKill) while (n < 16 && w(0x0F80 + 4 * n) != 0) n++;   // the list above goes on
		for (int s2 = 0; s2 < 16 && n < 16; s2++)
		{
			if (!(used >> (31 - s2) & 1) || !E.slotCopy[s2] || s_slotRem[s2] == -1) continue;
			const UINT32 rb = 0x1A0000 + (UINT32) (4 + s2) * 0x4000;
			const UINT32 w0 = w(rb);
			if ((w0 & 3) != 3 || (w0 & 0x04000000u) || (INT16) h(rb + 0x3F02) <= 0) continue;
			bool listed = false; for (int j = 0; j < n; j++) if (w(0x0F80 + 4 * j) == rb) listed = true;
			if (listed) continue;
			*(UINT32 *) &ram[0x0F80 + 4 * n++] = rb;
			if (s_slotRem[s2] > 0) s_slotRem[s2] = 0;
		}
		*(UINT32 *) &ram[0x0F80 + 4 * n] = 0;
		if (n > 0) g_copyFreeKill = true;
	}
	// 12/05 (owner: TOO MANY ROB OPEN!!! - a boss wave came wrong): the queue routine puts each queued enemy in a free enemy
	// slot (8-link: Rob 4-15) and, when they run out, prints "TOO MANY ROB OPEN!!! (enemy open control)" and DROPS the rest
	// of the queue (0x5AC4C). Copies fill those slots. Now, when more enemies are queued than slots are free and copies are
	// alive: the queue is held (the routine sees an empty queue this frame; at most 600 game frames, then as the game does)
	// and as many copies as are missing are beaten (as above: 0x225B8 + the fall); enemies already falling count as free.
	g_queueHold = false;
	if (head >= ring && head < ringEnd && ((head - ring) % 0x28) == 0 && tail >= ring && tail < ringEnd)
	{
		int queued = (int) (((tail + (ringEnd - ring) - head) % (ringEnd - ring)) / 0x28);
		if (queued == 0) queued = (int) ((ringEnd - ring) / 0x28);
		const int firstR = (w(0x5ABE4) == 0x4BFA849Cu) ? 4 : 0;
		int freeR = 0, dying = 0, liveCopies = 0;
		for (int s2 = firstR; s2 < 16; s2++)
		{
			if (!(used >> (31 - s2) & 1)) { freeR++; continue; }
			const UINT32 rb = 0x1A0000 + (UINT32) (4 + s2) * 0x4000;
			const UINT32 w0 = w(rb);
			if ((w0 & 0x04000000u) || (INT16) h(rb + 0x3F02) <= 0) { dying++; continue; }
			if ((w0 & 3) == 3 && E.slotCopy[s2] && s_slotRem[s2] != -1) liveCopies++;
		}
		if (queued > freeR && (liveCopies > 0 || dying > 0) && E.holdQ < 600)
		{
			g_queueHold = true;
			E.holdQ++;
			int need = queued - freeR - dying;
			int n = 0;
			if (g_copyFreeKill) while (n < 16 && w(0x0F80 + 4 * n) != 0) n++;   // the list above goes on
			for (int s2 = 15; s2 >= firstR && need > 0 && n < 16; s2--)
			{
				if (!(used >> (31 - s2) & 1) || !E.slotCopy[s2] || s_slotRem[s2] == -1) continue;
				const UINT32 rb = 0x1A0000 + (UINT32) (4 + s2) * 0x4000;
				const UINT32 w0 = w(rb);
				if ((w0 & 3) != 3 || (w0 & 0x04000000u) || (INT16) h(rb + 0x3F02) <= 0) continue;
				bool listed = false; for (int j = 0; j < n; j++) if (w(0x0F80 + 4 * j) == rb) listed = true;
				if (listed) continue;
				*(UINT32 *) &ram[0x0F80 + 4 * n++] = rb;
				if (s_slotRem[s2] > 0) s_slotRem[s2] = 0;
				need--;
			}
			*(UINT32 *) &ram[0x0F80 + 4 * n] = 0;
			if (n > 0) g_copyFreeKill = true;
			if (E.holdQ == 1) printf("[EnemyClone] %d enemies queued, %d slots free: the queue waits, copies are beaten\n", queued, freeR);
		}
		else if (queued <= freeR) E.holdQ = 0;
	}
	else E.holdQ = 0;
	// 3. put a copy in
	if (s_pendN == 0 || head != 0 || s_tagN >= 32) return;
	const int first = (w(0x5ABE4) == 0x4BFA849Cu) ? 4 : 0;
	int freeSlots = 0;
	for (int s = first; s < 16; s++) if (!(used >> (31 - s) & 1)) freeSlots++;
	if (freeSlots < 4) return;
	// 12/05 (owner: a boss's textures broke - the copies hold the places): the game keeps an enemy's picture in one of 5
	// places (fa_enemy = *0x104118, +0x11C: 8 bytes each, +0 picture id (-1 free), +6 users; the spawn 0x51BF0 takes the
	// place already holding that id or a free one, Rob +0x734 = place 1-5; with none free the request (ring +0x170, 32 x
	// {id, Rob}) waits and the enemy is drawn with a wrong place until one is freed (0x51ED0, the last user gone)).
	// A copy goes in only while no enemy waits for a place (and see below); else it waits (900 frames at most, above).
	{
		const UINT32 fe = w(0x104118) & 0x7FFFFF;
		if (fe >= 0x10000 && fe < 0x7FF000)
		{
			UINT32 ids[5]; int freeP = 0;
			for (int k = 0; k < 5; k++) { ids[k] = w(fe + 0x11C + 8 * k); if (ids[k] == 0xFFFFFFFFu) freeP++; }
			bool waiting = false;
			if (freeP == 0)
				for (int r = 0; r < 32 && !waiting; r++)
				{
					const UINT32 id = w(fe + 0x170 + 8 * r);
					if (id >= 0x80000000u) continue;   // -1 none, -2 dropped
					bool in = false; for (int k = 0; k < 5; k++) if (ids[k] == id) in = true;
					if (!in) waiting = true;
				}
			if (waiting) return;
			// 12/05 (owner: still broken as the boss comes, right once it is invincible): the spawn 0x51CFC sets Rob +0x734
			// to 0 and, with no place, queues the request and leaves it 0 (drawn wrong) until a place frees. Copies kept an
			// old kind's place held on their own. Now a copy goes in only if an enemy that is not a copy holds its picture
			// (the kind is still part of this wave), or at least 2 places are free.
			const UINT32 pic = s_pend[0].pic;
			bool held = false;
			for (int s2 = 0; s2 < 16 && !held; s2++)
			{
				if (!(used >> (31 - s2) & 1) || E.slotCopy[s2] || E.slotDead[s2]) continue;
				const UINT32 rb = 0x1A0000 + (UINT32) (4 + s2) * 0x4000;
				const unsigned k = ram[(rb + 0x734) ^ 3];
				if (!(w(rb) & 2) || (INT16) h(rb + 0x3F02) <= 0) continue;   // players 5-8 (8-link slots 0-3) / beaten
				if (k >= 1 && k <= 5 && pic != 0xFFFFFFFFu && ids[k - 1] == pic) held = true;
			}
			if (!held && freeP < 2) return;
		}
	}
	// 12/05 (owner: a copy came where another copy stood, was pushed a little and went through the wall - the area could not
	// be finished): a copy goes in only when nobody (enemy or player, Rob 0-19 in use) stands within 1.2 (x / z, height
	// within 2) of its spawn point; else it waits (900 frames at most, above)
	{
		const Pend &pp = s_pend[0];
		float sx = pp.x, sy = pp.y, sz = pp.z;
		if (pp.hasRec) { memcpy(&sx, &pp.rec[1], 4); memcpy(&sy, &pp.rec[2], 4); memcpy(&sz, &pp.rec[3], 4); }
		for (int r2 = 0; r2 < 20; r2++)
		{
			const UINT32 rb = 0x1A0000 + (UINT32) r2 * 0x4000;
			if (!(w(rb) & 1)) continue;
			const float rx = *(const float *) &ram[rb + 0x380], ry = *(const float *) &ram[rb + 0x384], rz = *(const float *) &ram[rb + 0x388];
			const float dx = rx - sx, dz = rz - sz;
			if (dx * dx + dz * dz < 1.2f * 1.2f && std::fabs(ry - sy) < 2.0f) return;
		}
	}
	// 12/06 (owner: copies still came on top of one another): the generator (0x5AEF4-0x5AF54) puts an enemy at a spawn
	// point only when that point's timer (fa_scenario +0x244 + point, 64 bytes, -1 each frame at 0x5B124) is 0, and sets
	// it to 100 - so two enemies never come at one point within 100 frames. Copies do the same: the point = the entry of
	// the area's point table (*(+0x21C), 16 bytes each: x / y / z, -1 = end) at the copy's spawn place (x / z within 0.5);
	// a copy at a place that is no point (a queued-list enemy) doesn't wait.
	int spawnPt = -1;
	{
		const Pend &pp = s_pend[0];
		float sx = pp.x, sz = pp.z;
		if (pp.hasRec) { memcpy(&sx, &pp.rec[1], 4); memcpy(&sz, &pp.rec[3], 4); }
		const UINT32 pt = w(scen + 0x21C) & 0x7FFFFF;
		if (pt >= 0x10000 && pt < 0x7FF000)
		{
			float best = 0.5f * 0.5f;
			for (int i = 0; i < 64; i++)
			{
				const UINT32 e = pt + (UINT32) i * 0x10;
				if (w(e) == 0xFFFFFFFFu) break;
				const float dx = *(const float *) &ram[e] - sx, dz = *(const float *) &ram[e + 8] - sz;
				if (dx * dx + dz * dz < best) { best = dx * dx + dz * dz; spawnPt = i; }
			}
		}
		if (spawnPt >= 0 && ram[(scen + 0x244 + (UINT32) spawnPt) ^ 3] != 0) return;
	}
	if (spawnPt >= 0) ram[(scen + 0x244 + (UINT32) spawnPt) ^ 3] = 100;
	const Pend p = s_pend[0];
	for (int i = 1; i < s_pendN; i++) s_pend[i - 1] = s_pend[i];
	s_pendN--;
	const UINT32 at = (tail >= ring && tail < ringEnd && ((tail - ring) % 0x28) == 0) ? tail : ring;
	const UINT32 q = scen + (at - raw);
	for (int o = 0; o < 0x28; o += 4) *(UINT32 *) &ram[q + o] = 0;
	*(float *) &ram[q + 4] = p.x; *(float *) &ram[q + 8] = p.y; *(float *) &ram[q + 0xC] = p.z;
	*(UINT32 *) &ram[q + 0x10] = p.w10;
	*(UINT32 *) &ram[q + 0x14] = p.w14;
	*(UINT32 *) &ram[q + 0x24] = 0x0F000000u;
	if (p.hasRec)   // the record the beaten one came from: its spawn point (height), entry move and the rest; HP / type / class / id
	{              // as above, generator number +0x1D 0 (as the ROM lists: the generator doesn't count it as its own), mask as above
		for (int o = 0; o < 10; o++) if (o != 4 && o != 5 && o != 9) *(UINT32 *) &ram[q + 4 * o] = p.rec[o];
		*(UINT32 *) &ram[q + 0x10] = (p.rec[4] & 0xFFFF0000u) | (p.w10 & 0xFFFF);
		ram[(q + 0x1D) ^ 3] = 0;
	}
	*(UINT32 *) &ram[scen + 0x198] = (at + 0x28 == ringEnd) ? ring : at + 0x28;
	*(UINT32 *) &ram[scen + 0x48] = at;
	s_tag[s_tagN++] = Tag{ p.w14, p.rem, 0, p.area };
}
// 12/05: the hook - 0x5ABB4 "lwz r3,0x48(r12)" (the queue's head) is replaced by "sc" (Spikeout8Link-style patch, so it
// goes back into RAM after a state load); here: EnemyClone's frame, then that lwz.
static UINT8 *g_enemyCloneRam = nullptr;
// 12/05 (owner): "stop all generators" (area script 02 28 03, handler 0x5DD58) also beats every live enemy but the
// bosses (SpikeoutEnemyCloneIsBoss). Setting HP to 0 alone left the standing ones standing (the game only checks HP
// when a hit lands), so each one goes through the game's own damage routine 0x225B8 with its whole HP (dead bit, kill
// counts, as a beaten enemy) and gets the action 0x06030196 (motion 406, the fall the game gives one whose HP ran out,
// 0x2090C). The handler's "li r3,0" -> b 0x0E04 (a free spot after the FP-assist vector): there "sc" (here: the list of
// enemies at 0x0F04.., 0 at its end), then the loop calling 0x225B8 (r14 = Rob, r4 = HP), then li r3,0 / back.
// Rob 4..19 with the enemy bit (+0 & 2; in 8-link Rob 4-7 are players 5-8), in use (+0 & 1), not dead (+0 & 0x04000000)
// and HP > 0. EnemyClone: these make no copy and the copies still to put in are dropped (a copy already in the game's
// queue comes, without copies after it).
static UINT8 *g_genStopRam = nullptr;
// 12/06 (owner: "random colours, new ones too"): CostumeRandom - when a player picks a character (the col8 cave, 0x3DC8,
// r22 = slot, r19 = character, r18 = pick index, r23 = the colour bytes), the costume's look is drawn from 16 colours
// (the 8 colours, then yellow lime mint cyan navy brown maroon olive), none that another player of the same character
// shows. It is kept in RAM at 0x0FE0 + slot (look + 1; 0 = none: the colour byte as before), so save states, NETLINK
// joins and the satellite carry it; it comes from the game's own random seed (SDA -0x7F60 = 0x1000A0, the same on every
// linked cabinet), not advanced. Real3D.cpp swaps the costume upload to that look; the name tag takes its colour.
// The game's colour byte (0-7, HUD name colour) stays as it is.
static UINT8 *g_costumeRandRam = nullptr;
// 12/29 (owner: "Shenlong began with black though nobody else was him"): the colours are given by counting the players of
// the same character (0x7347C), and the game only knows the four bodies: Akemi and Shenlong counted as one. The set each
// cabinet sends (+0x2F8, in the same record as the body +0x25) counts too. Returns the body, or none if the sets differ
static UINT8 *g_colourRam = nullptr;
static UINT32 SpikeoutColourBody(const UINT8 *ram, UINT32 other, UINT32 node)
{
	const auto setOf = [&](UINT32 rec) -> UINT32
	{
		rec &= 0x7FFFFF;
		const UINT32 w = rec >= 0x100000 && rec < 0x7FFC00 ? *(const UINT32 *) &ram[(rec & ~3u) + 0x2F8] : 0;
		return (w >> 16) == 0x5342u ? (w & 7) : 0;
	};
	const UINT32 own = *(const UINT32 *) &ram[0x150060 + 4 * (node & 15)];
	return setOf(other) == setOf(own) ? ram[((other & 0x7FFFFF) + 0x25) ^ 3] : 0xFFu;
}
// 12/29 (owner: "Gorn, Hikaru, Alberto, Fengli: blue, red, green, orange, pink, purple, black, white; the others as they are"):
// the first set has the first two colours of the order the other way round. The game counts how many show each colour and takes
// the first of the least used: the colours go in (0x3530, "clrlwi r3,r3,29") and the place comes out (0x3DD4, "mr r3,r18")
static UINT32 SpikeoutColourOrder(const UINT8 *ram, UINT32 node, UINT32 c)
{
	const UINT32 rec = *(const UINT32 *) &ram[0x150060 + 4 * (node & 15)] & 0x7FFFFF;
	const UINT32 w = rec >= 0x100000 && rec < 0x7FFC00 ? *(const UINT32 *) &ram[(rec & ~3u) + 0x2F8] : 0;
	c &= 7;
	return (w >> 16) == 0x5342u && (w & 7) == 1 && c < 2 ? c ^ 1 : c;
}
static void SpikeoutCostumeRandom(UINT8 *ram)
{
	const UINT32 slot = ppc_get_gpr(22) & 7, chr = ppc_get_gpr(19) & 0xFF, cols = ppc_get_gpr(23) & 0x7FFFFF;
	const UINT32 mask = *(const UINT32 *) &ram[0x140128];
	UINT32 used = 0;   // looks shown by the other players of this character
	for (UINT32 k = 0; k < 8; k++)
	{
		if (k == slot || !(mask & (0x80000000u >> k))) continue;
		const UINT8 cb = ram[(cols + k) ^ 3];
		if (cb == 0xFF) continue;
		const UINT32 np = *(const UINT32 *) &ram[0x150060 + 4 * k] & 0x7FFFFF;
		if (np < 0x100000 || np >= 0x7FFF00 || ram[(np + 0x25) ^ 3] != chr) continue;
		const UINT8 lk = ram[(0x0FE0 + k) ^ 3];
		used |= 1u << ((lk >= 1 && lk <= 16) ? lk - 1 : (cb & 7));
	}
	UINT32 h = *(const UINT32 *) &ram[0x1000A0];
	h ^= slot * 0x9E3779B1u ^ chr * 0x85EBCA6Bu ^ (ppc_get_gpr(18) & 0xFF) * 0xC2B2AE35u;
	h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16;
	int free_[16], n = 0;
	for (int c = 0; c < 16; c++) if (!(used & (1u << c))) free_[n++] = c;
	const int look = n ? free_[h % (UINT32) n] : (int) (h % 16u);
	ram[(0x0FE0 + slot) ^ 3] = (UINT8) (look + 1);
}
// 12/29 (owner: "add the number of fry that fell to every player's K.O. count"): called with an enemy about to go through
// the damage routine 0x225B8 with its whole HP. The routine itself counts it (0x22A3C, cave 0x37C4) for the one who hit
// it last (+0x1BD0; 8+ = the first of the mask +0x32E0): the other players in the game get the same + 1 here, in the
// same three counts (0x160150 / 60 / 70 + 2 x player, and the game's own for players 1-4). Not in the scenes where the
// routine does no damage (0x104008 = 3 / 19, 0x140030 not 0).
static bool SpikeoutNoDamageScene(const UINT8 *ram)
{
	const UINT8 sc = ram[0x104008 ^ 3];
	return sc == 3 || sc == 19 || *(const UINT16 *) &ram[0x140030 ^ 2] != 0;
}
// 12/29 (owner: "only when every player is a bot"): the K.O. for all and the BREAK THE GATE part below - every linked
// cabinet's record, our own too, carries the bot mark (the records go round the link: the same answer on every cabinet)
static bool SpikeoutEveryoneBot(const UINT8 *ram);
static void SpikeoutKoForAll(UINT8 *ram, UINT32 rob)
{
	if (SpikeoutNoDamageScene(ram) || !SpikeoutEveryoneBot(ram)) return;
	unsigned by = ram[(rob + 0x1BD0) ^ 3];
	if (by >= 8) { const UINT32 m = *(const UINT32 *) &ram[rob + 0x32E0]; by = m ? (unsigned) __builtin_clz(m) : 32; }
	const UINT32 mask = *(const UINT32 *) &ram[0x140128];
	static const UINT32 kAll[3] = { 0x160150, 0x160160, 0x160170 }, kOwn[3] = { 0x1040A0, 0x1040D0, 0x1040D8 };
	for (unsigned p = 0; p < 8; p++)
	{
		if (p == by || !(mask & (0x80000000u >> p))) continue;
		for (int k = 0; k < 3; k++)
		{
			const UINT16 v = (UINT16) (*(const UINT16 *) &ram[(kAll[k] + 2 * p) ^ 2] + 1);
			*(UINT16 *) &ram[(kAll[k] + 2 * p) ^ 2] = v;
			if (p < 4) *(UINT16 *) &ram[(kOwn[k] + 2 * p) ^ 2] = v;
		}
	}
}
// 12/29 (owner: "when BREAK THE GATE is shown, beat the fry that are left and stop the spawning"): the message is bit 2 of
// fa_scenario +0x2A4 (script 02 2C 06 .. 02 on, 07 .. 02 off when the gate is passed); the scripts show it once all of the
// area's bosses are beaten (or, at a gate in the middle, once its enemies are). While it is on, at the queue routine
// (0x5ABB4, the same game frame on every cabinet): the running generators' mask (+0x19C) is cleared (not the "started"
// one, +0x240, so "generators done" waits still pass) and the live fry are listed at listA for the cave that beats them.
// Area 26 has no fry left then and its message comes with the next area's enemies: left alone.
static int SpikeoutGateFry(UINT8 *ram, UINT32 scen, UINT32 listA, int most)
{
	if (scen < 0x10000 || scen > 0x7FF000 || !(*(const UINT32 *) &ram[scen + 0x2A4] & 2) || ram[0x10402D ^ 3] == 26 || !SpikeoutEveryoneBot(ram)) return 0;
	*(UINT32 *) &ram[scen + 0x19C] = 0;
	if (SpikeoutNoDamageScene(ram)) return 0;
	int n = 0;
	for (int r = 4; r < 20 && n < most; r++)
	{
		const UINT32 rob = 0x1A0000 + (UINT32) r * 0x4000, w0 = *(const UINT32 *) &ram[rob];
		if ((w0 & 3) != 3 || (w0 & 0x04000000u) || (INT16) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= 0) continue;
		if (SpikeoutEnemyCloneIsBoss(*(const UINT16 *) &ram[(rob + 0x15C) ^ 2], ram[(rob + 0x73) ^ 3])) continue;
		*(UINT32 *) &ram[listA + 4 * n++] = rob;
		SpikeoutKoForAll(ram, rob);
	}
	if (n == 0) return 0;
	if (most > 1) *(UINT32 *) &ram[listA + 4 * n] = 0;
	printf("[Gate] area %d BREAK THE GATE: %d enemies beaten\n", ram[0x10402D ^ 3], n);
	return n;
}
static void SpikeoutGenStopList(UINT8 *ram)
{
	EnemyCloneState &E = g_enemyClone;
	int n = 0;
	for (int r = 4; r < 20; r++)
	{
		const UINT32 rob = 0x1A0000 + (UINT32) r * 0x4000;
		const UINT32 w0 = *(const UINT32 *) &ram[rob];
		if ((w0 & 3) != 3 || (w0 & 0x04000000u)) continue;
		if ((INT16) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= 0) continue;
		if (SpikeoutEnemyCloneIsBoss(*(const UINT16 *) &ram[(rob + 0x15C) ^ 2], ram[(rob + 0x73) ^ 3])) continue;
		*(UINT32 *) &ram[0x0F04 + 4 * n++] = rob;
		SpikeoutKoForAll(ram, rob);
		if (E.slotRem[r - 4] > 0) E.slotRem[r - 4] = 0;
	}
	*(UINT32 *) &ram[0x0F04 + 4 * n] = 0;
	E.give += E.pendN;   // the kills held back for the dropped copies count now
	E.pendN = 0;
	for (int i = 0; i < E.tagN; i++) if (E.tag[i].rem > 0) E.tag[i].rem = 0;
	printf("[GenStop] all generators stopped: %d enemies beaten\n", n);
}
// 12/21 (owner: "take each character's voices out of SB and use them"): the game's sound queue routine 0x5830 (r3 = the command);
// its "b 0x5910" at 0x5858 is an sc. A player's voice always comes with r14 = the player through 0x36740 (distance, one voice
// at a time by priority) -> 0x36864. For a player who is a Spikers Battle character the command is dropped and SB's own voice
// is mixed in by the sound board (SoundBoard.cpp); nothing of the game's state changes, so no effect on the link.
// partover/sbvoc_N.bin (N = body, spkrbtl_work/sbvoice.py): 'SBV1', u32 n, 48 bytes SB voice slot -> voice (FF none), 8 bytes
// damage voices light -> heavy, 8 bytes knocked out, n x (u32 rate, u32 volume 0-127, u32 samples, s16 samples).
// Which one: the voice tag of the move's record (type 9: u8 Spikeout slot, u8 0x80 | SB slot in the converted ones).
struct SBVoice { UINT32 rate, vol; std::vector<INT16> pcm; };
static struct { bool ok; UINT8 slot[48], dm[8], ov[8]; std::vector<SBVoice> v; } g_sbVoc[kSBIdx]; static bool g_sbVocAkemi = false;	// [SBSetIdx]
void SBVoicePlay(int player, const INT16 *pcm, UINT32 samples, UINT32 rate, float vol);	// SoundBoard.cpp
static UINT8 *g_sbVoiceRam = nullptr, *g_sbVoiceCrom = nullptr;
// 12/24 (owner: thanks, help and sorry spoken by each character): Assets/sbtalk.bin, made with a speech synthesizer's stock
// speakers (no game data): 'SBT1', then per character [SBSetIdx] thanks, help, sorry: u32 rate, u32 volume 0-127, u32
// samples (0 = the lines SBVoiceSend picks), s16 samples. No file = those for all
static SBVoice g_sbTalk[kSBIdx][3];	// (the file has the first 12)
static void SBTalkLoad(void)
{
	FILE *f = fopen("Assets/sbtalk.bin", "rb");
	if (!f) return;
	UINT32 h = 0, e[3];
	bool ok = fread(&h, 4, 1, f) == 1 && h == 0x31544253;
	for (int i = 0; ok && i < 36; i++)
	{
		ok = fread(e, 4, 3, f) == 3 && (!e[2] || (e[0] >= 4000 && e[0] <= 48000)) && e[2] <= 0x100000;
		if (!ok) break;
		SBVoice &x = g_sbTalk[i / 3][i % 3];
		x.rate = e[0]; x.vol = e[1]; x.pcm.resize(e[2]);
		ok = fread(x.pcm.data(), 2, e[2], f) == e[2];
	}
	if (!ok) for (auto &c : g_sbTalk) for (auto &x : c) x.pcm.clear();
	fclose(f);
	printf("sbtalk.bin %s\n", ok ? "loaded" : "is broken - off");
}
// which of the three a talk line (bank 0x15) is, by the game's own names of its lines; -1 = another
static int SBTalkKind(unsigned i)
{
	switch (i)
	{
	case 0x08: case 0x09: case 0x16: case 0x1E: case 0x23: case 0x24: case 0x32: return 0;	// STh1, STh2, WThanks, TThank, Lthanks1 / 2, kthankyou
	case 0x44: case 0x45: return 2;	// WsorryB1 / B2
	case 0x46: case 0x47: return 1;	// WheelpB1 / B2
	}
	return i >= 0x34 && i <= 0x3D ? 2 : i >= 0x3E && i <= 0x43 ? 1 : -1;	// Lsorry1 - Wsorry10, Lhelp1 - Whelp2
}
static void SBVoiceLoad(void)
{
	SBTalkLoad();
	for (int c = 0; c < kSBIdx; c++)
	{
		char nm[260]; SBSetFile(nm, sizeof(nm), c, "sbvoc");
		FILE *f = SBFile(nm);
		if (!f) continue;
		UINT32 h[2] = {}, e[3];
		bool ok = fread(h, 4, 2, f) == 2 && h[0] == 0x31564253 && h[1] <= 64 && fread(g_sbVoc[c].slot, 1, 48, f) == 48 && fread(g_sbVoc[c].dm, 1, 8, f) == 8 && fread(g_sbVoc[c].ov, 1, 8, f) == 8;
		for (UINT32 i = 0; ok && i < h[1]; i++)
		{
			ok = fread(e, 4, 3, f) == 3 && e[0] >= 4000 && e[0] <= 48000 && e[2] <= 0x100000;
			if (!ok) break;
			g_sbVoc[c].v.push_back({ e[0], e[1], std::vector<INT16>(e[2]) });
			ok = fread(g_sbVoc[c].v.back().pcm.data(), 2, e[2], f) == e[2];
		}
		g_sbVoc[c].ok = ok;
		fclose(f);
	}
	g_sbVocAkemi = g_sbVoc[15].ok;
	// 12/29: no voice of her own: Hikaru's (thanks, help and sorry too), played slower, so lower too (owner)
	if (!g_sbVocAkemi)
	{
		const auto slow = [](SBVoice &x) { x.rate = x.rate * 86 / 100; };
		g_sbVoc[15] = g_sbVoc[2]; for (SBVoice &x : g_sbVoc[15].v) slow(x);
		for (int i = 0; i < 3; i++) { g_sbTalk[15][i] = g_sbTalk[2][i]; slow(g_sbTalk[15][i]); }
	}
}
// 12/25 (owner: "SPIKE", "LINDA" ... are called out when picked, the new characters were not): the announcer's names, Spikers
// Battle's own recordings (partover/sbname.bin, SBCharMaker): 'SBN1', per character [SBSetIdx] u32 rate, u32 volume 0-127, u32
// samples, s16 samples. The select's own call is at 0x76044. true = said (no file or one of the old four: the game's own)
static bool SBNameSay(const UINT8 *ram, int idx)
{
	static SBVoice s_name[kSBIdx];	// 12/29: 12 = Junior and 15 = Akemi from files of their own, if there
	static bool s_load = false, s_ok = false;
	if (!s_load)
	{
		s_load = true;
		if (FILE *f = SBFile("partover/sbname.bin"))
		{
			UINT32 h = 0, e[3];
			s_ok = fread(&h, 4, 1, f) == 1 && h == 0x314E4253;
			for (int i = 0; s_ok && i < 12; i++)
			{
				s_ok = fread(e, 4, 3, f) == 3 && e[0] >= 4000 && e[0] <= 48000 && e[1] <= 127 && e[2] && e[2] <= 0x100000;
				if (!s_ok) break;
				s_name[i].rate = e[0]; s_name[i].vol = e[1]; s_name[i].pcm.resize(e[2]);
				s_ok = fread(s_name[i].pcm.data(), 2, e[2], f) == e[2];
			}
			fclose(f);
		}
		for (int i : { 12, 15 })
			if (FILE *f = SBFile(i == 12 ? "partover/v4/sbname_0.bin" : "partover/v4/sbname_3.bin"))
			{
				UINT32 e[3];
				if (fread(e, 4, 3, f) == 3 && e[0] >= 4000 && e[0] <= 48000 && e[1] <= 127 && e[2] <= 0x100000)
				{
					s_name[i].rate = e[0]; s_name[i].vol = e[1]; s_name[i].pcm.resize(e[2]);
					if (fread(s_name[i].pcm.data(), 2, e[2], f) != e[2]) s_name[i].pcm.clear();
				}
				fclose(f);
			}
		printf("[SBChars] announcer's names: %s\n", s_ok ? "loaded" : "not in sbchars.pak (make it again with the new SBCharMaker)");
	}
	if (idx >= 12 && idx < kSBIdx && s_name[idx].pcm.empty()) return true;	// 12/29 (owner: Akemi was called "Tenshin"): no call rather than the body's name
	if (!s_ok || idx < 0 || idx >= kSBIdx || s_name[idx].pcm.empty()) return false;
	const SBVoice &x = s_name[idx];
	SBVoicePlay(ram[0x10065B ^ 3] - 1, x.pcm.data(), (UINT32) x.pcm.size(), x.rate, x.vol / 127.0f);
	return true;
}
// true = the command is not to be queued
static bool SBVoiceSend(UINT8 *ram)
{
	const UINT32 r3 = ppc_get_gpr(3), r14 = ppc_get_gpr(14), bank = (r3 >> 8) & 0xFF;
	if (r14 < 0x1A0000 || r14 >= 0x1C0000 || (r14 & 0x3FFF) || ppc_get_lr() != 0x36864 || (r3 >> 16) != 0xA0) return false;
	extern int g_sbVoiceMark; if (bank >= 0x1F && bank <= 0x25) g_sbVoiceMark = 1;	// TEMP 12/21
	const unsigned nd = (r14 - 0x1A0000) >> 14, body = ram[(r14 + 0x3F00) ^ 3];
	const int ci = SBSetIdx(nd, body);
	if (ci < 0) return false;
	const unsigned ch = (unsigned) ci;
	static bool s_loaded = false;
	if (!s_loaded) { s_loaded = true; SBVoiceLoad(); }
	if (!g_sbVoc[ch].ok) return false;
	// the game's slot(s) with this voice (table 0x91FE8: slot -> 4 words, one per body; a voice may be in more than one)
	int gs = 0;
	for (int i = 1; i <= 0x24 && !gs; i++)
	{
		const UINT32 p = *(UINT32 *) &ram[0x91FE8 + 4 * i];
		if (p >= 0x1000 && p < 0x7FFFF0 && !(p & 3) && *(UINT32 *) &ram[p + 4 * body] == r3) gs = i;
	}
	// who asked: the first return address after 0x36740's own (0x367F8)
	UINT32 from = 0; const UINT32 r1 = ppc_get_gpr(1);
	for (int i = 0, seen = 0; i < 24 && !from; i++)
	{
		const UINT32 w = *(UINT32 *) &ram[(r1 + 0x30 + 4 * i) & 0x7FFFFC];
		if (w == 0x367F8) seen = 1; else if (seen && w >= 0x3000 && w < 0x90000 && !(w & 3)) from = w;
	}
	const UINT32 mot = *(UINT16 *) &ram[(r14 + 0x3C) ^ 2];
	// Spikeout slot -> SB slot, from the moves both games have (spkrbtl_work/motion_notes.md)
	static const UINT8 kSlot[0x25] = { 0, 1, 6, 3, 2, 0xC, 0x17, 0x18, 0x19, 6, 9, 0xC, 0x1A, 0x13, 0xA, 8, 0x1F, 0x22, 0x24, 0x23, 0x14, 0x15, 0x16, 5,
		0, 0, 0, 0, 0, 0, 0, 0x21, 0x20, 0x21, 0x2F, 0x2F, 0x14 };
	int v = 0xFF; bool drop = false;
	if (from == 0x21B28)	// the move's record
	{
		const UINT32 r28 = ppc_get_gpr(28);
		const UINT8 a = r28 >= 0xFF800000 ? g_sbVoiceCrom[((r28 + 4) & 0x7FFFFF) ^ 3] : 0, b = r28 >= 0xFF800000 ? g_sbVoiceCrom[((r28 + 5) & 0x7FFFFF) ^ 3] : 0;
		if (a >= 1 && a <= 0x24) { gs = a; const int s = (b & 0x80) ? b & 0x7F : kSlot[a]; drop = true; if ((s || (b & 0x80)) && s < 48) v = g_sbVoc[ch].slot[s]; }	// 12/24: slot 0 is a voice too (the first punch), as SB's 0xC061FA0 plays it
	}
	const bool hasDm = g_sbVoc[ch].dm[0] != 0xFF;	// 12/22: set 2 has no damage voices picked yet: the body's own stay
	if (gs >= 0x18 && gs <= 0x1B) { if (hasDm) { drop = true; v = g_sbVoc[ch].dm[gs - 0x18]; for (int k = gs - 0x18; v == 0xFF && k > 0; ) v = g_sbVoc[ch].dm[--k]; } }
	else if (gs == 0x1C || gs == 0x1D) { if (hasDm) { drop = true; v = g_sbVoc[ch].ov[0]; } }
	else if (gs == 0x1E) { if (hasDm) { drop = true; v = g_sbVoc[ch].dm[0]; } }
	else if (gs && from != 0x21B28)
	{
		drop = true;	// a hit's own shout: SB has none, its moves carry their voice themselves
		if (!(mot <= 3400 && g_sbHitPtr[SBMovIdx((int) ch)][mot]) && kSlot[gs]) v = g_sbVoc[ch].slot[kSlot[gs]];
	}
	// 12/21 (owner: "the voices too"): the talk lines (bank 0x15: thanks, yes, sorry, help ...). Spikers Battle has no such
	// lines, so they take its winning (..WIN) and appeal (..APL) voices by the line's sense, no / sorry / help the light
	// damage one (which for which = my choice)
	if (bank == 0x15 && (r3 & 0xFF) < 0x48 && ch < kSBIdx)	// 12/23 (owner): sets 2 and 3 too, not the body's own lines any more
	{
		static const UINT8 kWin[kSBIdx][3] = { { 0x1C, 0x1D, 0x1E }, { 0x21, 0x22, 0x21 }, { 0x21, 0x22, 0x21 }, { 0x25, 0x26, 0x27 },	// Gorn, Alberto, Hikaru, Fengli
			{ 0x13, 0x14, 0x13 }, { 0x14, 0x15, 0x14 }, { 0x12, 0x13, 0x12 }, { 0x17, 0x18, 0x17 },	// Rudolf, Raphael, Kitty, Shenlong
			{ 0x11, 0x12, 0x13 }, { 0x14, 0x15, 0x16 }, { 0x13, 0x14, 0x13 }, { 0x11, 0x12, 0x13 }, {}, {}, {}, { 0x1B, 0x1C, 0x1D } };	// Champ, Tsuka (White's ..PRD), Bullet, Clay
		static const UINT8 kApl[kSBIdx][3] = { { 0x1F, 0x20, 0x1F }, { 0x23, 0x24, 0x25 }, { 0x23, 0x24, 0x23 }, { 0x28, 0x29, 0x2A },
			{ 0x15, 0x16, 0x15 }, { 0x16, 0x16, 0x16 }, { 0x14, 0x14, 0x14 }, { 0x19, 0x1A, 0x19 },
			{ 0x14, 0x15, 0x14 }, { 0x17, 0x17, 0x17 }, { 0x15, 0x16, 0x18 }, { 0x14, 0x14, 0x14 }, {}, {}, {}, { 0x1E, 0x1F, 0x1E } };
		const unsigned vc = ch == 15 && !g_sbVocAkemi ? 2 : ch;
		// per line 0x00-0x47: t = thanks, a = yes / come on / a call, n = no / sorry / help
		static const char kLine[] = "aaaaannnttaaaaaaaaaaantaaaannnt" "aaantta" "aaaaaaaaa" "nna" "tannnnnnnnnnnnnnnnnnnnn";
		const unsigned i = r3 & 0xFF; const char k = i < sizeof(kLine) - 1 ? kLine[i] : 'a';
		drop = true;
		v = k == 't' ? kWin[vc][i % 3] : k == 'n' ? g_sbVoc[ch].dm[0] : kApl[vc][i % 3];
		const int tk = SBTalkKind(i);
		if (tk >= 0 && !g_sbTalk[ch][tk].pcm.empty())	// 12/24 (owner): Hikaru speaks with her own again
		{
			const SBVoice &x = g_sbTalk[ch][tk];
			SBVoicePlay(nd, x.pcm.data(), (UINT32) x.pcm.size(), x.rate, x.vol / 127.0f);
			v = 0x100 + tk;	// (for the log; past every bank)
		}
		else if (ch == 1 && (tk == 0 || tk == 2)) v = g_sbVoc[ch].slot[tk ? 0x29 : 0x27];	// 12/24 (owner): Alberto's thanks and sorry are his two appeals
		else if (tk >= 0)	// 12/24 (owner): thanks, help and sorry are White's lines (0x16, 0x47, 0x44) for the men, Linda's for Hikaru and Kitty
		{
			static const UINT8 kLines[2][3] = { { 0x16, 0x47, 0x44 }, { 0x23, 0x3E, 0x34 } };
			ppc_set_gpr(3, (r3 & ~0xFFu) | kLines[ch == 2 || ch == 6 || ch == 15][tk]);
			drop = false; v = 0xFF;
		}
	}
	if (drop && v < (int) g_sbVoc[ch].v.size())
	{
		const SBVoice &x = g_sbVoc[ch].v[v];
		SBVoicePlay(nd, x.pcm.data(), (UINT32) x.pcm.size(), x.rate, x.vol / 127.0f);
	}
	static FILE *f = DevEnv("PONMI_VOICELOG") ? fopen("voicelog.txt", "w") : nullptr;	// TEMP 12/21
	if (f) { fprintf(f, "nd %u ch %u code %06X mot %u from %05X gs %02X -> %s %d\n", nd, ch, r3, mot, from, gs, drop ? "sb" : "game", v); fflush(f); }
	return drop;
}
// 12/21 (owner: the team list showed WHITE, LINDA ... for the Spikers Battle characters): the list (0x1AA98 on) draws the
// name of player r23 (body r30) at column r25, row r24 of layer 0's copy in RAM (0x188000). Its letter tiles get numbers
// that no tile uses (0x3E00 on = the name tables themselves): 0x3E00 + body x 0x40 + row x 9 + column = the Spikers
// Battle name, 0x3F00 + n = the game's own tile 0x3500 + n (TileGen's own-HUD swap would change those too).
static volatile UINT8 g_sbNode[8] = {};
extern int SBHudNameTile(int body, int tile);
extern volatile bool g_sbListOn;
volatile int g_sbHudNameBase = 0x3500, g_sbHudFaceBase = 0x3300;	// 12/21: where the picture cache put the own name's letters and the faces (it moves with the stage)
volatile int g_sbListChr[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };	// 12/29: who player k is (set x 4 + body - 4), for TileGen
static int SBListBase(int k) { return 0x3E00 + k * 0x26; }	// 12/29: by player (12 characters were the most by character): name 0..0x11, face 0x12..0x25; 0x3FC8 on = the game's own letters (TileGen SBHudRow)
static void SBListName(UINT8 *ram)
{
	const unsigned p = ppc_get_gpr(23), body = ppc_get_gpr(30), x = ppc_get_gpr(25), y = ppc_get_gpr(24);
	if (p > 7 || body > 3 || x > 54 || y > 62) return;
	const bool sb = g_sbNode[p] != 0;	// 12/22 (owner: the link list bottom right): the third set too
	if (!sb && g_sbHudChar < 0) return;
	for (unsigned r = 0; r < 2; r++)
		for (unsigned c = 0; c < 9; c++)
		{
			UINT16 &t = *(UINT16 *) &ram[(0x188000 + (y + r) * 128 + (x + c) * 2) ^ 2];
			// 12/21 (8 linked): the name picture sits wherever the picture cache put it (0x3500, 0x2500, 0x2200 ... + letter,
			// one per name colour); only the ones at 0x3500 are what TileGen's own-HUD swap would change
			const int n = t & 0x3FFF, l = n & 0x7F;	// (the cache's places are 0x80 tiles apart)
			if (n < 0x80 || n >= 0x3E00 || l < 1 || l > 0x38) continue;
			const int k = sb ? SBHudNameTile((int) body, 0x3500 + l) : -1;
			if (k < 0 && (n & ~0x7F) != g_sbHudNameBase) continue;
			t = (UINT16) ((t & 0xC000) | (k >= 0 ? SBListBase((int) p) + k : 0x3FC8 + l - 1));
		}
}
// 12/13 (owner): Start held 5 seconds in a game puts our own player down (HP 0). Setting HP to 0 alone leaves one
// standing (the game only checks HP when a hit lands, see GenStop), so it goes as the game's own hit with no HP left
// (0x20898..0x2090C): the damage routine 0x225B8 with its whole HP, then - only if the HP did run out (the routine
// gives no damage in some scenes) - the action 0x06030196 (the fall). Done in the cave at 0x0EB0 from the hook at
// 0x5ABB4 (inside the game's frame, like EnemyClone); the Rob is put at 0x0FD8 for it.
// 12/13 later (owner: "the other cabinets never see it", then with a link-record request + 0x1000A8: "out of step"):
// every cabinet runs every player, so all must do it in the same game frame - 0x1000A8 and the records go by screen
// frames, not game frames (8 players: a game frame is longer). The game's own input sync is used instead: the cabinet
// whose Start it is sends all four lever directions at once (port 0x08 bits 0xF0 - no real lever gives that) until
// its player is down (at most 60 frames); the game carries that pad to every cabinet for the same game frame, and in
// the game frame (the hook) every cabinet puts down a player (Rob 0-7 without the enemy bit) whose pad (Rob +0x2000,
// the bits as port 0x08) has all four - the same on every cabinet.
static UINT8 *g_selfDownRam = nullptr;   // set when the cave (and the hook) is in
static unsigned g_selfDownHeld = 0;      // frames Start has been held
static bool g_selfDownDone = false;      // done for this hold (Start must be let go first)
static unsigned g_selfDownPad = 0;       // frames left to send the four directions
static const unsigned kSelfDownFrames = 288;   // 5 s at 57.5 frames / s
static bool SpikeoutSelfDownAlive(const UINT8 *ram, UINT32 rob)
{
	const UINT32 w0 = *(const UINT32 *) &ram[rob];
	return (w0 & 1) && !(w0 & 0x04000000u) && (INT16) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] > 0;
}
static void SpikeoutSelfDownTick(UINT8 *ram, bool startHeld)
{
	if (!g_selfDownRam || g_satClone.on) { g_selfDownHeld = 0; g_selfDownDone = false; g_selfDownPad = 0; return; }
	const unsigned node = ram[0x10065B ^ 3];
	const UINT32 rob = 0x1A0000 + ((node >= 1 && node <= 8 ? node : 1) - 1) * 0x4000;
	if (g_selfDownPad && (g_selfDownPad--, !SpikeoutSelfDownAlive(ram, rob))) g_selfDownPad = 0;   // down: stop sending
	if (!startHeld) { g_selfDownHeld = 0; g_selfDownDone = false; return; }
	if (node < 1 || node > 8 || ram[0x140104 ^ 3] != 4) { g_selfDownHeld = 0; return; }   // own link state 4 = in a game
	if (!SpikeoutSelfDownAlive(ram, rob)) { g_selfDownHeld = 0; return; }
	if (g_selfDownDone) return;
	if (++g_selfDownHeld >= kSelfDownFrames)
	{
		g_selfDownDone = true;
		g_selfDownPad = 60;
		printf("[SelfDown] Start held 5 s: player %u sends the down pad\n", node);
	}
}
// port 0x08: the bits to press (active-low: the caller clears them)
static inline UINT8 SpikeoutSelfDownPadBits() { return g_selfDownPad ? 0xF0 : 0x00; }
// at the hook (0x5ABB4, the queue's head in headv): true = the cave runs (it loads r3 from 0x0F78 itself)
static bool SpikeoutSelfDownGo(UINT8 *ram, UINT32 headv)
{
	UINT32 rob = 0;
	for (unsigned k = 0; k < 8 && !rob; k++)
	{
		const UINT32 r = 0x1A0000 + k * 0x4000;
		if ((*(const UINT32 *) &ram[r] & 2) || (ram[(r + 0x2000) ^ 3] & 0xF0) != 0xF0 || !SpikeoutSelfDownAlive(ram, r)) continue;
		rob = r;
		printf("[SelfDown] player %u down (frame %u)\n", k + 1, g_ppcTraceFrame);
	}
	if (!rob) return false;
	*(UINT32 *) &ram[0x0FD8] = rob;
	*(UINT32 *) &ram[0x0F78] = headv;
	ppc_jump(0x0EB0);
	return true;
}
static const Spikeout8LinkPatch s_selfDownCave[] =
{
	{ 0x00EB0, 0x00000000, 0x7C0802A6 },   // mflr r0
	{ 0x00EB4, 0x00000000, 0x9421FF80 },   // stwu r1,-0x80(r1)
	{ 0x00EB8, 0x00000000, 0x90010004 },   // stw r0,4(r1)
	{ 0x00EBC, 0x00000000, 0xBC410008 },   // stmw r2,8(r1)
	{ 0x00EC0, 0x00000000, 0x81C00FD8 },   // lwz r14,0x0FD8(0)    our Rob
	{ 0x00EC4, 0x00000000, 0xA08E3F02 },   // lhz r4,0x3F02(r14)   its HP
	{ 0x00EC8, 0x00000000, 0x480216F1 },   // bl 0x225B8           the damage routine
	{ 0x00ECC, 0x00000000, 0xA06E3F02 },   // lhz r3,0x3F02(r14)
	{ 0x00ED0, 0x00000000, 0x7C630735 },   // extsh. r3,r3
	{ 0x00ED4, 0x00000000, 0x41810010 },   // bgt 0xEE4            HP left (no damage here): no fall
	{ 0x00ED8, 0x00000000, 0x3C600603 },   // lis r3,0x603
	{ 0x00EDC, 0x00000000, 0x60630196 },   // ori r3,r3,0x196
	{ 0x00EE0, 0x00000000, 0x906E0034 },   // stw r3,0x34(r14)     action: motion 406 (the fall)
	{ 0x00EE4, 0x00000000, 0xB8410008 },   // lmw r2,8(r1)
	{ 0x00EE8, 0x00000000, 0x80010004 },   // lwz r0,4(r1)
	{ 0x00EEC, 0x00000000, 0x7C0803A6 },   // mtlr r0
	{ 0x00EF0, 0x00000000, 0x38210080 },   // addi r1,r1,0x80
	{ 0x00EF4, 0x00000000, 0x80600F78 },   // lwz r3,0x0F78(0)     the queue's head the hook left there
	{ 0x00EF8, 0x00000000, 0x48059CC0 },   // b 0x5ABB8
};
// 12/22 (owner: the name of the gauge top right): the gauge of the one we hit (0x1B2B8 on; r15 = its Rob, r28 = its slot) shows
// a player as "PLAYER:", its face (4 x 5 tiles at column 0x39, row 2 + 5 x r21 of layer 0) and the name from the game's
// table (CROM 0xFFF80A60 + Rob +0x15C x 4, printed "%+12s" - WHITE, LINDA ...). Its "lwzx r3,r3,r4" (0x1B4B0, the
// name's pointer) is the sc: for a Spikers Battle player the pointer goes to the name written at 0x0B10 + body x 16 (the
// unused vector 0xB00), and the face's tiles become 0x3E00 + body x 0x40 + 0x20 + row x 4 + column (TileGen SBHudRow).
static void SBPanelName(UINT8 *ram, const UINT8 *crom)
{
	const UINT32 a = ppc_get_gpr(3) + ppc_get_gpr(4);
	UINT32 v = a >= 0xFF800000u ? *(const UINT32 *) &crom[a & 0x7FFFFC] : *(const UINT32 *) &ram[a & 0x7FFFFC];
	const UINT32 rob = ppc_get_gpr(15);
	const unsigned slot = (rob - 0x1A0000) / 0x4000, body = ram[(rob + 0x3F00) ^ 3];
	if (rob >= 0x1A0000 && slot < 8 && (rob & 0x3FFF) == 0 && body < 4 && g_sbNode[slot] != 0)
	{
		static const char *kSB[16] = { "GORN", "ALBERTO", "HIKARU", "FENGLI", "RUDOLF", "RAPHAEL", "KITTY", "SHENLONG", "CHAMP", "TSUKA", "BULLET", "CLAY", "JUNIOR", "", "", "AKEMI" };	// 12/22: the third set too
		const int n = (int) body + (g_sbNode[slot] - 1) * 4;
		const UINT32 o = 0x0B10 + body * 16;
		const size_t len = strlen(kSB[n]);
		for (size_t i = 0; i < 16; i++) ram[(o + i) ^ 3] = (UINT8) (i < len ? kSB[n][i] : 0);
		v = o;
		const unsigned y0 = 2 + 5 * ppc_get_gpr(21);
		for (unsigned r = 0; r < 5 && y0 + r < 64; r++)
			for (unsigned c = 0; c < 4; c++)
			{
				UINT16 &t = *(UINT16 *) &ram[(0x188000 + (y0 + r) * 128 + (0x39 + c) * 2) ^ 2];
				t = (UINT16) ((t & 0xC000) | (SBListBase((int) slot) + 0x12 + r * 4 + c));
			}
	}
	ppc_set_gpr(3, v);
}
// 12/22 (owner: "the Spikers Battle characters' hits are tight, they miss - make the spheres bigger"): the hit test 0x27908
// (r14 / r15 = the two Robs; +0x19A8 = their 26 sphere radii, sphere i = mask bit 0x80000000 >> i; the victim's spheres are
// all 26) loads the radius of r14's sphere (0x27BC4 "lfsx f26,r21,r3") and of r15's (0x27C58 / 0x27CA4 "lfsx f14,r22,r3").
// Those are the sc. A Rob attacks in this test as the game decides it (0x27960): +0x1BDC has the other's bit (+0x72), or
// +0x1E04 bit 0x00800000 with its motion frame (+0x3E) in +0x1E0C - 2 .. +0x1E0E + 8; its attack spheres are the move's
// set, word 0x90878 + (+0x1E20) x 4 (r29 for r14, r30 for r15). Those spheres of a Spikers Battle player are g_sbHitScale
// times larger (ini SBHitScale, default 1.0 = as the old four); its spheres as the one hit stay. Every cabinet does the same (g_sbNode is the same).
// (The first try scaled spheres 14 - 25: those are the legs - a punch's spheres were not made bigger.)
static float g_sbHitScale = 1.0f;	// 12/22 later (owner): the same as the old four (1.0); ini SBHitScale
static bool SBAttacking(const UINT8 *ram, UINT32 rob, UINT32 other)
{
	const UINT32 hitMask = *(const UINT32 *) &ram[rob + 0x1BDC];
	if (hitMask & (0x80000000u >> (ram[(other + 0x72) ^ 3] & 31))) return true;
	if (!(*(const UINT32 *) &ram[rob + 0x1E04] & 0x00800000u)) return false;
	const int f = *(const UINT16 *) &ram[(rob + 0x3E) ^ 2], a = *(const UINT16 *) &ram[(rob + 0x1E0C) ^ 2], b = *(const UINT16 *) &ram[(rob + 0x1E0E) ^ 2];
	return f >= a - 2 && f < b + 9;
}
static inline UINT32 SBAttackSet(const UINT8 *ram, UINT32 rob) { return *(const UINT32 *) &ram[0x90878 + ram[(rob + 0x1E20) ^ 3] * 4]; }
static void SBHitRadius(UINT8 *ram, unsigned fr, unsigned robReg, unsigned otherReg, unsigned baseReg, unsigned setReg)
{
	const UINT32 idx4 = ppc_get_gpr(3), a = ppc_get_gpr(baseReg) + idx4;
	float r = *(const float *) &ram[a & 0x7FFFFC];
	const UINT32 rob = ppc_get_gpr(robReg), slot = (rob - 0x1A0000) / 0x4000, i = idx4 >> 2;
	if (rob >= 0x1A0000 && slot < 8 && i < 32 && (ppc_get_gpr(setReg) & (0x80000000u >> i)) && ram[(rob + 0x3F00) ^ 3] < 4 && g_sbNode[slot] != 0 &&
	    SBAttacking(ram, rob, ppc_get_gpr(otherReg)))
		r = r * g_sbHitScale;
	ppc_set_fpr(fr, (double) r);
}
// 12/24 (owner: "the arena without the boss, one fry that comes back"): ini ArenaTest = 2, in the arena's area only (stage 7,
// area 75). At the queue routine (0x5ABB4, inside the game's frame, the same on every cabinet) the records waiting in the
// spawn queue are dropped, but for the first plain fry (class 1, no id a script waits for) while no enemy is out. The
// area's first enemy (id 88) never comes, so its script waits for it: no further waves, no boss, the way out stays shut.
static UINT8 *g_dummyRam = nullptr;
static const UINT32 kDummyHP = 80;
static bool ArenaDummyArea(const UINT8 *ram) { return ram[0x10402C ^ 3] == 7 && ram[0x10402D ^ 3] == 75; }
// 12/24 later (owner: "not at HP 0, but as it has fallen and vanishes"): the fry is beaten as usual; in the frame its slot is
// free again a record with all its HP goes into the empty queue, at the place it lay, facing as before (entry move 0 = it just stands there).
static struct { bool dead; float x, z; UINT32 face; } g_dummyLast;
static void ArenaDummyQueue(UINT8 *ram, UINT32 scen)
{
	if (!ArenaDummyArea(ram) || scen < 0x10000 || scen > 0x7FF000) { g_dummyLast.dead = false; return; }
	auto w = [ram](UINT32 a) -> UINT32 & { return *(UINT32 *) &ram[a & 0x7FFFFC]; };
	const UINT32 ring = scen + 0x58, end = scen + 0x198, tail = w(scen + 0x198), used = w(scen + 0x44);
	UINT32 head = w(scen + 0x48);
	const bool out = used != 0;	// an enemy slot in use
	if (out)
	{
		g_dummyLast.dead = false;
		for (UINT32 s = 0; s < 16; s++)
		{
			const UINT32 rob = 0x1A0000 + (4 + s) * 0x4000;
			if (!(used >> (31 - s) & 1) || !(w(rob) & 2)) continue;
			g_dummyLast.dead = (INT16) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= 0;
			g_dummyLast.x = *(const float *) &ram[rob + 0x380]; g_dummyLast.z = *(const float *) &ram[rob + 0x388];
			g_dummyLast.face = *(const UINT16 *) &ram[(rob + 0x74) ^ 2];
			break;
		}
	}
	else if (g_dummyLast.dead)
	{
		g_dummyLast.dead = false;
		for (UINT32 o = 0; o < 0x28; o += 4) w(ring + o) = 0;
		*(float *) &ram[ring + 4] = g_dummyLast.x; *(float *) &ram[ring + 8] = g_arena.floorY; *(float *) &ram[ring + 0xC] = g_dummyLast.z;
		w(ring + 0x10) = g_dummyLast.face << 16 | kDummyHP;
		w(ring + 0x14) = 0x17010000u | 35;
		w(ring + 0x24) = 0x0F000000u;
		w(scen + 0x198) = ring + 0x28;
		w(scen + 0x48) = ring;
		return;
	}
	if (head < ring || head >= end || (head - ring) % 0x28 || tail < ring || tail >= end) return;
	for (int k = 0; k < 8 && head; k++)
	{
		const UINT32 cls = ram[(head + 0x15) ^ 3], id = *(const UINT16 *) &ram[(head + 0x16) ^ 2];
		if (!out && cls == 1 && !SpikeoutEnemyCloneIsBoss(id, cls))
		{	// 12/24 later (owner): it comes as HALL (area 86's fry: type 0x17, HP 80, id 35), where this one would
			*(UINT16 *) &ram[(head + 0x12) ^ 2] = (UINT16) kDummyHP;
			ram[(head + 0x14) ^ 3] = 0x17;
			*(UINT16 *) &ram[(head + 0x16) ^ 2] = 35;
			break;
		}
		head += 0x28;
		if (head == end) head = ring;
		if (head == tail) head = 0;
	}
	w(scen + 0x48) = head;
}
static bool SpikeoutEnemyCloneHook(UINT32 pc)
{
	if (pc == 0x5ABB4 && g_dummyRam) ArenaDummyQueue(g_dummyRam, ppc_get_gpr(12) & 0x7FFFFF);
	if (pc == 0x27BC4 && g_sbVoiceRam) { SBHitRadius(g_sbVoiceRam, 26, 14, 15, 21, 29); return true; }
	if ((pc == 0x27C58 || pc == 0x27CA4) && g_sbVoiceRam) { SBHitRadius(g_sbVoiceRam, 14, 15, 14, 22, 30); return true; }
	if (pc == 0x1B4B0 && g_sbVoiceRam) { SBPanelName(g_sbVoiceRam, g_sbVoiceCrom); return true; }
	// 12/13 SelfDown without EnemyClone (GreatTyphoon 0): the hook at 0x5ABB4 is its own - the lwz, or the cave
	if (pc == 0x5ABB4 && !g_enemyCloneRam && g_selfDownRam)
	{
		const UINT32 headv = *(const UINT32 *) &g_selfDownRam[(ppc_get_gpr(12) + 0x48) & 0x7FFFFC];
		if (!SpikeoutSelfDownGo(g_selfDownRam, headv))
		{
			// 12/29: the fry left at BREAK THE GATE, one a game frame (the self-down cave beats one)
			if (g_genStopRam && SpikeoutGateFry(g_selfDownRam, ppc_get_gpr(12) & 0x7FFFFF, 0x0FD8, 1)) { *(UINT32 *) &g_selfDownRam[0x0F78] = headv; ppc_jump(0x0EB0); }
			else ppc_set_gpr(3, headv);
		}
		return true;
	}
	// 12/25 (owner: the select's move sound was heard twice): our cursor (g_sel8Cell) leads the game's hidden 2 x 2 one, which may
	// need two taps for one move, each with its sound (0xA01833, 0x75F10). That one is left out while our cursor is there, and the
	// same sound goes out once when ours has moved (0x75F60, every frame of the select: its "bl 0x22C84" is the sc)
	if (pc == 0x75F10 && g_sbVoiceRam) { ppc_set_gpr(3, 0xA00000); if (g_sel8Cell >= 0) ppc_jump(0x75F60); return true; }
	if (pc == 0x75F60 && g_sbVoiceRam)
	{
		// 12/29: Spike Jr. on the select: Spike's figure is set up anew as character 4 (and back). The figure's record 0xCCA58 +0x14 is its character
		// (0xFF = as it is) and brings its clothes; the select changes the figure when the place shown (+0x40) is not the cursor's, 4 = place 0 again
		{
			UINT8 *r = g_sbVoiceRam; const bool jr = g_sel8Cell == 16, is = r[0x1A3F00 ^ 3] == 4;
			r[(0xCCA58 + 0x14) ^ 3] = jr ? 4 : is ? 0 : 0xFF;
			if (g_sel8Cell >= 0 && jr != is && (ppc_get_gpr(17) & 3) == 0 && (*(const UINT32 *) &r[0x1A0000] & 1)) r[((ppc_get_gpr(12) & 0x7FFFFF) + 0x40) ^ 3] = 4;
		}
		int &s_cell = s_sel8Snd;
		const int c = g_sel8Cell; const bool moved = c >= 0 && s_cell >= 0 && c != s_cell;
		s_cell = c;
		if (moved) { ppc_set_gpr(3, 0xA00000); ppc_jump(0x75F14); return true; }	// the game's own call, which comes back to 0x75F60
		ppc_set_lr(0x75F64); ppc_jump(0x22C84);
		return true;
	}
	if (pc == 0x75E18 && g_sbVoiceRam)	// 12/29: the pick is made (its "lwz r3,0(r17)", r17 = the figure): a Junior who was picked at once is still Spike
	{
		UINT8 *r = g_sbVoiceRam; const UINT32 rob = ppc_get_gpr(17) & 0x7FFFFF; const bool jr = s_sbOwn == 4 && (ppc_get_gpr(16) & 3) == 0;	// (a bot's pick has no cursor of ours)
		if (rob == 0x1A0000)
		{
			r[(0xCCA58 + 0x14) ^ 3] = jr ? 4 : 0;
			if (jr && r[0x1A3F00 ^ 3] == 0 && (*(const UINT32 *) &r[rob] & 1)) { ppc_set_gpr(3, 0); ppc_set_lr(0x75E18); ppc_jump(0x5160C); return true; }	// the game's own "take it away", then it is made anew
		}
		ppc_set_gpr(3, *(const UINT32 *) &r[rob]);
		return true;
	}
	if (pc == 0x76044 && g_sbVoiceRam)	// 12/25: the select's announcer (its "bl 0x5830", r17 = the body picked)
	{
		if (s_sbOwn >= 1 && s_sbOwn <= 4 && SBNameSay(g_sbVoiceRam, (s_sbOwn - 1) * 4 + (int) (ppc_get_gpr(17) & 3))) return true;
		ppc_set_lr(0x76048); ppc_jump(0x5830);
		return true;
	}
	if (g_sbVoiceRam && (pc == 0x1AC58 || pc == 0x1AC5C)) { SBListName(g_sbVoiceRam); ppc_jump(0x1ACE4); return true; }
	if (g_sbVoiceRam && (pc == 0x5858 || pc == 0x585C)) { ppc_jump(SBVoiceSend(g_sbVoiceRam) ? 0x5A04 : 0x5910); return true; }
	if (pc == 0x0E04 && g_genStopRam) { SpikeoutGenStopList(g_genStopRam); return true; }
	if ((pc == 0x34D0 || pc == 0x7352C) && g_colourRam) { ppc_set_gpr(4, SpikeoutColourBody(g_colourRam, ppc_get_gpr(3), ppc_get_gpr(22))); return true; }	// 12/29: their "lbz r4,0x25(r3)"
	if ((pc == 0x3530 || (pc == 0x3DD4 && !g_costumeRandRam)) && g_colourRam) { ppc_set_gpr(3, SpikeoutColourOrder(g_colourRam, ppc_get_gpr(22), ppc_get_gpr(pc == 0x3530 ? 3 : 18))); return true; }
	if (pc == 0x3DC8 && g_costumeRandRam) { ppc_set_gpr(0, 0); SpikeoutCostumeRandom(g_costumeRandRam); return true; }   // 12/06: its "li r0,0" is the sc
	// 12/06 (owner: "the HUD name colour does not match the costume"): the colour byte the game stores (r3, was "mr r3,r18")
	// = the costume's look, so the HUD name takes that colour. Looks 8-15 have no HUD colour: the nearest of the 8
	// (yellow -> orange, lime / mint / olive -> green, cyan / navy -> blue, brown -> orange, maroon -> red).
	if (pc == 0x3DD4 && g_costumeRandRam)
	{
		static const UINT8 kHud[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 3, 2, 2, 1, 1, 3, 0, 2 };
		const UINT8 lk = g_costumeRandRam[(0x0FE0 + (ppc_get_gpr(22) & 7)) ^ 3];
		ppc_set_gpr(3, (lk >= 1 && lk <= 16) ? kHud[lk - 1] : (ppc_get_gpr(18) & 7));
		return true;
	}
	// 12/06 generator copies: 02 28 00 (the area's generator list, r18 = list - its "addi r18,r18,-4" is the sc) - its length noted
	if (pc == 0x5DD04 && g_enemyCloneRam)
	{
		const UINT32 r18 = ppc_get_gpr(18);
		int n = 0;
		for (UINT32 a = r18 & 0x7FFFFC; n < 31 && a + 4 * (UINT32) n < 0x7FFFFC; n++) if (*(const UINT32 *) &g_enemyCloneRam[a + 4 * (UINT32) n] == 0xFFFFFFFFu) break;
		g_enemyClone.genN = n;
		ppc_set_gpr(18, r18 - 4);
		return true;
	}
	// the script's "generators done" check (0x5C448): its "lwz r4,0x19C(r12)" is the sc
	if (pc == 0x5C450 && g_enemyCloneRam)
	{
		ppc_set_gpr(4, SpikeoutGenCopyMaskForCheck(g_enemyCloneRam, ppc_get_gpr(12) & 0x7FFFFF));
		return true;
	}
	// 12/11 (owner: "the link goes out of step"): the game's join sync (0x5A388, called from 0x59DD0 on every cabinet at
	// once: the joiners take the host's fa_scenario - generator mask, list positions, kill count) - its "lwz r0,4(r1)"
	// before the return is the sc. Our copy bookkeeping is not in that data: a joiner had none and took every running
	// generator for one just started (4 new copies only there, 01 / 02-04 out of step 12/11 18:46). So every cabinet
	// starts it again here from the synced RAM alone: the running generators (copies too) are the area's own now, none
	// of them gets a copy, nothing owed - the same on every cabinet. New generators the script starts later get copies.
	if (pc == 0x5A810 && g_enemyCloneRam)
	{
		ppc_set_gpr(0, *(const UINT32 *) &g_enemyCloneRam[(ppc_get_gpr(1) + 4) & 0x7FFFFC]);
		UINT8 *ram = g_enemyCloneRam;
		const UINT32 scen = *(const UINT32 *) &ram[0x10413C] & 0x7FFFFF;
		SpikeoutEnemyCloneReset();
		if (scen >= 0x10000 && scen < 0x7FF000)
		{
			int n = 0;
			for (int g = 31; g >= 1; g--) if (*(const UINT32 *) &ram[scen + 0x19C + 4 * (UINT32) g] != 0) { n = g; break; }
			g_enemyClone.genN = n;
			g_enemyClone.lastMask = *(const UINT32 *) &ram[scen + 0x19C];
		}
		printf("[GenCopy] join sync: copy bookkeeping started again (generators 1..%d, mask %08X)\n", g_enemyClone.genN, g_enemyClone.lastMask);
		return true;
	}
	if (pc != 0x5ABB4 || !g_enemyCloneRam) return false;
	g_copyFreeKill = false; g_queueHold = false;
	SpikeoutEnemyCloneTick(g_enemyCloneRam);
	if (!g_copyFreeKill && g_genStopRam && SpikeoutGateFry(g_enemyCloneRam, ppc_get_gpr(12) & 0x7FFFFF, 0x0F80, 16)) g_copyFreeKill = true;   // 12/29
	// the queue's head (0 = empty: the routine returns at once) - 0 while the queue is held (12/05, TOO MANY ROB OPEN)
	const UINT32 headv = g_queueHold ? 0 : *(const UINT32 *) &g_enemyCloneRam[(ppc_get_gpr(12) + 0x48) & 0x7FFFFC];
	if (g_copyFreeKill) { g_copyFreeKill = false; *(UINT32 *) &g_enemyCloneRam[0x0F78] = headv; ppc_jump(0x0E5C); return true; }   // the cave beats them, then loads r3 from 0x0F78 and goes back
	if (g_selfDownRam && SpikeoutSelfDownGo(g_selfDownRam, headv)) return true;   // 12/13 SelfDown (a frame with copies to beat: the next one)
	ppc_set_gpr(3, headv);
	return true;
}
static const Spikeout8LinkPatch s_enemyClonePatch[] =
{
	{ 0x5ABB4, 0x806C0048, 0x44000002 },   // lwz r3,0x48(r12) -> sc
	{ 0x5DD04, 0x3A52FFFC, 0x44000002 },   // 12/06: 02 28 00 "addi r18,r18,-4" -> sc (the list's length; the hook does the addi)
	{ 0x5C450, 0x808C019C, 0x44000002 },   // 12/06: generators-done check "lwz r4,0x19C(r12)" -> sc (copies count as their original)
	{ 0x5A810, 0x80010004, 0x44000002 },   // 12/11: the join sync's "lwz r0,4(r1)" before its return -> sc (the bookkeeping starts again)
	// 12/05: the copies holding a picture place an enemy waits for are beaten here (list at 0x0F80, 0 at its end; the
	// hook jumps here instead of doing the lwz). 0x5ABB4 is a routine's entry (r12 / r13 / LR in use): r2-r31 / LR kept.
	{ 0x00E5C, 0x00000000, 0x7C0802A6 },   // mflr r0
	{ 0x00E60, 0x00000000, 0x9421FF80 },   // stwu r1,-0x80(r1)
	{ 0x00E64, 0x00000000, 0x90010004 },   // stw r0,4(r1)
	{ 0x00E68, 0x00000000, 0xBC410008 },   // stmw r2,8(r1)
	{ 0x00E6C, 0x00000000, 0x3DE00000 },   // lis r15,0
	{ 0x00E70, 0x00000000, 0x61EF0F7C },   // ori r15,r15,0xF7C
	{ 0x00E74, 0x00000000, 0x85CF0004 },   // loop: lwzu r14,4(r15)
	{ 0x00E78, 0x00000000, 0x2C0E0000 },   // cmpwi r14,0
	{ 0x00E7C, 0x00000000, 0x4182001C },   // beq 0xE98
	{ 0x00E80, 0x00000000, 0xA08E3F02 },   // lhz r4,0x3F02(r14)   its HP
	{ 0x00E84, 0x00000000, 0x48021735 },   // bl 0x225B8           the damage routine
	{ 0x00E88, 0x00000000, 0x3C600603 },   // lis r3,0x603
	{ 0x00E8C, 0x00000000, 0x60630196 },   // ori r3,r3,0x196
	{ 0x00E90, 0x00000000, 0x906E0034 },   // stw r3,0x34(r14)     action: motion 406 (the fall)
	{ 0x00E94, 0x00000000, 0x4BFFFFE0 },   // b loop
	{ 0x00E98, 0x00000000, 0xB8410008 },   // lmw r2,8(r1)
	{ 0x00E9C, 0x00000000, 0x80010004 },   // lwz r0,4(r1)
	{ 0x00EA0, 0x00000000, 0x7C0803A6 },   // mtlr r0
	{ 0x00EA4, 0x00000000, 0x38210080 },   // addi r1,r1,0x80
	{ 0x00EA8, 0x00000000, 0x80600F78 },   // lwz r3,0x0F78(0)     the queue's head the hook left there (0 = held)
	{ 0x00EAC, 0x00000000, 0x48059D0C },   // b 0x5ABB8
};
static const Spikeout8LinkPatch s_genStopPatch[] =
{
	{ 0x5DD58, 0x38600000, 0x4BFA30AC },   // 02 28 03 handler: li r3,0 -> b 0xE04
	{ 0x00E04, 0x00000000, 0x44000002 },   // sc: SpikeoutGenStopList (the enemies -> 0xF04..)
	{ 0x00E08, 0x00000000, 0x7C0802A6 },   // mflr r0
	{ 0x00E0C, 0x00000000, 0x9421FFA0 },   // stwu r1,-0x60(r1)
	{ 0x00E10, 0x00000000, 0x90010004 },   // stw r0,4(r1)
	{ 0x00E14, 0x00000000, 0xBD810008 },   // stmw r12,8(r1)
	{ 0x00E18, 0x00000000, 0x3DE00000 },   // lis r15,0
	{ 0x00E1C, 0x00000000, 0x61EF0F00 },   // ori r15,r15,0xF00
	{ 0x00E20, 0x00000000, 0x85CF0004 },   // loop: lwzu r14,4(r15)
	{ 0x00E24, 0x00000000, 0x2C0E0000 },   // cmpwi r14,0
	{ 0x00E28, 0x00000000, 0x4182001C },   // beq 0xE44
	{ 0x00E2C, 0x00000000, 0xA08E3F02 },   // lhz r4,0x3F02(r14)   its HP
	{ 0x00E30, 0x00000000, 0x48021789 },   // bl 0x225B8           the damage routine
	{ 0x00E34, 0x00000000, 0x3C600603 },   // lis r3,0x603
	{ 0x00E38, 0x00000000, 0x60630196 },   // ori r3,r3,0x196
	{ 0x00E3C, 0x00000000, 0x906E0034 },   // stw r3,0x34(r14)     action: motion 406 (the fall of one with no HP left)
	{ 0x00E40, 0x00000000, 0x4BFFFFE0 },   // b loop
	{ 0x00E44, 0x00000000, 0xB9810008 },   // lmw r12,8(r1)
	{ 0x00E48, 0x00000000, 0x80010004 },   // lwz r0,4(r1)
	{ 0x00E4C, 0x00000000, 0x7C0803A6 },   // mtlr r0
	{ 0x00E50, 0x00000000, 0x38210060 },   // addi r1,r1,0x60
	{ 0x00E54, 0x00000000, 0x38600000 },   // li r3,0              (the replaced instruction)
	{ 0x00E58, 0x00000000, 0x4805CF04 },   // b 0x5DD5C
};
extern bool g_texGhost;   // Real3D.cpp: Spikeout costumes 4-7 in ghost texture pages (New3D)
#include "Model3/SpikeoutAI.inl"	// the bot AI
static bool SpikeoutEveryoneBot(const UINT8 *ram) { return *(const UINT32 *) &ram[0x140100 + 0x2FC] == SPIKEOUT_BOT_MARK && SpikeoutAllBots(ram); }
#include "Model3/SpikeoutSolo.inl"	// SoloLink: 2-8 linked in this one program, P2-P8 are bots

// InputLog=1 (11/14, human cabinets only - AIPlayer=0): this cabinet's lever and S/B/C/J every frame, with the own
// character id and motion, to measure combo timings. Kept in memory and appended to inputlog.txt every 60 frames (the
// rest at exit). One line per emulated frame (the first read of the port in that frame).
static bool g_spikeoutInputLog = false;
static std::string g_ilBuf; static unsigned g_ilN = 0; static UINT32 g_ilLastF = ~0u;
// 11/23 AIProfile=1: is the bot weak because the AI costs too much? Per 600 frames, aiprof.txt gets the frame rate
// (wall clock), the AI calls per frame, the AI's time per call (average / max, in µs) and the path searches.
struct SpikeoutAIProf
{
	unsigned frames = 0, calls = 0, callsThisF = 0, maxCallsF = 0, multiF = 0, over1 = 0, over4 = 0;
	unsigned skipF = 0, win = 0, winLoops = 0, winMin = 999, lastSync = 0; UINT32 link0 = 0;   // 12/06: frames with no game loop, the fewest loops in 60 frames, sync counter 0x1000A8
	unsigned gameF0 = 0, enSum = 0, enMax = 0;        // 12/06: game loops (EnemyClone sync at 0x5ABB4) at the start, live enemies per frame
	unsigned kills = 0, dmgTaken = 0, specials = 0;   // strength: enemies gone, own HP lost, own SP spent (this period)
	double sumUs = 0, maxUs = 0, maxFrameMs = 0;
	bool started = false;
	std::chrono::steady_clock::time_point t0, lastF;
};
static SpikeoutAIProf g_aip;
static void SpikeoutAIProfCall(double us)
{
	g_aip.calls++; g_aip.callsThisF++; g_aip.sumUs += us;
	if (us > g_aip.maxUs) g_aip.maxUs = us;
	if (us > 1000.0) g_aip.over1++;
	if (us > 4000.0) g_aip.over4++;
}
static void SpikeoutAIProfFrame(const UINT8 *ram)   // once per emulated frame
{
	auto now = std::chrono::steady_clock::now();
	if (!g_aip.started) { g_aip = SpikeoutAIProf(); g_aip.started = true; g_aip.t0 = g_aip.lastF = now; g_aip.gameF0 = g_aip.lastSync = g_enemyClone.sync; g_aip.link0 = *(const UINT32 *) &ram[0x1000A8]; g_aipFnSearch = g_aipWnSearch = g_aipFnPops = 0; return; }
	double fms = std::chrono::duration<double, std::milli>(now - g_aip.lastF).count();
	g_aip.lastF = now;
	if (fms > g_aip.maxFrameMs) g_aip.maxFrameMs = fms;
	if (g_aip.callsThisF > g_aip.maxCallsF) g_aip.maxCallsF = g_aip.callsThisF;
	if (g_aip.callsThisF > 1) g_aip.multiF++;
	g_aip.callsThisF = 0;
	{   // strength counters (own slot = node - 1; enemies = slots from the player count on)
		static UINT32 prevAlive = 0; static int prevHp = -1, prevSp = -1;
		unsigned node = ram[0x10065B ^ 3], pc = ram[0x10065A ^ 3]; if (pc < 1 || pc > 8) pc = 4;
		UINT32 alive = 0;
		for (unsigned e = pc; e < 20; e++) if (*(const UINT32 *) &ram[0x1A0000 + e * 0x4000] & 1u) alive |= 1u << e;
		g_aip.kills += (unsigned) __builtin_popcount(prevAlive & ~alive);
		{ const unsigned en = (unsigned) __builtin_popcount(alive); g_aip.enSum += en; if (en > g_aip.enMax) g_aip.enMax = en; }
		{ const unsigned sy = g_enemyClone.sync; const unsigned d = sy - g_aip.lastSync; g_aip.lastSync = sy; if (d == 0) g_aip.skipF++;
		  g_aip.winLoops += d; if (++g_aip.win == 60) { if (g_aip.winLoops < g_aip.winMin) g_aip.winMin = g_aip.winLoops; g_aip.win = 0; g_aip.winLoops = 0; } }
		prevAlive = alive;
		if (node >= 1 && node <= 8 && ram[0x10402D ^ 3])
		{
			UINT32 rob = 0x1A0000 + (node - 1) * 0x4000;
			int hp = (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2], sp = ram[(rob + 0x3F25) ^ 3];
			if (prevHp >= 0 && hp < prevHp) g_aip.dmgTaken += (unsigned) (prevHp - hp);
			if (prevSp >= 0 && sp < prevSp) g_aip.specials++;
			prevHp = hp; prevSp = sp;
		}
		else prevHp = prevSp = -1;
	}
	if (++g_aip.frames < 600) return;
	double sec = std::chrono::duration<double>(now - g_aip.t0).count();
	if (FILE *f = fopen("aiprof.txt", "a"))
	{
		fprintf(f, "f=%u node=%u area=%u fps=%.1f frameMax=%.1fms calls=%u callsPerF(max)=%u multiF=%u ai_avg=%.1fus ai_max=%.1fus >1ms=%u >4ms=%u fnSearch=%u fnPops=%u wnSearch=%u kills=%u dmg=%u sp=%u gameF=%u en_avg=%.1f en_max=%u skipF=%u loops60min=%u link=%u\n",
			g_ppcTraceFrame, ram[0x10065B ^ 3], ram[0x10402D ^ 3], sec > 0 ? g_aip.frames / sec : 0.0, g_aip.maxFrameMs,
			g_aip.calls, g_aip.maxCallsF, g_aip.multiF, g_aip.calls ? g_aip.sumUs / g_aip.calls : 0.0, g_aip.maxUs,
			g_aip.over1, g_aip.over4, g_aipFnSearch, g_aipFnPops, g_aipWnSearch, g_aip.kills, g_aip.dmgTaken, g_aip.specials,
			g_enemyClone.sync - g_aip.gameF0, g_aip.enSum / 600.0, g_aip.enMax, g_aip.skipF, g_aip.winMin, *(const UINT32 *) &ram[0x1000A8] - g_aip.link0);
		fclose(f);
	}
	g_aip = SpikeoutAIProf(); g_aip.started = true; g_aip.t0 = g_aip.lastF = now; g_aip.gameF0 = g_aip.lastSync = g_enemyClone.sync; g_aip.link0 = *(const UINT32 *) &ram[0x1000A8];
	g_aipFnSearch = g_aipWnSearch = g_aipFnPops = 0;
}

static void SpikeoutInputLogFlush()
{
	if (g_ilBuf.empty()) return;
	if (FILE *f = fopen("inputlog.txt", "a")) { fwrite(g_ilBuf.data(), 1, g_ilBuf.size(), f); fclose(f); }
	g_ilBuf.clear(); g_ilN = 0;
}
static void SpikeoutInputLogFrame(const UINT8 *ram, UINT8 pressed)   // pressed: active-high (UP 0x20 DOWN 0x10 LEFT 0x80 RIGHT 0x40 B 1 C 2 S 4 J 8)
{
	if (g_ppcTraceFrame == g_ilLastF) return;
	g_ilLastF = g_ppcTraceFrame;
	unsigned node = ram[0x10065B ^ 3]; if (node < 1 || node > 8) node = 1;
	UINT32 rob = 0x1A0000 + (node - 1) * 0x4000;
	// character id: Rob +0x3F00 (byte; = the node packet's chr_id +0x25 on all 8 in a linked dump, 11/14). The packet
	// table *(0x150060 + 4 x node) is empty when playing alone.
	int chr = (int) ram[(rob + 0x3F00) ^ 3];
	char lv[5]; int k = 0;
	if (pressed & 0x20) lv[k++] = 'U';
	if (pressed & 0x10) lv[k++] = 'D';
	if (pressed & 0x80) lv[k++] = 'L';
	if (pressed & 0x40) lv[k++] = 'R';
	if (!k) lv[k++] = '-';
	lv[k] = 0;
	char line[200];
	snprintf(line, sizeof(line), "f=%u lv=%-2s S=%d B=%d C=%d J=%d chr=%d mot=%d kind=%08X area=%u\n", g_ppcTraceFrame, lv,
	         (pressed >> 2) & 1, pressed & 1, (pressed >> 1) & 1, (pressed >> 3) & 1, chr,
	         (int) (short) *(const UINT16 *) &ram[(rob + 0x3C) ^ 2], *(const UINT32 *) &ram[rob + 0x44], (unsigned) ram[0x10402D ^ 3]);
	g_ilBuf += line;
	if (++g_ilN >= 60) SpikeoutInputLogFlush();
}
static unsigned char g_taskShadow[0x40];     // 4 arrays x 4 overflow entries (idx 4-7) x 4 bytes
// 11/14: every patch applied at boot (all tables, in order). The patches go into the CROM image, which the game copies
// to RAM at the same address; loading a save state puts back the RAM of whatever exe saved it, so after a load they are
// put into RAM again (only where RAM still holds the original word: a patch missing from an older exe's state).
static std::vector<Spikeout8LinkPatch> g_spk8Applied;
static unsigned char g_taskPcBase[0x20000];  // PC>>2 -> array base (0x10/0x20/0x30/0x40), 0 = not a task accessor
static const struct { UINT32 pc; UINT8 base; } s_spikeofeTaskPc[] = {
  {0x1E29C,0x40},{0x22C90,0x30},{0x22CB0,0x30},{0x27278,0x10},{0x272AC,0x10},{0x28A9C,0x10},{0x28AC4,0x10},
  {0x28B54,0x10},{0x3EF30,0x10},{0x4A844,0x40},{0x4A888,0x40},{0x4A9AC,0x40},{0x4A9B0,0x40},{0x4A9B4,0x30},
  {0x4AB10,0x10},{0x4AB40,0x10},{0x513A8,0x10},{0x513AC,0x30},{0x513B0,0x40},{0x51424,0x20},{0x51428,0x30},
  {0x51430,0x40},{0x51454,0x40},{0x5145C,0x10},{0x51468,0x20},{0x5146C,0x30},{0x51478,0x10},{0x51494,0x10},
  {0x514FC,0x30},{0x5150C,0x20},{0x515EC,0x30},{0x51628,0x10},{0x516C8,0x10},{0x516D8,0x10},{0x51794,0x10},
  {0x517A4,0x10},{0x517F4,0x10},{0x517FC,0x40},{0x51878,0x10},{0x51910,0x10},{0x53CA0,0x40},{0x53F3C,0x10},
  {0x540F4,0x10},{0x56B50,0x10},{0x5ADE4,0x10},{0x5ADE8,0x10},{0x5ADEC,0x10},{0x5ADF0,0x10},{0x5B5E8,0x10},{0x5BA20,0x10},
  {0x5BB24,0x10},{0x5BBA8,0x10},{0x5BC20,0x10},{0x5BD08,0x10},{0x5BD74,0x10},{0x5D5FC,0x30},{0x68194,0x30},
  {0x6946C,0x40},{0x6A2AC,0x40},{0x72BA8,0x30},{0x72C30,0x30},
};
// If the current access (RAM addr) is an index-4..7 task-array slot for this PC, return its shadow
// byte offset (0..0x3F); otherwise return -1. ram[] is the main RAM array (member of CModel3).
#define TASK_SHADOW_OFF(A) ({ int _r = -1; if (g_spikeofe8task && (A) < 0x00800000) { \
    unsigned _b = g_taskPcBase[(ppc_get_pc()>>2) & 0x1FFFF]; \
    if (_b) { UINT32 _fp = (*(UINT32 *) &ram[0x104114]) & 0x7FFFFF; int _so = (int)(A) - (int)_fp - (int)_b; \
      if (_so >= 0x10 && _so < 0x20) _r = (((int)_b - 0x10) & 0x30) + (_so - 0x10); } } _r; })

/******************************************************************************
 Model 3 Inputs

 Game controls. The EEPROM is mapped here as well.
******************************************************************************/

/*
 * Test input script (config option TestInputScript). Each line is
 *   <start frame> <end frame> <input>
 * and holds that input down from start to end (inclusive). Inputs: coin1,
 * start1, service, test, up, down, left, right, beat, charge, jump, shift.
 * Lines starting with '#' are ignored. Used for automated link tests.
 * "<start> <end> poke <hex address> <hex byte>" writes a RAM byte every frame
 * in the range instead.
 */
void CModel3::LoadTestInputScript(const std::string &path)
{
  static const struct { const char *name; unsigned reg; UINT8 mask; } names[] =
  {
    { "coin1", 0x04, 0x01 }, { "test", 0x04, 0x04 }, { "service", 0x04, 0x08 }, { "start1", 0x04, 0x10 },
    { "up", 0x08, 0x20 }, { "down", 0x08, 0x10 }, { "left", 0x08, 0x80 }, { "right", 0x08, 0x40 },
    { "beat", 0x08, 0x01 }, { "charge", 0x08, 0x02 }, { "shift", 0x08, 0x04 }, { "jump", 0x08, 0x08 },
  };

  m_testInputs.clear();
  m_testPokes.clear();
  FILE *fp = fopen(path.c_str(), "r");
  if (fp == NULL)
  {
    ErrorLog("TestInputScript: unable to open '%s'.", path.c_str());
    return;
  }
  char line[256];
  while (fgets(line, sizeof(line), fp))
  {
    unsigned start, end;
    char input[64];
    if (line[0] == '#' || sscanf(line, "%u %u %63s", &start, &end, input) != 3)
      continue;
    unsigned pokeAddr, pokeData;
    if (strcmp(input, "poke") == 0 && sscanf(line, "%*u %*u %*s %x %x", &pokeAddr, &pokeData) == 2)
      m_testPokes.push_back({ start, end, pokeAddr & 0x7FFFFF, (UINT8) pokeData });
    for (const auto &n : names)
    {
      if (strcmp(n.name, input) == 0)
        m_testInputs.push_back({ start, end, n.reg, n.mask });
    }
  }
  fclose(fp);
  InfoLog("TestInputScript: loaded %zu events from '%s'.", m_testInputs.size(), path.c_str());
}

UINT8 CModel3::ApplyTestInputs(unsigned reg, UINT8 data) const
{
  for (const auto &e : m_testInputs)
  {
    if (e.reg == reg && m_testFrame >= e.startFrame && m_testFrame <= e.endFrame)
      data &= ~e.mask;
  }
  return data;
}

UINT8 CModel3::ReadInputs(unsigned reg)
{
  UINT8 adc[8];
  UINT8 data;

  // 11/20 satellite clone (Stream/Satellite.h): every linked cabinet records what the game read from port
  // 0x04 (bank 0), 0x08 and 0x0C this frame; the clone replays the followed cabinet's record instead.
  static bool s_satInner = false;
  if (g_spikeofe8task && !s_satInner)
  {
    int p = SatInputPort(reg & 0x3F);
    if (p == 0 && (inputBank & 1))
      p = -1;
    if (p >= 0)
    {
      if (g_satClone.on)
      {
        SatCloneState &c = g_satClone;
        if (!c.haveInputs || !c.inpCnt[p])
          return c.inpLast[p];
        unsigned i = c.inpIdx[p] < c.inpCnt[p] ? c.inpIdx[p] : c.inpCnt[p] - 1u;
        c.inpIdx[p]++;
        return c.inp[p][i];
      }
      s_satInner = true;
      UINT8 d = ReadInputs(reg);
      s_satInner = false;
      SatInputRecord &r = g_satInRec;
      if (r.cnt[p] < 4)
        r.val[p][r.cnt[p]++] = d;
      else
        r.val[p][3] = d;
      return d;
    }
  }
  reg &= 0x3F;
  switch (reg)
  {
  case 0x00:  // input bank
    return inputBank;

  case 0x04:  // current input bank

    data = 0xFF;

    if ((inputBank&1) == 0)
    {
      data &= ~(Inputs->coin[0]->value);        // Coin 1
      data &= ~(Inputs->coin[1]->value<<1);     // Coin 2
      data &= ~(Inputs->test[0]->value<<2);     // Test A
      data &= ~(Inputs->service[0]->value<<3);  // Service A
      data &= ~(Inputs->start[0]->value<<4);    // Start 1
      data &= ~(Inputs->start[1]->value<<5);    // Start 2
      // 11/16 (owner): Shift + Beat + Charge + Jump held with Start opens the 3-minute mode (outside the link session).
      // While all four are held, Start does not reach the game. Fixed rule, no ini switch. Shift + Start (ally stats)
      // and every other use of Start are untouched.
      // 11/27 (owner): not on a single cabinet (Network = 0, LINKS 1 - no net board running): there the 3-minute mode is
      // allowed again.
      if ((m_game.inputs & Game::INPUT_SPIKEOUT) && m_runNetBoard && Inputs->shift->value && Inputs->beat->value &&
          Inputs->charge->value && Inputs->jump->value)
        data |= 0x10;
      data = ApplyTestInputs(0x04, data);
      if (g_floorDump)   // 11/13 FloorDump: coin on this cabinet -> ask all cabinets to dump (see SpikeoutFloorDumpTick)
      {
        static bool prevCoinD = false;
        bool coin = Inputs->coin[0]->value != 0;
        if (coin && !prevCoinD) SpikeoutFloorDumpRequest(ram);
        prevCoinD = coin;
      }
      if (g_spikeoutWaypointRecord)
      {
        static bool prevCoin = false;
        bool coin = Inputs->coin[0]->value != 0;
        // 11/15 (user): not while an AI cabinet is starting / continuing (01 as a bot logged a waypoint on every continue)
        if (coin && !prevCoin && !(g_spikeoutAI && SpikeoutAIWantsStart(ram))) SpikeoutRecordWaypoint(ram);
        prevCoin = coin;
      }
      // 11/15 (user: on a continue the character was fixed at once, the lever taps never counted): Start confirms the
      // character on the select screen - no coin / Start there (own link state 0x140104 = 2); Beat after the taps does it.
      static const unsigned s_late = DevEnv("PONMI_LATE") ? atoi(DevEnv("PONMI_LATE")) : 0;	// TEMP test: join late
      if (g_ppcTraceFrame >= s_late && g_spikeoutAI && !SpkHumanHere() && SpikeoutAIWantsStart(ram) && ram[0x140104 ^ 3] != 2)   // AI player: one coin, then start, once a second (P4: not once a streaming client took the slot)
      {
        unsigned t = g_aiContT0 ? (g_ppcTraceFrame - g_aiContT0) : g_ppcTraceFrame % 60;   // 11/15: a continue: once per attempt
        // 11/15 (user): no coin any more - the cabinets are on free play; Start only.
        if (t >= 20 && t < 24) data &= ~0x10;
      }
    }
    else
    {
      data &= ~(Inputs->service[1]->value<<6);  // Service B
      data &= ~(Inputs->test[1]->value<<7);     // Test B
      data = (data&0xDF)|(EEPROM.Read()<<5);    // bank 1 contains EEPROM data bit
    }

    if ((m_game.inputs & Game::INPUT_SKI))
    {
      if ((inputBank&1) == 0)
      {
        data &= ~(Inputs->skiPollLeft->value<<5);
        data &= ~(Inputs->skiSelect1->value<<6);
        data &= ~(Inputs->skiSelect2->value<<7);
        data &= ~(Inputs->skiSelect3->value<<4);
      }
    }

    return data;

  case 0x08:  // game-specific inputs

    data = 0xFF;

    if ((m_game.inputs & Game::INPUT_SKI))
    {
      data &= ~(Inputs->skiPollRight->value<<0);
    }

    if ((m_game.inputs & Game::INPUT_JOYSTICK1))
    {
      data &= ~(Inputs->up[0]->value<<5);     // P1 Up
      data &= ~(Inputs->down[0]->value<<4);   // P1 Down
      data &= ~(Inputs->left[0]->value<<7);   // P1 Left
      data &= ~(Inputs->right[0]->value<<6);  // P1 Right
    }

    if ((m_game.inputs & Game::INPUT_FIGHTING))
    {
      data &= ~(Inputs->escape[0]->value<<3); // P1 Escape
      data &= ~(Inputs->guard[0]->value<<2);  // P1 Guard
      data &= ~(Inputs->kick[0]->value<<1);   // P1 Kick
      data &= ~(Inputs->punch[0]->value<<0);  // P1 Punch
    }

    if ((m_game.inputs & Game::INPUT_SPIKEOUT))
    {
      data &= ~(Inputs->shift->value<<2);     // Shift
      data &= ~(Inputs->beat->value<<0);      // Beat
      data &= ~(Inputs->charge->value<<1);    // Charge
      data &= ~(Inputs->jump->value<<3);      // Jump

      data &= ~SpikeoutSelfDownPadBits();   // 12/13 (owner): Start held 5 s - the four lever directions (every cabinet puts us down)
      SpikeoutSBInput(ram, data);   // 12/20 SBChars: Shift on the select screen
      if (g_spikeoutInputLog && !g_spikeoutAI) SpikeoutInputLogFrame(ram, (UINT8) ~data);   // 11/14 InputLog

      if (g_spikeoutAI && !SpkHumanHere() && !(Sel8Test() && (ram[0x140104 ^ 3] == 2 || g_cont8Row >= 0)))   // AI player: override stick/beat for this cabinet (P4: stops for good once a streaming client took the slot)
      {
        g_spikeoutCrom = crom; g_spikeoutCromBank = cromBank; g_spikeoutRam = ram;
        if (g_spikeoutAIProfile)   // 11/23 AIProfile
        {
          auto t0 = std::chrono::steady_clock::now();
          data &= ~SpkBcjGuard(SpikeoutAIOnce(ram));
          SpikeoutAIProfCall(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count());
        }
        else
        data &= ~SpkBcjGuard(SpikeoutAIOnce(ram));     // (active-low: clearing a bit = pressed)
      }
    }

    if ((m_game.inputs & Game::INPUT_SOCCER))
    {
      data &= ~(Inputs->shortPass[0]->value<<2);  // P1 Short Pass
      data &= ~(Inputs->longPass[0]->value<<0);   // P1 Long Pass
      data &= ~(Inputs->shoot[0]->value<<1);      // P1 Shoot
    }

    if ((m_game.inputs & Game::INPUT_VR4))
    {
      data &= ~(Inputs->vr[0]->value<<0); // VR1 Red
      data &= ~(Inputs->vr[1]->value<<1); // VR2 Blue
      data &= ~(Inputs->vr[2]->value<<2); // VR3 Yellow
      data &= ~(Inputs->vr[3]->value<<3); // VR4 Green
    }

    if ((m_game.inputs & Game::INPUT_VIEWCHANGE))
    {
      // Harley is wired slightly differently
      if ((m_game.inputs & Game::INPUT_HARLEY))
        data &= ~(Inputs->viewChange->value<<1);  // View change
      else
        data &= ~(Inputs->viewChange->value<<0);  // View change
    }

    if ((m_game.inputs & Game::INPUT_SHIFT4))
    {
      if (Inputs->gearShift4->value == 2)       // Shift 2
        data &= ~0x60;
      else if (Inputs->gearShift4->value == 4)  // Shift 4
        data &= ~0x20;
      if (Inputs->gearShift4->value == 1)       // Shift 1
        data &= ~0x50;
      else if (Inputs->gearShift4->value == 3)  // Shift 3
        data &= ~0x10;
    }

    if ((m_game.inputs & Game::INPUT_SHIFTUPDOWN))
    {
      // Harley is wired slightly differently
      if ((m_game.inputs & Game::INPUT_HARLEY))
      {
        if (Inputs->gearShiftUp->value)         // Shift up
          data &= ~0x20;
        else if (Inputs->gearShiftDown->value)  // Shift down
          data &= ~0x10;
      }
      else
      {
        if (Inputs->gearShiftUp->value)         // Shift up
          data &= ~0x50;
        else if (Inputs->gearShiftDown->value)  // Shift down
          data &= ~0x60;
      }
    }

    if ((m_game.inputs & Game::INPUT_HANDBRAKE))
      data &= ~(Inputs->handBrake->value<<1);   // Hand brake

    if ((m_game.inputs & Game::INPUT_HARLEY))
      data &= ~(Inputs->musicSelect->value<<0); // Music select

    if ((m_game.inputs & Game::INPUT_GUN1))
      data &= ~(Inputs->trigger[0]->value<<0);  // P1 Trigger

    if ((m_game.inputs & Game::INPUT_ANALOG_JOYSTICK))
    {
      data &= ~(Inputs->analogJoyTrigger1->value<<5); // Trigger 1
      data &= ~(Inputs->analogJoyTrigger2->value<<4); // Trigger 2
      data &= ~(Inputs->analogJoyEvent1->value<<0);   // Event Button 1
      data &= ~(Inputs->analogJoyEvent2->value<<1);   // Event Button 2
    }

    if ((m_game.inputs & Game::INPUT_TWIN_JOYSTICKS)) // First twin joystick
    {
      /*
       * Process left joystick inputs first
       */

      // Shot trigger and Turbo
      data &= ~(Inputs->twinJoyShot1->value<<0);
      data &= ~(Inputs->twinJoyTurbo1->value<<1);

      // Stick
      data &= ~(Inputs->twinJoyLeft1->value<<7);
      data &= ~(Inputs->twinJoyRight1->value<<6);
      data &= ~(Inputs->twinJoyUp1->value<<5);
      data &= ~(Inputs->twinJoyDown1->value<<4);

      /*
       * Next, process twin joystick macro inputs (higher level inputs
       * that map to actions on both joysticks simultaneously).
       */

      /*
       * Forward/reverse/turn are mutually exclusive.
       *
       * Turn Left:   1D 2U
       * Turn Right:  1U 2D
       * Forward:     1U 2U
       * Reverse:     1D 2D
       */
      if (Inputs->twinJoyTurnLeft->value)
        data &= ~0x10;
      else if (Inputs->twinJoyTurnRight->value)
        data &= ~0x20;
      else if (Inputs->twinJoyForward->value)
        data &= ~0x20;
      else if (Inputs->twinJoyReverse->value)
        data &= ~0x10;

      /*
       * Strafe/crouch/jump are mutually exclusive.
       *
       * Strafe Left:   1L 2L
       * Strafe Right:  1R 2R
       * Jump:          1L 2R
       * Crouch:        1R 2L
       */
      if (Inputs->twinJoyStrafeLeft->value)
        data &= ~0x80;
      else if (Inputs->twinJoyStrafeRight->value)
        data &= ~0x40;
      else if (Inputs->twinJoyJump->value)
        data &= ~0x80;
      else if (Inputs->twinJoyCrouch->value)
        data &= ~0x40;
    }

    if ((m_game.inputs & Game::INPUT_ANALOG_GUN1))
    {
      data &= ~(Inputs->analogTriggerLeft[0]->value<<0);
      data &= ~(Inputs->analogTriggerRight[0]->value<<1);
      if (m_game.name == "lostwsga" || m_game.name == "lostwsgp")
      {
        const int border = 255 / 100;
        const bool nearEdge = Inputs->analogGunX[0]->value <= border || Inputs->analogGunX[0]->value >= 255 - border ||
          Inputs->analogGunY[0]->value <= border || Inputs->analogGunY[0]->value >= 255 - border;
        if (nearEdge && !m_lostWorldReloaded[0])
          data &= ~2;
        m_lostWorldReloaded[0] = nearEdge;
      }
    }

    if ((m_game.inputs & Game::INPUT_MAGTRUCK))
      data &= ~(Inputs->magicalPedal1->value << 0);

    if ((m_game.inputs & Game::INPUT_FISHING))
    {
      if (m_game.name == "getbassur")
      {
        // bass fishing
        data &= ~(Inputs->fishingCast->value << 0);
        data &= ~(Inputs->fishingSelect->value << 1);
      }
      else
      {
        // get bass fishing
        data &= ~(!Inputs->fishingCast->value << 4);
        data &= ~(!Inputs->fishingSelect->value << 5);
      }
    }
    return ApplyTestInputs(0x08, data);

  case 0x10: // Drive board
      return OutputRegister[0];
  case 0x14: // Lamps
      return OutputRegister[1];

  case 0x0C:  // game-specific inputs

    data = 0xFF;

    if (DriveBoard->IsAttached())
      data = DriveBoard->Read();

    if ((m_game.inputs & Game::INPUT_JOYSTICK2))
    {
      data &= ~(Inputs->up[1]->value<<5);     // P2 Up
      data &= ~(Inputs->down[1]->value<<4);   // P2 Down
      data &= ~(Inputs->left[1]->value<<7);   // P2 Left
      data &= ~(Inputs->right[1]->value<<6);  // P2 Right
    }

    if ((m_game.inputs & Game::INPUT_FIGHTING))
    {
      data &= ~(Inputs->escape[1]->value<<3); // P2 Escape
      data &= ~(Inputs->guard[1]->value<<2);  // P2 Guard
      data &= ~(Inputs->kick[1]->value<<1);   // P2 Kick
      data &= ~(Inputs->punch[1]->value<<0);  // P2 Punch
    }

    if ((m_game.inputs & Game::INPUT_SOCCER))
    {
      data &= ~(Inputs->shortPass[1]->value<<2);  // P2 Short Pass
      data &= ~(Inputs->longPass[1]->value<<0);   // P2 Long Pass
      data &= ~(Inputs->shoot[1]->value<<1);      // P2 Shoot
    }

    if ((m_game.inputs & Game::INPUT_TWIN_JOYSTICKS)) // Second twin joystick (see register 0x08 for comments)
    {

      data &= ~(Inputs->twinJoyShot2->value<<0);
      data &= ~(Inputs->twinJoyTurbo2->value<<1);

      data &= ~(Inputs->twinJoyLeft2->value<<7);
      data &= ~(Inputs->twinJoyRight2->value<<6);
      data &= ~(Inputs->twinJoyUp2->value<<5);
      data &= ~(Inputs->twinJoyDown2->value<<4);

      if (Inputs->twinJoyTurnLeft->value)
        data &= ~0x20;
      else if (Inputs->twinJoyTurnRight->value)
        data &= ~0x10;
      else if (Inputs->twinJoyForward->value)
        data &= ~0x20;
      else if (Inputs->twinJoyReverse->value)
        data &= ~0x10;

      if (Inputs->twinJoyStrafeLeft->value)
        data &= ~0x80;
      else if (Inputs->twinJoyStrafeRight->value)
        data &= ~0x40;
      else if (Inputs->twinJoyJump->value)
        data &= ~0x40;
      else if (Inputs->twinJoyCrouch->value)
        data &= ~0x80;
    }

    if ((m_game.inputs & Game::INPUT_GUN2))
      data &= ~(Inputs->trigger[1]->value<<0);  // P2 Trigger

    if ((m_game.inputs & Game::INPUT_ANALOG_GUN2))
    {
      data &= ~(Inputs->analogTriggerLeft[1]->value<<0);
      data &= ~(Inputs->analogTriggerRight[1]->value<<1);
      if (m_game.name == "lostwsga" || m_game.name == "lostwsgp")
      {
        const int border = 255 / 100;
        const bool nearEdge = Inputs->analogGunX[1]->value <= border || Inputs->analogGunX[1]->value >= 255 - border ||
          Inputs->analogGunY[1]->value <= border || Inputs->analogGunY[1]->value >= 255 - border;
        if (nearEdge && !m_lostWorldReloaded[1])
          data &= ~2;
        m_lostWorldReloaded[1] = nearEdge;
      }
    }

    if ((m_game.inputs & Game::INPUT_MAGTRUCK))
      data &= ~(Inputs->magicalPedal2->value << 0);

    return data;

  case 0x18:         // swtrilgy and getbass. Remove IO board error on getbass. Not sure, but may be related to device feedback ?
      data = 0x7f;   // Note : when this returned value is wrong, there is a side effect on Ocean Hunter game, a sort of 3d interlaced effect
      if (m_game.name == "bassdx" || m_game.name == "getbassdx" || m_game.name == "getbass")  // Prevent I/O erreur after a while (related to tension)
      {
          data = 0x01;
      }
      return data;

  case 0x2C:  // Serial FIFO 1
    return serialFIFO1;

  case 0x30:  // Serial FIFO 2
    return serialFIFO2;

  case 0x34:  // Serial FIFO full/empty flags
    if (m_game.inputs & (Game::INPUT_GUN1 | Game::INPUT_GUN2)) {
      return 0x0C;
    }
    else {
      return 0;
    }

  case 0x3C:  // ADC

    // Load ADC channels with input data
    memset(adc, 0, sizeof(adc));
    if ((m_game.inputs & Game::INPUT_VEHICLE))
    {
      adc[0] = (UINT8)Inputs->steering->value;
      adc[1] = (UINT8)Inputs->accelerator->value;
      adc[2] = (UINT8)Inputs->brake->value;
      if ((m_game.inputs & Game::INPUT_HARLEY))
        adc[3] = (UINT8)Inputs->rearBrake->value;
    }

    if ((m_game.inputs & Game::INPUT_ANALOG_JOYSTICK))
    {
      adc[0] = (UINT8)Inputs->analogJoyY->value;
      adc[1] = (UINT8)Inputs->analogJoyX->value;
    }

    if (m_game.inputs & (Game::INPUT_ANALOG_GUN1 | Game::INPUT_ANALOG_GUN2))
    {
      adc[0] = (UINT8)Inputs->analogGunX[0]->value;
      adc[2] = (UINT8)Inputs->analogGunY[0]->value;
      adc[1] = (UINT8)Inputs->analogGunX[1]->value;
      adc[3] = (UINT8)Inputs->analogGunY[1]->value;

  	  // Unclear why this is necessary or how to cleanly fix it, so I'm
  	  // disabling it but leaving it here for future reference. The proper fix is
  	  // probably to allow users to define inverted controls for this game only,
  	  // which means the input system must support loading per-game config (not
  	  // all analog_gun games require axis inversion to be playable).
      if (m_game.name == "lostwsga" || m_game.name == "lostwsgp")
	  { // to do, not a string compare
        adc[0] =       (UINT8)Inputs->analogGunX[0]->value; // order is different for some reason in lost world
        adc[1] = 255 - (UINT8)Inputs->analogGunY[0]->value; // why are values inverted? is this the wrong place to fix this
        adc[2] =       (UINT8)Inputs->analogGunX[1]->value;
        adc[3] = 255 - (UINT8)Inputs->analogGunY[1]->value;
      }
    }

    if ((m_game.inputs & Game::INPUT_SKI))
    {
      adc[0] = (UINT8)Inputs->skiY->value;
      adc[1] = (UINT8)Inputs->skiX->value;
    }

    if ((m_game.inputs & Game::INPUT_MAGTRUCK))
    {
      adc[0] = uint8_t(Inputs->magicalLever1->value);
      adc[1] = uint8_t(Inputs->magicalLever2->value);
    }

    if ((m_game.inputs & Game::INPUT_FISHING))
    {
      adc[0] = uint8_t(Inputs->fishingRodY->value);
      adc[1] = uint8_t(Inputs->fishingRodX->value);
      adc[2] = uint8_t(Inputs->fishingTension->value); // get bass fishing only : Tension Sensor ?
      adc[3] = uint8_t(Inputs->fishingReel->value);
      adc[5] = uint8_t(Inputs->fishingStickX->value);
      adc[4] = uint8_t(Inputs->fishingStickY->value);
    }

    // Read out appropriate channel
    data = adc[adcChannel&7];
    ++adcChannel;
    return data;

  default:
    break;
  }

  return 0xFF;  // controls are active low
}

void CModel3::WriteInputs(unsigned reg, UINT8 data)
{
  switch (reg&0x3F)
  {
  case 0:
    EEPROM.Write((data>>6)&1,(data>>7)&1,(data>>5)&1);
    inputBank = data;
    break;

  case 0x10:  // Drive board or billboard
    if (DriveBoard->IsAttached())
      DriveBoard->Write(data);
    if (BillBoard->IsAttached())
      BillBoard->Write(data);
    if (NULL != Outputs) // TODO - check gameInputs
      Outputs->SetValue(OutputRawDrive, data);
    OutputRegister[0] = data;
    break;

  case 0x14:  // Lamp outputs (Daytona/Scud Race/Sega Rally/Le Mans 24)
    if (NULL != Outputs) // TODO - check gameInputs
    {
      Outputs->SetValue(OutputLampStart, !!(data&0x04));
      Outputs->SetValue(OutputLampView1, !!(data&0x08));
      Outputs->SetValue(OutputLampView2, !!(data&0x10));
      Outputs->SetValue(OutputLampView3, !!(data&0x20));
      Outputs->SetValue(OutputLampView4, !!(data&0x40));
      Outputs->SetValue(OutputLampLeader, !!(data&0x80));
      Outputs->SetValue(OutputRawLamps, data);
    }
    OutputRegister[1] = data;
    break;

  case 0x24:  // Serial FIFO 1
    switch (data) // Command
    {
    case 0x00:    // Light gun register select
      gunReg = serialFIFO2;
      break;
    case 0x87:    // Read light gun register
      serialFIFO1 = 0;  // clear serial FIFO 1
      serialFIFO2 = 0;
      if ((m_game.inputs & Game::INPUT_GUN1)||(m_game.inputs & Game::INPUT_GUN2))
      {
        switch (gunReg)
        {
        case 0: // Player 1 gun Y (low 8 bits)
          serialFIFO2 = Inputs->gunY[0]->value&0xFF;
          break;
        case 1: // Player 1 gun Y (high 2 bits)
          serialFIFO2 = (Inputs->gunY[0]->value>>8)&3;
          break;
        case 2: // Player 1 gun X (low 8 bits)
          serialFIFO2 = Inputs->gunX[0]->value&0xFF;
          break;
        case 3: // Player 1 gun X (high 2 bits)
          serialFIFO2 = (Inputs->gunX[0]->value>>8)&3;
          break;
        case 4: // Player 2 gun Y (low 8 bits)
          serialFIFO2 = Inputs->gunY[1]->value&0xFF;
          break;
        case 5: // Player 2 gun Y (high 2 bits)
          serialFIFO2 = (Inputs->gunY[1]->value>>8)&3;
          break;
        case 6: // Player 2 gun X (low 8 bits)
          serialFIFO2 = Inputs->gunX[1]->value&0xFF;
          break;
        case 7: // Player 2 gun X (high 2 bits)
          serialFIFO2 = (Inputs->gunX[1]->value>>8)&3;
          break;
        case 8: // Off-screen indicator (bit 0 = player 1, bit 1 = player 2, set indicates off screen)
          serialFIFO2 = (Inputs->trigger[1]->offscreenValue<<1)|Inputs->trigger[0]->offscreenValue;
          if (m_game.name == "lostwsga" || m_game.name == "lostwsgp")
          {
            const int border = 255 / 100;
            const auto nearEdge = [border](const auto &x, const auto &y)
            {
              return x <= border || x >= 255 - border || y <= border || y >= 255 - border;
            };
            serialFIFO2 |= nearEdge(Inputs->analogGunX[0]->value, Inputs->analogGunY[0]->value) ? 1 : 0;
            serialFIFO2 |= nearEdge(Inputs->analogGunX[1]->value, Inputs->analogGunY[1]->value) ? 2 : 0;
          }
          break;
        default:
          DebugLog("Unknown gun register: %X\n", gunReg);
          break;
        }
      }
      break;
    default:
      DebugLog("Uknown command to serial FIFO: %02X\n", data);
      break;
    }
    break;
  case 0x28:  // Serial FIFO 2
    serialFIFO2 = data;
    break;
  case 0x3C:
    adcChannel = data&7;
    break;
  default:
    break;
  }
  //printf("Controls: %X=%02X\n", reg, data);
}


/******************************************************************************
 Model 3 Security Device

 The security device is present in some games. Virtual On and Dirt Devils read
 tile pattern data from it. Spikeout calls a routine at PC=0x6FAC8 that writes/
 reads the security device and, if the return value in R3 is 0, prints "ILLEGAL
 ROM" and locks the game. Our habit of returning all 1's for unknown reads
 seems to help avoid this.
******************************************************************************/

uint16_t CModel3::ReadSecurityRAM(uint32_t addr)
{
  if (addr < 0x8000)
    return (*(uint32_t *) &securityRAM[addr * 4]) >> 16;
  return 0;
}

UINT32 CModel3::ReadSecurity(unsigned reg)
{
  switch (reg)
  {
  case 0x00:  // Status
    return 0;
  case 0x1C:  // Data
    if (m_securityFirstRead)
    {
      m_securityFirstRead = false;
      return 0xFFFF0000;
    }
    else
    {
      uint8_t *base_ptr;
      return m_cryptoDevice.Decrypt(&base_ptr) << 16;
    }
  default:
    DebugLog("Security read: reg=%X\n", reg);
    break;
  }

  return 0xFFFFFFFF;
}

void CModel3::WriteSecurity(unsigned reg, UINT32 data)
{
  switch (reg)
  {
  case 0x10:
  case 0x14:
    m_cryptoDevice.SetAddressLow(0);
    m_cryptoDevice.SetAddressHigh(0);
    m_securityFirstRead = true;
    break;
  case 0x18:
  {
    uint16_t subKey = data >> 16;
    subKey = ((subKey & 0xFF00) >> 8) | ((subKey & 0x00FF) << 8);
    m_cryptoDevice.SetSubKey(subKey);
    break;
  }
  default:
    DebugLog("Security write: reg=%X, data=%08X (PC=%08X, LR=%08X)\n", reg, data, ppc_get_pc(), ppc_get_lr());
    break;
  }
}


/******************************************************************************
 PCI Devices

 Unknown PCI devices are handled here.
******************************************************************************/

UINT32 CModel3::ReadPCIConfigSpace(unsigned device, unsigned reg, unsigned bits, unsigned offset) const
{
  if ((bits==8) || (bits==16))
  {
    DebugLog("Model 3: %d-bit PCI read request for reg=%02X\n", bits, reg);
    return 0;
  }

  switch (device)
  {
  case 16:  // Used by Daytona 2
    switch (reg)
    {
    case 0: // PCI vendor and device ID
      return 0x182711DB;
    default:
      break;
    }
    break;
  default:
    break;
  }

  DebugLog("Model 3: PCI %d-bit write request for device=%d, reg=%02X\n", bits, device, reg);
  return 0;
}

void CModel3::WritePCIConfigSpace(unsigned device, unsigned reg, unsigned bits, unsigned offset, UINT32 data)
{
  DebugLog("Model 3: PCI %d-bit write request for device=%d, reg=%02X, data=%08X\n", bits, device, reg, data);
}


/******************************************************************************
 Model 3 System Registers

 NOTE: Different modules that generate IRQs, like the tilegen, Real3D, and
 SCSP, should each call IRQ.Assert() on their own.
******************************************************************************/

// Set the CROM bank index (active low logic)
void CModel3::SetCROMBank(unsigned idx)
{
  cromBankReg = idx;
  idx = (~idx) & 0xF;
  cromBank = &crom[0x800000 + (idx*0x800000)];
  DebugLog("CROM bank setting: %d (%02X), PC=%08X, LR=%08X\n", idx, cromBankReg, ppc_get_pc(), ppc_get_lr());
}

UINT8 CModel3::ReadSystemRegister(unsigned reg) const
{
  switch (reg&0x3F)
  {
  case 0x08:  // CROM bank
    return cromBankReg;
  case 0x14:  // IRQ enable
    return IRQ.ReadIRQEnable();
  case 0x18:  // IRQ pending
    return IRQ.ReadIRQState();
  case 0x1C:  // unknown (apparently expects some or all bits set)
    //DebugLog("System register %02X read\n", reg);
    return 0xFF;
  case 0x10:  // JTAG Test Access Port
    return m_jtag.Read() << 5;
  default:
    //DebugLog("System register %02X read\n", reg);
    break;
  }

  return 0xFF;
}

void CModel3::WriteSystemRegister(unsigned reg, UINT8 data)
{
  switch (reg&0x3F)
  {
  case 0x08:  // CROM bank
    SetCROMBank(data);
    break;
  case 0x14:  // IRQ enable
    IRQ.WriteIRQEnable(data);
    DebugLog("IRQ ENABLE=%02X\n", data);
    break;
  case 0x18:  // IRQ acknowledge
    IRQ.Deassert(data);
    DebugLog("IRQ ACK? %02X=%02X\n", reg, data);
    break;
  case 0x0C:  // JTAG Test Access Port
  {
    uint8_t tck = (data >> 6) & 1;
    uint8_t tms = (data >> 2) & 1;
    uint8_t tdi = (data >> 5) & 1;
    uint8_t trst = (data >> 7) & 1; // not sure about this one (trst not required to exist by JTAG spec)
    m_jtag.Write(tck, tms, tdi, trst);
    break;
  }
  case 0x0D:
  case 0x0E:
  case 0x0F:
  case 0x1C:  // LED control
    break;
  default:
    //DebugLog("System register %02X=%02X\n", reg, data);
    break;
  }
}


/******************************************************************************
 Address Space Access Handlers

 NOTE: Testing of some of the address ranges is not strict enough, especially
 for the MPC10x. Write32() handles the MPC10x most correctly.
******************************************************************************/

/*
 * CModel3::Read8(addr):
 * CModel3::Read16(addr):
 * CModel3::Read32(addr):
 * CModel3::Read64(addr):
 *
 * Read handlers.
 */
UINT8 CModel3::Read8(UINT32 addr)
{
  // RAM (most frequently accessed)
  if (addr<0x00800000)
  {
    TASKLOG(addr, 0, 8);
    { int _s = TASK_SHADOW_OFF(addr); if (_s >= 0) return g_taskShadow[_s^3]; }
    return ram[addr^3];
  }

  // Reads over the bus wait for posted tile generator writes (tile generator reads are timed by TileGen itself)
  if ((addr - 0xF1000000) >= 0x00200000)
    ppc_add_cycles(TileGen.BusReadCycles(ppc_total_cycles()));

  // Other
  switch ((addr >> 24))
  {
  // CROM
  case 0xFF:
    if (addr < 0xFF800000)
      return cromBank[(addr & 0x7FFFFF) ^ 3];
    else
    {
      UINT32 v;
      if (g_sbChars && addr >= 0xFFF12000 && addr < 0xFFF2A000 && SBScrRead(ram, crom, addr, 1, v)) return (UINT8) v;
      return crom[(addr & 0x7FFFFF) ^ 3];
    }

  // Real3D DMA
  case 0xC2:
    return GPU.ReadDMARegister8(addr & 0xFF);
  case 0xFD:	// 12/29
    return (UINT8) SBXRead(addr, 1);

  // Various
  case 0xF0:
  case 0xFE:  // mirror

    switch ((addr >> 16) & 0xFF)
    {
    // Inputs
    case 0x04:
      return ReadInputs(addr & 0x3F);

    // Sound Board
    case 0x08:
      switch (addr & 0xf)
      {
      case 0x0:         // MIDI data port
        return 0x00;    // Something to do with region locked in magtruck (0=locked, 1=unlocked). /!\ no effect if rom patch is activated!
      case 0x4:         // MIDI control port
        return 0x83;    // magtruck country check
      default:
        return 0;
      }
      break;

    // System registers
    case 0x10:
      return ReadSystemRegister(addr & 0x3F);

    // RTC
    case 0x14:
      if ((addr & 3) == 1)  // battery voltage test
        return 0x03;
      else if ((addr & 3) == 0)
        return RTC.ReadRegister((addr >> 2) & 0xF);
      return 0;

    // Unknown
    default:
      //printf("CMODEL3 : unknown R8 mirror : %x\n", addr >> 16);
      break;
    }

    break;

  // Tile generator
  case 0xF1:
    if (addr < 0xF1120000)
    {
      // Tile generator accesses its RAM as little endian, no adjustment needed here
      ppc_add_cycles(TileGen.BusAccessCycles(ppc_total_cycles(), false, addr < 0xF1100000));
      return TileGen.ReadRAM8(addr & 0x1FFFFF);
    }
    break;

  // 53C810 SCSI
  case 0xC0:  // only on Step 1.x
    if (m_runNetBoard)
    {
      switch ((addr & 0x3ffff) >> 16)
      {
      case 0:
        return NetBoard->ReadCommRAM8((addr & 0xFFFF) ^ 2);

      case 1: // ioreg 32bits access in 16bits environment
        if (addr > 0xc00101ff)
        {
          printf("R8 ATTENTION OUT OF RANGE\n");
          SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Info", "Out of Range", NULL);
        }
        return (UINT8)NetBoard->ReadIORegister((addr & 0x1FF) / 2);

      case 2:
      case 3:
        return netRAM[((addr & 0x1FFFF) / 2)];

      default:
        printf("R8 ATTENTION OUT OF RANGE\n");
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Info", "Out of Range", NULL);
        break;
      }
    }
  else if (m_stepping > Game::Stepping::MODEL3_1_5 || SCSI.GetBaseAddress() != 0xC0) break;
  case 0xF9:
  case 0xC1:
    return SCSI.ReadRegister(addr&0xFF);

  // Unknown
  default:
    printf("CMODEL3 : unknown R8 : %x addr=%08X PC=%08X LR=%08X\n", addr >> 24, addr, ppc_get_pc(), ppc_get_lr());
    break;
  }

  DebugLog("PC=%08X\tread8 : %08X\n", ppc_get_pc(), addr);
  return 0xFF;
}

UINT16 CModel3::Read16(UINT32 addr)
{
  UINT16  data;

  if ((addr&1))
  {
    data =  Read8(addr+0)<<8;
    data |= Read8(addr+1);
    return data;
  }

  // RAM (most frequently accessed)
  if (addr<0x00800000)
  {
    TASKLOG(addr, 0, 16);
    { int _s = TASK_SHADOW_OFF(addr); if (_s >= 0) return *(UINT16 *) &g_taskShadow[_s^2]; }
    return *(UINT16 *) &ram[addr^2];
  }

  // Reads over the bus wait for posted tile generator writes (tile generator reads are timed by TileGen itself)
  if ((addr - 0xF1000000) >= 0x00200000)
    ppc_add_cycles(TileGen.BusReadCycles(ppc_total_cycles()));

  // Other
  switch ((addr>>24))
  {
  // CROM
  case 0xFF:
    if (addr < 0xFF800000)
      return *(UINT16 *) &cromBank[(addr&0x7FFFFF)^2];
    else
    {
      UINT32 v;
      if (g_sbChars && addr >= 0xFFF12000 && addr < 0xFFF2A000 && SBScrRead(ram, crom, addr, 2, v)) return (UINT16) v;
      return *(UINT16 *) &crom[(addr&0x7FFFFF)^2]; }
  case 0xFD:	// 12/29
    return (UINT16) SBXRead(addr, 2);

  // Various
  case 0xF0:
  case 0xFE:  // mirror

    switch ((addr>>16)&0xFF)
    {
    // Backup RAM
    case 0x0C:
    case 0x0D:
      return *(UINT16 *) &backupRAM[(addr&0x1FFFF)^2];

    // Sound Board
    case 0x08:
      //printf("PPC: Read16 %08X\n", addr);
      break;

    // MPC105
    case 0xC0:  // F0C00CF8
      if (PCIBridge.GetModel() == 0x105)
        return PCIBridge.ReadPCIConfigData(16,addr&3);
      break;

    // MPC106
    case 0xE0:
    case 0xE1:
    case 0xE2:
    case 0xE3:
    case 0xE4:
    case 0xE5:
    case 0xE6:
    case 0xE7:
    case 0xE8:
    case 0xE9:
    case 0xEA:
    case 0xEB:
    case 0xEC:
    case 0xED:
    case 0xEE:
    case 0xEF:
      if (PCIBridge.GetModel() == 0x106)
        return PCIBridge.ReadPCIConfigData(16,addr&3);
      break;

    // Unknown
    default:
      //printf("CMODEL3 : unknown R16 mirror : %x\n", addr >> 16);
      break;
    }

    break;

  // Tile generator
  case 0xF1:
    if (addr < 0xF1120000)
    {
      // Tile generator accesses its RAM as little endian, no adjustment needed here
      ppc_add_cycles(TileGen.BusAccessCycles(ppc_total_cycles(), false, addr < 0xF1100000));
      data = TileGen.ReadRAM16(addr&0x1FFFFF);
      return FLIPENDIAN16(data);
    }
    break;

  case 0xc0: // spikeout calls this
  // interesting : poking @4 master to same value as slave (0x100) or simply !=0 -> connected and go in game, but freeze (prints comm error) as soon as players appear after the gate
  // sort of sync ack ? who writes this 16b value ?
  {
    UINT16 result;
    switch ((addr & 0x3ffff) >> 16)
    {
    case 0:
      result = NetBoard->ReadCommRAM16((addr & 0xFFFF) ^ 2);
      return FLIPENDIAN16(result); // result
    default:
      printf("CMODEL3 : unknown R16 : %x (C0)\n", addr);
      break;
    }
  }
  break;
  // Unknown
  default:
    printf("CMODEL3 : unknown R16 : %x (%x)\n", addr, addr >> 24);
    {
      char _msg[128];
      snprintf(_msg, sizeof(_msg), "CMODEL3 : Unknown R16 : 0x%08X (PC=0x%08X)", addr, ppc_get_pc());
      SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Info", _msg, NULL);
    }
    break;
  }

  DebugLog("PC=%08X\tread16: %08X\n", ppc_get_pc(), addr);
  return 0xFFFF;
}

UINT32 CModel3::Read32(UINT32 addr)
{
  UINT32  data;

  if ((addr&3))
  {
    data =  Read16(addr+0)<<16;
    data |= Read16(addr+2);
    return data;
  }

  // RAM (most frequently accessed)
  if (addr < 0x00800000)
  {
    /* Player pointer table probe: log reads of the 4-entry table at 0x140014+(slot+1)*4
       (0x140018..0x140034) with PC, to find every accessor before relocating it to 8 entries.
       Node-mask/link reads in the same range are distinguished later by disassembling each PC. */
    if (g_ppcStateTrace && addr >= 0x00140018 && addr < 0x00140038)
    {
      static FILE *ptf = NULL;
      if (!ptf) ptf = fopen("ptbl.txt", "w");
      if (ptf) { fprintf(ptf, "f=%u addr=%08X PC=%08X LR=%08X\n", m_testFrame, addr, ppc_get_pc(), ppc_get_lr()); fflush(ptf); }
    }
    TASKLOG(addr, 0, 32);
    { int _s = TASK_SHADOW_OFF(addr); if (_s >= 0) return *(UINT32 *) &g_taskShadow[_s]; }
    return *(UINT32 *) &ram[addr];
  }

  // Reads over the bus wait for posted tile generator writes (tile generator reads are timed by TileGen itself)
  if ((addr - 0xF1000000) >= 0x00200000)
    ppc_add_cycles(TileGen.BusReadCycles(ppc_total_cycles()));

  // Other
  switch ((addr>>24))
  {
  // CROM
  case 0xFF:
    if (addr < 0xFF800000)
      return *(UINT32 *) &cromBank[(addr&0x7FFFFF)];
    else
    {
      if (g_sbChars && addr >= 0xFFF12000 && addr < 0xFFF2A000)
      {
        UINT32 v;
        if (SBScrRead(ram, crom, addr, 4, v)) return v;
      }
      if (addr == 0xFFB00008 && g_sbChars)
        if (const UINT32 t = SBMotTable(ram, crom)) return t;
      if (g_sbChars && addr >= 0xFFAD0000 && addr < 0xFFAD0000 + (kSBMotMax + 1) * 4)
        if (const UINT32 t = SBHitRead(ram, crom, addr)) return t;
      if (g_sbChars && addr >= 0xFF800000)
      {
        UINT32 v;
        if (addr >= 0xFFF6C0F0 && addr < 0xFFF6C110 && SBTallRead(ram, addr, &v)) return v;
        if (SBSkelRead(ram, addr, &v)) return v;
      }
      return *(UINT32 *) &crom[(addr&0x7FFFFF)];
    }
  case 0xFD:	// 12/29: Akemi's motions (SBAkemiLoad)
    return SBXRead(addr, 4);

  // Real3D registers
  case 0x84:
    data = GPU.ReadRegister(addr&0x3F);
    return FLIPENDIAN32(data);

  // Real3D DMA
  case 0xC2:
    data = GPU.ReadDMARegister32(addr&0xFF);
    return FLIPENDIAN32(data);

  // Various
  case 0xF0:
  case 0xFE:  // mirror

    switch ((addr>>16)&0xFF)
    {
    // Inputs
    case 0x04:
      data =  ReadInputs((addr&0x3F)+0) << 24;
      data |= ReadInputs((addr&0x3F)+1) << 16;
      data |= ReadInputs((addr&0x3F)+2) << 8;
      data |= ReadInputs((addr&0x3F)+3) << 0;
      return data;

    // Sound Board
    case 0x08:
      //printf("PPC: Read32 %08X\n", addr);
      break;

    // Backup RAM
    case 0x0C:
    case 0x0D:
      return *(UINT32 *) &backupRAM[(addr&0x1FFFF)];

    // System registers
    case 0x10:
      data =  ReadSystemRegister((addr&0x3F)+0) << 24;
      data |= ReadSystemRegister((addr&0x3F)+1) << 16;
      data |= ReadSystemRegister((addr&0x3F)+2) << 8;
      data |= ReadSystemRegister((addr&0x3F)+3) << 0;
      return data;

    // MPC105
    case 0xC0:  // F0C00CF8
      if (PCIBridge.GetModel() == 0x105)
        return PCIBridge.ReadPCIConfigData(32,0);
      break;

    // MPC106
    case 0xE0:
    case 0xE1:
    case 0xE2:
    case 0xE3:
    case 0xE4:
    case 0xE5:
    case 0xE6:
    case 0xE7:
    case 0xE8:
    case 0xE9:
    case 0xEA:
    case 0xEB:
    case 0xEC:
    case 0xED:
    case 0xEE:
    case 0xEF:
      if (PCIBridge.GetModel() == 0x106)
        return PCIBridge.ReadPCIConfigData(32,0);
      break;

    // RTC
    case 0x14:
      data = (RTC.ReadRegister((addr>>2)&0xF) << 24);
      data |= 0x00030000; // set these bits to pass battery voltage test
      return data;

    // Security board RAM
    case 0x18:
    case 0x19:
      return *(UINT32 *) &securityRAM[(addr&0x1FFFF)];  // so far, only 32-bit access observed, so we use little endian access

    // Security board registers
    case 0x1A:
      return ReadSecurity(addr&0x3F);

    // Unknown
    default:
      //printf("CModel 3 unknown R32 mirror %x", (addr >> 16) & 0xFF);
      break;
    }

    break;

  // Tile generator
  case 0xF1:
    // Tile generator accesses its RAM as little endian, must flip for big endian PowerPC
    if (addr < 0xF1120000)
    {
      ppc_add_cycles(TileGen.BusAccessCycles(ppc_total_cycles(), false, addr < 0xF1100000));
      data = TileGen.ReadRAM32(addr&0x1FFFFF);
      return FLIPENDIAN32(data);
    }
    else if ((addr>=0xF1180000) && (addr<0xF1180100))
    {
      data = TileGen.ReadRegister(addr & 0xFF);
      return FLIPENDIAN32(data);
    }

    break;

  // 53C810 SCSI
  case 0xC0:  // only on Step 1.x
    if (m_runNetBoard)
    {
      UINT32 result;

      switch ((addr & 0x3ffff) >> 16)
      {
      case 0:
        result = NetBoard->ReadCommRAM32(addr & 0xFFFF);
        result = FLIPENDIAN32(result);
        return ((result << 16) | (result >> 16));

      case 1: // ioreg 32bits access to 16bits range
        if (addr > 0xc00101ff)
        {
          printf("R32 ATTENTION OUT OF RANGE\n");
        }

        result = NetBoard->ReadIORegister((addr & 0x1FF) / 2);
        return FLIPENDIAN32(result);

      case 2:
      case 3:
        result = (*(UINT32 *)&netRAM[((addr & 0x1FFFF) / 2)]) & 0x0000ffff;
        return FLIPENDIAN32(result); // result

      default:
        printf("R32 ATTENTION OUT OF RANGE\n");
        break;
      }

    }
    else if (m_stepping > Game::Stepping::MODEL3_1_5 || SCSI.GetBaseAddress() != 0xC0) break;
  case 0xF9:
  case 0xC1:
    data =  (SCSI.ReadRegister((addr+0)&0xFF) << 24);
    data |= (SCSI.ReadRegister((addr+1)&0xFF) << 16);
    data |= (SCSI.ReadRegister((addr+2)&0xFF) << 8);
    data |= (SCSI.ReadRegister((addr+3)&0xFF) << 0);
    return data;

  // Unknown
  default:
    printf("CMODEL3 : unknown R32 : %x addr=%08X PC=%08X LR=%08X\n", addr >> 24, addr, ppc_get_pc(), ppc_get_lr());
    break;
  }

  DebugLog("PC=%08X\tread32: %08X\n", ppc_get_pc(), addr);
  return 0xFFFFFFFF;
}

UINT64 CModel3::Read64(UINT32 addr)
{
  UINT64  data;

  data = Read32(addr+0);
  data <<= 32;
  data |= Read32(addr+4);
  //printf("read64 %x = %x\n",addr,data);
  return data;
}

/*
 * CModel3::Write8(addr, data):
 * CModel3::Write16(addr, data):
 * CModel3::Write32(addr, data):
 * CModel3::Write64(addr, data):
 *
 * Write handlers.
 */
void CModel3::Write8(UINT32 addr, UINT8 data)
{
  // RAM (most frequently accessed)
  if (addr < 0x00800000)
  {
    // spikeofe: log writes to the fa_enemy type table (one byte per enemy index), i.e. enemy creation
    if (m_traceEnemyCreate && addr >= 0x1113FC && addr < 0x11140C)
      printf("[ENEMY] frame=%u index=%u type=%u PC=%08X LR=%08X\n", m_testFrame, addr - 0x1113FC, data, ppc_get_pc(), ppc_get_lr());
    if (addr >= m_watchStart && addr < m_watchEnd)
      WLOG("[WATCH] frame=%u sync=%u w8 %08X=%02X PC=%08X LR=%08X\n", m_testFrame, *(UINT32 *) &ram[0x1000A8], addr, data, ppc_get_pc(), ppc_get_lr());
    TASKLOG(addr, 1, 8);
    { int _s = TASK_SHADOW_OFF(addr); if (_s >= 0) { g_taskShadow[_s^3] = data; return; } }
    ram[addr^3] = data;
    return;
  }

  // Other
  switch ((addr>>24))
  {
  // Real3D DMA
  case 0xC2:
    GPU.WriteDMARegister8(addr&0xFF,data);
    break;

  // Various
  case 0xF0:
  case 0xFE:  // mirror

    switch ((addr>>16)&0xFF)
    {
    // Inputs
    case 0x04:
      WriteInputs(addr&0x3F,data);
      break;

    // Sound Board
    case 0x08:
      //printf("PPC: %08X=%02X * (PC=%08X, LR=%08X)\n", addr, data, ppc_get_pc(), ppc_get_lr());
      if ((addr & 0xF) == 0)      // MIDI data port: the USART's transmit buffer
      {
        // The byte goes to the sound board at once, as before the USART was
        // emulated: The Lost World sends its 3 byte commands with the sound IRQ
        // masked, about 100 cycles apart, without waiting for TxRDY, so through
        // the USART (a byte takes 320 us at 31.25 kbaud) all but the first of
        // each were lost and it had no sound (ECA lost the odd byte too). The
        // USART only times the IRQ.
        SoundBoard.WriteMIDIPort(data);

        // TxRDY comes back when the byte moves to the transmit register, a
        // USART clock or so later (MAME's i8251, ported, does it at once): the
        // games' handlers poll until IRQ 0x40 is clear after writing a byte
        // (Scud Race at 1E18, Ski Champ at 99A84), so it stays clear for that
        m_holdSoundIRQ = true;
        m_soundWriteCycle = ppc_total_cycles();
        m_uart.WriteData(data);   // only for TxRDY's timing: its output is discarded (OnTransmit)
        IRQ.Deassert(0x40);
      }
      else if ((addr & 0xF) == 4) // MIDI control port: the USART's mode/command register
      {
        midiCtrlPort = data;
        m_uart.WriteControl(data);
      }
      break;

    // Backup RAM
    case 0x0C:
    case 0x0D:
      backupRAM[(addr&0x1FFFF)^3] = data;
      break;

    // System registers
    case 0x10:
      WriteSystemRegister(addr&0x3F,data);
      break;

    // RTC
    case 0x14:
      if ((addr&3)==0)
        RTC.WriteRegister((addr>>2)&0xF,data);
      break;

    // Unknown
    default:
      //printf("CMODEL3 : unknown W8 mirror : %x\n", addr >> 16);
      break;
    }

    DebugLog("PC=%08X\twrite8 : %08X=%02X\n", ppc_get_pc(), addr, data);
    break;

  // Tile generator
  case 0xF1:
    if (addr < 0xF1120000)
    {
      // Tile generator accesses its RAM as little endian, no adjustment needed here
      ppc_add_cycles(TileGen.BusAccessCycles(ppc_total_cycles(), true, addr < 0xF1100000));
      TileGen.WriteRAM8(addr&0x1FFFFF, data);
      break;
    }
    goto Unknown8;

  // MPC105
  case 0xF8:
    if (PCIBridge.GetModel() == 0x105)
      PCIBridge.WriteRegister(addr&0xFF,data);
    break;

  // 53C810 SCSI
  case 0xC0:  // only on Step 1.x
    if (m_runNetBoard)
    {
      //printf("CModel 3 : write8 %x<-%x\n", addr, data);

      switch ((addr & 0x3ffff) >> 16)
      {
      case 0:
        NetBoard->WriteCommRAM8((addr & 0xFFFF) ^ 2, data);
        break;

      case 1: // ioreg 32bits access to 16bits range
        if (addr > 0xc00101ff)
        {
          printf("W8 ATTENTION OUT OF RANGE\n");
        }

        NetBoard->WriteIORegister((addr & 0x1FF) / 2, data);
        break;

      case 2:
      case 3:
        *(UINT8 *)&netRAM[(addr & 0x1FFFF)/2] = data;
        break;

      default:
        printf("W8 ATTENTION OUT OF RANGE\n");
        break;
      }

      break;
    }
    else if (m_stepping > Game::Stepping::MODEL3_1_5 || SCSI.GetBaseAddress() != 0xC0) break;
  case 0xF9:
  case 0xC1:
    SCSI.WriteRegister(addr&0xFF,data);
    break;

  // Unknown:
  default:
  Unknown8:
    //printf("CMODEL3 : unknown W8 : %x\n", addr >> 24); // harleyb unknown 0xF1
    DebugLog("PC=%08X\twrite8 : %08X=%02X\n", ppc_get_pc(), addr, data);
    break;
  }
}

void CModel3::Write16(UINT32 addr, UINT16 data)
{
  if ((addr&1))
  {
    Write8(addr+0,data>>8);
    Write8(addr+1,data&0xFF);
    return;
  }

  // RAM (most frequently accessed)
  if (addr < 0x00800000)
  {
    if (addr + 2 > m_watchStart && addr < m_watchEnd)
      WLOG("[WATCH] frame=%u w16 %08X=%04X PC=%08X LR=%08X call=%08X(%08X,%08X,%08X,%08X)\n", m_testFrame, addr, data, ppc_get_pc(), ppc_get_lr(),
        g_ppcTraceCallInfo[0], g_ppcTraceCallInfo[1], g_ppcTraceCallInfo[2], g_ppcTraceCallInfo[3], g_ppcTraceCallInfo[4]);
    /* Live player-HP probe (StateTrace=1): log every change of a player's HP (rob+0x3F02, slots 0-7),
       so we can see which players enemies actually damage (exit dumps are unreliable). */
    if (g_ppcStateTrace && (addr & 0x3FFF) == 0x3F02 && addr >= 0x1A0000 && addr < 0x1C0000)
    {
      static FILE *hf = NULL;
      UINT16 old = *(UINT16 *) &ram[addr^2];
      if (old != (UINT16) data)
      {
        if (!hf) hf = fopen("hp.txt", "w");
        if (hf)
        {
          fprintf(hf, "f=%u slot=%d hp=%d->%d PC=%08X LR=%08X\n", m_testFrame, (int)((addr - 0x1A0000) / 0x4000),
                  (int)(INT16) old, (int)(INT16) data, ppc_get_pc(), ppc_get_lr());
          fflush(hf);
        }
      }
    }
    TASKLOG(addr, 1, 16);
    { int _s = TASK_SHADOW_OFF(addr); if (_s >= 0) { *(UINT16 *) &g_taskShadow[_s^2] = data; return; } }
    *(UINT16 *) &ram[addr^2] = data;
    return;
  }

  // Other
  switch ((addr>>24))
  {
  // Various
  case 0xF0:
  case 0xFE:  // mirror

    switch ((addr>>16)&0xFF)
    {
    // Sound Board
    case 0x08:
      //printf("%08X=%04X\n", addr, data);
      break;

    // Backup RAM
    case 0x0C:
    case 0x0D:
      *(UINT16 *) &backupRAM[(addr&0x1FFFF)^2] = data;
      break;

    // MPC105
    case 0xC0:  // F0C00CF8
      if (PCIBridge.GetModel() == 0x105)
        PCIBridge.WritePCIConfigData(16,addr&2,data);
      break;

    // Unknown
    default:
      //printf("CMODEL3 : unknown W16 mirror : %x\n", addr >> 16);
      break;
    }

    DebugLog("PC=%08X\twrite16 : %08X=%04X\n", ppc_get_pc(), addr, data);
    break;

  // Tile generator
  case 0xF1:
    if (addr < 0xF1120000)
    {
      // Tile generator accesses its RAM as little endian, no adjustment needed here
      ppc_add_cycles(TileGen.BusAccessCycles(ppc_total_cycles(), true, addr < 0xF1100000));
      TileGen.WriteRAM16(addr&0x1FFFFF, FLIPENDIAN16(data));
    }
    goto Unknown16;

  // MPC105
  case 0xF8:
    if (PCIBridge.GetModel() == 0x105)
    {
      // Write in big endian order, like a real PowerPC
      PCIBridge.WriteRegister((addr&0xFF)+0,data>>8);
      PCIBridge.WriteRegister((addr&0xFF)+1,data&0xFF);
    }
    break;

  case 0xC0: // skichamp only
    //printf("CModel 3 : write16 %x<-%x\n", addr, data);

    switch ((addr & 0x3ffff) >> 16)
    {
    case 0:
      NetBoard->WriteCommRAM16((addr & 0xFFFF) ^ 2, FLIPENDIAN16(data));
      break;

    default:
      //printf("CMODEL3 : unknown W16 : %x\n", addr >> 24);
      break;
    }

    break;

  // Unknown
  default:
  Unknown16:
    DebugLog("PC=%08X\twrite16: %08X=%04X\n", ppc_get_pc(), addr, data);
    break;
  }
}

void CModel3::Write32(UINT32 addr, UINT32 data)
{
  if ((addr&3))
  {
    Write16(addr+0,data>>16);
    Write16(addr+2,data);
    return;
  }

  // RAM (most frequently accessed)
  if (addr<0x00800000)
  {
    if (addr + 4 > m_watchStart && addr < m_watchEnd)
      WLOG("[WATCH] frame=%u sync=%u w32 %08X=%08X PC=%08X LR=%08X call=%08X(%08X,%08X,%08X,%08X)\n", m_testFrame, *(UINT32 *) &ram[0x1000A8], addr, data, ppc_get_pc(), ppc_get_lr(),
        g_ppcTraceCallInfo[0], g_ppcTraceCallInfo[1], g_ppcTraceCallInfo[2], g_ppcTraceCallInfo[3], g_ppcTraceCallInfo[4]);
    /* Live enemy-target probe: log every write of an enemy's target field (rob+0x32E4), so we can
       see which players enemies actually lock onto during play (exit dumps are unreliable). */
    if (g_ppcStateTrace && (addr & 0x3FFF) == 0x32E4 && addr >= 0x1A0000 && addr < 0x00200000)
    {
      static FILE *tf = NULL;
      if (!tf) tf = fopen("target.txt", "w");
      if (tf)
      {
        UINT32 tgt = data & 0x7FFFFF;
        int eslot = (int)((addr - 0x1A0000) / 0x4000);
        int tslot = (tgt >= 0x1A0000 && tgt < 0x00200000) ? (int)((tgt - 0x1A0000) / 0x4000) : -1;
        fprintf(tf, "f=%u enemy_slot=%d target=%08X tslot=%d\n", m_testFrame, eslot, data, tslot);
        fflush(tf);
      }
    }
    if (g_ppcStateTrace && (addr & 0x3FFF) == 0x3F00 && addr >= 0x1A0000 && addr < 0x1C0000 &&
        ((*(UINT32 *) &ram[addr]) & 0xFFFF) != (data & 0xFFFF))
    {
      static FILE *hf32 = NULL;
      if (!hf32) hf32 = fopen("hp32.txt", "w");
      if (hf32)
      {
        fprintf(hf32, "f=%u slot=%d hp=%d->%d PC=%08X\n", m_testFrame, (int)((addr - 0x1A0000) / 0x4000),
                (int)(INT16)((*(UINT32 *) &ram[addr]) & 0xFFFF), (int)(INT16)(data & 0xFFFF), ppc_get_pc());
        fflush(hf32);
      }
    }
    TASKLOG(addr, 1, 32);
    { int _s = TASK_SHADOW_OFF(addr); if (_s >= 0) { *(UINT32 *) &g_taskShadow[_s] = data; return; } }
    *(UINT32 *) &ram[addr] = data;
    return;
  }

  // Other
  switch ((addr>>24))
  {
  // Real3D trigger
  case 0x88:  // 88000000
    GPU.Flush();
    break;

  // Real3D low culling RAM
  case 0x8C:  // 8C000000-8C400000
    GPU.WriteLowCullingRAM(addr&0x3FFFFF,FLIPENDIAN32(data));
    break;

  // Real3D high culling RAM
  case 0x8E:  // 8E000000-8E100000
    GPU.WriteHighCullingRAM(addr&0xFFFFF,FLIPENDIAN32(data));
    break;

  // Real3D texture port
  case 0x90:  // 90000000-90??????
    GPU.WriteTexturePort(addr&0xFF,FLIPENDIAN32(data));
    break;

  // Real3D texture FIFO
  case 0x94:  // 94000000-94100000
    GPU.WriteTextureFIFO(FLIPENDIAN32(data));
    break;

  // Real3D polygon RAM
  case 0x98:  // 98000000-98400000
    GPU.WritePolygonRAM(addr&0x3FFFFF,FLIPENDIAN32(data));
    break;

  // Real3D configuration registers
  case 0x9C:  // 9Cxxxxxx
    GPU.WriteConfigurationRegister(addr, FLIPENDIAN32(data));
    break;

  // Real3D DMA
  case 0xC2:  // C2000000-C2000100
    GPU.WriteDMARegister32(addr&0xFF,FLIPENDIAN32(data));
    break;

  // Various
  case 0xF0:
  case 0xFE:  // mirror

    switch ((addr>>16)&0xFF)
    {
    // Inputs
    case 0x04:
      WriteInputs((addr&0x3F)+0,(data>>24)&0xFF);
      WriteInputs((addr&0x3F)+1,(data>>16)&0xFF);
      WriteInputs((addr&0x3F)+2,(data>>8)&0xFF);
      WriteInputs((addr&0x3F)+3,(data>>0)&0xFF);
      break;

    // Sound Board
    case 0x08:
      //printf("PPC: %08X=%08X\n", addr, data);
      break;

    // Backup RAM
    case 0x0C:
    case 0x0D:
      *(UINT32 *) &backupRAM[(addr&0x1FFFF)] = data;
      break;

    // MPC105
    case 0x80:  // F0800CF8
      if (PCIBridge.GetModel() == 0x105)
        PCIBridge.WritePCIConfigAddress(data);
      break;

    // MPC105/106
    case 0xC0: case 0xD0: case 0xE0:
    case 0xC1: case 0xD1: case 0xE1:
    case 0xC2: case 0xD2: case 0xE2:
    case 0xC3: case 0xD3: case 0xE3:
    case 0xC4: case 0xD4: case 0xE4:
    case 0xC5: case 0xD5: case 0xE5:
    case 0xC6: case 0xD6: case 0xE6:
    case 0xC7: case 0xD7: case 0xE7:
    case 0xC8: case 0xD8: case 0xE8:
    case 0xC9: case 0xD9: case 0xE9:
    case 0xCA: case 0xDA: case 0xEA:
    case 0xCB: case 0xDB: case 0xEB:
    case 0xCC: case 0xDC: case 0xEC:
    case 0xCD: case 0xDD: case 0xED:
    case 0xCE: case 0xDE: case 0xEE:
    case 0xCF: case 0xDF: case 0xEF:
      if ((PCIBridge.GetModel() == 0x105) && (addr>=0xF0C00CF8) && (addr<0xF0C00D00))    // MPC105
        PCIBridge.WritePCIConfigData(32,0,data);
      else if ((PCIBridge.GetModel() == 0x106) && (addr>=0xFEC00000) && (addr<0xFEE00000)) // MPC106
        PCIBridge.WritePCIConfigAddress(data);
      else if ((PCIBridge.GetModel() == 0x106) && (addr>=0xFEE00000) && (addr<0xFEF00000)) // MPC106
        PCIBridge.WritePCIConfigData(32,0,data);
      break;

    // System registers
    case 0x10:
      WriteSystemRegister((addr&0x3F)+0,(data>>24)&0xFF);
      WriteSystemRegister((addr&0x3F)+1,(data>>16)&0xFF);
      WriteSystemRegister((addr&0x3F)+2,(data>>8)&0xFF);
      WriteSystemRegister((addr&0x3F)+3,(data>>0)&0xFF);
      break;

    // RTC
    case 0x14:
      RTC.WriteRegister((addr>>2)&0xF,data);
      break;

    // Security board RAM
    case 0x18:
    case 0x19:
      *(UINT32 *) &securityRAM[(addr&0x1FFFF)] = data;
      break;

    // Security board registers
    case 0x1A:
      WriteSecurity(addr&0x3F,data);
      break;

    // Unknown
    default:
      //printf("CMODEL3 : unknown W32 mirror : %x\n", addr >> 16);
      break;
    }

    DebugLog("PC=%08X\twrite32: %08X=%08X\n", ppc_get_pc(), addr, data);
    break;

  // Tile generator
  case 0xF1:
    if (addr < 0xF1120000)
    {
      // Tile generator accesses its RAM as little endian, must flip for big endian PowerPC
      data = FLIPENDIAN32(data);
      ppc_add_cycles(TileGen.BusAccessCycles(ppc_total_cycles(), true, addr < 0xF1100000));
      TileGen.WriteRAM32(addr&0x1FFFFF,data);
      break;
    }
    else if ((addr>=0xF1180000) && (addr<0xF1180100))
    {
      TileGen.WriteRegister(addr&0xFF,FLIPENDIAN32(data));
      if (addr == 0xf118000c) {
        GPU.TilegenDrawFrame(FLIPENDIAN32(data));
      }
      break;
    }

    goto Unknown32;

  // MPC105
  case 0xF8:  // F8FFF000-F8FFF0FF
    if (PCIBridge.GetModel() == 0x105)
    {
      // Write in big endian order, like a real PowerPC
      PCIBridge.WriteRegister((addr&0xFF)+0,(data>>24)&0xFF);
      PCIBridge.WriteRegister((addr&0xFF)+1,(data>>16)&0xFF);
      PCIBridge.WriteRegister((addr&0xFF)+2,(data>>8)&0xFF);
      PCIBridge.WriteRegister((addr&0xFF)+3,data&0xFF);
    }
    break;

  // 53C810 SCSI
  case 0xC0:  // step 1.x only
    if (m_runNetBoard)
    {
      UINT32 temp;
      switch ((addr & 0x3ffff) >> 16)
      {
      case 0:
        temp = FLIPENDIAN32(data);
        NetBoard->WriteCommRAM32(addr & 0xFFFF, (temp << 16) | (temp >> 16));
        break;

      case 1: // ioreg 32bits access to 16bits range
        if (addr > 0xc00101ff)
        {
          printf("W32 ATTENTION OUT OF RANGE\n");
        }

        NetBoard->WriteIORegister((addr & 0x1FF) / 2, FLIPENDIAN16(data >> 16));
        break;

      case 2:
      case 3:
        *(UINT16 *)&netRAM[((addr & 0x1FFFF) / 2)] = FLIPENDIAN16(data >> 16);
        break;

      default:
        printf("W32 ATTENTION OUT OF RANGE\n");
        break;
      }

      break;
    }
    else if (m_stepping > Game::Stepping::MODEL3_1_5 || SCSI.GetBaseAddress() != 0xC0) break;
  case 0xF9:
  case 0xC1:
    SCSI.WriteRegister((addr&0xFF)+0,(data>>24)&0xFF);
    SCSI.WriteRegister((addr&0xFF)+1,(data>>16)&0xFF);
    SCSI.WriteRegister((addr&0xFF)+2,(data>>8)&0xFF);
    SCSI.WriteRegister((addr&0xFF)+3,data&0xFF);
    break;

  // Unknown
  default:
  Unknown32:
    if (m_runNetBoard) printf("CMODEL3 : unknown W32 : %x (%x) data=%d\n", addr,addr >> 24,data);
    //printf("PC=%08X\twrite32: %08X=%08X\n", ppc_get_pc(), addr, data);
    DebugLog("PC=%08X\twrite32: %08X=%08X\n", ppc_get_pc(), addr, data);
    break;
  }
}

void CModel3::Write64(UINT32 addr, UINT64 data)
{
    //printf("write64 %x <- %x\n", addr, data);
    Write32(addr+0, (UINT32) (data>>32));
    Write32(addr+4, (UINT32) data);
}


/******************************************************************************
 Emulation and Interface Functions
******************************************************************************/

bool CModel3::SupportsSaveStates(void) const
{
  return true;
}

void CModel3::SaveState(CBlockFile *SaveState)
{
  // Write Model 3 state
  SaveState->NewBlock("Model 3", __FILE__);
  SaveState->Write(&inputBank, sizeof(inputBank));
  SaveState->Write(&serialFIFO1, sizeof(serialFIFO1));
  SaveState->Write(&serialFIFO2, sizeof(serialFIFO2));
  SaveState->Write(&gunReg, sizeof(gunReg));
  SaveState->Write(&adcChannel, sizeof(adcChannel));
  SaveState->Write(&cromBankReg, sizeof(cromBankReg));
  SaveState->Write(&securityPtr, sizeof(securityPtr));
  SaveState->Write(ram, 0x800000);
  SaveState->Write(backupRAM, 0x20000);
  SaveState->Write(securityRAM, 0x20000);
  SaveState->Write(&midiCtrlPort, sizeof(midiCtrlPort));
  int32_t securityFirstRead = m_securityFirstRead;
  SaveState->Write(&securityFirstRead, sizeof(securityFirstRead));

  // All devices...
  ppc_save_state(SaveState);
  IRQ.SaveState(SaveState);
  PCIBridge.SaveState(SaveState);
  SCSI.SaveState(SaveState);
  EEPROM.SaveState(SaveState);
  TileGen.SaveState(SaveState);
  GPU.SaveState(SaveState);
  SoundBoard.SaveState(SaveState);  // also saves DSB state
  DriveBoard->SaveState(SaveState);
  BillBoard->SaveState(SaveState);
  m_cryptoDevice.SaveState(SaveState);
  m_jtag.SaveState(SaveState);
  m_uart.SaveState(SaveState, "Model 3 UART");
  SaveState->NewBlock("Model 3 UART clock", __FILE__);
  SaveState->Write(m_uartClockFrac);
  // 11/23 main6: the link (comm RAM, counter, bank) - own block, SimNetBoard.cpp
  if (NetBoard) NetBoard->SaveState(SaveState);

  // 11/14 Spikeout 8 players: data the emulator keeps outside RAM (the task arrays' slots 4-7). Own block, so
  // states without it still load.
  if (g_spikeofe8task)
  {
    SaveState->NewBlock("Spikeout8", __FILE__);
    UINT32 ver = 1;
    SaveState->Write(&ver, sizeof(ver));
    SaveState->Write(g_taskShadow, sizeof(g_taskShadow));
  }
  // 12/05 EnemyClone: its state, so a client that loads this does the same as the host
  if (g_spikeoutEnemyClone)
  {
    SaveState->NewBlock("EnemyClone", __FILE__);
    UINT32 ver = 1, size = (UINT32) sizeof(g_enemyClone);
    SaveState->Write(&ver, sizeof(ver));
    SaveState->Write(&size, sizeof(size));
    SaveState->Write(&g_enemyClone, sizeof(g_enemyClone));
  }
  // 12/25 SBChars: what the additional characters keep outside RAM, so a client / the satellite goes on as the host does
  if (g_sbChars)
  {
    SaveState->NewBlock("SBChars", __FILE__);
    UINT32 ver = 2;
    SaveState->Write(&ver, sizeof(ver));
    for (int k = 0; k < 8; k++)
    {
      const UINT32 v[6] = { s_sbHeld[k], (UINT32) s_sbCnt[k], s_sbAlive[k] ? 1u : 0u, s_sbPrevM[k], g_ppcTraceFrame - s_sbPrevF[k], s_sbIdleOk[k] ? 1u : 0u };
      SaveState->Write(v, sizeof(v));
    }
    const int cell = g_sel8Cell;   // ver 2: the select under way (else 0), our own set
    const UINT32 w[2] = { s_sel8Kind && cell >= 0 && cell < kSel8Cells ? (UINT32) (cell + 1) | (s_sel8Done ? 0x100u : 0u) : 0u, s_sbOwn };
    SaveState->Write(w, sizeof(w));
  }
}

void CModel3::LoadState(CBlockFile *SaveState)
{
  // Load Model 3 state
  if (Result::OKAY != SaveState->FindBlock("Model 3"))
  {
    ErrorLog("Unable to load Model 3 core state. Save state file is corrupt.");
    return;
  }

  SaveState->Read(&inputBank, sizeof(inputBank));
  SaveState->Read(&serialFIFO1, sizeof(serialFIFO1));
  SaveState->Read(&serialFIFO2, sizeof(serialFIFO2));
  SaveState->Read(&gunReg, sizeof(gunReg));
  SaveState->Read(&adcChannel, sizeof(adcChannel));
  SaveState->Read(&cromBankReg, sizeof(cromBankReg));
  SetCROMBank(cromBankReg); // update CROM bank
  SaveState->Read(&securityPtr, sizeof(securityPtr));
  SaveState->Read(ram, 0x800000);
  s_sbLoaded = true;
  if (!g_costumeRandRam) for (UINT32 k = 0; k < 8; k++) ram[(0x0FE0 + k) ^ 3] = 0;   // 12/06: CostumeRandom off - a state saved with it on keeps no looks
  SaveState->Read(backupRAM, 0x20000);
  SaveState->Read(securityRAM, 0x20000);
  SaveState->Read(&midiCtrlPort, sizeof(midiCtrlPort));
  int32_t securityFirstRead;
  SaveState->Read(&securityFirstRead, sizeof(securityFirstRead));
  m_securityFirstRead = securityFirstRead != 0;

  // All devices...
  GPU.LoadState(SaveState);
  TileGen.LoadState(SaveState);
  EEPROM.LoadState(SaveState);
  SCSI.LoadState(SaveState);
  PCIBridge.LoadState(SaveState);
  IRQ.LoadState(SaveState);
  ppc_load_state(SaveState);
  SoundBoard.LoadState(SaveState);
  DriveBoard->LoadState(SaveState);
  BillBoard->LoadState(SaveState);
  m_cryptoDevice.LoadState(SaveState);
  m_jtag.LoadState(SaveState);
  // 11/23 main6: the link (only when the save is of the same link as now; SimNetBoard.cpp)
  if (NetBoard) NetBoard->LoadState(SaveState);

  // 11/14 Spikeout 8 players: the task arrays' slots 4-7 (kept outside RAM) - cleared when the state has none.
  if (g_spikeofe8task)
  {
    UINT32 ver = 0;
    if (Result::OKAY == SaveState->FindBlock("Spikeout8"))
    {
      SaveState->Read(&ver, sizeof(ver));
      if (ver == 1) SaveState->Read(g_taskShadow, sizeof(g_taskShadow));
    }
    if (ver != 1)
    {
      memset(g_taskShadow, 0, sizeof(g_taskShadow));
      InfoLog("Spikeout8: this save state has no 8-player data (older exe); slots 4-7 task data cleared.");
    }
  }
  // 12/05 EnemyClone: its state from the save (none / another layout = start empty)
  {
    UINT32 ver = 0, size = 0;
    if (Result::OKAY == SaveState->FindBlock("EnemyClone"))
    {
      SaveState->Read(&ver, sizeof(ver));
      SaveState->Read(&size, sizeof(size));
    }
    if (ver == 1 && size == (UINT32) sizeof(g_enemyClone)) SaveState->Read(&g_enemyClone, sizeof(g_enemyClone));
    else SpikeoutEnemyCloneReset();
  }
  // 12/25 SBChars (none = the flags in RAM count at once, s_sbLoaded)
  if (g_sbChars)
  {
    SBPreload(crom);
    s_sel8New = true; s_sel8Load = 0; s_sel8Done = false; s_sel8Snd = -1; g_sel8Cell = -1;   // what this run was at no longer counts
    UINT32 ver = 0;
    if (Result::OKAY == SaveState->FindBlock("SBChars"))
      SaveState->Read(&ver, sizeof(ver));
    if (ver == 1 || ver == 2)
    {
      for (int k = 0; k < 8; k++)
      {
        UINT32 v[6] = {};
        SaveState->Read(v, sizeof(v));
        g_sbSlot[k] = s_sbHeld[k] = (UINT8) std::min<UINT32>(v[0] & 7, 4); s_sbCnt[k] = (int) v[1]; s_sbAlive[k] = v[2] != 0;
        s_sbPrevM[k] = v[3]; s_sbPrevF[k] = g_ppcTraceFrame - v[4]; s_sbIdleOk[k] = v[5] != 0;
      }
      UINT32 w[2] = {};
      if (ver == 2) SaveState->Read(w, sizeof(w));
      if ((w[0] & 0xFF) >= 1 && (w[0] & 0xFF) <= kSel8Cells && w[1] <= 4) { s_sel8Load = (int) (w[0] & 0x1FF); g_sel8Cell = (int) (w[0] & 0xFF) - 1; s_sbOwn = (UINT8) w[1]; }
      s_sbLoaded = false;
      if (ver == 2 && w[1] <= 4) s_sbOwn = (UINT8) w[1];
    }
    // 12/27 (owner: a loaded new character became White): our own set comes with the state in a stage too, not only on the
    // select screen - this run's (0 after the start) went out as our flag and took the player back to the old character
    const UINT32 own = *(const UINT32 *) &ram[0x140100 + 0x2F8];
    if ((own >> 16) == 0x5342u)
    {
      if (ver != 2) s_sbOwn = (UINT8) (own & 7);
      s_sbOwnLoad = (int) (own & 7);
      s_sbOwnKeep = true;
    }
    // 12/29: a state saved with such a one (the fourth set has no White and no Linda): the old character again
    auto none = [&](int k) { const UINT8 b = ram[(0x1A3F00 + k * 0x4000) ^ 3]; return b == 1 || b == 2; };
    for (int k = 0; k < 8; k++) if (s_sbHeld[k] == 4 && none(k)) g_sbSlot[k] = s_sbHeld[k] = 0;
    const int me = (int) ram[0x10065B ^ 3] - 1;
    if (me >= 0 && me < 8 && s_sbOwnLoad == 4 && none(me)) { s_sbOwnLoad = 0; s_sbOwn = 0; }
  }
  SpikeoutSoloLoaded(ram);
  // ...and this exe's patches back into RAM: where RAM holds the original word (an older exe without that patch),
  // the new one goes in; where it holds neither (an older exe's other version of it, or data the game has changed
  // since), it is left alone and counted.
  if (!g_spk8Applied.empty())
  {
    unsigned put = 0, other = 0;
    for (const Spikeout8LinkPatch &p : g_spk8Applied)
    {
      if (p.addr + 4 > 0x800000) continue;
      UINT32 *w = (UINT32 *) &ram[p.addr];
      if (*w == p.newValue) continue;
      // 11/27: the first NorahBallerina (b 0x1210 at 0x7239C) is gone; a state saved with it gets the original back
      if (p.addr == 0x01210 && *(UINT32 *) &ram[0x7239C] == 0x4BF8EE74u) *(UINT32 *) &ram[0x7239C] = 0x3B400000u;
      // 11/27: a word that was 0 in the ROM is our own code / data in an unused area (an older exe may have put
      // another version of it there, e.g. NorahBallerina 0x27 -> 0x12); the game never writes there, so always ours
      if (*w == p.oldValue || p.oldValue == 0) { *w = p.newValue; put++; }
      else other++;
    }
    if (put || other)
    {
      InfoLog("Spikeout8: after the state load, %u patch(es) put back into RAM, %u word(s) left as they were.", put, other);
    }
  }

  // The MIDI port USART; states saved before it was emulated: reset, set up
  // as the games do (x16, 8 bits, no parity, 1 stop: 4E), with their command
  if (Result::OKAY == SaveState->FindBlock("Model 3 UART"))
  {
    m_uart.LoadState(SaveState, "Model 3 UART");
    if (Result::OKAY == SaveState->FindBlock("Model 3 UART clock"))
      SaveState->Read(m_uartClockFrac);
  }
  else
  {
    m_uart.Reset();
    m_uart.WriteCTS(0);
    m_uart.WriteControl(0x4E);
    m_uart.WriteControl(midiCtrlPort);
    m_uartClockFrac = 0;
  }

  // The sound IRQ starts held clear (see Write8): a state saved just after a
  // byte was written, its handler polling for the IRQ to clear, carries on
  // (the hold isn't saved); otherwise the IRQ just comes a moment later
  m_holdSoundIRQ = true;
  m_soundWriteCycle = ppc_total_cycles();
  UpdateSoundIRQ();
}

void CModel3::SaveNVRAM(CBlockFile *NVRAM)
{
  // SoloLink: the COMM ID goes to the file as it was
  if (s_soloCommOld >= 0)
    SoloCommId(EEPROM.Words(), backupRAM, s_soloCommOld);

  // Load EEPROM
  EEPROM.SaveState(NVRAM);

  // Save backup RAM
  NVRAM->NewBlock("Backup RAM", __FILE__);
  NVRAM->Write(backupRAM, 0x20000);
  if (s_soloCommOld >= 0)
    SoloCommId(EEPROM.Words(), backupRAM, g_commWant);
}

void CModel3::LoadNVRAM(CBlockFile *NVRAM)
{
  // Load EEPROM
  EEPROM.LoadState(NVRAM);

  // Load backup RAM
  if (Result::OKAY != NVRAM->FindBlock("Backup RAM"))
  {
    ErrorLog("Unable to load Model 3 backup RAM. NVRAM file is corrupt.");
    return;
  }
  NVRAM->Read(backupRAM, 0x20000);
  if (g_commWant >= 0)
    s_soloCommOld = SoloCommId(EEPROM.Words(), backupRAM, g_commWant);
}

void CModel3::ClearNVRAM(void)
{
  memset(backupRAM, 0, 0x20000);
  EEPROM.Clear();
}

// Milliseconds on a clock that only ever goes forward. For measuring intervals.
static UINT32 GetTicks(void)
{
  return UINT32(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

void CModel3::RunFrame(void)
{
  UINT32 start = GetTicks();

  // See if currently running multi-threaded
  if (m_multiThreaded)
  {
    // If so, check all threads are up and running
    if (!StartThreads())
      return;

    // Wake threads for PPC main board (if multi-threading GPU), sound board (if sync'd), drive board and billboard (if attached) so they can process a frame
    if (m_gpuMultiThreaded)
      ppcBrdThreadSync.Post();
    if (syncSndBrdThread)
      sndBrdThreadSync.Post();
    if (DriveBoard->IsAttached())
      drvBrdThreadSync.Post();
    if (BillBoard->IsAttached())
      bilBrdThreadSync.Post();

    // If not multi-threading GPU, then run PPC main board for a frame and sync GPUs now in this thread
    if (!m_gpuMultiThreaded)
    {
      RunMainBoardFrame();
      SyncGPUs();
    }

    // Render frame
    RenderFrame();

    // Wait for PPC main board, sound board, drive board and billboard threads to finish their work (if they are running and haven't finished already)
    {
      std::unique_lock<std::mutex> lock(notifyLock);
      while ((m_gpuMultiThreaded      && !ppcBrdThreadDone) ||
             (syncSndBrdThread        && !sndBrdThreadDone) ||
             (DriveBoard->IsAttached() && !drvBrdThreadDone) ||
             (BillBoard->IsAttached()  && !bilBrdThreadDone))
      {
        notifySync.wait(lock);
      }
      ppcBrdThreadDone = false;
      sndBrdThreadDone = false;
      drvBrdThreadDone = false;
      bilBrdThreadDone = false;
    }

    // If multi-threading GPU, then sync GPUs last while PPC main board thread is waiting
    if (m_gpuMultiThreaded)
      SyncGPUs();

    if (NetBoard->IsRunning() && m_config["SimulateNet"].ValueAs<bool>())
        RunNetBoardFrame();
  }
  else
  {
    // If not multi-threaded, then just process and render a single frame for PPC main board, sound board and drive board in turn in this thread
    RunMainBoardFrame();
    SyncGPUs();
    RenderFrame();
    RunSoundBoardFrame();
    if (DriveBoard->IsAttached())
      RunDriveBoardFrame();
    if (BillBoard->IsAttached())
      RunBillBoardFrame();
    if (NetBoard->IsRunning())
      RunNetBoardFrame();
  }

  timings.frameTicks = GetTicks() - start;
  // Frame counter
  timings.frameId++;
}

static unsigned GetCPUClockFrequencyInHz(const Game &game, Util::Config::Node &config)
{
  unsigned mhz = config["PowerPCFrequency"].ValueAsDefault<unsigned>(0);
  if (!mhz)
  {
    if (game.stepping == Game::Stepping::MODEL3_1_0)
    {
      mhz = 66;
    }
    else if (game.stepping == Game::Stepping::MODEL3_1_5)
    {
      mhz = 100;
    }
    else  // 2.x
    {
      mhz = 166;
    }
  }
  return mhz * 1000000;
}

// 11/20 satellite clone (Stream/Satellite.h): before every frame, make our link records match the node
// we follow. On a switch: our node number and the record pointers the link code set up at link time
// (0x6D3EC / 0x6D6E4); the received records are refreshed by sequence (+0x58), so clear those to take the
// next ones whatever they are. With SatelliteMirror, our own link block 0x140100 is the followed node's.
// 12/12 desync recorder: the link record our own game made for a frame must be the one the followed node sent for
// that frame. The block holds the last 4 records (0x200 bytes each, from +0x100; +0xDC of a record is its number),
// our RAM has the one being made at 0x140200: before a frame it is what the node sends with the next number. We keep
// our last records by that number and compare when the node's arrive; the
// first differences go to a file of their own (desync_<date>_<time>.txt, never overwritten) with both records.
static void SatelliteCloneCompare(const UINT8 *ram)
{
	SatCloneState &c = g_satClone;
	enum { kWords = 0x130 / 4, kHist = 64, kMaxLines = 2000 };   // (+0x128: the countdown timers; from +0x130 on the name / avatar / bot mark / input record)
	static UINT32 hist[kHist][kWords];
	static UINT32 histId[kHist];
	static bool histOn[kHist];
	static unsigned histPos = 0;
	static UINT32 lastCompared = 0;
	static FILE *f = nullptr;
	static unsigned lines = 0, badRun = 0, goodTotal = 0;
	const UINT32 *own = (const UINT32 *) &ram[0x140200];
	const unsigned last = (histPos + kHist - 1) % kHist;
	if (own[0xDC / 4] && (!histOn[last] || histId[last] != own[0xDC / 4] + 1))
	{
		memcpy(hist[histPos], own, sizeof(hist[0]));
		histId[histPos] = own[0xDC / 4] + 1;
		histOn[histPos] = true;
		histPos = (histPos + 1) % kHist;
	}
	if (!c.havePacket || c.mirror)
		return;
	for (int e = 3; e >= 0; e--)   // (oldest first)
	{
		const UINT32 *rec = &c.packet[(0x100 + e * 0x200) / 4];
		const UINT32 id = rec[0xDC / 4];
		if (!id || (INT32) (id - lastCompared) <= 0)
			continue;
		int at = -1;
		for (int i = 0; i < kHist; i++)
			if (histOn[i] && histId[i] == id)
				at = i;
		if (at < 0)
			continue;
		lastCompared = id;
		unsigned nDiff = 0, first[12];
		for (unsigned w = 0; w < kWords; w++)
			if (hist[at][w] != rec[w] && w != 0xD8 / 4 && w != 0xDC / 4)   // (the record's own counters)
			{
				if (nDiff < 12) first[nDiff] = w;
				nDiff++;
			}
		if (!nDiff)
		{
			goodTotal++;
			badRun = 0;
			continue;
		}
		badRun++;
		// (a button bit can be a frame apart for a moment: only differences that stay are a game out of step)
		if (badRun < 8 || lines >= kMaxLines)
			continue;
		if (!f)
		{
			char name[64];
			time_t t = time(nullptr);
			strftime(name, sizeof(name), "desync_%Y%m%d_%H%M%S.txt", localtime(&t));
			f = fopen(name, "w");
			if (!f) { lines = kMaxLines; return; }
			printf("[Netlink] Client: our game and the host's differ - recorded in %s\n", name);
			fprintf(f, "node %d of %d, area %u, frame %u, %u records compared equal before this\n", c.node, c.numMachines, (unsigned) ram[0x10402D ^ 3], g_ppcTraceFrame, goodTotal);
			for (int pass = 0; pass < 2; pass++)
			{
				const UINT32 *b = pass ? rec : hist[at];
				fprintf(f, "%s record %08X:\n", pass ? "node's" : "our", id);
				for (unsigned w = 0; w < kWords; w++)
					fprintf(f, "%s%08X%s", (w % 8) ? " " : (w ? "\n " : " "), b[w], w + 1 == kWords ? "\n" : "");
			}
		}
		fprintf(f, "f=%u rec=%08X area=%u st%u m%08X run=%u equal=%u diff=%u:", g_ppcTraceFrame, id, (unsigned) ram[0x10402D ^ 3], (unsigned) ram[0x140104 ^ 3], *(const UINT32 *) &ram[0x140128], badRun, goodTotal, nDiff);
		for (unsigned i = 0; i < nDiff && i < 12; i++)
			fprintf(f, " %03X:%08X/%08X", first[i] * 4, hist[at][first[i]], rec[first[i]]);
		fprintf(f, "\n");
		fflush(f);
		lines++;
	}
}

static void SatelliteCloneApply(UINT8 *ram)
{
	SatCloneState &c = g_satClone;
	const int n = c.numMachines, me = c.node;
	if (me < 1 || n < 2 || me > n)
		return;
	{
		// satclone.txt: our own link block vs the followed node's (state +4, flags +8, mask +0x28, seq +0x58),
		// every change - the clone must stay in step with the node it follows
		static FILE *f = fopen("satclone.txt", "w");
		static UINT32 prev[8] = {};
		const UINT32 *own = (const UINT32 *) &ram[0x140100];
		UINT32 cur[8] = { own[1] >> 24, own[2] & 0xFFFF, own[0x28 / 4], 0,
		                  c.havePacket ? c.packet[1] >> 24 : 0, c.havePacket ? c.packet[2] & 0xFFFF : 0, c.havePacket ? c.packet[0x28 / 4] : 0, (UINT32) me };
		if (f && memcmp(cur, prev, sizeof(cur)) != 0)
		{
			fprintf(f, "f=%u node=%u area=%u c0=%08X c1C=%08X/%08X %08X | ours st%u f%04X m%08X seq%08X | node st%u f%04X m%08X seq%08X\n", g_ppcTraceFrame, cur[7],
			        (unsigned) ram[0x10402D ^ 3], own[0], own[0x1C / 4], c.havePacket ? c.packet[0] : 0, c.havePacket ? c.packet[0x1C / 4] : 0, cur[0], cur[1], cur[2], own[0x58 / 4], cur[4], cur[5], cur[6], c.havePacket ? c.packet[0x58 / 4] : 0);
			fflush(f);
			memcpy(prev, cur, sizeof(cur));
		}
	}
	SatelliteCloneCompare(ram);
	if (c.switched && ram[0x10065A ^ 3] == n)
	{
		c.switched = false;
		auto rec = [&](int node) { return 0x150400u + (UINT32) (((n - 1 + me - node) % n + n) % n) * 0x300u; };
		ram[0x10065B ^ 3] = (UINT8) me;
		if (c.havePacket)                                                      // our link sequence (0x140048, +1 a frame into
			*(UINT32 *) &ram[0x140048] = c.packet[0x58 / 4];                   // block +0x58, 0x6D9DC) is the followed node's
		*(UINT32 *) &ram[0x104024] = 0x1A0000u + (UINT32) (me - 1) * 0x4000u;   // my Rob (SDA -0x3FDC, 0x11C3C / 0x513D4)
		*(UINT32 *) &ram[0x106008] = 0x106DFEu + (UINT32) me * 2u;             // SDA -0x1FF8 (0x11C64)
		UINT32 cam = *(const UINT32 *) &ram[0x104150] & 0x7FFFFF;              // the camera follows player cam+0x4A (set from 0x10065B - 1
		if (cam >= 0x100000 && cam < 0x7FF000)                                // only at an area's start, 0x4B428)
			ram[(cam + 0x4A) ^ 3] = (UINT8) (me - 1);
		*(UINT32 *) &ram[0x140004] = rec(me);
		*(UINT32 *) &ram[0x140008] = rec(me);
		*(UINT32 *) &ram[0x14000C] = rec(1);
		for (int node = 1; node <= n; node++)
			*(UINT32 *) &ram[0x150060 + 4 * node] = rec(node);
		for (int i = 0; i < n; i++)
			*(UINT32 *) &ram[0x152000 + i * 0x900 + 0x58] = 0;
	}
	for (int k = 1; k <= 8; k++)
	{
		c.hp[k] = (INT16) *(const UINT16 *) &ram[(0x1A0000 + (k - 1) * 0x4000 + 0x3F02) ^ 2];
		c.robOn[k] = (*(const UINT32 *) &ram[0x1A0000 + (k - 1) * 0x4000] & 1) != 0;
	}
	// 11/21 (owner): an area / stage change (LOADING...: no player on the field, or the passage area 36) - CloneChoose
	// then follows the lowest-numbered node of the game.
	{
		bool anyOn = false;
		for (int k = 1; k <= 8; k++) anyOn = anyOn || c.robOn[k];
		c.loadingNow = ram[0x140104 ^ 3] == 4 && (!anyOn || ram[0x10402D ^ 3] == SPIKEOUT_AREA_GATE_PASSAGE);
	}
	if ((c.mirror || c.mirrorOnce) && c.havePacket)
	{
		c.mirrorOnce = false;
		memcpy(&ram[0x140100], c.packet, 0x900);
	}
	c.inpIdx[0] = c.inpIdx[1] = c.inpIdx[2] = 0;
}

void CModel3::RunPPC(unsigned cycles)
{
  ppc_execute(cycles);
  {	// TEMP 12/21: where the game hangs
    static const bool on = DevEnv("PONMI_THRBOT") != nullptr; static UINT32 lf = 0; static int same = 0;
    if (on)
    {
      if (g_ppcTraceFrame != lf) { lf = g_ppcTraceFrame; same = 0; }
      else if (++same >= 200 && same < 240)
      {
        printf("HANG f%u pc=%08X lr=%08X", lf, ppc_get_pc(), ppc_get_lr());
        for (int k = 0; k < 32; k++) printf(" r%d=%X", k, ppc_get_gpr(k));
        printf("\n");
        if (same == 200)
        {
          const UINT32 sp = ppc_get_gpr(1); printf("HANGSTACK");
          for (UINT32 q = sp & ~3u; q < sp + 0x300 && q < 0x800000; q += 4) printf(" %X", *(UINT32 *) &ram[q]);
          printf("\n"); FILE *f = fopen("hang_ram.bin", "wb"); if (f) { fwrite(ram, 1, 0x800000, f); fclose(f); }
        }
        fflush(stdout);
      }
    }
  }

  // The MIDI port USART's clock: 16 x 31.25 kbaud (the games set the 8251's x16
  // mode, 4E), as MAME's Model 2 (the same uPD71051 to the SCSP)
  static constexpr UINT64 UART_CLOCK = 500000;

  m_uartClockFrac += UINT64(cycles) * UART_CLOCK;

  const unsigned clocks = unsigned(m_uartClockFrac / m_ppcHz);

  m_uartClockFrac %= m_ppcHz;

  if (clocks) {
    m_uart.Clock(clocks);
  }

  // PowerPC cycles the sound IRQ stays clear after a byte is written (see Write8)
  static constexpr UINT64 SOUND_IRQ_HOLD_CYCLES = 1000;

  if (m_holdSoundIRQ && ppc_total_cycles() - m_soundWriteCycle >= SOUND_IRQ_HOLD_CYCLES) {
    m_holdSoundIRQ = false;
    UpdateSoundIRQ();
  }
}

// The sound interrupt is the USART's TxRDY (transmitter enabled, its buffer
// empty: ready for the next byte) or RxRDY
void CModel3::UpdateSoundIRQ()
{
  if ((m_uart.TxRdy() || m_uart.RxRdy()) && !m_holdSoundIRQ) {
    IRQ.Assert(0x40);
  }
  else {
    IRQ.Deassert(0x40);
  }
}

static constexpr double REFRESH_RATE_HZ = 57.524160;

void CModel3::RunMainBoardFrame(void)
{
	UINT32 start = GetTicks();
	if (g_satClone.on) SatelliteCloneApply(ram);
	if (g_satView.on) g_satView.inGame = ram[0x140104 ^ 3] == 4;
	// 12/01 (owner: P1 game over, no continue, joins again -> P2-P8 costumes garbled on P1's screen only): the costume
	// upload de-dup (11/11, LASTTEX[slot] = 8 words at 0x3C24, node-local) still said "sent" after this cabinet had left
	// the game, but the title / attract / character select had drawn over those texture places meanwhile. While this
	// cabinet is not in a game (own link state != 4) the record is emptied, so a (re)join sends every costume again.
	if (m_game.name == "spikeofe" && g_spikeofe8task && ram[0x140104 ^ 3] != 4)
		memset(&ram[0x3C24], 0, 8 * 4);
	if (m_game.name == "spikeofe") { const int m8 = ram[0x104008 ^ 3], m9 = ram[0x104009 ^ 3]; 
	  const bool hold8 = ((m8 == 5 && m9 == 2) || (m8 == 6 && m9 == 0) || (m8 == 7 && m9 == 1)) && g_sel8On;	// 05 02: the close-up when joining a game that runs TileGen.SetSel8Hold(hold8);
	  { static const bool vd = DevEnv("PONMI_VDUMP") != nullptr; static int n = 0; static bool was = false; if (m8 == 5 && m9 == 3) was = true;	// TEMP dev: the 2D memory and the RAM after joining, every 40 frames
	    if (vd && was && n < 45 && g_ppcTraceFrame % 40 == 0) { char nm[64]; snprintf(nm, sizeof(nm), "vd_%02d.bin", n); if (FILE *f = fopen(nm, "wb")) { fwrite(TileGen.SatVRAM(), 1, 0x120000, f); fwrite(TileGen.SatRegs(), 4, 64, f); fwrite(ram, 1, 0x200000, f); fclose(f); } printf("vd %d: mode %d %d link %d\n", n++, m8, m9, ram[0x140104 ^ 3]); } }
	  { static int l8 = -1; const int now = m8 << 16 | m9 << 8 | ram[0x140104 ^ 3]; if (DevEnv("PONMI_SELLOG") && now != l8) { l8 = now; if (FILE *f = fopen("sel8log.txt", "a")) { fprintf(f, "%u mode %d %d link %d sel8 %d cell %d body %d sb %d\n", g_ppcTraceFrame, m8, m9, ram[0x140104 ^ 3], (int) g_sel8On, g_sel8Cell, ram[(0x1A3F00) ^ 3], (int) g_sbSlot[0]); fclose(f); } } }
	  TileGen.SetCharSel(hold8 || (m8 == 5 && (m9 == 1 || m9 == 4 || m9 == 5))); TileGen.SetA88(ram[0x10402C ^ 3] == 7 && ram[0x10402D ^ 3] == 88); TileGen.SetGateMode((m8 == 6 && m9 == 0) || (m8 == 7 && (m9 == 1 || m9 == 8 || m9 == 9)), (m8 == 6 && m9 == 0) || (m8 == 7 && (m9 == 1 || m9 == 8)));   // 12/01 (owner): the gate before a game -> title_gate.png   // 12/01 (owner): character select (05 01 / 05 04 / 05 05, logged) -> CharSel.png
	  TileGen.SetTitle(m8 != 3 ? -1 : (m9 >= 1 && m9 <= 7) ? 0 : ((m9 >= 9 && m9 <= 0x0C) || (m9 >= 0x0E && m9 <= 0x10)) ? 1 : -1); }   // the attract loop (03 00-03 11, logged): 03 01-03 07 TEAM SPIKEOUT PRESENTS (faded in from red / out to black by the colour offset), 03 09-03 0C and 03 0E-03 10 SPIKEOUT FINAL EDITION (twice a loop) -> title_yellow.png; only while layer 2 is on and above the 3D   // 12/01 (owner): TEAM SPIKEOUT PRESENTS -> title_white.png (03 03; 03 01 = the red / white screen before it, owner: red too)
	if (g_satView.on && g_satView.inGame && m_config["SatelliteFontDump"].ValueAsDefault<bool>(false))
	{
		// 11/20 debug: the tile generator's VRAM / registers once, 20 s into a game (tilegen_dump.bin)
		static unsigned inGameFrames = 0;
		if (++inGameFrames == 1200)
		{
			FILE *f = fopen("tilegen_dump.bin", "wb");
			if (f)
			{
				fwrite(TileGen.SatVRAM(), 1, 0x120000, f);
				fwrite(TileGen.SatRegs(), 4, 64, f);
				fclose(f);
			}
		}
	}
	g_satInRec = SatInputRecord();   // 11/20: this frame's input reads, for the satellite clone
	m_testFrame++;
	g_ppcTraceFrame = m_testFrame;
	if (g_spikeoutAIProfile) SpikeoutAIProfFrame(ram);   // 11/23 AIProfile
	if (g_spikeoutScenarioLog) SpikeoutScenarioLog(ram);
	if (g_spikeoutItemLog) SpikeoutItemLog(ram);
	if (ArenaTick(ram)) g_fn.ok = false;   // 12/23: the bots' floor map is made again
	if (g_sbChars) SBPreload(crom);
	SpikeoutSBCharsTick(ram);   // 12/20 SBChars
	// 12/27 (owner): the picture effects that follow the stage. 12/29: the stage's script switches the rain on and off (sound 11 of the
	// surroundings, the steps on wet ground: a bit in the word at +0x35C)
	const UINT32 surround = *(const UINT32 *) &ram[0x10413C];
	const bool rain = surround >= 0x100000 && surround < 0x7FF000 && !(surround & 3) && (*(const UINT32 *) &ram[surround + 0x35C] & 0x00100000);
	SetEffectStage(ram[0x10402C ^ 3], ram[0x10402D ^ 3], rain);
	// 12/27: the very first run, no NVRAM file yet: the game sets its memory up as SINGLE. Once that is there it gets our COMM ID, and
	// the game starts again with it (Main.cpp)
	if (g_commWant >= 0 && s_soloCommOld < 0)
	{
		static int there = 0;
		const UINT16 *e = EEPROM.Words();
		there = e[0] == 0x4D33 && e[1] == 0x5345 && e[2] == 0x4741 ? there + 1 : 0;
		if (there >= 120)
		{
			s_soloCommOld = SoloCommId(EEPROM.Words(), backupRAM, g_commWant);
			if (s_soloCommOld >= 0 && s_soloCommOld != g_commWant) { g_spkResetWanted = true; InfoLog("SoloLink: new NVRAM, COMM ID %d -> %d, the game starts again.", s_soloCommOld, g_commWant); }
		}
	}
	if (m_game.name == "spikeofe") SpikeoutSelfDownTick(ram, Inputs && Inputs->start[0] && Inputs->start[0]->value != 0);   // 12/13 (owner): Start held 5 s -> own player down
	SpikeoutP1StateTick(ram);   // bot cabinets mark their link record, so the bots can tell a started human (bots must not start a game on their own)
	SpikeoutSessionTick(ram);   // 11/17: the games in the link, for the lobby / Discord
	if (g_floorDump && SpikeoutFloorDumpDue(ram))
	{
		// 11/13 FloorDump: every cabinet writes the same link-synced moment (sync counter 0x1000A8)
		UINT32 sync = *(const UINT32 *) &ram[0x1000A8];
		char path[64]; snprintf(path, sizeof(path), "floordump_%u.bin", g_floorDumpTarget);
		FILE *f = fopen(path, "wb");
		if (f)
		{
			auto sec = [f](const char *name, const void *p, uint32_t len) {
				char n[8] = {}; strncpy(n, name, 8); fwrite(n, 1, 8, f); fwrite(&len, 4, 1, f); fwrite(p, 1, len, f);
			};
			char meta[256];
			int ml = snprintf(meta, sizeof(meta), "node=%u frame=%u sync=%u target=%u localRob=%08X mask=%08X\n",
				(unsigned) ram[0x10065B ^ 3], m_testFrame, sync, g_floorDumpTarget, *(const UINT32 *) &ram[0x104024], *(const UINT32 *) &ram[0x14002C]);
			fwrite("FDMP0001", 1, 8, f);
			sec("META", meta, (uint32_t) ml);
			sec("RAM", ram, 0x800000);				// host order: word access as is, bytes at a^3
			sec("TASKSHD", g_taskShadow, sizeof(g_taskShadow));
			GPU.DumpRaw(f);
			fclose(f);
		}
	}
	g_spikeoutCrom = crom; g_spikeoutCromBank = cromBank; g_spikeoutRam = ram;   // for the gate readers (01 runs no AI)
	if (g_spikeoutGateLog) { SpikeoutGateLog(ram); SpikeoutGateDump(ram); SpikeoutGateWorkDump(ram); }   // diagnostic: area-clear flags + the whole gate work area
	if (g_spikeoutCpicLog) SpikeoutCpicLog(ram, m_testFrame);   // 11/15: texture cache use / "[CPM]: No idle cpic." -> cpiclog.txt
	for (const auto &e : m_testPokes)
	{
		if (m_testFrame >= e.startFrame && m_testFrame <= e.endFrame)
			ram[e.reg ^ 3] = e.mask;
	}
	if (g_atkLog)   // 12/03 AtkLog: the HP before this frame; = 2 and not linked: put back to the most seen
	{
		static int top[8];
		for (unsigned p = 0; p < 8; p++)
		{
			const UINT32 pr = 0x1A0000 + p * 0x4000;
			int hp = (*(const UINT32 *) &ram[pr] & 1) ? (short) *(const UINT16 *) &ram[(pr + 0x3F02) ^ 2] : 0;
			if (hp > top[p]) top[p] = hp;
			if (g_atkLog == 2 && !m_runNetBoard && p < 4 && p < ram[0x10065A ^ 3] && hp > 0 && hp < top[p] && !SpikeoutAttract(ram)) { hp = top[p]; *(UINT16 *) &ram[(pr + 0x3F02) ^ 2] = (UINT16) hp; }
			g_atkHp[p] = hp;
		}
	}
	if (g_spikeoutP1Invincible && !SpikeoutAttract(ram) && (*(const UINT32 *) &ram[0x1A0000] & 1))
		*(UINT16 *) &ram[(0x1A0000 + 0x3F22) ^ 2] = 0xD8;   // the game's own spawn invincibility (0x1E85C), ticks down at 0x1E384
	// 11/23 (owner): SpikeJr=1 - a player who picked Spike becomes Spike Jr. Same as the owner's cheat (Rob +0x3F00
	// word 0x000001C2 Spike -> 0x040001C2 Jr), but only the character byte is changed, not the HP. Every live player
	// slot 0-7 (Rob 0x1A0000 + slot x 0x4000) with character 0 gets 4, once a frame, outside the demo. Every cabinet
	// sets all 8 slots in its own RAM, so it MUST be on on all cabinets (Jr moves differently: inputs would desync).
	// 11/27 (owner: "with Spike's HP 450 kept, write NORAH's number into the HP address during the game" = their cheat):
	// ForceCharP1 = N (0 = off; NORAH = 94 = 0x5E, the cheat value 1577058754 = 0x5E0001C2): player 1 (Rob 0x1A0000)
	// +0x3F00 = (N << 24) | 0x1C2 - the character byte N and HP 450. For one cabinet alone (00): others would differ.
	// 11/27 (owner: "wait until the character appears, wait until an enemy hits you"): the writing starts only after
	// player 1 is on the field and its HP has gone down once (the first hit); it stops when player 1 leaves the field.
	if (g_spikeoutForceCharP1)
	{
		static bool s_forceOn = false;
		const bool live = !SpikeoutAttract(ram) && (*(const UINT32 *) &ram[0x1A0000] & 1);
		if (!live) s_forceOn = false;
		else
		{
			// 11/27 (owner: "write it now"): a file forcechar_now.txt in the working folder = write it on this frame
			// (checked every 15 frames, the file is deleted), whether or not the hit has come
			static unsigned s_nowTick = 0;
			if (++s_nowTick % 15 == 0)
			{
				if (FILE *nf = fopen("forcechar_now.txt", "r"))
				{
					fclose(nf); remove("forcechar_now.txt");
					*(UINT32 *) &ram[0x1A3F00] = ((UINT32) g_spikeoutForceCharP1 << 24) | 0x1C2;
					s_forceOn = true;
					printf("ForceCharP1: written now (%08X)\n", ((UINT32) g_spikeoutForceCharP1 << 24) | 0x1C2);
				}
			}
			const int hp = (short) *(const UINT16 *) &ram[(0x1A0000 + 0x3F02) ^ 2];
			// once (owner: "no need to write every frame"): on the first hit, then not again until player 1 leaves
			if (!s_forceOn && hp > 0 && hp < 0x1C2)
			{
				s_forceOn = true;
				*(UINT32 *) &ram[0x1A3F00] = ((UINT32) g_spikeoutForceCharP1 << 24) | 0x1C2;
			}
		}
	}
	if (!g_spikeoutSpikeJr)	// 12/29: who picked Spike Jr. (SpikeoutSBCharsTick; 4 = he is)
	{
		if (g_sbChars && !SpikeoutAttract(ram) && ram[0x104008 ^ 3] != 5)
			for (unsigned s = 0; s < 8; s++)
			{
				const UINT32 r = 0x1A0000 + s * 0x4000;
				if (ram[(0x0FE8 + s) ^ 3] == 4 && (*(const UINT32 *) &ram[r] & 1) && !(*(const UINT32 *) &ram[r] & 2) && ram[(r + 0x3F00) ^ 3] == 0) ram[(r + 0x3F00) ^ 3] = 4;
			}
	}
	else if (!SpikeoutAttract(ram))
	{
		for (unsigned s = 0; s < 8; s++)
		{
			const UINT32 r = 0x1A0000 + s * 0x4000;
			if ((*(const UINT32 *) &ram[r] & 1) && ram[(r + 0x3F00) ^ 3] == 0)
				ram[(r + 0x3F00) ^ 3] = g_spikeoutJrChar;
		}
	}
	// 11/26 (owner): PlayerJumpMul=X (1.0-6.0, 11/26 owner: was 1.0-2.0) - the players jump X times as high. A jump is velocity-driven (DownLog,
	// motion 622: Vy +0x20 0.131 on the first frame, - 0.005 a frame, y up 1.77), so on the frame a player's mot_kind
	// has jump 0x00080000 and Vy turns > 0 (the take-off), Vy is multiplied by sqrt(X) once (height ~ Vy^2). "Was going up" is kept in
	// the game's RAM (0xDC0 + slot, in the unused trace vector), so a save state / netlink state carries it and every
	// cabinet does it on the same frame. All player slots (the same on every cabinet): MUST be the same everywhere.
	if (g_spikeoutJumpMul != 1.0f && !SpikeoutAttract(ram))
	{
		const unsigned pc = ram[0x10065A ^ 3];
		const unsigned np = (pc >= 1 && pc <= 8) ? pc : 4;
		for (unsigned s = 0; s < np; s++)
		{
			const UINT32 r = 0x1A0000 + s * 0x4000;
			// the take-off: in a jump and moving up, the first such frame (the jump bit is on already in the crouch before it,
			// motion 1063 with Vy 0, so its own edge is too early)
			float *vy = (float *) &ram[r + 0x20];
			const bool up = (*(const UINT32 *) &ram[r] & 1) && (*(const UINT32 *) &ram[r + 0x44] & 0x00080000u) && *vy > 0.0f;
			UINT8 &was = ram[(0xDC0 + s) ^ 3];
			if (up && !was) *vy *= sqrtf(g_spikeoutJumpMul);
			was = up ? 1 : 0;
		}
	}
	// Per-player timers (time-out = game over): 0x1062B0 (4 players) / 0x106E00 with the 8-player patch (T8 in
	// phase2.py), ticked once a frame at 0x5B604, shown as value>>6 seconds, 0x18FF = 99 (0x5CB64), link-synced.
	// The FixTimer ini switch was removed on 11/16. 11/16 later (owner): with 5 or more players in the game the timers
	// are held at 99; with 4 or fewer they count down as in the original. The count is the in-game mask 0x140128 (the
	// same word the 5-8 player heal / damage caves count; the same on every node, so all nodes hold or run together).
	// Zero means "not started", so it is left alone.
	// 11/17 (owner): TimerStop=1 in the ini holds them with 4 or fewer players as well (someone in the game). The timers
	// are link-synced, so it must be the same on every cabinet.
	if (g_spikeofe8task)
	{
		UINT32 inGame = *(const UINT32 *) &ram[0x140128];
		// 11/21 (owner): the satellite clone always holds them (it timed out to a game over; it sends nothing that
		// counts for the others, so this does not touch the link). Timers that are 0 (not started) stay 0.
		// 12/12: not a NETLINK player's clone - its node counts them down (4 or fewer players) and times out; held here,
		// the client showed 99 for ever and went out of step with the host when a timer ran out there.
		const bool spectatorClone = g_satClone.on && !(NetlinkClientOn() && !NetlinkClientIsWatch());
		if (__builtin_popcount(inGame) >= 5 || (g_spikeoutTimerStop && inGame != 0) || spectatorClone)
		{
			for (unsigned i = 0; i < 8; i++)
			{
				UINT16 *t = (UINT16 *) &ram[(0x106E00 + i * 2) ^ 2];
				if (*t) *t = 0x18FF;   // 12/06 (owner): held at 99 (99 << 6 | 0x3F; 11/25-12/06 it was 0x087F = 33)
			}
		}
	}

	/* Per-player stat dump (StateTrace=1): every 60 frames, dump each slot's Rob combat-stat
	   region (0x1A0000+slot*0x4000 + 0x3F00..0x3F80) and relocated save record
	   (0x160008+slot*0x28). Diffing slots 0-3 vs 4-7 after an all-8 session reveals which field
	   holds the special-attack stock, defeated-enemy count and score so slots 4-7 can be fixed. */
	if (g_ppcStateTrace)
	{
		static FILE *sdf = NULL;
		if (!sdf) sdf = fopen("statdump.txt", "w");
		if (sdf && (m_testFrame % 60) == 0)
		{
			for (int s = 0; s < 8; s++)
			{
				UINT32 rob = 0x1A0000 + s * 0x4000;
				UINT32 rec = 0x160008 + s * 0x28;
				fprintf(sdf, "f=%u slot=%d rob3F00=", m_testFrame, s);
				for (int o = 0x3F00; o < 0x3F80; o++) fprintf(sdf, "%02X", ram[(rob + o) ^ 3]);
				fprintf(sdf, " rec=");
				for (int o = 0; o < 0x28; o++) fprintf(sdf, "%02X", ram[(rec + o) ^ 3]);
				fprintf(sdf, "\n");
			}
			fflush(sdf);
		}
	}


	/*
   * Compute display timings. Refresh rate is 57.524160 Hz and we assume frame timing is the same as System 24:
   *
   * - 25 scanlines from /VSYNC high to /BLANK high (top border)
   * - 384 scanlines from /BLANK high to /BLANK low (active display)
   * - 11 scanlines from /BLANK low to /VSYNC low (bottom border)
   * - 4 scanlines from /VSYNC low to /VSYNC high (vertical sync. pulse)
	 *
   * 424 lines total: 384 display and 40 blanking/vsync.
	 */ 
	unsigned ppcCycles		= GetCPUClockFrequencyInHz(m_game, m_config);
	unsigned frameCycles	= (unsigned)((float)ppcCycles / (float)REFRESH_RATE_HZ);

    m_ppcHz = ppcCycles;

	// Tile and palette RAM bus timing: nothing is fetched during vertical blanking
	TileGen.SetCPUClock(ppcCycles);
	TileGen.BeginBusBlanking();
	unsigned lineCycles     = frameCycles / 424;
    unsigned vBlankCycles   = lineCycles * 40;

	// Games will start writing a new frame after the ping-pong buffers have been flipped, which is indicated by the
	// ping-pong status bit. The timing of ping-pong flip is determined by the value of tilegen register 0x08, which
	// is the number of active video lines to display before ping-pong flip occurs. Most games set it to 238 or 239
	// so that ping-pong flip occurs 66% of the frame time after IRQ2, though a few games set it to a higher value.

	// Scale PPC timer ratio according to speed at which the PowerPC is being emulated so that the observed running frequency of the PPC timer
	// registers is more or less correct.  This is needed to get the Virtua Striker 2 series of games running at the right speed (they are
	// too slow otherwise).  Other games appear to not be affected by this ratio so much as their running speed depends more on the timing of
	// the Real3D status bit below.
	ppc_set_timer_ratio(ppc_get_bus_freq_multipler() * 2 * ppcCycles / ppc_get_cycles_per_sec());

	// VBlank
	if (gpusReady)
	{
        TileGen.BeginVBlank();
		GPU.BeginVBlank();
        
		// keep running cycles until IRQ2 is acknowledged
		while (IRQ.ReadIRQEnable() & 0x2 && IRQ.ReadIRQState() & 0x2 && vBlankCycles > 1000)
		{
			RunPPC(1000);
            vBlankCycles -= 1000;
		}

		// The rest of vblank, a line at a time (the USART is clocked with the PowerPC)
		while (vBlankCycles)
		{
			const unsigned cycles = std::min(vBlankCycles, lineCycles);
			RunPPC(cycles);
			vBlankCycles -= cycles;
		}

		IRQ.Assert(0x0D);

		// End VBlank
		GPU.EndVBlank();
		TileGen.EndVBlank();
	}

    auto pingPongFlipLine = TileGen.ReadRegister(0x08);

	// Run the PowerPC for the active display part of the frame
    for (unsigned int i = 0; i < 384; i++)
    {
        if (i == pingPongFlipLine) {
            GPU.FlipPingPongBit();
        }

        if (i == 383) {
            IRQ.Assert(0x02);       // irq2 is asserted at the start of the last line on system24 (as apposed to the end). Lost world won't work without this, the game soft locks. We assume the same here
        }

        if (!g_skipTileDraw)
          TileGen.DrawLine(i);
        TileGen.BeginBusLine(ppc_total_cycles());
        RunPPC(lineCycles);
    }

	// 11/13 IdleSkipLog=1: every 60 frames, how much of the PPC time was idle (skipped) and how many
	// frames the game itself counted as late (byte SDA -0x7ff3 = 0x10000D, +1 in 0x36F58 when the
	// frame-wait saw the counter move by 2 or more = the game's work did not fit in one frame).
	if (g_spikeoutIdleLog)
	{
		static FILE *ilf = nullptr;
		static UINT64 lastSkip = 0;
		static unsigned frames = 0, lateFrames = 0, worstPct = 100;
		static UINT8 lastLate = 0;
		static UINT64 frameStartSkip = 0;
		if (!ilf) { ilf = fopen("idlelog.txt", "w"); lastSkip = frameStartSkip = ppc_get_idle_skipped(); lastLate = ram[0x10000D ^ 3]; }
		UINT64 nowSkip = ppc_get_idle_skipped();
		unsigned pct = (unsigned)((nowSkip - frameStartSkip) * 100 / (frameCycles ? frameCycles : 1));
		if (pct < worstPct) worstPct = pct;				// least idle frame in this window
		frameStartSkip = nowSkip;
		UINT8 late = ram[0x10000D ^ 3];
		lateFrames += (UINT8)(late - lastLate);
		lastLate = late;
		if (++frames >= 60 && ilf)
		{
			fprintf(ilf, "f=%u mhz=%u idle_avg=%u%% idle_min=%u%% late=%u\n", m_testFrame, ppcCycles / 1000000,
				(unsigned)((nowSkip - lastSkip) * 100 / ((UINT64)frameCycles * frames)), worstPct, lateFrames);
			fflush(ilf);
			lastSkip = nowSkip; frames = 0; lateFrames = 0; worstPct = 100;
		}
	}

	timings.ppcTicks = GetTicks() - start;
}

// 11/20 satellite clone: our camera (Stream/Satellite.h SatViewState). The game's view is rebuilt from its camera
// (*(0x104150): eye +0x10, looks at +0x404), ours chases the followed player from behind (Rob +0x35C 3x3 rows,
// +0x380 position); New3D puts "ours x game's^-1" in front of the 3D world. Real3D eye axes: forward, right, down.
// Called where the display list is taken over (SyncGPUs), so camera and picture are of the same frame.
// 11/22 (owner): while a boss is out, the satellite shows the boss - the first one of the boss list (the top row of the
// overlay's boss bars: enemy slots 8-19 in order, live, class Rob +0x73 >= 4, +0x3F00 != 0x26, HP > 0). -1: none.
// 11/22 (owner, 2nd): with several bosses, the next one of the list every 10 s (600 frames), from the top one; the one
// shown is gone (dead / left) -> the top one of the rest at once. Worked out once a frame (camera and HUD agree).
static int SatBossTarget(const UINT8 *ram)
{
	static int cur = -1; static UINT32 since = 0, lastF = 0xFFFFFFFFu;
	if (g_ppcTraceFrame == lastF) return cur;
	lastF = g_ppcTraceFrame;
	int list[12], n = 0;
	for (int slot = 8; slot < 20; slot++)
	{
		const UINT32 r = 0x1A0000 + (UINT32) slot * 0x4000;
		if (!(*(const UINT32 *) &ram[r] & 1) || ram[(r + 0x73) ^ 3] < 4 || ram[(r + 0x3F00) ^ 3] == 0x26) continue;
		if ((INT16) *(const UINT16 *) &ram[(r + 0x3F02) ^ 2] <= 0) continue;
		list[n++] = slot;
	}
	if (n == 0) { cur = -1; return -1; }
	int at = -1;
	for (int i = 0; i < n; i++) if (list[i] == cur) at = i;
	if (at < 0) { cur = list[0]; since = g_ppcTraceFrame; }
	else if (n > 1 && g_ppcTraceFrame - since >= 600u) { cur = list[(at + 1) % n]; since = g_ppcTraceFrame; }
	return cur;
}
float g_satCamDist = 3.5f, g_satCamHeight = 1.5f, g_satCamLook = 0.6f, g_satCamDown = 0.8f;   // 11/25: SatelliteCamDown (1.0 -> 0.8, owner: a little higher)
int g_satCamAxis = 1;   // the character faces -(row 2) (11/20: with +row 2 we saw the face)
// 11/21 (owner): keep the chase camera out of walls - "a wall in the way: go up". The game's wall list (the one the bots
// steer by: *(0x106168)+0x08, per wall +0x0C/+0x18 the ends x y z, +0x24/+0x28 the heights; +0 bit 0x80000000 = off).
// For every wall that the line from the player (Rob y + 0.6) to the wanted camera crosses on the map and that stands
// in that line's height there: raise the camera until the line passes 0.4 over the wall's top. A raise of more than
// 6 (a wall right behind the player, or a tall one): pull the camera in to just in front of that wall instead, at the
// usual height. The glide from one player to another may still go through walls (owner: fine).
static bool SatCamClearWalls(const UINT8 *ram, const float p[3], float de[3])
{
	const UINT32 wh = *(const UINT32 *) &ram[0x106168] & 0x7FFFFF;
	if (wh < 0x10000 || wh + 0x18 > 0x800000) return false;
	const UINT32 wt = *(const UINT32 *) &ram[wh + 0x08] & 0x7FFFFF;
	if (wt < 0x10000 || wt >= 0x800000) return false;
	const float ex = p[1] + 0.6f;                                  // eye of the line: the player's chest
	const float baseY = de[1];
	float needY = de[1], pullT = 2.0f;
	const float dx = de[0] - p[0], dz = de[2] - p[2];
	for (unsigned wid = 0; wid < 2048 && wt + (wid + 1) * 4 <= 0x800000; wid++)
	{
		UINT32 wp = *(const UINT32 *) &ram[wt + wid * 4];
		if (wp == 0xFFFFFFFFu) break;
		wp &= 0x7FFFFF;
		if (wp < 0x10000 || wp + 0x2C > 0x800000) break;
		if (*(const UINT32 *) &ram[wp] & 0x80000000u) continue;   // off
		const float x0 = *(const float *) &ram[wp + 0x0C], y0 = *(const float *) &ram[wp + 0x10], z0 = *(const float *) &ram[wp + 0x14];
		const float x1 = *(const float *) &ram[wp + 0x18], y1 = *(const float *) &ram[wp + 0x1C], z1 = *(const float *) &ram[wp + 0x20];
		const float h0 = *(const float *) &ram[wp + 0x24], h1 = *(const float *) &ram[wp + 0x28];
		if (!(x0 == x0) || !(z0 == z0) || !(x1 == x1) || !(z1 == z1) || !(h0 == h0) || !(h1 == h1)) continue;
		const float wx = x1 - x0, wz = z1 - z0;
		const float den = dx * wz - dz * wx;
		if (std::fabs(den) < 1e-6f) continue;
		const float rx = x0 - p[0], rz = z0 - p[2];
		const float t = (rx * wz - rz * wx) / den;                 // along player -> camera, 0..1
		const float u = (rx * dz - rz * dx) / den;                 // along the wall, 0..1
		if (t <= 0.02f || t > 1.0f || u < 0.0f || u > 1.0f) continue;
		const float bot = y0 + (y1 - y0) * u, top = bot + h0 + (h1 - h0) * u;
		const float lineY = ex + (baseY - ex) * t;
		if (lineY < bot - 0.2f || lineY > top + 0.4f) continue;   // under it (a beam overhead) or already over it
		const float want = ex + (top + 0.4f - ex) / t;            // the camera height that clears this wall
		if (want - baseY > 6.0f) { if (t < pullT) pullT = t; }
		else if (want > needY) needY = want;
	}
	if (pullT <= 1.0f)
	{
		const float k = pullT * 0.85f;                             // just in front of the nearest such wall
		de[0] = p[0] + dx * k; de[2] = p[2] + dz * k;
		return true;
	}
	de[1] = needY;
	return needY > baseY;
}
// 12/05 (owner): on the satellite, the cursor keys (Main.cpp) - left / right: the next / previous target (the players on
// the field of the shown game, then the bosses), up: keep it (locked), down: let go. A target picked without the lock is
// kept for SatelliteInterval (as long as a timed switch would have kept it), then the usual switching goes on; a locked one
// until down. A target that leaves (dead, off the field, beaten): the next one (locked), or back to the usual (not locked).
std::atomic<int> g_satKeyStep{ 0 };   // + right, - left (Main.cpp adds, we take)
std::atomic<int> g_satKeyLock{ 0 };   // 1 up (lock), 2 down (let go)
static int s_satPick = 0;             // 0 none, 1..8 a player (node), 100 + slot a boss
static bool s_satLocked = false;
static UINT32 s_satPickUntil = 0;     // the frame the unlocked pick ends
static int s_satPickFrames = 600;     // SatelliteInterval x 60
static void SatTargets(const UINT8 *ram, int *list, int &n)
{
	n = 0;
	const int nm = std::min(g_satClone.numMachines, 8);
	const int cur = g_satClone.node;
	for (int m = 1; m <= nm; m++)
	{
		if (g_satClone.linkState[m] != 4 || g_satClone.hp[m] <= 0 || !g_satClone.robOn[m]) continue;
		if (cur >= 1 && cur <= 8 && g_satClone.group[m] != g_satClone.group[cur]) continue;
		list[n++] = m;
	}
	for (int slot = 8; slot < 20; slot++)   // the bosses, as SatBossTarget
	{
		const UINT32 r = 0x1A0000 + (UINT32) slot * 0x4000;
		if (!(*(const UINT32 *) &ram[r] & 1) || ram[(r + 0x73) ^ 3] < 4 || ram[(r + 0x3F00) ^ 3] == 0x26) continue;
		if ((INT16) *(const UINT16 *) &ram[(r + 0x3F02) ^ 2] <= 0) continue;
		list[n++] = 100 + slot;
	}
}
// the target this frame: -1 = the usual (the shown player / the auto boss), else a player node (1..8) or 100 + boss slot
static int SatPickUpdate(const UINT8 *ram, int usual)
{
	int list[32], n = 0;
	SatTargets(ram, list, n);
	auto has = [&](int t) { for (int i = 0; i < n; i++) if (list[i] == t) return i; return -1; };
	const int step = g_satKeyStep.exchange(0);
	const int lk = g_satKeyLock.exchange(0);
	if (lk == 1 || step != 0)
	{
		if (!s_satPick) s_satPick = usual;   // up / a step starts from what is shown now
	}
	if (s_satPick && has(s_satPick) < 0)    // gone
	{
		if (s_satLocked && n > 0)
			s_satPick = list[0];
		else { s_satPick = 0; s_satLocked = false; }
	}
	if (step != 0 && n > 0)
	{
		int at = has(s_satPick);
		at = at < 0 ? (step > 0 ? 0 : n - 1) : ((at + (step > 0 ? 1 : n - 1)) % n);
		s_satPick = list[at];
		s_satPickUntil = g_ppcTraceFrame + (UINT32) s_satPickFrames;
		printf("[Satellite] Target: %s %d%s\n", s_satPick >= 100 ? "boss slot" : "player", s_satPick >= 100 ? s_satPick - 100 : s_satPick, s_satLocked ? " (locked)" : "");
	}
	if (lk == 1 && s_satPick) { s_satLocked = true; printf("[Satellite] Target locked\n"); }
	if (lk == 2) { s_satLocked = false; s_satPick = 0; printf("[Satellite] Target: the usual switching\n"); }
	if (s_satPick && !s_satLocked && s_satPickFrames > 0 && (INT32) (g_ppcTraceFrame - s_satPickUntil) >= 0)
		s_satPick = 0;                      // the unlocked pick has had its time
	g_satClone.manualHold = s_satPick >= 1 && s_satPick <= 8;
	if (g_satClone.manualHold)
		g_satClone.view = s_satPick;        // the HUD / names follow it too
	return s_satPick ? s_satPick : -1;
}

static void SatelliteCamUpdate(const UINT8 *ram)
{
	SatViewState &v = g_satView;
	v.camValid = false;
	if (!v.inGame || !v.cam)
		return;
	auto rf = [&](UINT32 a) { return *(const float *) &ram[a]; };
	auto view = [](const float pos[3], const float fwd0[3], float R[9]) -> bool
	{
		float f[3] = { fwd0[0], fwd0[1], fwd0[2] };
		float l = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
		if (l < 1e-4f) return false;
		for (float &x : f) x /= l;
		float r[3] = { -f[2], 0.0f, f[0] };            // right = (-fz, 0, fx) (as measured for the bots' lever)
		float lr = std::sqrt(r[0] * r[0] + r[2] * r[2]);
		if (lr < 1e-4f) return false;
		r[0] /= lr; r[2] /= lr;
		float d[3] = { f[1] * r[2] - f[2] * r[1], f[2] * r[0] - f[0] * r[2], f[0] * r[1] - f[1] * r[0] };   // down = fwd x right
		R[0] = f[0]; R[1] = f[1]; R[2] = f[2];
		R[3] = r[0]; R[4] = r[1]; R[5] = r[2];
		R[6] = d[0]; R[7] = d[1]; R[8] = d[2];
		return true;
	};
	UINT32 cam = *(const UINT32 *) &ram[0x104150] & 0x7FFFFF;
	if (cam < 0x100000 || cam > 0x7FF000)
		return;
	float ge[3] = { rf(cam + 0x10), rf(cam + 0x14), rf(cam + 0x18) };
	float gt[3] = { rf(cam + 0x404), rf(cam + 0x408), rf(cam + 0x40C) };
	float gf[3] = { gt[0] - ge[0], gt[1] - ge[1], gt[2] - ge[2] };
	float Rg[9];
	if (!view(ge, gf, Rg))
		return;

	// ours
	static float cp[3], ct[3];
	static int lastNode = -1;
	float ne[3], nt[3];
	if (v.cam == 2)
	{
		memcpy(ne, ge, sizeof(ne));
		memcpy(nt, gt, sizeof(nt));
	}
	else
	{
		int node = g_satClone.view >= 1 && g_satClone.view <= 8 ? g_satClone.view : g_satClone.node;   // 11/21: the shown player, not the clone's node
		if (node < 1 || node > 8)
			return;
		UINT32 rob = 0x1A0000 + (UINT32) (node - 1) * 0x4000;
		const int bossSlot = SatBossTarget(ram);   // 11/22 (owner): a boss out -> the camera on the (top) boss
		const int pick = SatPickUpdate(ram, bossSlot >= 0 ? 100 + bossSlot : node);   // 12/05 (owner): the cursor keys
		if (pick >= 100) { rob = 0x1A0000 + (UINT32) (pick - 100) * 0x4000; node = pick; }
		else if (pick >= 1) { rob = 0x1A0000 + (UINT32) (pick - 1) * 0x4000; node = pick; }
		else if (bossSlot >= 0) { rob = 0x1A0000 + (UINT32) bossSlot * 0x4000; node = 100 + bossSlot; }   // node: the glide's "who" key
		float p[3] = { rf(rob + 0x380), rf(rob + 0x384), rf(rob + 0x388) };
		float de[3], dt[3];
		if (v.cam == 3)
		{
			// 11/21 (owner): the game's own camera, moved over to the shown player - the game's camera (eye ge, looking at gt)
			// frames the clone's own player; the same eye / look-at offset is put on the shown player. Same angle and distance
			// as the game's (that of the clone's player's spot - another camera region of the map is not looked up).
			const int me = g_satClone.node;
			if (me < 1 || me > 8) return;
			const UINT32 mr = 0x1A0000 + (UINT32) (me - 1) * 0x4000;
			const float off[3] = { p[0] - rf(mr + 0x380), p[1] - rf(mr + 0x384), p[2] - rf(mr + 0x388) };
			for (int i = 0; i < 3; i++) { de[i] = ge[i] + off[i]; dt[i] = gt[i] + off[i]; }
			// 11/22 (owner): a little further back than the game's. 11/25 (owner): back along the ground only (it used to go
			// back along the look-at -> eye line, which also raised it) and no more lift (was up 0.05) - the game's height.
			const float SAT_CAM_BACK = 0.2f;   // 11/22: back 0.2 (was 0.5, 1.5)
			float bx = de[0] - dt[0], bz = de[2] - dt[2], bl = std::sqrt(bx * bx + bz * bz);
			if (bl > 1e-3f) { de[0] += bx / bl * SAT_CAM_BACK; de[2] += bz / bl * SAT_CAM_BACK; }
			de[1] -= g_satCamDown;   // 11/25 (owner, "still well above - lower"): the eye lower (ini SatelliteCamDown, 1.0); the look-at stays
		}
		else
		{
			int row = (g_satCamAxis & 2) ? 0 : 2;          // 0: +row 2, 1: -row 2, 2: +row 0, 3: -row 0
			float sg = (g_satCamAxis & 1) ? -1.0f : 1.0f;
			float h[3] = { sg * rf(rob + 0x35C + row * 12), 0.0f, sg * rf(rob + 0x35C + row * 12 + 8) };
			float lh = std::sqrt(h[0] * h[0] + h[2] * h[2]);
			if (lh < 1e-3f) return;
			h[0] /= lh; h[2] /= lh;
			de[0] = p[0] - h[0] * g_satCamDist; de[1] = p[1] + g_satCamHeight; de[2] = p[2] - h[2] * g_satCamDist;
			dt[0] = p[0] + h[0] * 1.0f; dt[1] = p[1] + g_satCamLook; dt[2] = p[2] + h[2] * 1.0f;
		}
		const bool wallAdj = SatCamClearWalls(ram, p, de);   // 11/21 (owner): not into walls - over them
		// 11/21 (owner): smoother - the camera follows slowly, and a change of the shown player is not a cut: the camera
		// glides over to the new one (eases in, then slows down as it gets near). A snap only for a jump of the same
		// player (area change / warp) or the very first frame.
		static bool glide = false, haveCam = false;
		float jump = std::fabs(de[0] - cp[0]) + std::fabs(de[1] - cp[1]) + std::fabs(de[2] - cp[2]);
		if (!haveCam || (node == lastNode && !glide && jump > 20.0f))
		{
			memcpy(cp, de, sizeof(cp));
			memcpy(ct, dt, sizeof(ct));
			haveCam = true;
		}
		static unsigned glideF = 0;
		if (node != lastNode) { glide = true; glideF = 0; lastNode = node; }
		float kp = 0.015f, kt = 0.035f;               // following (11/22 owner: half; was 0.03 / 0.07)
		if (wallAdj) kp = 0.2f;                      // a wall moved the camera: get there quickly (not left inside it)
		if (glide)
		{
			glideF++;
			const float s = glideF < 40 ? glideF / 40.0f : 1.0f;   // ease in over the first 40 frames
			kp = 0.0025f + 0.0175f * s; kt = 0.005f + 0.03f * s;   // 11/22: half (was 0.005-0.04 / 0.01-0.07)
			if (jump < 1.0f) glide = false;
		}
		for (int i = 0; i < 3; i++)
		{
			cp[i] += (de[i] - cp[i]) * kp;
			ct[i] += (dt[i] - ct[i]) * kt;
		}
		memcpy(ne, cp, sizeof(ne));
		memcpy(nt, ct, sizeof(nt));
	}
	float nf[3] = { nt[0] - ne[0], nt[1] - ne[1], nt[2] - ne[2] };
	float Rn[9];
	if (!view(ne, nf, Rn))
		return;

	// C = [Rn Rg^T, Rn (ge - ne)]
	float M[9];
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++)
			M[i * 3 + j] = Rn[i * 3 + 0] * Rg[j * 3 + 0] + Rn[i * 3 + 1] * Rg[j * 3 + 1] + Rn[i * 3 + 2] * Rg[j * 3 + 2];
	float d[3] = { ge[0] - ne[0], ge[1] - ne[1], ge[2] - ne[2] };
	float t[3];
	for (int i = 0; i < 3; i++)
		t[i] = Rn[i * 3 + 0] * d[0] + Rn[i * 3 + 1] * d[1] + Rn[i * 3 + 2] * d[2];
	float *c = v.camFix;
	for (int col = 0; col < 4; col++)
		for (int row = 0; row < 4; row++)
			c[col * 4 + row] = (row < 3 && col < 3) ? M[row * 3 + col] : (row < 3 ? t[row] : (col == 3 ? 1.0f : 0.0f));
	memcpy(v.camEye, ne, sizeof(v.camEye));
	memcpy(v.camTgt, nt, sizeof(v.camTgt));
	v.camValid = true;
}

// 12/05 (owner): name tags over the players' heads - every cabinet, the satellite, the netlink clients; drawn by Main.cpp
// (into the stream picture too). A player: the name in its cabinet's link record (SpikeoutP1StateTick); a bot cabinet
// (bot mark): "<character>_BOT". Players in this game only (own link state 4), alive. The camera the picture is drawn with
// (the game's, or the satellite's own).
struct SpkNameTag { float pos[3]; int slot; bool bot; char name[132]; int col; int hp, hpMax; int sp; bool boss; bool mob; int chr; bool help; uint8_t av[25]; };   // 12/11: av = the player's Discord avatar (link record +0x2DC)   // 12/07: mob = small fry; chr = the player's character (Rob +0x3F00)   // col: costume colour 0-7; hp / hpMax: Rob +0x3F02 / +0x3F04; sp: special stock +0x3F25 (12/05)
struct SpkNameTags { uint32_t f; int n; int self; float cam[3], itr[3]; SpkNameTag t[28]; };   // 12/07: 8 players + the enemies (slots up to 19)
SpkNameTags g_spkNameTags = {};
struct SpkCloneRec { uint8_t b[0x300]; };   // 12/05: SimNetBoard.cpp - the "NAM1" records in a clone's followed node's segment
extern SpkCloneRec g_spkCloneRecs[4];
extern volatile int g_spkCloneRecN;
extern volatile unsigned g_spkCloneOwnSeq;
struct SpkSegName1 { unsigned char link, body; unsigned short game;	// 12/22: the link state (+4), the game (+0x3C), the body + 1 (SBChars)
 bool ok, bot; char name[128]; uint8_t av[25]; uint8_t sb, cell; };   // 12/05: SimNetBoard.cpp - every node's name / bot mark from its segment   // 12/20 sb: +0x2F8 SBChars
struct SpkSegNames { unsigned seq; SpkSegName1 n[8]; };
extern SpkSegNames g_spkSegNames;
extern std::mutex g_spkSegNamesMx;
// 12/20 SBChars (see g_sbChars): Shift on the select screen switches our pick (a human; a bot keeps its AIChar)
// 12/21 (owner: only the old four could be picked on a continue): a continue's select is a picture over the stage (link state 4):
// 4 faces of 10 x 10 tiles on layer 0, columns 8 / 20 / 32 / 44, numbers B + 14 / 0 / 1E / A; bit 15 = the pick is made
// 12/22 (owner: 6 x 2, Shenlong Rudolf Raphael Kitty): the grid's cell = y * 6 + x. Columns 0-3 are SB's own 2 x 4 (row 0 Spike White
// Linda Tenshin, row 1 Alberto Hikaru Gorn Fengli: set = row); columns 4-5 the third set (row 0 Shenlong Rudolf, row 1 Raphael Kitty)
void SB12Of(int c, int &set, int &body)
{
	static const int kB8[8] = { 0, 1, 2, 3, 1, 2, 0, 3 }, kB2[4] = { 3, 0, 1, 2 }, kB3[4] = { 2, 3, 0, 1 };	// 12/22 (owner: 4 more): 8 x 2, columns 6-7 Bullet Clay / Champ Tsuka
	const int x = Sel8Col(c), y = Sel8Row(c);
	if (x == 8) { set = 4; body = y ? 3 : 0; }	// 12/29: Spike Jr. (as Spike), Akemi
	else if (x < 4) { set = y; body = kB8[y * 4 + x]; } else if (x < 6) { set = 2; body = kB2[y * 2 + x - 4]; } else { set = 3; body = kB3[y * 2 + x - 6]; }
}
int SB12Cell(int set, int body)
{
	for (int c = 0; c < kSel8Cells; c++) { int s2, b2; SB12Of(c, s2, b2); if (s2 == set && b2 == body) return c; }
	return 0;
}
static int s_sbContRow = -1; static bool s_sbContDone = false;
volatile int g_sbContFace = -1;	// the row of the faces while the Spikers Battle four are the choice (TileGen draws theirs)
volatile int g_cont8Row = -1, g_cont8Cell = -1, g_cont8Body = -1; volatile bool g_cont8Done = false; extern volatile bool g_sel8Have;	// 12/22 (owner): all 8 on the continue too (partover/sel8.bin)
static void SBContSelect(const UINT8 *ram)
{
	const int row0 = g_cont8Row; g_cont8Row = -1;
	s_sbContRow = -1; s_sbContDone = false; g_sbContFace = -1;
	if (ram[0x140104 ^ 3] != 4 || ram[0x104008 ^ 3] != 7) return;
	auto t = [&](int x, int y) { return (int) *(const UINT16 *) &ram[(0x188000 + y * 128 + x * 2) ^ 2]; };
	for (int y = 10; y <= 30; y++)
	{
		const int b = t(20, y) & 0x3FFF;
		if ((t(8, y) & 0x3FFF) != b + 0x14 || (t(32, y) & 0x3FFF) != b + 0x1E || (t(44, y) & 0x3FFF) != b + 0xA || (t(21, y) & 0x3FFF) != b + 1) continue;
		s_sbContRow = y; s_sbContDone = ((t(8, y) | t(20, y) | t(32, y) | t(44, y)) & 0x8000) != 0;
		if (g_sel8Have)
		{
			if (row0 < 0) g_cont8Body = -1;
			for (int k = 0; k < 4; k++) { const int f = t(7 + 12 * k, y) & 0x3FFF; if (f && f != 0x20) g_cont8Body = k; }	// the game's frame stands around it
			g_cont8Row = y; g_cont8Done = s_sbContDone; g_cont8Cell = g_sel8Cell >= 0 ? (int) g_sel8Cell : g_cont8Body >= 0 ? SB12Cell(s_sbOwn, g_cont8Body) : -1;
		}
		else if (s_sbOwn) g_sbContFace = y;
		return;
	}
}
// 12/22 (owner: all 8 on one screen): our own cursor on Spikers Battle's grid of 4 x 2; the game's cursor (4 faces) is led to the body
// that belongs to it, a button counts only when it is there. PONMI_SELTEST: a made-up player for the test
volatile int g_sel8Cell = -1; extern volatile int g_selBody, g_sel8Picked; extern volatile bool g_sel8On;
static bool Sel8Test() { static const bool s = DevEnv("PONMI_SELTEST") != nullptr; return s; }
static void Sel8Input(UINT8 &data, bool cont)
{
	static const int kX[4] = { 0, 1, 1, 0 }, kY[4] = { 0, 1, 0, 1 };	// body: Spike White Linda Tenshin -> the game's 2 x 2
	static UINT32 lastF = 0xFFFFFFFFu, t = 0; static UINT8 held = 0xFF, out = 0, wait = 0; static int phase = 0, fire = 0; bool &done = s_sel8Done;
	UINT8 in = (UINT8) ~data;
	if (g_ppcTraceFrame != lastF)
	{
		if (g_ppcTraceFrame - lastF > 30 || s_sel8New) { s_sel8New = false; g_sel8Cell = -1; held = 0xFF; phase = 0; fire = 0; wait = 0; t = 0; done = false;	// a new select
			if (s_sel8Load) { g_sel8Cell = (s_sel8Load & 0xFF) - 1; done = (s_sel8Load >> 8) != 0; s_sel8Load = 0; } }	// or the loaded one
		lastF = g_ppcTraceFrame; t++;
		if (Sel8Test())
		{
			static const UINT8 kS[] = { 0x40, 0x40, 0x40, 0x10, 0x80, 0x80, 0x80, 0x20, 0x10, 0x40 };	// along the first row, down, back, up, down, one to the right: Hikaru
			static const char *want = DevEnv("PONMI_SELTEST"); const int c = want[1] && want[2] ? -1 : want[1] ? (want[0] - '0') * 10 + want[1] - '0' : want[0] - '0';	// one or two digits: that cell (0-11)
			if (c >= 0) { if (g_sel8Cell >= 0) in = t % 12 >= 4 || t < 60 ? 0 : Sel8Row(g_sel8Cell) != Sel8Row(c) ? 0x10 : Sel8Col(g_sel8Cell) != Sel8Col(c) ? 0x40 : DevEnv("PONMI_SELBG") ? 0 : 0x01; }
			else {
			const unsigned k = (t - 60) / 40; in = t >= 60 && k < sizeof(kS) && (t - 60) % 40 < 6 ? kS[k] : 0; if (t >= 500 && t < 506) in = 0x01; }
		}
		const int at = cont ? g_cont8Body : g_selBody;	// where the game's cursor is
		if (g_sel8Cell < 0 && at >= 0) { int st, bd; g_sel8Cell = SB12Cell(s_sbOwn, at); SB12Of(g_sel8Cell, st, bd); s_sbOwn = (UINT8) st; }
		const UINT8 edge = (UINT8) (in & ~held); held = in; out = 0;
		if (g_sel8Cell >= 0)
		{
			int x = Sel8Col(g_sel8Cell), y = Sel8Row(g_sel8Cell), nc = -1;
			if (!wait && !fire && !done)	// 12/22 (owner): once decided the lever no longer moves the cursor (12/28: on a continue too - each one starts unlocked)
			{
				if (edge & 0x40) x = (x + 1) % kSel8Cols; if (edge & 0x80) x = (x + kSel8Cols - 1) % kSel8Cols;
				if (edge & (0x20 | 0x10)) y ^= 1;	// up / down: the other row (12/22 owner: Shift no longer switches)
				if (cont && (edge & 0xC0)) nc = (g_sel8Cell + ((edge & 0x40) ? 1 : kSel8Cells - 1)) % kSel8Cells;	// one row
				g_sel8Cell = nc >= 0 ? nc : Sel8At(x, y); { int st, bd; SB12Of(g_sel8Cell, st, bd); s_sbOwn = (UINT8) st; } wait = (UINT8) ((edge & 0x0B) | ((edge & 0x04) ? 0x01 : 0));	// 12/22 (owner): Shift decides too (as B)
			}
			int wantSet, want; SB12Of(g_sel8Cell, wantSet, want);
			if (phase > 0) phase--;
			if (at >= 0 && at != want) { static UINT8 dir = 0; if (!phase) { phase = 8; dir = cont ? (want > at ? 0x40 : 0x80) : kX[at] != kX[want] ? (kX[want] ? 0x40 : 0x80) : (kY[want] ? 0x10 : 0x20); } if (phase > 4) out = dir; }
			else if (!phase && wait) { if (++fire > 4) { fire = 0; wait = 0; done = true; } else out = wait; }
		}
	}
	data = (UINT8) ~out;
}
static void SpikeoutSBInput(const UINT8 *ram, UINT8 &data)
{
	int &lastKind = s_sel8Kind;
	const int kind = (g_sbChars && ram[0x140104 ^ 3] == 2 && (!g_spikeoutAI || SpkHumanHere() || Sel8Test()) && g_sel8On) ? 1
		: (g_sbChars && g_cont8Row >= 0 && !s_sbContDone && (!g_spikeoutAI || SpkHumanHere() || Sel8Test())) ? 2 : 0;
	// a new select: its own cursor, not locked. 12/28 (owner: the frame could still be moved after the pick): not when the same one was only
	// away for a moment; and it is locked however the pick was made - Start or the time running out are the game's own, no button of ours:
	// the game's select is past its picking (mode 05 04 / 05 05), or it shows our face's negative
	static int s_was = 0; static UINT32 s_wasF = 0;
	if (kind != lastKind && kind && (kind != s_was || g_ppcTraceFrame - s_wasF > 30)) s_sel8New = true;
	if (kind) { s_was = kind; s_wasF = g_ppcTraceFrame; }
	const bool picked = kind == 1 && ((ram[0x104008 ^ 3] == 5 && (ram[0x104009 ^ 3] == 4 || ram[0x104009 ^ 3] == 5)) || g_sel8Picked >= 2);
	lastKind = kind;
	if (kind) { if (picked && !s_sel8New && !s_sel8Load) s_sel8Done = true; Sel8Input(data, kind == 2); return; }
	if (!g_sbChars || (ram[0x140104 ^ 3] != 2 && (s_sbContRow < 0 || s_sbContDone))) return;
	if (g_spikeoutAI && !SpkHumanHere()) { if (!s_sbOwnKeep || ram[0x140104 ^ 3] == 2) s_sbOwn = (UINT8) g_sbBotPick; return; }	// 12/29: (not the set that came with a state)
	// 12/22 (owner): Shift no longer switches old / new characters (all 8 are on the select screen)
}
// every frame: our choice into our link record, and every slot's choice for the renderer
// 12/22 (owner: "SB's hands open and close"): Spikers Battle's grip, ported. Each hand has a value 0-255 (0 = the fist) that
// moves to a target in a number of frames along a 3-key curve (SB 0x0C03E2F0: the middle key at (0.5 + ease / 256) of the
// time, valued target + (start - target) x that share - here straight lines between the keys). When a motion starts SB picks a
// preset (table 0x0C1713C0: flags, frames, target, ease) from the motion record's flags (0x0C03DDF0, +0x29C / +0x2A0 = f0 / f8);
// the record's events (op 0x1D: frame, flags, frames, target, ease; handler 0x0C03A1D0 -> 0x0C03E240) set one or both hands
// (flags bit 0 / 1) on their frame; flags 0x10 = take that preset's values; 4 / 8 = the open (gp) / pointing (gf) shapes, a
// change between them starts again from 0; motions SB has no record for keep the game's own hand. Presets 8 and 10 go back to the default after 20 frames (0x0C03E130). The shape
// is value x (n + 1) / 255, at most n (0x0C03DD00). Alberto (SB kind 7) has the open hand (preset 5) where the others have
// the fist (4). Data: partover/sbgrip.bin (spkrbtl_work/sbgrip_build.py), the shapes' models partover/sbhand.bin (mkhand.py).
struct SBGripMot { UINT32 f0 = 0, f8 = 0; std::vector<std::array<int, 5>> ev; };
struct SBGripBody { UINT32 kind7 = 0, ngp = 0, ngf = 0; std::unordered_map<UINT32, SBGripMot> mot; };
static void SBGripTick(UINT8 *ram, const UINT8 *sl)
{
	static bool s_load = false, s_oks[4] = {};
	static UINT8 s_pre[64][4];
	static SBGripBody s_bs[4][4];	// 12/22: [1] = the third set (partover/v2)
	for (int set = 0; set < 4 && !s_load; set++)
	{
		bool &s_ok = s_oks[set];
		SBGripBody *s_b = s_bs[set];
		char nm[260]; snprintf(nm, sizeof(nm), set == 3 ? "%s/v4/sbgrip.bin" : set == 2 ? "%s/v3/sbgrip.bin" : set ? "%s/v2/sbgrip.bin" : "%s/sbgrip.bin", SBDataDir());
		if (FILE *f = SBFile(nm))
		{
			UINT32 h[2] = {}, nb = 0;
			bool ok = fread(h, 4, 2, f) == 2 && h[0] == 0x31474253 && h[1] <= 64 && fread(s_pre, 4, h[1], f) == h[1] && fread(&nb, 4, 1, f) == 1 && nb <= 4;
			for (UINT32 b = 0; ok && b < nb; b++)
			{
				UINT32 w[5];
				ok = fread(w, 4, 5, f) == 5 && w[0] < 4 && w[4] < 5000;
				if (!ok) break;
				SBGripBody &B = s_b[w[0]]; B.kind7 = w[1]; B.ngp = w[2]; B.ngf = w[3];
				for (UINT32 k = 0; ok && k < w[4]; k++)
				{
					UINT32 m[6]; ok = fread(m, 4, 6, f) == 6 && m[5] < 64;
					if (!ok) break;
					SBGripMot &M = B.mot[m[0]]; M.f0 = m[1]; M.f8 = m[2];
					for (UINT32 e = 0; ok && e < m[5]; e++)
					{
						UINT8 r[8]; ok = fread(r, 1, 8, f) == 8;
						M.ev.push_back({ r[0] | (r[1] << 8), r[2], r[3], r[4], (int) (INT8) r[5] });
					}
				}
			}
			fclose(f);
			s_ok = ok;
			printf("SB grip: %s %s\n", nm, ok ? "loaded" : "not valid");
		}
	}
	s_load = true;
	struct Hand { int flags = 4; float v = 0, v0 = 0, vm = 0, v1 = 0; int t = 0, mid = 0, dur = 0; };
	static Hand H[8][2];
	static UINT16 s_m[8] = {}, s_f[8] = {};
	static int s_pc[8] = {}, s_since[8] = {};
	static bool s_on[8] = {};
	for (int i = 0; i < 8; i++)
	{
		const UINT32 rob = 0x1A0000 + i * 0x4000;
		const unsigned body = ram[(rob + 0x3F00) ^ 3];
		if (sl[i] < 1 || sl[i] > 4 || !s_oks[sl[i] - 1]) { s_on[i] = false; g_sbHand[i][0] = g_sbHand[i][1] = -1; continue; }
		if (body >= 4) { g_sbHand[i][0] = g_sbHand[i][1] = -1; continue; }
		const SBGripBody &B = s_bs[sl[i] - 1][body];
		const UINT16 m = *(const UINT16 *) &ram[(rob + 0x3C) ^ 2], fr = *(const UINT16 *) &ram[(rob + 0x3E) ^ 2];
		auto setHand = [&](int h, int flags, int dur, int target, int ease)	// 0x0C03E2F0
		{
			Hand &x = H[i][h];
			if (((x.flags & 4) && (flags & 8)) || ((x.flags & 8) && (flags & 4))) x.v = 0;
			x.flags = flags;
			if (dur <= 0) { x.v = (float) target; x.dur = 0; return; }
			x.v0 = x.v; x.v1 = (float) target; x.dur = dur; x.t = 0;
			x.mid = (int) ((ease / 256.0f + 0.5f) * dur);
			x.vm = target + (x.v0 - target) * x.mid / dur;
		};
		auto apply = [&](int flags, int dur, int target, int ease)	// 0x0C03E240
		{
			if (flags & 0x10) { const UINT8 *p = s_pre[dur & 63]; flags = p[0] | (flags & 3); dur = p[1]; target = p[2]; ease = (INT8) p[3]; }
			if (flags & 1) setHand(0, flags, dur, target, ease);
			if (flags & 2) setHand(1, flags, dur, target, ease);
		};
		const int def = B.kind7 ? 5 : 4;
		auto preset = [&](int P, int hands) { const UINT8 *p = s_pre[P & 63]; apply(p[0] | hands, p[1], p[2], (INT8) p[3]); s_pc[i] = P; };
		if (!s_on[i]) { s_on[i] = true; s_m[i] = 0xFFFF; for (Hand &x : H[i]) x = Hand(); H[i][0].v = H[i][1].v = B.kind7 ? 255.0f : 0.0f; }
		const bool start = m != s_m[i] || fr < s_f[i];
		auto it = B.mot.find(m);
		if (start)	// 0x0C03DDF0
		{
			const UINT32 f0 = it != B.mot.end() ? it->second.f0 : 0, f8 = it != B.mot.end() ? it->second.f8 : 0;
			int P;
			if (f0 & 0x400000) P = (f8 & 0x40) ? def : 6;
			else if (f0 & 0x800000) P = (f0 & 0x800) ? 9 : 7;
			else if ((f0 & 0x200) && !(f0 & 0x800)) P = def;
			else if (f0 & 4) P = def;
			else if (f0 & 0x400) P = 8;
			else if (f0 & 0x800) P = 9;
			else if (f0 & 0x20000) P = 10;
			else P = def;
			preset(P, 3);
			s_since[i] = 0;
			s_f[i] = 0;
		}
		if (it != B.mot.end())	// the record's events on their frame (SB's own length: the motions keep it)
			for (const auto &e : it->second.ev)
				if ((int) e[0] > (start ? -1 : (int) s_f[i]) && (int) e[0] <= (int) fr) apply(e[1], e[2], e[3], e[4]);
		s_m[i] = m; s_f[i] = fr;
		if ((s_pc[i] == 8 || s_pc[i] == 10) && ++s_since[i] > 20) preset(def, 3);	// 0x0C03E130
		for (int h = 0; h < 2; h++)
		{
			Hand &x = H[i][h];
			if (x.dur > 0)
			{
				x.t++;
				if (x.t >= x.dur) { x.v = x.v1; x.dur = 0; }
				else if (x.t <= x.mid) x.v = x.mid > 0 ? x.v0 + (x.vm - x.v0) * x.t / x.mid : x.vm;
				else x.v = x.vm + (x.v1 - x.vm) * (x.t - x.mid) / (x.dur - x.mid);
			}
			const bool gf = (x.flags & 8) != 0;
			const int n = (int) (gf ? B.ngf : B.ngp);
			int k = n > 0 ? (int) std::max(0.0f, std::min(255.0f, x.v)) * (n + 1) / 255 : 0;
			if (k > n) k = n;
			g_sbHand[i][h] = it == B.mot.end() ? -1 : (INT16) (k | (gf ? 0x100 : 0));	// a motion with no Spikers Battle record (hit, down, hold - Spikeout's own): the game's own hand (its partover holds the SB shape)
		}
	}
}
// 12/24 StartHP=N (owner: start a game in the HELP state, to check it; 0 = off): the own player's HP (Rob +0x3F02) goes down
// to N as a game started from the title begins and after each continue (HELP = 1-149). Held for the first 2 seconds, as the game fills it there.
// One cabinet only: in a link the others would not know of it.
static int g_startHP = 0;
static void SpikeoutStartHPTick(UINT8 *ram)
{
	static bool armed = true; static UINT32 first = 0;
	if (g_startHP <= 0 || ram[0x10065A ^ 3] > 1) return;
	if (ram[0x140104 ^ 3] == 1) { armed = true; first = 0; return; }	// title / attract
	const unsigned node = ram[0x10065B ^ 3];
	const UINT32 rob = 0x1A0000 + (node >= 1 && node <= 8 ? node - 1 : 0) * 0x4000;
	UINT16 &hp = *(UINT16 *) &ram[(rob + 0x3F02) ^ 2];
	if (!SpikeoutInStage(ram) || !(*(const UINT32 *) &ram[rob] & 1)) return;
	if ((INT16) hp <= 0) { armed = true; first = 0; return; }	// beaten: the continue starts so too (owner, 12/24)
	if (!armed) return;
	static const bool s_hold = DevEnv("PONMI_HOLDHP") != nullptr;	// test: stay there, never beaten (the enemies untouched)
	if (s_hold) { hp = (UINT16) g_startHP; return; }
	if (!first) { first = g_ppcTraceFrame; printf("StartHP: %d -> %d (frame %u)\n", hp, g_startHP, g_ppcTraceFrame); }
	if (g_ppcTraceFrame - first > 120) { armed = false; return; }
	if ((INT16) hp > g_startHP) hp = (UINT16) g_startHP;
}
static void SpikeoutSBCharsTick(UINT8 *ram)
{
	SpikeoutStartHPTick(ram);
#ifdef PONMI_DEV
	{	// 12/21 dev: ramdump.req in the working folder -> the 8 MB PowerPC RAM to ramdump_N.bin (the request file is removed)
		static int s_k = 0, s_n = 0;
		if ((++s_k % 30) == 0)
			if (FILE *rq = fopen("ramdump.req", "rb"))
			{
				fclose(rq); remove("ramdump.req");
				char nm[64]; snprintf(nm, sizeof(nm), "ramdump_%d.bin", s_n++);
				if (FILE *fp = fopen(nm, "wb")) { fwrite(ram, 1, 0x800000, fp); fclose(fp); printf("ramdump: %s (frame %u)\n", nm, g_ppcTraceFrame); }
			}
	}
	{	// 12/21 dev: motuse.txt - which motion ids each character plays (character, motion, frames seen), rewritten every 10 s
		static unsigned s_use[5][4096]; static int s_t = 0;
		for (unsigned nd = 0; nd < 4; nd++)
		{
			const UINT32 rob = 0x1A0000 + nd * 0x4000;
			const unsigned chr = ram[(rob + 0x3F00) ^ 3];
			const unsigned m = *(const UINT16 *) &ram[(rob + 0x3C) ^ 2];
			if (chr < 5 && m < 4096) s_use[chr][m]++;
		}
		if (DevEnv("PONMI_WEAK") && SpikeoutInStage(ram))	// TEMP 12/21: every enemy has 1 HP (quick clears), the players are full
			for (unsigned nd = 0; nd < 20; nd++)
			{
				UINT16 &hp = *(UINT16 *) &ram[(0x1A0000 + nd * 0x4000 + 0x3F02) ^ 2];
				if (nd >= std::max<unsigned>(1, ram[0x10065A ^ 3]) && (short) hp > 1) hp = 1;
				static const int s_tired = atoi(DevEnv("PONMI_WEAK"));	// 2 = our own HP low (the tired pose)
				if (nd == 0) hp = s_tired == 2 ? 20 : 200;
				if (s_tired == 3 && nd >= std::max<unsigned>(1, ram[0x10065A ^ 3])) *(float *) &ram[0x1A0000 + nd * 0x4000 + 0x380] = 300.0f;	// 3 = the enemies far away
			}
		// 12/22 the owner: the prologue room (stage 7) is no measure (its enemies stand bent, its boss has a flame thrower): 1 HP there, the test starts behind its gate
		if (DevEnv("PONMI_BJ") && atoi(DevEnv("PONMI_BJ")) / 2 == 1 && SpikeoutInStage(ram) && ram[0x10402C ^ 3] == 7)
			for (unsigned nd = 0; nd < 20; nd++) { UINT16 &hp = *(UINT16 *) &ram[(0x1A0000 + nd * 0x4000 + 0x3F02) ^ 2]; if (nd == 0) hp = 200; else if (nd >= std::max<unsigned>(1, ram[0x10065A ^ 3]) && (short) hp > 1) hp = 1; }
		if (DevEnv("PONMI_BJ") && atoi(DevEnv("PONMI_BJ")) / 2 == 1 && g_ppcTraceFrame > 2060 && SpikeoutInStage(ram) && ram[0x10402C ^ 3] != 7)	// TEMP 12/22: one enemy held in front of the player at 0.7-1.9 m, the others far; hits -> reach.txt
		{
			static FILE *rf = fopen("reach.txt", "w"); static unsigned s_e = 0; static short s_hp = 0; static float fx, fz, ox, oz; static unsigned s_last = 0; static bool s_spot = false; static float s_sp[3], s_p0[3]; static UINT16 s_yaw = 0, s_y0 = 0;	// a place without a wall: every trial goes back there
			auto G = [&](UINT32 o) -> float & { return *(float *) &ram[0x1A0000 + o]; };
			const unsigned u = g_ppcTraceFrame % 200, n = g_ppcTraceFrame / 200; const float D = 0.7f + 0.2f * (n % (DevEnv("PONMI_BJHOLD") ? 5 : 7));
			auto HP = [&](unsigned e) -> UINT16 & { return *(UINT16 *) &ram[(0x1A0000 + e * 0x4000 + 0x3F02) ^ 2]; };
			HP(0) = 200;
			if (u == 0) { s_e = 0; for (unsigned e = 1; e < 20 && !s_e; e++) if (*(UINT32 *) &ram[0x1A0000 + e * 0x4000] && (short) HP(e) > 0 && ram[(0x1A0000 + e * 0x4000 + 0x73) ^ 3] < 4 && std::abs(G(e * 0x4000 + 0x380) - G(0x380)) < 12 && std::abs(G(e * 0x4000 + 0x388) - G(0x388)) < 12) s_e = e; if (!s_spot && n % 12 >= 7) s_e = 0; g_bjEnemy = s_e != 0; }
			if (s_spot && std::abs(s_sp[0] - G(0x380)) + std::abs(s_sp[2] - G(0x388)) > 15) s_spot = false;	// another area
			if (s_spot && s_e && u >= 34 && u < 60) { G(0x380) = s_sp[0]; G(0x384) = s_sp[1]; G(0x388) = s_sp[2]; *(UINT16 *) &ram[(0x1A0000 + 0x2A) ^ 2] = s_yaw; }
			// 12/22 (the owner: it does not face the enemy): the opponent is the one Shift turned the player to, and it is put where the player looks NOW
			auto FE = [&](unsigned e) { return (INT16) (UINT16) (*(const UINT16 *) &ram[(0x1A0000 + 0x2A) ^ 2] - *(const UINT16 *) &ram[(0x1A0000 + 0x3260 + 2 * e) ^ 2]); };
			if (u == 38 && s_e) { int best = 99999; for (unsigned e = 1; e < 20; e++) if (*(UINT32 *) &ram[0x1A0000 + e * 0x4000] && (short) HP(e) > 0 && ram[(0x1A0000 + e * 0x4000 + 0x73) ^ 3] < 4 && std::abs(G(e * 0x4000 + 0x380) - G(0x380)) < 12 && std::abs(G(e * 0x4000 + 0x388) - G(0x388)) < 12 && !(*(const UINT32 *) &ram[0x1A0000 + e * 0x4000 + 0x44] & 0x08038001u)) { const float dx = G(e * 0x4000 + 0x380) - G(0x380), dz = G(e * 0x4000 + 0x388) - G(0x388); const int l = (int) (100 * std::sqrt(dx * dx + dz * dz)); if (l < best) { best = l; s_e = e; } } }
			if (u >= 40 && u < 62)	// the way the player looks = both feet's ankle to toe
			{
				{ const float y = (short) *(const UINT16 *) &ram[(0x1A0000 + 0x2A) ^ 2] * 3.14159265f / 32768.0f; fx = -sinf(y); fz = -cosf(y); } ox = G(0x380); oz = G(0x388); s_p0[0] = ox; s_p0[1] = G(0x384); s_p0[2] = oz; s_y0 = *(const UINT16 *) &ram[(0x1A0000 + 0x2A) ^ 2];
			}
			if (s_e && u >= 40 && u < 180) for (unsigned e = 1; e < 20; e++) if (e != s_e && *(UINT32 *) &ram[0x1A0000 + e * 0x4000])	// all the others behind it on the same line: Shift can only turn that way
			{
				float dx = G(s_e * 0x4000 + 0x380) - G(0x380), dz = G(s_e * 0x4000 + 0x388) - G(0x388); const float l = std::sqrt(dx * dx + dz * dz);
				if (u < 62 || l < 0.05f) { dx = fx; dz = fz; } else { dx /= l; dz /= l; }
				const float w = std::max(l, D) + 3.0f; G(e * 0x4000 + 0x380) = G(0x380) + dx * w; G(e * 0x4000 + 0x388) = G(0x388) + dz * w; G(e * 0x4000 + 0x384) = G(0x384);
			}
			if (s_e)
			{
				if (u < 40) HP(s_e) = 150;
				else if (u < 62) { G(s_e * 0x4000 + 0x380) = ox + fx * D; G(s_e * 0x4000 + 0x388) = oz + fz * D; G(s_e * 0x4000 + 0x384) = G(0x384); HP(s_e) = 150; s_hp = 150; }
				static const bool s_hold = DevEnv("PONMI_BJHOLD") != nullptr;	// the enemy stays at D from the player through the whole string
				static float s_push = 0, s_pin[2]; if (u == 62) s_push = 0;	// how far the game moved it away from there (a wall)
				static int s_nh = 0, s_miss = 0; if (u == 62) s_nh = 0;	// hits in this trial: only a place where the punches got through is kept (not through a gate)
				if (u == 179) { s_miss = s_nh ? 0 : s_miss + 1; if (s_miss >= 3) { s_spot = false; s_miss = 0; } }
				if (u == 179 && s_nh >= 2 && !s_spot) { s_spot = true; memcpy(s_sp, s_p0, sizeof(s_sp)); s_yaw = s_y0; fprintf(rf, "%u D%.1f SPOT\n", g_ppcTraceFrame, D); }
				if (s_hold && u >= 63 && u < 180) { const float qx = G(s_e * 0x4000 + 0x380) - s_pin[0], qz = G(s_e * 0x4000 + 0x388) - s_pin[1]; s_push = std::max(s_push, std::sqrt(qx * qx + qz * qz)); }
				if (s_hold && u >= 62 && u < 180) { G(s_e * 0x4000 + 0x380) = G(0x380) + fx * D; G(s_e * 0x4000 + 0x388) = G(0x388) + fz * D; G(s_e * 0x4000 + 0x384) = G(0x384); s_pin[0] = G(s_e * 0x4000 + 0x380); s_pin[1] = G(s_e * 0x4000 + 0x388); }
				const unsigned m = *(UINT16 *) &ram[0x1A003C ^ 2];
				if (rf && u >= 62 && u < 180)
				{
					const float dx = G(s_e * 0x4000 + 0x380) - G(0x380), dz = G(s_e * 0x4000 + 0x388) - G(0x388);
					const UINT32 er = 0x1A0000 + s_e * 0x4000; const bool can = !(*(const UINT32 *) &ram[er + 0x44] & 0x08038001u) && *(const UINT16 *) &ram[(er + 0x3F22) ^ 2] == 0;	// it can be hit (SpkAtkPlan's test)
					if (m != s_last) { fprintf(rf, "%u D%.1f M %u d%.2f %s\n", g_ppcTraceFrame, D, m, std::sqrt(dx * dx + dz * dz), !can ? "inv" : s_push > 0.45f ? "wall" : "ok"); fprintf(rf, "# push %.2f\n%u FACE %u %d body %u area %u\n", s_push, g_ppcTraceFrame, m, (int) FE(s_e) * 360 / 65536, (unsigned) *(const UINT16 *) &ram[(0x1A0000 + s_e * 0x4000 + 0x3F00) ^ 2], (unsigned) ram[0x10402D ^ 3]); s_last = m; }
					{	// every frame: the enemy's motion, state, body (waist, chest, head) and the player's hands
						static FILE *vf = fopen("vic.txt", "w"); auto J = [&](unsigned r, unsigned j, unsigned k) { return *(const float *) &ram[0x1A0000 + r * 0x4000 + 0x38C + j * 0x30 + 36 + k * 4]; };
						if (vf) { fprintf(vf, "%u %u %u %u %08X %d", g_ppcTraceFrame, m, s_e, (unsigned) *(const UINT16 *) &ram[(er + 0x3C) ^ 2], *(const UINT32 *) &ram[er + 0x44], (int) FE(s_e) * 360 / 65536);
						for (unsigned r = 0; r < 2; r++) for (unsigned j : { 0u, 1u, 2u, 5u, 9u, 13u, 17u }) fprintf(vf, " %.3f %.3f %.3f", J(r ? s_e : 0, j, 0), J(r ? s_e : 0, j, 1), J(r ? s_e : 0, j, 2)); fprintf(vf, "\n"); }
					}
					if ((short) HP(s_e) != s_hp) { fprintf(rf, "%u D%.1f HIT %u -%d d%.2f\n", g_ppcTraceFrame, D, m, s_hp - (short) HP(s_e), std::sqrt(dx * dx + dz * dz)); s_hp = (short) HP(s_e); s_nh++; if (s_hold) { HP(s_e) = 150; s_hp = 150; } }
					fflush(rf);
				}
			}
		}
		if (DevEnv("PONMI_BJ") && g_ppcTraceFrame > 2060)	// TEMP 12/22
		{
			static FILE *bl = fopen("bjlog.txt", "w");
			if (bl)
			{
				const UINT32 rob = 0x1A0000; auto F = [&](UINT32 o) { return *(const float *) &ram[rob + o]; };
				fprintf(bl, "%u %u %.3f %.3f %.3f |", g_ppcTraceFrame, (unsigned) *(const UINT16 *) &ram[(rob + 0x3C) ^ 2], F(0x380), F(0x384), F(0x388));
				for (int j = 0; j < 28; j++) { for (int k = 0; k < 12; k++) fprintf(bl, " %.3f", F(0x38C + j * 0x30 + k * 4)); fprintf(bl, " ;"); }
				fprintf(bl, "\n"); fflush(bl);
			}
		}
		if (const char *rd = DevEnv("PONMI_RAMDUMP"))	// TEMP 12/21: "f1,f2,.." = the work RAM at these frames
		{
			static UINT32 s_done = 0;
			for (const char *q = rd; q; q = strchr(q, ','), q = q ? q + 1 : nullptr)
				if ((UINT32) atoi(q) == g_ppcTraceFrame && s_done != g_ppcTraceFrame)
				{
					s_done = g_ppcTraceFrame; char fnm[40]; sprintf(fnm, "ramd_%05u.bin", g_ppcTraceFrame);
					if (FILE *fp = fopen(fnm, "wb")) { fwrite(&ram[0x100000], 1, 0xA8000, fp); fclose(fp); }
				}
		}
		if (DevEnv("PONMI_MOTSEQ"))	// TEMP 12/21: each player's motion changes in order (for pairing move slots)
		{
			static FILE *ms = fopen("motseq.txt", "w"); static unsigned s_last[20];
			static UINT32 s_st = ~0u; const UINT32 st = (UINT32) SpikeoutInStage(ram) << 16 | ram[0x10402C ^ 3] << 8 | ram[0x140104 ^ 3] | ram[0x1A1E0D ^ 3] << 24;
			if (ms && st != s_st) { s_st = st; fprintf(ms, "%u S %06X\n", g_ppcTraceFrame, st); fflush(ms); }
			for (unsigned nd = 0; ms && nd < 20; nd++)
			{
				const UINT32 rob = 0x1A0000 + nd * 0x4000;
				const unsigned m = *(const UINT16 *) &ram[(rob + 0x3C) ^ 2];
				if (m == s_last[nd]) continue;
				s_last[nd] = m;
				fprintf(ms, "%u %u %u %u %08X\n", g_ppcTraceFrame, nd, (unsigned) ram[(rob + 0x3F00) ^ 3], m, *(const UINT32 *) &ram[rob + 0x38]);
				fflush(ms);
			}
		}
		static const bool s_mu = DevEnv("PONMI_MOTUSE") != nullptr;	// 12/22 (owner: short stops in link play): only when asked for
		if (s_mu && ++s_t % 600 == 0)
			if (FILE *fp = fopen("motuse.txt", "w"))
			{
				for (int c = 0; c < 5; c++) for (int m = 1; m < 4096; m++) if (s_use[c][m]) fprintf(fp, "%d %d %u\n", c, m, s_use[c][m]);
				fclose(fp);
			}
	}
#endif
#ifdef PONMI_DEV
	if (const char *sp = DevEnv("PONMI_SYNCLOG"))	// TEMP 12/21: the state of all 20 fighters per game frame, to find where a cabinet leaves the others
	{
		static FILE *f = fopen(sp, "wb"); static UINT32 last = 0;
		const UINT32 sy = *(const UINT32 *) &ram[0x1000A8];
		if (f && sy != last)
		{
			last = sy;
			UINT32 r[4 + 28 + 20 * 8] = {}; int n = 0;
			r[n++] = 0x31434E53; r[n++] = sy; r[n++] = g_ppcTraceFrame; r[n++] = (ram[0x140104 ^ 3] << 24) | (ram[0x10402C ^ 3] << 16) | (ram[0x10402D ^ 3] << 8) | ram[0x10065B ^ 3];
			for (int i = 0; i < 28; i++) r[n++] = *(const UINT32 *) &ram[0x100040 + 4 * i];
			for (int k = 0; k < 20; k++)
			{
				const UINT32 b = 0x1A0000 + k * 0x4000;
				static const UINT16 o[6] = { 0x0, 0x380, 0x384, 0x388, 0x3C, 0x44 };
				for (int i = 0; i < 6; i++) r[n++] = *(const UINT32 *) &ram[b + o[i]];
				r[n++] = *(const UINT32 *) &ram[b + 0x3F00];
				r[n++] = k < 8 ? g_sbSlot[k] : 0;
			}
			fwrite(r, 4, n, f); if (sy % 60 == 0) fflush(f);
		}
	}
#endif
#ifdef PONMI_DEV
	if (DevEnv("PONMI_CONT"))	// TEMP 12/21: get knocked out at frame 2400, and what changes until we are back
	{
		static FILE *f = fopen("cont.txt", "w"); static UINT8 last[24] = {};
		const UINT32 rob = 0x1A0000 + (ram[0x10065B ^ 3] >= 1 && ram[0x10065B ^ 3] <= 8 ? ram[0x10065B ^ 3] - 1 : 0) * 0x4000;
		UINT16 &hp = *(UINT16 *) &ram[(rob + 0x3F02) ^ 2];
		if (g_ppcTraceFrame >= (UINT32) atoi(DevEnv("PONMI_CONT")) && g_ppcTraceFrame < 4000 && (short) hp > 1 && SpikeoutInStage(ram)) hp = 1;
		UINT8 v[24] = {}; for (int i = 0; i < 16; i++) v[i] = ram[(0x104008 + i) ^ 3];
		v[16] = ram[0x140104 ^ 3]; v[17] = ram[0x10402C ^ 3]; v[18] = ram[0x10402D ^ 3]; v[19] = ram[(rob + 0) ^ 3]; v[20] = ram[(rob + 3) ^ 3]; v[21] = (short) hp > 0; v[22] = ram[(rob + 0x3F00) ^ 3]; v[23] = ram[0x14002C ^ 3];
		if (f && memcmp(v, last, 24)) { memcpy(last, v, 24); fprintf(f, "%u:", g_ppcTraceFrame); for (int i = 0; i < 24; i++) fprintf(f, "%s%02X", i % 4 ? "" : " ", v[i]); fprintf(f, " t%d\n", g_aiContT0 ? (int) (g_ppcTraceFrame - g_aiContT0) : -1); fflush(f); }
		static int s_up = 0; if (s_sbContRow < 0) s_up = 0; else if (++s_up == 20) g_sbBotPick ^= 1;	// (the test's Shift)
		if (g_aiContT0 && g_ppcTraceFrame - g_aiContT0 < 200 && (g_ppcTraceFrame - g_aiContT0) % 25 == 10)
		{ char nm[64]; snprintf(nm, sizeof(nm), "cont_%d.bin", (int) (g_ppcTraceFrame - g_aiContT0)); if (FILE *fp = fopen(nm, "wb")) { fwrite(ram, 1, 0x800000, fp); fclose(fp); } }
	}
#endif
	if (!g_sbChars) return;
	SBIdleTick(ram);
	// 12/25 (owner: a NETLINK client could not pick the new characters): the client plays the host's recorded inputs, so
	// Sel8Input never runs here (it runs on the host, with this player's pad). The pick and the select screen's cursor are
	// the host's: they come in the followed node's own segment, +0x2F8 (bits 0-1 the set, 8-10 the body + 1, 11-15 the cell + 1)
	const bool netClient = g_satClone.on && NetlinkClientOn() && !NetlinkClientIsWatch();
	static UINT8 s_pub = 0;
	if (s_sbOwnLoad >= 0) { s_pub = (UINT8) s_sbOwnLoad; s_sbOwnLoad = -1; }
	// picked anew. 12/29 (owner: names showed only "_BOT"): not on the continue of a bot with a set character - it takes the same body again,
	// so the launcher's set on the body of the state's character made one that does not exist (AKEMI's set on White / Linda)
	if (ram[0x140104 ^ 3] == 2 || (s_sbContRow >= 0 && !(g_spikeoutAI && !SpkHumanHere() && g_spikeoutAIChar >= 0))) s_sbOwnKeep = false;
	if (netClient)
	{
		const UINT32 w = *(const UINT32 *) &ram[0x140100 + 0x2F8];	// (until the first segment: from the host's state)
		if ((w >> 16) == 0x5342u) s_pub = (UINT8) (w & 7);
		const unsigned me = ram[0x10065B ^ 3]; int cell = -1;
		// 12/26: with the inputs of this very frame (the select screen's segments hold no record of the node)
		if (const UINT32 sw = g_satClone.sbWord) { s_pub = (UINT8) (sw & 7); cell = (int) ((sw >> 11) & 31) - 1; }
		else
		{
			std::lock_guard<std::mutex> lk(g_spkSegNamesMx);
			if (g_spkSegNames.seq && me >= 1 && me <= 8 && g_spkSegNames.n[me - 1].ok) { s_pub = g_spkSegNames.n[me - 1].sb; cell = (int) g_spkSegNames.n[me - 1].cell - 1; }
		}
		s_sbOwn = s_pub; g_sel8Cell = cell >= 0 && cell < kSel8Cells ? cell : -1;
		if (g_sel8Cell >= 0) { int st, bd; SB12Of(g_sel8Cell, st, bd); s_sbOwn = (UINT8) st; }
	}
	if (g_spikeoutAI && !SpkHumanHere() && !Sel8Test() && !s_sbOwnKeep) s_sbOwn = (UINT8) g_sbBotPick;
	{	// 12/21 (owner: the close-up after the pick showed the old character): the own link state leaves 2 at the pick, the
		// game's select mode (0x104008 = 5) lasts until the close-up is over
		static bool sel = false;
		if (ram[0x140104 ^ 3] == 2) sel = true; else if (ram[0x104008 ^ 3] != 5) sel = false;
		g_sbSelect = sel ? s_sbOwn : -1; if (!sel && s_sbContRow < 0) g_sel8Cell = -1;
	}
	// 12/21: on a continue the choice counts from the pick on (the one lying there stays who it was until then)
	SBContSelect(ram);
	if (!netClient && (s_sbContRow < 0 || s_sbContDone)) s_pub = s_sbOwn;
	const bool spectator = g_satClone.on && !netClient;	// the satellite: the followed node's own choice comes with it
	if (!spectator) *(UINT32 *) &ram[0x140100 + 0x2F8] = 0x53420000u | s_pub | (g_sel8Cell >= 0 && g_sel8Cell < kSel8Cells ? (UINT32) (g_sel8Cell + 1) << 11 : 0) | (ram[0x140104 ^ 3] == 4 ? (UINT32) (ram[(0x1A3F00 + ((ram[0x10065B ^ 3] >= 1 && ram[0x10065B ^ 3] <= 8 ? ram[0x10065B ^ 3] - 1 : 0) * 0x4000)) ^ 3] % 4 + 1) << 8 : 0);	// 12/22: bits 8-10 = the body of who plays + 1 (for GAME SELECT's faces)
	if (!g_satClone.on) g_satInRec.sbWord = *(const UINT32 *) &ram[0x140100 + 0x2F8];	// 12/26: goes to a NETLINK client with this frame's inputs
	UINT8 sl[8] = {};
	const unsigned total = ram[0x10065A ^ 3], self = ram[0x10065B ^ 3];
	if (total < 1 || total > 8 || self < 1 || self > total) sl[0] = s_pub;
	else
	{
		SpkSegNames seg;
		{
			std::lock_guard<std::mutex> lk(g_spkSegNamesMx);
			seg = g_spkSegNames;
		}
		static unsigned seqLast = 0; static int still = 0;
		if (seg.seq == seqLast) still++; else { still = 0; seqLast = seg.seq; }
		const bool segFresh = seg.seq != 0 && still < 30;
		for (unsigned n = 0; n < total; n++)
		{
			UINT32 rec = 0x140100;
			if (n)
			{
				rec = *(const UINT32 *) &ram[0x150060 + 4 * n];
				if (rec < 0x150000 || rec > 0x160000 - 0x300 || (rec & 3)) continue;
			}
			const unsigned node = ((self - 1 + 8 * total - n) % total) + 1;
			UINT8 f = 0;
			if (n == 0 && !spectator) f = s_pub;
			else if (segFresh && seg.n[node - 1].ok) f = seg.n[node - 1].sb;
			else { const UINT32 w = *(const UINT32 *) &ram[rec + 0x2F8]; if ((w >> 16) == 0x5342u) f = (UINT8) (w & 7); }
			if (f > 4) f = 0;
			sl[node - 1] = f;
		}
	}
	// 12/30 (owner: the figures of MAKE A TEAM shook and stood at different heights, the demo's camera was off): before the select (mode
	// 0x104008 below 5) the figures are the game's own four, in the slots of the players: no player's flag counts for them
	if (ram[0x104008 ^ 3] < 5) memset(sl, 0, sizeof(sl));
	// 12/21 (owner, 8 linked: "05 is in another session"): the moves, hits and bones of a player hang on this flag, so one
	// frame of a wrong value on one cabinet puts that cabinet out of step. In a stage a flag only changes after 60 frames in
	// a row of the new value (it is settled long before, on the select screen)
	{
		auto &s_held = s_sbHeld; auto &s_cnt = s_sbCnt; auto &s_alive = s_sbAlive;	// alive: seen alive in this stage
		const bool inStage = SpikeoutInStage(ram);
		// 12/25: just joined (a state was loaded): nothing to hold, the flags in the state are the host's (the first second
		// was played with the old characters' moves otherwise, out of step with the host)
		if (s_sbLoaded) { s_sbLoaded = false; for (int k = 0; k < 8; k++) { s_held[k] = sl[k]; s_cnt[k] = 0; s_alive[k] = false; } }
		for (int k = 0; k < 8; k++)
		{
			if (!inStage) s_alive[k] = false; else if ((short) *(const UINT16 *) &ram[(0x1A0000 + k * 0x4000 + 0x3F02) ^ 2] > 0) s_alive[k] = true;
			if (sl[k] == s_held[k]) { s_cnt[k] = 0; continue; }
			// (a player who is down - a continue - 20 frames: they are back ~60 frames after the pick)
			const bool down = s_alive[k] && (short) *(const UINT16 *) &ram[(0x1A0000 + k * 0x4000 + 0x3F02) ^ 2] <= 0;
			if (inStage && ++s_cnt[k] < (down ? 20 : 60))
			{
				if (s_cnt[k] == 1) { printf("SBChars: player %d flag %u -> %u in the stage, sync %u (held)\n", k + 1, s_held[k], sl[k], *(const UINT32 *) &ram[0x1000A8]); fflush(stdout); }
				sl[k] = s_held[k];
			}
			else { s_held[k] = sl[k]; s_cnt[k] = 0; }
		}
	}
	if (!g_spikeoutSpikeJr) for (int k = 0; k < 8; k++) ram[(0x0FE8 + k) ^ 3] = sl[k] == 4 ? 4 : 0;	// 12/29: which character a player who picked "Spike" is (the caves of SpikeoutSpikeJr)
	if (g_sbForceAll) for (int k = 0; k < 8; k++) sl[k] = 1;	// dev check: every player (the attract too)
	// 12/28 (owner: Hikaru's body broke while waiting for the others after the pick): the select's figures stand in the slot of their body
	// (Linda's = slot 2), so they moved by the set of whoever plays there (player 3), and when that one's choice changed, the pose went on
	// in a motion that is much shorter. On the select every figure is our own choice.
	const bool ownFigures = g_sbSelect >= 0 && ram[0x104008 ^ 3] == 5;
	for (int k = 0; k < 8; k++) g_sbSlot[k] = ownFigures ? (UINT8) g_sbSelect : sl[k];
	g_sbSelf = self >= 1 && self <= 8 ? (int) self - 1 : 0;
	for (int k = 0; k < 8; k++)
	{
		const UINT32 r = 0x1A0000 + k * 0x4000;
		g_sbBody[k] = (*(const UINT32 *) &ram[r] & 1) && (INT16) *(const UINT16 *) &ram[(r + 0x3F04) ^ 2] > 0 ? ram[(r + 0x3F00) ^ 3] : 0xFF;
		if (g_sbBody[k] == 4) g_sbBody[k] = 0;	// (Junior has Spike's icon)
		for (int i = 0; i < 3; i++) g_sbPos[k][i] = *(const float *) &ram[r + 0x380 + 4 * i];
	}
	{	// 12/22: for the screens after joining a running game
		SBTeamInfo ti = {}; const bool lk = total >= 1 && total <= 8 && self >= 1 && self <= total; const unsigned me = lk ? self - 1 : 0;
		ti.ownSB = sl[me]; ti.gameSelect = ram[0x104008 ^ 3] == 5 && (ram[0x104009 ^ 3] == 3 || ram[0x104009 ^ 3] == 6);
		// from what each cabinet sent (the game's own list of the others can hold ourselves come round instead of one of them)
		UINT8 bd[8]; memset(bd, 255, sizeof(bd)); int gm[8] = {};
		int id[8]; for (int &v : id) v = -1;	// the running game of every cabinet; -2 = on the select / joining the game gm
		SpkSegNames sg; { std::lock_guard<std::mutex> g(g_spkSegNamesMx); sg = g_spkSegNames; }
		for (unsigned k = 0; lk && k < total; k++)
		{
			const UINT8 st = k == me ? ram[0x140104 ^ 3] : sg.n[k].ok ? sg.n[k].link : 0;
			gm[k] = k == me ? *(const UINT16 *) &ram[(0x140100 + 0x3C) ^ 2] : sg.n[k].game;
			id[k] = st == 4 ? gm[k] : st == 2 ? -2 : -1;
			const UINT8 b = k == me ? (UINT8) ((*(const UINT32 *) &ram[0x140100 + 0x2F8] >> 8) & 7) : sg.n[k].ok ? sg.n[k].body : 0; if (b >= 1 && b <= 4) bd[k] = b - 1;
		}
		for (unsigned k = 0; k < 8; k++)
		{
			if (k != me && id[k] != -1 && gm[k] == gm[me]) { ti.join[ti.n] = id[k] < 0; ti.body[ti.n] = bd[k]; ti.sb[ti.n++] = sl[k]; }
			if (id[k] < 0) continue;
			if (std::find(id, id + k, id[k]) != id + k) continue;	// the game is in the list
			for (unsigned j = k; j < 8; j++) if (id[j] == id[k]) { ti.gbody[ti.ng][ti.gn[ti.ng]] = bd[j]; ti.gsb[ti.ng][ti.gn[ti.ng]++] = sl[j]; }
			ti.ng++;
		}
		g_sbTeam = ti;
	}
	// 12/21 (owner: the clothes in the 8 colours too): the game's own colour bytes (fa_player +0xA0 + slot, 0-7 in pick order)
	{
		const UINT32 fa = *(const UINT32 *) &ram[0x104114] & 0x7FFFFF;
		static const char *test = DevEnv("PONMI_SBCOL");	// dev check: 1-8 = every player in that colour, 9 = one after the other
		for (int k = 0; k < 8; k++)
		{
			UINT8 c = (fa >= 0x100000 && fa < 0x7FFF00) ? ram[(fa + 0xA0 + k) ^ 3] : 0;
			if (c > 7) c = g_sbSlot[k] == 1 ? 1 : 0;	// 0xFF = not picked yet (the select screen): the first of the order
			const UINT8 lk = g_costumeRandRam ? ram[(0x0FE0 + k) ^ 3] : 0; if (lk >= 1 && lk <= 16) c = (lk - 1) & 7;	// CostumeRandom
			if (test) { const int t = atoi(test); c = (UINT8) (t == 9 ? (g_ppcTraceFrame / 60 + k) & 7 : (t - 1) & 7); }
			g_sbColour[k] = c;
		}
	}
	// 12/20 (owner: the HUD's name and face): the own node's character id (Rob +0x3F00: 0 Spike, 1 White, 2 Linda, 3 Tenshin)
	{
		const unsigned me = (total >= 1 && total <= 8 && self >= 1 && self <= total) ? self : 1;
		int chr = (int) ram[(0x1A0000 + (me - 1) * 0x4000 + 0x3F00) ^ 3];
		g_sbHudChar = (sl[me - 1] && chr >= 0 && (chr <= 3 || (chr == 4 && sl[me - 1] == 4))) ? (chr & 3) + (sl[me - 1] - 1) * 4 : -1;	// 12/22: 4-7 the third set (TileGen's pictures 4-7)
		for (int i = 0; i < 8; i++) { g_sbNode[i] = sl[i]; g_sbListChr[i] = sl[i] ? (sl[i] - 1) * 4 + (ram[(0x1A0000 + i * 0x4000 + 0x3F00) ^ 3] & 3) : -1; }
		g_sbListOn = ram[0x140104 ^ 3] == 4;	// own link state: in a game
		SBGripTick(ram, sl);
		// 12/22 (owner: after the appeal the body broke when nobody touched the lever): Spikers Battle's appeal is longer than the
		// thanks it stands in for and its record's end op does not run, so the action never ended and the motion ran past its last
		// frame. On its last frame we do what the thanks' end op does (0x15: Rob +0x38 = (+0x38 & 0xDF00) | 0x0100 = the stance);
		// the game then goes to the stance motion as after its own thanks. Every cabinet does it on the same frame.
		for (int i = 0; i < 8; i++)
		{
			if (!sl[i]) continue;
			const UINT32 rob = 0x1A0000 + i * 0x4000;
			const unsigned body = ram[(rob + 0x3F00) ^ 3], m = *(const UINT16 *) &ram[(rob + 0x3C) ^ 2], fr = *(const UINT16 *) &ram[(rob + 0x3E) ^ 2];
			UINT16 &act = *(UINT16 *) &ram[(rob + 0x38) ^ 2];
			// 12/24: the appeals are the special with the lever turned round now (SBMotions.cpp Special). Their lengths:
			static const unsigned kM[4] = { 3383, 3349, 2808, 3382 };
			static const unsigned kL[4][4] = { { 330, 240, 252, 394 }, { 186, 408, 248, 244 }, { 248, 245, 303, 230 }, { 0, 0, 0, 244 } };
			unsigned last = sl[i] <= 4 && body < 4 && m == kM[body] ? kL[sl[i] - 1][body] : 0;
			if (sl[i] == 1 && body == 1) { if (m == 2024) last = 304; else if (m == 3314) last = 134; }	// Alberto: a win pose there, the appeals are his thanks and sorry
			if (last && fr >= last - 1 && act == 0) act = (UINT16) ((act & 0xDF00) | 0x0100);
		}
		// 12/21 (8 linked: from stage 2 on the new characters had the old names and faces): the own name is at 5,1 (2 rows)
		// and the face at 1,2 (4 x 5) of layer 0 - read where their tiles are now
		if (g_sbHudChar >= 0)
		{
			auto tile = [&](int x, int y) { return (int) (*(const UINT16 *) &ram[(0x188000 + y * 128 + x * 2) ^ 2] & 0x3FFF); };
			chr &= 3;
			const int nb = tile(5, 1) & ~0x7F, nc = chr == 3 ? 9 : 7;
			bool ok = nb != 0;
			for (int r = 0; r < 2 && ok; r++)
				for (int c = 0; c < nc && ok; c++) { const int t = tile(5 + c, 1 + r); ok = (t & ~0x7F) == nb && SBHudNameTile(chr, 0x3500 + (t & 0x7F)) >= 0; }
			if (ok) g_sbHudNameBase = nb;
			const int fb = tile(4, 2) & ~0x7F;
			ok = fb != 0;
			for (int r = 0; r < 5 && ok; r++) ok = tile(4, 2 + r) == fb + r * 0x10 + chr * 4 + 3;
			if (ok) g_sbHudFaceBase = fb;
		}
	}
}
SpkNameTags g_spkNameTagHist[4] = {};   // 12/05: the last 4 (the picture is drawn from one of them: Main.cpp picks it by the camera)
volatile unsigned g_spkNameTagHi = 0;
static int g_nameTagDelay = 0;
static float g_nameTagSmooth = 0.0f;   // ini NameTagSmooth: 0 = the raw position; 1 = steadied (12/05, owner: "it sways - keep it fixed")   // ini NameTagDelay: frames (0-3) - the picture is drawn from the frame before (12/05: the tags swayed)
// 12/22 (owner: "show the Spikers Battle characters' special's hit spheres - they seem narrow"): ini HitSpheres = 1 - the
// spheres the hit test 0x27908 uses (Rob +0x1700 -> 4 + sphere i x 12 = its centre, +0x19A8 + i x 4 its radius, +0x1BD4 the
// spheres in use): a player's move's attack spheres while they hit (SBAttackSet; a Spikers Battle player's g_sbHitScale times
// larger, as the test does) and the enemies' spheres as the ones hit (all 26). Main.cpp draws them, picked by the tags' camera.
struct SpkHitViz { int n; float p[320][4]; uint8_t kind[320]; };	// kind 1 = SB player attack, 2 = other player attack, 3 = enemy body
SpkHitViz g_spkHitVizHist[4] = {};
bool g_spkHitViz = false;
static void SpkHitVizFill(const UINT8 *ram, SpkHitViz &v)
{
	v.n = 0;
	for (unsigned slot = 0; slot < 20; slot++)
	{
		const UINT32 rob = 0x1A0000 + slot * 0x4000, w0 = *(const UINT32 *) &ram[rob];
		if (!(w0 & 1) || (short) *(const UINT16 *) &ram[(rob + 0x3F02) ^ 2] <= 0) continue;
		const UINT32 ptr = *(const UINT32 *) &ram[rob + 0x1700] & 0x7FFFFF, mask = *(const UINT32 *) &ram[rob + 0x1BD4];
		if (ptr < 0x1000 || ptr > 0x7FF000) continue;
		const bool player = slot < 8 && !(w0 & 2);
		const bool sb = player && ram[(rob + 0x3F00) ^ 3] < 4 && g_sbNode[slot] != 0;
		// a player: the spheres of its move while it hits (the window of 0x27960); an enemy: its spheres as the one hit
		UINT32 set = 0xFFFFFFC0u;
		if (player)
		{
			const int f = *(const UINT16 *) &ram[(rob + 0x3E) ^ 2], a = *(const UINT16 *) &ram[(rob + 0x1E0C) ^ 2], b = *(const UINT16 *) &ram[(rob + 0x1E0E) ^ 2];
			set = ((*(const UINT32 *) &ram[rob + 0x1E04] & 0x00800000u) && f >= a - 2 && f < b + 9) ? SBAttackSet(ram, rob) : 0;
		}
		for (unsigned i = 0; i < 26 && v.n < 320; i++)
		{
			const UINT32 bit = 0x80000000u >> i;
			if (!(set & bit) || !(mask & bit)) continue;
			float r = *(const float *) &ram[rob + 0x19A8 + i * 4];
			if (!(r > 0.001f && r < 5.0f)) continue;
			if (sb) r *= g_sbHitScale;
			const UINT32 a = ptr + 4 + i * 12;
			v.p[v.n][0] = *(const float *) &ram[a]; v.p[v.n][1] = *(const float *) &ram[a + 4]; v.p[v.n][2] = *(const float *) &ram[a + 8]; v.p[v.n][3] = r;
			v.kind[v.n++] = (UINT8) (sb ? 1 : player ? 2 : 3);
		}
	}
}
// 12/29 (owner): the others' list for TileGen / Render2D, in the order of the game's own (0x1AA90..0x1AD20): players 0-7 whose
// bit is set in the list of those in this game, without ourselves and those whose Rob +0 has 0x400
AllyList g_allyList = {};
static void SpikeoutAllyListUpdate(const UINT8 *ram)
{
	AllyList a = {};
	a.on = ram[0x140104 ^ 3] == 4 && !SpikeoutAttract(ram);
	a.frame = g_ppcTraceFrame;
	const UINT32 p = *(const UINT32 *) &ram[0x140004] & 0x7FFFFF;
	const unsigned self = ram[0x10065B ^ 3];
	if (a.on && p >= 0x1000 && p < 0x7FFF00 && !(p & 3))
	{
		const UINT32 in = *(const UINT32 *) &ram[p + 0x28];
		static const char *const kChar[5] = { "SPIKE", "WHITE", "LINDA", "TENSHIN", "JUNIOR" };
		for (unsigned k = 0; k < 8; k++)
		{
			const UINT32 r = 0x1A0000 + k * 0x4000, w = *(const UINT32 *) &ram[r];
			if (!(in & (0x80000000u >> k)) || k + 1 == self || (w & 0x400)) continue;
			AllyEntry &e = a.e[a.n++];
			const unsigned ch = ram[(r + 0x3F00) ^ 3], h = *(const UINT16 *) &ram[(r + 0x3F06) ^ 2];
			const char *sbn = SBCharName(ch, k);
			snprintf(e.name, sizeof(e.name), "%s", sbn ? sbn : kChar[ch < 5 ? ch : 0]);
			e.colour = g_sbColour[k] & 7;
			e.sp = std::min<int>(5, ram[(r + 0x3F25) ^ 3]);
			e.down = (w & 0x04000000u) != 0;
			e.help = h != 0 && h < 150 && !e.down;
		}
	}
	g_allyList = a;
}
static void SpikeoutNameTagsUpdate(const UINT8 *ram, const UINT8 *crom)
{
	SpkNameTags nt = {};
	nt.f = g_ppcTraceFrame;
	nt.self = -1;
	static SpkNameTags hist[4] = {};
	static unsigned hi = 0;
	auto done = [&]() {
		hist[hi & 3] = nt;
		g_spkNameTags = hist[(hi - (unsigned) g_nameTagDelay) & 3];
		g_spkNameTagHist[hi & 3] = nt;
		if (g_spkHitViz) SpkHitVizFill(ram, g_spkHitVizHist[hi & 3]);
		hi++;
		g_spkNameTagHi = hi;
	};
	if (SpikeoutAttract(ram) || ram[(0x140100 + 4) ^ 3] != 4) return done();
	auto rf = [&](UINT32 a) { return *(const float *) &ram[a]; };
	if (g_satView.on && g_satView.cam && g_satView.camValid)
	{
		memcpy(nt.cam, g_satView.camEye, sizeof(nt.cam));
		memcpy(nt.itr, g_satView.camTgt, sizeof(nt.itr));
	}
	else
	{
		const UINT32 cam = *(const UINT32 *) &ram[0x104150] & 0x7FFFFF;
		if (cam < 0x100000 || cam >= 0x7FF000) return done();
		for (int k = 0; k < 3; k++) { nt.cam[k] = rf(cam + 0x10 + 4 * k); nt.itr[k] = rf(cam + 0x404 + 4 * k); }
	}
	unsigned total = ram[0x10065A ^ 3], self = ram[0x10065B ^ 3];
	if (total < 1 || total > 8 || self < 1 || self > total) return done();
	if (!g_satView.on) nt.self = (int) self - 1;
	static const char *const kChar[5] = { "SPIKE", "WHITE", "LINDA", "TENSHIN", "JUNIOR" };
	// 12/05 (owner: a netlink client showed our name over the bot P4): the names by node number, from the segments the
	// nodes sent this frame (SimNetBoard.cpp); the game's records only when there are none (no link)
	SpkSegNames seg;
	{
		std::lock_guard<std::mutex> lk(g_spkSegNamesMx);
		seg = g_spkSegNames;
	}
	static unsigned segSeqLast = 0; static int segStill = 0;
	if (seg.seq == segSeqLast) segStill++; else { segStill = 0; segSeqLast = seg.seq; }
	const bool segFresh = seg.seq != 0 && segStill < 30;
	for (unsigned n = 0; n < total && nt.n < 8; n++)
	{
		UINT32 rec = 0x140100;
		if (n)
		{
			rec = *(const UINT32 *) &ram[0x150060 + 4 * n];
			if (rec < 0x150000 || rec > 0x160000 - 0x300 || (rec & 3)) continue;
		}
		if (ram[(rec + 4) ^ 3] != 4) continue;                                 // not in a game
		const unsigned node = ((self - 1 + 8 * total - n) % total) + 1;
		const UINT32 r = 0x1A0000 + (node - 1) * 0x4000;
		if (!(*(const UINT32 *) &ram[r] & 1) || (INT16) *(const UINT16 *) &ram[(r + 0x3F04) ^ 2] <= 0) continue;
		SpkNameTag &t = nt.t[nt.n];
		t.slot = (int) node - 1;
		memset(t.av, 0, sizeof(t.av));
		{ const UINT32 fa = *(const UINT32 *) &ram[0x104114];   // 12/05 (owner: the tag in the costume's colour): fa_player +0xA0 + slot = colour 0-7
		  t.col = (fa >= 0x100000 && fa < 0x7FFF00) ? (ram[(fa + 0xA0 + t.slot) ^ 3] & 7) : (t.slot & 7);
		  const UINT8 lk = g_costumeRandRam ? ram[(0x0FE0 + (t.slot & 7)) ^ 3] : 0; if (lk >= 1 && lk <= 16) t.col = lk - 1; }   // 12/06 CostumeRandom: the costume's look 0-15
		t.hp = (INT16) *(const UINT16 *) &ram[(r + 0x3F02) ^ 2]; t.hpMax = (INT16) *(const UINT16 *) &ram[(r + 0x3F04) ^ 2];   // 12/05 (owner): the HP bar under the name
		t.chr = ram[(r + 0x3F00) ^ 3];   // 12/07 (owner): the tag's background by character
		// 12/10 (owner): the HELP state, the game's own test (ally HUD 0x1ABC8): Rob +0x3F06 not 0 and under 150, Rob +0 bit
		// 0x08000000 off (the HUD then shows HELP every other 16 frames). 12/10 later (owner): no HELP text on the tag - the
		// HP bar flashes red / yellow / green, a colour a frame (Main.cpp)
		{
			const unsigned h6 = *(const UINT16 *) &ram[(r + 0x3F06) ^ 2];
			t.help = h6 != 0 && h6 < 150 && !(*(const UINT32 *) &ram[r] & 0x08000000u);
		}
		t.sp = ram[(r + 0x3F25) ^ 3];   // 12/05 (owner): the special stock (0-5) as lightning marks right of the bar
		t.bot = *(const UINT32 *) &ram[rec + 0x2FC] == SPIKEOUT_BOT_MARK;
		// 12/05 (owner): a clone (the satellite, a netlink client) - the followed node's own name / bot mark come from its
		// segment (SimNetBoard.cpp SpkCloneOwnName), the clone's own record does not have them
		// (the segment's records: the one most like our own record's game part, +0x000..+0x22F, is the node's own)
		const SpkCloneRec *cr = nullptr;
		if (n == 0 && g_satClone.on && g_spkCloneOwnSeq != 0)
		{
			int best = -1;
			const int cn = std::min((int) g_spkCloneRecN, 4);
			for (int c = 0; c < cn; c++)
			{
				int same = 0;
				for (unsigned b = 0; b < 0x230; b++)
					same += g_spkCloneRecs[c].b[b] == ram[(rec + b) ^ 3];
				if (same > best) { best = same; cr = &g_spkCloneRecs[c]; }
			}
		}
		const bool cloneOwn = cr != nullptr;
		char cloneName[132] = {}; uint8_t cloneAv[25] = {};
		if (cloneOwn)
		{
			const uint8_t *b = cr->b;
			if (!t.bot)
				t.bot = (((uint32_t) b[0x2FC] << 24) | ((uint32_t) b[0x2FD] << 16) | ((uint32_t) b[0x2FE] << 8) | b[0x2FF]) == SPIKEOUT_BOT_MARK;
			for (unsigned i = 0; i < 127 && b[0x240 + i]; i++)
				cloneName[i] = (char) b[0x240 + i];
			memcpy(cloneAv, b + 0x2DC, sizeof(cloneAv));
		}
		const SpkSegName1 &sg = seg.n[(node - 1) & 7];
		const bool useSeg = segFresh && sg.ok;
		if (useSeg)
			t.bot = sg.bot;
		if (t.bot)
		{
			unsigned ch = ram[(r + 0x3F00) ^ 3];
			const char *sbn = SBCharName(ch, (node - 1) & 7);   // 12/20: a Spikers Battle character
			snprintf(t.name, sizeof(t.name), "%s_BOT", sbn ? sbn : ch < 5 ? kChar[ch] : "PLAYER");
		}
		else if (useSeg)
		{
			memcpy(t.name, sg.name, sizeof(sg.name));
			memcpy(t.av, sg.av, sizeof(t.av));
		}
		else if (cloneOwn && cloneName[0])
		{
			memcpy(t.name, cloneName, sizeof(t.name));
			memcpy(t.av, cloneAv, sizeof(t.av));
		}
		else if (*(const UINT32 *) &ram[rec + 0x23C] == 0x4E414D31u)
		{
			for (unsigned i = 0; i < 25; i++)
				t.av[i] = ram[(rec + 0x2DC + i) ^ 3];
			unsigned i = 0;
			for (; i < 127; i++)
			{
				char c = (char) ram[(rec + 0x240 + i) ^ 3];
				if (!c) break;
				t.name[i] = c;
			}
			t.name[i] = 0;
		}
		if (!t.name[0]) continue;                                              // nobody there (an empty stream slot)
		t.pos[0] = rf(r + 0x380); t.pos[1] = rf(r + 0x384) + g_nameTagHeight; t.pos[2] = rf(r + 0x388);
		// 12/05 (owner: the tag swayed): the Rob's position moves with every punch / grab / step of the body, not with the head
		// alone - the tag follows it smoothly (side 35 %, height 12 % a frame) and jumps only on a big move (warp, knock-away)
		{
			static float sm[28][3]; static UINT32 seen[28]; static bool have[28];
			const int k = t.slot & 7;   // (bosses: 8 + slot, below)
			const float dx = t.pos[0] - sm[k][0], dy = t.pos[1] - sm[k][1], dz = t.pos[2] - sm[k][2];
			if (!have[k] || g_nameTagSmooth <= 0.0f || g_ppcTraceFrame - seen[k] > 10 || dx * dx + dy * dy + dz * dz > 2.5f * 2.5f)
				memcpy(sm[k], t.pos, sizeof(t.pos));
			else
			{
				const float ks = std::min(1.0f, 0.35f / g_nameTagSmooth), ky = std::min(1.0f, 0.12f / g_nameTagSmooth);
				sm[k][0] += dx * ks; sm[k][1] += dy * ky; sm[k][2] += dz * ks;
			}
			have[k] = true;
			seen[k] = g_ppcTraceFrame;
			memcpy(t.pos, sm[k], sizeof(t.pos));
		}
		nt.n++;
	}
	// 12/07 (owner: "the class 4 bosses: a name and an HP bar over the head, as the players"): enemy slots from the player
	// count to 19, live, class (Rob +0x73) 4+, not 0x26 (+0x3F00), HP > 0 - as the satellite's boss bars. The name from the
	// game's name table (CROM 0xFFF80A60 + (Rob +0x15C) * 4, the HUD's enemy name). No special stock marks.
	// 12/07 (owner: "the small fry too, at 50 % of a player's tag"): the other live enemies (class 0-3) the same way (mob)
	for (unsigned slot = total; slot < 20 && nt.n < 28; slot++)
	{
		const UINT32 r = 0x1A0000 + slot * 0x4000;
		if (!(*(const UINT32 *) &ram[r] & 1) || ram[(r + 0x3F00) ^ 3] == 0x26) continue;
		const bool isBoss = ram[(r + 0x73) ^ 3] >= 4;
		const int hp = (INT16) *(const UINT16 *) &ram[(r + 0x3F02) ^ 2], hpMax = (INT16) *(const UINT16 *) &ram[(r + 0x3F04) ^ 2];
		if (hp <= 0 || hpMax <= 0) continue;
		SpkNameTag &t = nt.t[nt.n];
		t = SpkNameTag{};
		t.slot = (int) slot; t.boss = isBoss; t.mob = !isBoss; t.help = false; t.hp = hp; t.hpMax = hpMax; t.sp = 0; t.col = 0;
		{
			const unsigned idx = *(const UINT16 *) &ram[(r + 0x15C) ^ 2];
			const UINT32 p = (crom && idx < 2000) ? *(const UINT32 *) &crom[0x780A60 + idx * 4] : 0;
			if (p >= 0xFF800000u && p < 0xFFFFFFF0u)
			{
				const UINT32 o = p - 0xFF800000u;
				int n = 0;
				for (; n < 31; n++) { const UINT8 ch = crom[(o + n) ^ 3]; if (ch < 0x20 || ch >= 0x7F) break; t.name[n] = (char) ch; }
				t.name[n] = 0;
			}
		}
		if (!t.name[0]) snprintf(t.name, sizeof(t.name), isBoss ? "BOSS" : "ENEMY");
		t.pos[0] = rf(r + 0x380); t.pos[1] = rf(r + 0x384) + g_nameTagHeight; t.pos[2] = rf(r + 0x388);
		{
			static float sm[20][3]; static UINT32 seen[20]; static bool have[20];
			const int k = (int) slot;
			const float dx = t.pos[0] - sm[k][0], dy = t.pos[1] - sm[k][1], dz = t.pos[2] - sm[k][2];
			if (!have[k] || g_nameTagSmooth <= 0.0f || g_ppcTraceFrame - seen[k] > 10 || dx * dx + dy * dy + dz * dz > 2.5f * 2.5f)
				memcpy(sm[k], t.pos, sizeof(t.pos));
			else
			{
				const float ks = std::min(1.0f, 0.35f / g_nameTagSmooth), ky = std::min(1.0f, 0.12f / g_nameTagSmooth);
				sm[k][0] += dx * ks; sm[k][1] += dy * ky; sm[k][2] += dz * ks;
			}
			have[k] = true;
			seen[k] = g_ppcTraceFrame;
			memcpy(t.pos, sm[k], sizeof(t.pos));
		}
		nt.n++;
	}
	done();
}

// 11/20 (owner) satellite overlay: stage / area, the followed player's life, the bosses (Stream/Satellite.h SatHud).
// Names: the game's name table, CROM 0xFFF80A60 + (Rob +0x15C) * 4 -> a string (the HUD's enemy name, 0x1B4A0).
static void SatelliteHudUpdate(const UINT8 *ram, const UINT8 *crom)
{
	SatHud &h = g_satView.hud;
	h.valid = false;
	h.nBoss = 0;
	h.nAlly = 0;
	h.self = g_satClone.view >= 1 && g_satClone.view <= 8 ? g_satClone.view : g_satClone.node;   // 11/21: the shown player
	// 11/21 (owner): LOADING... while someone joins (a node's join flags), in the area-change passage (area 36), or while no
	// player is on the field (the stage / area change: every player's Rob +0 bit 1 goes off together).
	{
		bool anyOn = false;
		for (int s = 0; s < 8; s++) if (*(const UINT32 *) &ram[0x1A0000 + (UINT32) s * 0x4000] & 1) anyOn = true;
		h.loading = g_satClone.joining || ram[0x10402D ^ 3] == SPIKEOUT_AREA_GATE_PASSAGE || !anyOn;
	}
	int node = h.self;   // 11/21: the chase camera's player (g_satClone.view)
	if (!g_satView.inGame || node < 1 || node > 8)
		return;
	auto r16 = [&](UINT32 a) { return (int) (INT16) *(const UINT16 *) &ram[a ^ 2]; };
	h.stage = ram[0x10402C ^ 3];
	h.area = ram[0x10402D ^ 3];
	UINT32 me = 0x1A0000 + (UINT32) (node - 1) * 0x4000;
	h.hp = r16(me + 0x3F02);
	h.hpMax = r16(me + 0x3F04);
	// a name from the game's name table (CROM 0xFFF80A60, index n: 0 SPIKE 1 WHITE 2 LINDA 3 TENSHIN 4 JUNIOR ...)
	auto nameOf = [&](unsigned idx, char out[16])
	{
		out[0] = 0;
		if (!crom || idx >= 2000)
			return;
		UINT32 p = *(const UINT32 *) &crom[0x780A60 + idx * 4];
		if (p < 0xFF800000u || p >= 0xFFFFFFF0u)
			return;
		UINT32 o = p - 0xFF800000u;
		int n = 0;
		for (; n < 15; n++)
		{
			UINT8 ch = crom[(o + n) ^ 3];
			if (ch < 0x20 || ch >= 0x7F)
				break;
			out[n] = (char) ch;
		}
		out[n] = 0;
	};
	{
		unsigned ch = ram[(me + 0x3F00) ^ 3];
		nameOf(ch <= 4 ? ch : 0, h.name);
		if (ch > 4) snprintf(h.name, sizeof(h.name), "P%d", node);
		if (const char *sbn = SBCharName(ch, (node - 1) & 7)) snprintf(h.name, sizeof(h.name), "%s", sbn);   // 12/20
	}
	for (int slot = 8; slot < 20 && h.nBoss < 4; slot++)
	{
		UINT32 r = 0x1A0000 + (UINT32) slot * 0x4000;
		if (!(*(const UINT32 *) &ram[r] & 1) || ram[(r + 0x73) ^ 3] < 4 || ram[(r + 0x3F00) ^ 3] == 0x26)
			continue;
		int hp = r16(r + 0x3F02);
		if (hp <= 0)
			continue;
		const int bi = h.nBoss;
		SatHudBoss &b = h.boss[h.nBoss++];
		b.hp = hp;
		b.hpMax = r16(r + 0x3F04);
		nameOf(*(const UINT16 *) &ram[(r + 0x15C) ^ 2], b.name);
		// 11/22 (owner): its move under the bar. A move other than 00 (none) / 01 (let go) is latched with its steps when it
		// starts (the game puts 01 there as soon as a B move's input is fed); shown until the boss is back in its stance
		// (mot_kind kamae 0x00400000 with attack 0x00800000 off), then 20 frames more.
		{
			struct Mv { int act = -1, n = 0, step = -1; uint8_t seq[16] = {}; bool on = false; UINT32 idleF = 0; };
			static Mv mv[20];
			Mv &m = mv[slot];
			const int act = r16(r + 0x22C2) & 0xFF, step = ram[(r + 0x227A) ^ 3];
			const UINT32 ek = *(const UINT32 *) &ram[r + 0x44];
			if (act > 0x01 && (act != m.act || (step != 0xFF && step < m.step) || !m.on))
			{
				if (act != m.act || !m.on || step < m.step)
				{
					m.act = act; m.n = 0; m.on = true; m.idleF = 0;
					for (int k = 0; k < 16; k++) { const uint8_t v = ram[(r + 0x227C + k) ^ 3]; if (v == 0xFF) break; m.seq[m.n++] = v; }
				}
			}
			if (m.on)
			{
				m.step = (act == m.act && step != 0xFF) ? step : -1;
				const bool idle = !(ek & 0x00800000u) && (ek & 0x00400000u) && m.step < 0;
				if (!idle) m.idleF = 0;
				else if (!m.idleF) m.idleF = g_ppcTraceFrame ? g_ppcTraceFrame : 1;
				else if (g_ppcTraceFrame - m.idleF >= 20u) { m.on = false; m.act = -1; }
			}
			h.bossMvN[bi] = m.on ? m.n : 0;
			h.bossMvAct[bi] = m.act;
			h.bossMvStep[bi] = m.step;
			h.bossMvAtk[bi] = (ek & 0x00800000u) != 0;
			for (int k = 0; k < 16; k++) h.bossMvSeq[bi][k] = m.seq[k];
		}
	}
	// 11/21 (owner): name colours and bots for the list. A player's name colour number 0-7 (fa_player +0xA0 + slot; same
	// character colours in pick order) picks the name image 0x9A-0x9D / 0xF6-0xF9 (HudColors); its palette (xBGR555 after
	// the count, pattern table of the copies at bank 13 + 0x3E0000) gives the colour: the most vivid entry (the brightest
	// for the grey / white ones). A bot cabinet carries "BOT!" at +0x2FC of its link record (copies at 0x150400 + k * 0x300).
	static uint32_t nameCol[8] = {}; static bool colDone = false;
	if (!colDone && crom)
	{
		colDone = true;
		static const UINT16 img[8] = { 0x9A, 0x9B, 0x9C, 0x9D, 0xF6, 0xF7, 0xF8, 0xF9 };
		const UINT32 BANK13 = 0x800000 + 13 * 0x800000;
		for (int k = 0; k < 8; k++)
		{
			UINT32 p = *(const UINT32 *) &crom[BANK13 + 0x3E0000 + 4 * img[k]];
			if ((p & 0xFF000000u) != 0xFF000000u || p == 0xFFFFFFFFu) continue;   // (HudColors not applied: unused table)
			const UINT32 base = BANK13 + (p & 0x7FFFFF);
			auto H = [&](UINT32 off) { return *(const UINT16 *) &crom[base + (off ^ 2)]; };
			unsigned cnt = H(0); if (cnt > 64) cnt = 0;
			float bestS = -1.0f; UINT16 best = 0;
			for (unsigned j = 0; j < cnt; j++)
			{
				UINT16 c = H(2 + 2 * j);
				if ((c & 0x7FFF) == 0) continue;
				float r = (c & 31) / 31.0f, g = ((c >> 5) & 31) / 31.0f, b = ((c >> 10) & 31) / 31.0f;
				float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
				float score = (mx - mn) * mx * 4.0f + mx;          // vivid first; among greys the brightest
				if (score > bestS) { bestS = score; best = c; }
			}
			if (bestS >= 0.0f)
				nameCol[k] = 0xFF000000u | ((UINT32) (((best >> 10) & 31) * 255 / 31) << 16) | ((UINT32) (((best >> 5) & 31) * 255 / 31) << 8) | (UINT32) ((best & 31) * 255 / 31);
		}
	}
	const UINT32 faP = *(const UINT32 *) &ram[0x104114] & 0x7FFFFF;
	auto colOf = [&](int slot) -> uint32_t { return (faP >= 0x100000 && faP < 0x7FF000) ? nameCol[ram[(faP + 0xA0 + slot) ^ 3] & 7] : 0u; };
	const int nm_ = g_satClone.numMachines;
	auto isBot = [&](int nd) -> bool {
		if (nm_ < 1 || nd < 1 || nd > nm_) return false;
		const int me_ = g_satClone.node;   // 11/22: the record layout is the clone's own node's, not the shown player's
		const UINT32 rec = 0x150400u + (UINT32) (((nm_ - 1 + me_ - nd) % nm_ + nm_) % nm_) * 0x300u;
		return *(const UINT32 *) &ram[rec + 0x2FC] == SPIKEOUT_BOT_MARK;
	};
	h.selfBot = isBot(node);
	h.selfCol = colOf(node - 1);   // 11/22 (owner): the big name in the same colour as the ally list (the game's name images)
	// 11/21 (owner): the other players (slots 0-7 but the followed one) that are in this world: Rob +0 bit 1, max life set.
	// Name: their character (Rob +0x3F00: 0 Spike, 1 White, 2 Linda, 3 Tenshin, 4 Junior = the name table's first rows).
	const int hudBoss = SatBossTarget(ram);   // 11/22: a boss shown -> the big name / bar are the boss's, every player listed
	for (int slot = 0; slot < 8 && h.nAlly < 8; slot++)
	{
		// 11/24 (owner): every player in the list, the followed one too (was: all but the followed one unless a boss was shown)
		UINT32 r = 0x1A0000 + (UINT32) slot * 0x4000;
		if (!(*(const UINT32 *) &ram[r] & 1) || r16(r + 0x3F04) <= 0)
			continue;
		h.allySlot[h.nAlly] = slot;
		h.allyCol[h.nAlly] = colOf(slot);
		h.allyBot[h.nAlly] = isBot(slot + 1);
		h.allySp[h.nAlly] = ram[(r + 0x3F25) ^ 3];   // 11/21 (owner): special stock (0-5)
		SatHudBoss &a = h.ally[h.nAlly++];
		a.hp = r16(r + 0x3F02);
		a.hpMax = r16(r + 0x3F04);
		unsigned ch = ram[(r + 0x3F00) ^ 3];
		nameOf(ch <= 4 ? ch : 0, a.name);
		if (ch > 4) snprintf(a.name, sizeof(a.name), "P%d", slot + 1);
		if (const char *sbn = SBCharName(ch, (unsigned) slot)) snprintf(a.name, sizeof(a.name), "%s", sbn);   // 12/20
	}
	if (hudBoss >= 0)
	{
		// 11/22 (owner): the boss is shown - its name (the game's name table, Rob +0x15C) and life in the big row, in the
		// colour of the boss bars
		const UINT32 br = 0x1A0000 + (UINT32) hudBoss * 0x4000;
		nameOf(*(const UINT16 *) &ram[(br + 0x15C) ^ 2], h.name);
		h.hp = r16(br + 0x3F02);
		h.hpMax = r16(br + 0x3F04);
		h.selfBot = false;
		h.selfCol = 0xFF2058F0u;
	}
	h.valid = true;
}

// 11/25 (owner): the enemy list (ini EnemyHud = 1): every enemy Rob on the field (Rob +0 bit 1), from the first enemy slot
// (the player count) to 19, read once a frame here (display only). Shown in RenderFrame by Render2D::RenderEnemyOverlay.
EnemyHud g_enemyHud;
// 11/26 (owner: "they bounce off the back only, not when they land on the chest / head" - to find out why): DownLog=1
// (default 0) - downlog.txt, every frame, every live enemy that is flying / hit / down / getting up (mot_kind air
// 0x08000000, yarare 0x00004000, down 0x00020000, down_pose 0x00008000, rise 0x00010000): action +0x38, motion +0x3C,
// mot_kind +0x44 / +0x48, y +0x384, Vy +0x20, the motion's root height +0x2408 (what EnemyBounceMul scales).
// 11/27 (owner: NORAH's "ballerina throw" - how an enemy's hold plays out): HoldLog=1 (default 0) - holdlog.txt, every
// frame, every live Rob (players too) whose mot_kind2 +0x48 has a hold bit (0x00100000 held, 0x00200000 holding,
// 0x40000000) or whose AI rule +0x22BC is a hold rule: action, motion, +0x44/+0x48, the AI rule +0x22BC, the AI action
// +0x22C2 / step +0x227A and the target +0x32E4.
static bool g_holdLogOn = false;
static void HoldLogUpdate(const UINT8 *ram)
{
  static FILE *f = NULL; static UINT32 n = 0; static bool was[20];
  if (!f) { f = fopen("holdlog.txt", "w"); if (!f) return; }
  n++;
  for (unsigned e = 0; e < 20; e++)
  {
    const UINT32 er = 0x1A0000 + e * 0x4000;
    const UINT32 k2 = *(const UINT32 *) &ram[er + 0x48];
    const UINT32 rule = *(const UINT32 *) &ram[er + 0x22BC];
    const bool on = (*(const UINT32 *) &ram[er] & 1) && ((k2 & 0x40300000u) || (rule >= 0x72200 && rule < 0x72640));
    if (on || was[e])
      fprintf(f, "n=%u %c%u act=%u mot=%d mk=%08X mk2=%08X rule=%05X ai=%02X step=%02X tgt=%06X hp=%d%s\n", n, e < 8 ? 'P' : 'E', e,
              (unsigned) ram[(er + 0x38) ^ 3], (int) (short) *(const UINT16 *) &ram[(er + 0x3C) ^ 2], *(const UINT32 *) &ram[er + 0x44],
              k2, rule & 0xFFFFF, (unsigned) *(const UINT16 *) &ram[(er + 0x22C2) ^ 2] & 0xFF, (unsigned) ram[(er + 0x227A) ^ 3],
              *(const UINT32 *) &ram[er + 0x32E4] & 0xFFFFFF, (int) (short) *(const UINT16 *) &ram[(er + 0x3F02) ^ 2], on ? "" : " (end)");
    was[e] = on;
  }
}
// 12/02 (owner, Ⓔ): DamageLog = 1 - dmglog.txt, one line each time a player's HP drops: the victim (slot, HP, mot_kind, mot_kind2,
// motion, +0x3010 the damage before the player scaling, +0x34E2 after it) and every live enemy within 4 (slot, class, distance,
// attacking, +0x1E21 attack type, +0x1E22 attack power, +0x32DE combo count, its target).
static bool g_dmgLogOn = false;
static void DamageLogUpdate(const UINT8 *ram)
{
  static FILE *f = NULL; static int hpPrev[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
  if (!f) { f = fopen("dmglog.txt", "w"); if (!f) return; }
  const unsigned pc = ram[0x10065A ^ 3];
  const unsigned np = (pc >= 1 && pc <= 8) ? pc : 4;
  for (unsigned p = 0; p < np; p++)
  {
    const UINT32 pr = 0x1A0000 + p * 0x4000;
    const int hp = (*(const UINT32 *) &ram[pr] & 1) ? (int) (short) *(const UINT16 *) &ram[(pr + 0x3F02) ^ 2] : -1;
    if (hpPrev[p] > 0 && hp >= 0 && hp < hpPrev[p])
    {
      const float px = *(const float *) &ram[pr + 0x380], pz = *(const float *) &ram[pr + 0x388];
      fprintf(f, "f=%u sync=%u P%u hp=%d->%d (-%d) mk=%08X mk2=%08X mot=%d raw=%u scaled=%u |", g_ppcTraceFrame, *(const UINT32 *) &ram[0x1000A8], p + 1, hpPrev[p], hp, hpPrev[p] - hp,
              *(const UINT32 *) &ram[pr + 0x44], *(const UINT32 *) &ram[pr + 0x48], (int) (short) *(const UINT16 *) &ram[(pr + 0x3C) ^ 2],
              (unsigned) *(const UINT16 *) &ram[(pr + 0x3010) ^ 2], (unsigned) *(const UINT16 *) &ram[(pr + 0x34E2) ^ 2]);
      for (unsigned e = np; e < 20; e++)
      {
        const UINT32 er = 0x1A0000 + e * 0x4000;
        if (!(*(const UINT32 *) &ram[er] & 1)) continue;
        const float qx = *(const float *) &ram[er + 0x380] - px, qz = *(const float *) &ram[er + 0x388] - pz, d = sqrtf(qx * qx + qz * qz);
        if (d >= 4.0f) continue;
        const UINT32 tr = *(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF;
        const int tp = (tr >= 0x1A0000 && tr < 0x1A0000 + 8 * 0x4000) ? (int) ((tr - 0x1A0000) / 0x4000) + 1 : 0;
        fprintf(f, " E%u c%u d%.1f%s t%u pw%u n%u >P%d", e, (unsigned) ram[(er + 0x73) ^ 3], d, (*(const UINT32 *) &ram[er + 0x44] & 0x00800000u) ? " ATK" : "",
                (unsigned) ram[(er + 0x1E21) ^ 3], (unsigned) ram[(er + 0x1E22) ^ 3], (unsigned) ram[(er + 0x32DE) ^ 3], tp);
      }
      fprintf(f, " | all");
      for (unsigned q = 0; q < np; q++) fprintf(f, " %d", (int) (short) *(const UINT16 *) &ram[(0x1A0000 + q * 0x4000 + 0x3F02) ^ 2]);
      fprintf(f, "\n"); fflush(f);   // 12/02 (owner, Ⓗ): written line by line (a kill lost the tail)
    }
    hpPrev[p] = hp;
  }
}
// 12/03 (owner: reach, timing and recovery of every enemy move, to evade at the edge and hit back): AtkLog = 1 - atklog.txt,
// every frame for each enemy that attacks (ATK), is about to (SpkEnemyAtkSoon) or did within 60 frames: one A line; on those
// frames one P line per live player. by = +0x1BD0 of the player (who hit it last), ser = +0x1BD2 / the attacker's +0x32DC.
// AtkLog = 2 (not linked only): the players' HP is also put back after each hit (g_atkHeal), to collect without dying.
int g_atkLog = 0;
int g_atkHp[8];   // the HP at the start of this frame
static void AtkLogUpdate(const UINT8 *ram)
{
  static FILE *f = NULL; static UINT32 lastAtk[20];
  if (!f) { f = fopen("atklog.txt", "w"); if (!f) return; setvbuf(f, NULL, _IOFBF, 1 << 20); }
  if ((g_ppcTraceFrame % 600u) == 0) fflush(f);
  const unsigned pc = ram[0x10065A ^ 3], np = (pc >= 1 && pc <= 8) ? pc : 4;
  bool any = false;
  // 12/03 (owner, by character): P lines also while a player attacks (ATK) and 60 frames after; H = an enemy was touched: its
  // HP went down or its +0x1BD0 / +0x1BD2 (who, which attack) changed.
  {
    static UINT32 pAtkF = 0; static int eHp[20]; static UINT32 eBy[20]; static bool eOn[20];
    for (unsigned p = 0; p < np; p++)
      if ((*(const UINT32 *) &ram[0x1A0000 + p * 0x4000] & 1) && (*(const UINT32 *) &ram[0x1A0000 + p * 0x4000 + 0x44] & 0x00800000u)) pAtkF = g_ppcTraceFrame;
    if (pAtkF && g_ppcTraceFrame - pAtkF <= 60u) any = true;
    for (unsigned e = np; e < 20; e++)
    {
      const UINT32 er = 0x1A0000 + e * 0x4000;
      if (!(*(const UINT32 *) &ram[er] & 1)) { eOn[e] = false; continue; }
      const int hp = (int) (short) *(const UINT16 *) &ram[(er + 0x3F02) ^ 2];
      const UINT32 by = ((UINT32) ram[(er + 0x1BD0) ^ 3] << 16) | *(const UINT16 *) &ram[(er + 0x1BD2) ^ 2];
      if (eOn[e] && (hp < eHp[e] || by != eBy[e]))
        fprintf(f, "H %u %u n%u c%u by%u ser%u d%d hp%d m%d k%08X %.3f %.3f %.3f\n", g_ppcTraceFrame, e, (unsigned) *(const UINT16 *) &ram[(er + 0x15C) ^ 2], (unsigned) ram[(er + 0x73) ^ 3],
                (unsigned) (by >> 16), (unsigned) (by & 0xFFFF), eHp[e] - hp, hp, (int) (short) *(const UINT16 *) &ram[(er + 0x3C) ^ 2], *(const UINT32 *) &ram[er + 0x44],
                *(const float *) &ram[er + 0x380], *(const float *) &ram[er + 0x384], *(const float *) &ram[er + 0x388]);
      eOn[e] = true; eHp[e] = hp; eBy[e] = by;
    }
  }
  for (unsigned e = np; e < 20; e++)
  {
    const UINT32 er = 0x1A0000 + e * 0x4000;
    if (!(*(const UINT32 *) &ram[er] & 1)) { lastAtk[e] = 0; continue; }
    const UINT32 k1 = *(const UINT32 *) &ram[er + 0x44];
    if ((k1 & 0x00800000u) || SpkEnemyAtkSoon(ram, er)) lastAtk[e] = g_ppcTraceFrame;
    if (!lastAtk[e] || g_ppcTraceFrame - lastAtk[e] > 60u) continue;
    any = true;
    const UINT32 tr = *(const UINT32 *) &ram[er + 0x32E4] & 0x7FFFFF;
    fprintf(f, "A %u %u n%u c%u a%u ai%02X:%02X ", g_ppcTraceFrame, e, (unsigned) *(const UINT16 *) &ram[(er + 0x15C) ^ 2], (unsigned) ram[(er + 0x73) ^ 3],
            (unsigned) ram[0x10402D ^ 3], (unsigned) *(const UINT16 *) &ram[(er + 0x22C2) ^ 2] & 0xFF, (unsigned) ram[(er + 0x227A) ^ 3]);
    for (unsigned k = 0; k < 16; k++) { const UINT8 v = ram[(er + 0x227C + k) ^ 3]; if (v == 0xFF) break; fprintf(f, "%02X", (unsigned) v); }
    fprintf(f, " m%d k%08X h%08X o%u t%d w%u s%u v%d %.3f %.3f %.3f y%d hp%d\n", (int) (short) *(const UINT16 *) &ram[(er + 0x3C) ^ 2], k1, *(const UINT32 *) &ram[er + 0x48],
            (unsigned) ram[(er + 0x72) ^ 3], (int) ram[(er + 0x1E21) ^ 3], (unsigned) ram[(er + 0x1E22) ^ 3], (unsigned) *(const UINT16 *) &ram[(er + 0x32DC) ^ 2],
            (tr >= 0x1A0000 && tr < 0x1F0000) ? (int) ((tr - 0x1A0000) / 0x4000) : -1,
            *(const float *) &ram[er + 0x380], *(const float *) &ram[er + 0x384], *(const float *) &ram[er + 0x388],
            (int) (short) *(const UINT16 *) &ram[(er + 0x2A) ^ 2], (int) (short) *(const UINT16 *) &ram[(er + 0x3F02) ^ 2]);
  }
  for (unsigned p = 0; p < np && any; p++)
  {
    const UINT32 pr = 0x1A0000 + p * 0x4000;
    if (!(*(const UINT32 *) &ram[pr] & 1)) continue;
    const int hp = (short) *(const UINT16 *) &ram[(pr + 0x3F02) ^ 2];
    fprintf(f, "P %u %u %.3f %.3f %.3f y%d hp%d d%d m%d k%08X h%08X i%u o%u by%u ser%u", g_ppcTraceFrame, p, *(const float *) &ram[pr + 0x380], *(const float *) &ram[pr + 0x384],
            *(const float *) &ram[pr + 0x388], (int) (short) *(const UINT16 *) &ram[(pr + 0x2A) ^ 2], hp, g_atkHp[p] - hp, (int) (short) *(const UINT16 *) &ram[(pr + 0x3C) ^ 2],
            *(const UINT32 *) &ram[pr + 0x44], *(const UINT32 *) &ram[pr + 0x48], (unsigned) *(const UINT16 *) &ram[(pr + 0x3F22) ^ 2], (unsigned) ram[(pr + 0x72) ^ 3],
            (unsigned) ram[(pr + 0x1BD0) ^ 3], (unsigned) *(const UINT16 *) &ram[(pr + 0x1BD2) ^ 2]);
    fprintf(f, " ch%u s%u a%02X", (unsigned) ram[(pr + 0x3F00) ^ 3], (unsigned) *(const UINT16 *) &ram[(pr + 0x32DC) ^ 2], (unsigned) (*(const UINT32 *) &ram[pr + 0x38] >> 24));
    for (unsigned e = np; e < 20; e++)      // the game's own angle from the player to each enemy object, for the facing
    {
      const UINT32 er = 0x1A0000 + e * 0x4000; const unsigned eo = ram[(er + 0x72) ^ 3], po = ram[(pr + 0x72) ^ 3];
      if (!lastAtk[e] || g_ppcTraceFrame - lastAtk[e] > 60u || eo >= 20 || po >= 20) continue;
      fprintf(f, " e%u:%d", e, (int) (short) (UINT16) (*(const UINT16 *) &ram[(er + 0x2A) ^ 2] - *(const UINT16 *) &ram[(er + 0x3260 + 2 * po) ^ 2]));
    }
    fprintf(f, "\n");
  }
}
static bool g_downLogOn = false;
static void DownLogUpdate(const UINT8 *ram)
{
  static FILE *f = NULL; static UINT32 n = 0; static bool was[20];
  if (!f) { f = fopen("downlog.txt", "w"); if (!f) return; }
  n++;
  const unsigned pc = ram[0x10065A ^ 3];
  const unsigned es = (pc >= 1 && pc <= 8) ? pc : 4;
  for (unsigned e = es; e < 20; e++)
  {
    const UINT32 er = 0x1A0000 + e * 0x4000;
    const UINT32 k = *(const UINT32 *) &ram[er + 0x44];
    const bool on = (*(const UINT32 *) &ram[er] & 1) && (k & 0x0803C000u);
    if (on || was[e])
      fprintf(f, "n=%u E%u act=%u mot=%d mk=%08X mk2=%08X y=%.3f vy=%.3f root=%.3f hp=%d%s\n", n, e, (unsigned) ram[(er + 0x38) ^ 3],
              (int) (short) *(const UINT16 *) &ram[(er + 0x3C) ^ 2], k, *(const UINT32 *) &ram[er + 0x48],
              *(const float *) &ram[er + 0x384], *(const float *) &ram[er + 0x20], *(const float *) &ram[er + 0x2408],
              (int) (short) *(const UINT16 *) &ram[(er + 0x3F02) ^ 2], on ? "" : " (end)");
    was[e] = on;
  }
  // 11/26 (owner: player jump x1.0-2.0 - how a jump is made): the players in a jump (mot_kind jump 0x00080000), with the
  // other velocity set too (+0x84 / +0x88 / +0x8C, the one the hit physics writes)
  static bool pwas[8];
  for (unsigned p = 0; p < es && p < 8; p++)
  {
    const UINT32 pr = 0x1A0000 + p * 0x4000;
    const UINT32 k = *(const UINT32 *) &ram[pr + 0x44];
    const bool on = (*(const UINT32 *) &ram[pr] & 1) && (k & 0x08080000u);
    if (on || pwas[p])
      fprintf(f, "n=%u P%u act=%u mot=%d mk=%08X y=%.3f v=(%.3f,%.3f,%.3f) v2=(%.3f,%.3f,%.3f) root=%.3f%s\n", n, p, (unsigned) ram[(pr + 0x38) ^ 3],
              (int) (short) *(const UINT16 *) &ram[(pr + 0x3C) ^ 2], k, *(const float *) &ram[pr + 0x384],
              *(const float *) &ram[pr + 0x1C], *(const float *) &ram[pr + 0x20], *(const float *) &ram[pr + 0x24],
              *(const float *) &ram[pr + 0x84], *(const float *) &ram[pr + 0x88], *(const float *) &ram[pr + 0x8C],
              *(const float *) &ram[pr + 0x2408], on ? "" : " (end)");
    pwas[p] = on;
  }
  if ((n & 63) == 0) fflush(f);
}
bool g_enemyHudOn = false;
static void EnemyHudUpdate(const UINT8 *ram, const UINT8 *crom)
{
	EnemyHud &h = g_enemyHud;
	h.valid = false;
	h.n = 0;
	if (!SpikeoutInStage(ram))
		return;
	auto r16 = [&](UINT32 a) { return (int) (INT16) *(const UINT16 *) &ram[a ^ 2]; };
	const unsigned pcnt = ram[0x10065A ^ 3];
	const unsigned estart = (pcnt >= 1 && pcnt <= 8) ? pcnt : 4;
	// our own player: the clone shows the followed one, a cabinet its own node
	int self = g_satView.on ? (g_satClone.view >= 1 && g_satClone.view <= 8 ? g_satClone.view : g_satClone.node) : ram[0x10065B ^ 3];
	if (self < 1 || self > 8) self = 1;
	h.self = self;
	const UINT32 me = 0x1A0000 + (UINT32) (self - 1) * 0x4000;
	const float mx = *(const float *) &ram[me + 0x380], my = *(const float *) &ram[me + 0x384], mz = *(const float *) &ram[me + 0x388];
	for (unsigned slot = estart; slot < 20 && h.n < 12; slot++)
	{
		const UINT32 r = 0x1A0000 + slot * 0x4000;
		if (!(*(const UINT32 *) &ram[r] & 1))
			continue;
		EnemyHudRow &e = h.e[h.n++];
		e.slot = (int) slot;
		e.nameIdx = *(const UINT16 *) &ram[(r + 0x15C) ^ 2];
		e.name[0] = 0;
		if (crom && e.nameIdx < 2000)   // the game's name table (CROM 0xFFF80A60), as the satellite's boss names
		{
			const UINT32 p = *(const UINT32 *) &crom[0x780A60 + (UINT32) e.nameIdx * 4];
			if (p >= 0xFF800000u && p < 0xFFFFFFF0u)
			{
				const UINT32 o = p - 0xFF800000u;
				int k = 0;
				for (; k < 15; k++) { const UINT8 ch = crom[(o + k) ^ 3]; if (ch < 0x20 || ch >= 0x7F) break; e.name[k] = (char) ch; }
				e.name[k] = 0;
			}
		}
		e.hp = r16(r + 0x3F02);
		e.hpMax = r16(r + 0x3F04);
		e.obj = ram[(r + 0x72) ^ 3];
		e.cls = ram[(r + 0x73) ^ 3];
		e.chr = ram[(r + 0x3F00) ^ 3];
		e.act = *(const UINT32 *) &ram[r + 0x38];
		e.mot = r16(r + 0x3C);
		e.k1 = *(const UINT32 *) &ram[r + 0x44];
		e.k2 = *(const UINT32 *) &ram[r + 0x48];
		e.aiAct = r16(r + 0x22C2) & 0xFF;
		e.aiStep = ram[(r + 0x227A) ^ 3];
		e.inv = *(const UINT16 *) &ram[(r + 0x3F22) ^ 2];
		e.target = -1;
		const UINT32 tr = *(const UINT32 *) &ram[r + 0x32E4] & 0x7FFFFF;   // the player's Rob it goes for
		if (tr >= 0x1A0000 && tr < 0x1A0000 + 8 * 0x4000 && (tr & 0x3FFF) == 0) e.target = (int) ((tr - 0x1A0000) / 0x4000);
		const float dx = *(const float *) &ram[r + 0x380] - mx, dz = *(const float *) &ram[r + 0x388] - mz;
		e.dist = sqrtf(dx * dx + dz * dz);
		e.dy = *(const float *) &ram[r + 0x384] - my;
		// 11/25 (owner): its move, latched as the satellite's boss line (SatelliteHudUpdate): a move other than 00 (none) / 01
		// (let go) is taken with its steps when it starts; shown until it is back in its stance (kamae 0x00400000 with attack
		// 0x00800000 off and all steps fed), then 20 frames more.
		{
			struct Mv { int act = -1, n = 0, step = -1; uint8_t seq[16] = {}; bool on = false; UINT32 idleF = 0, lastF = 0; };
			static Mv mv[20];
			Mv &m = mv[slot];
			if (g_ppcTraceFrame - m.lastF > 60u) m = Mv();   // a new Rob in this slot (it was gone a while)
			m.lastF = g_ppcTraceFrame;
			const int act = r16(r + 0x22C2) & 0xFF, step = ram[(r + 0x227A) ^ 3];
			if (act > 0x01 && (act != m.act || (step != 0xFF && step < m.step) || !m.on))
			{
				m.act = act; m.n = 0; m.on = true; m.idleF = 0;
				for (int k = 0; k < 16; k++) { const uint8_t v = ram[(r + 0x227C + k) ^ 3]; if (v == 0xFF) break; m.seq[m.n++] = v; }
			}
			if (m.on)
			{
				m.step = (act == m.act && step != 0xFF) ? step : -1;
				const bool idle = !(e.k1 & 0x00800000u) && (e.k1 & 0x00400000u) && m.step < 0;
				if (!idle) m.idleF = 0;
				else if (!m.idleF) m.idleF = g_ppcTraceFrame ? g_ppcTraceFrame : 1;
				else if (g_ppcTraceFrame - m.idleF >= 20u) { m.on = false; m.act = -1; }
			}
			e.mvN = m.on ? m.n : 0;
			e.mvAct = m.act;
			e.mvStep = m.step;
			e.mvAtk = (e.k1 & 0x00800000u) != 0;
			for (int k = 0; k < 16; k++) e.mvSeq[k] = m.seq[k];
		}
	}
	h.stage = ram[0x10402C ^ 3];   // 11/25 (owner): the stage and area on the top line
	h.area = ram[0x10402D ^ 3];
	h.valid = true;
}

// 11/25 (owner): the launcher (PonLuncher) and the settings / lobby (PonUI) draw with the game's 8x8 font, taken from a
// save state's "Tile Generator" block - a PC that never saved a state had none. Once a run, about 30 s in (the font is
// in the tile VRAM by then), spikeofe writes Saves/font.st: a save state file with only that block (the player's own
// ROM data, made on their PC - nothing of the game is shipped).
static bool g_spikeoutFontDump = false;
void CModel3::SyncGPUs(void)
{
  UINT32 start = GetTicks();
  {
    static bool fontDone = false;
    if (g_spikeoutFontDump && !fontDone && g_ppcTraceFrame >= 1800)
    {
      fontDone = true;
      CBlockFile f;
      if (Result::OKAY == f.Create(std::string("Saves/font.st"), "Supermodel Save State", "PonMi font (Tile Generator only)"))
      {
        TileGen.SaveState(&f);
        f.Close();
      }
    }
  }
  if (g_satView.on) SatelliteCamUpdate(ram);
  if (g_satView.on) SatelliteHudUpdate(ram, crom);
  if (g_spikeofe8task) SpikeoutAllyListUpdate(ram);
  if (g_spikeofe8task) SpikeoutNameTagsUpdate(ram, crom);   // 12/05 (owner): name tags (Main.cpp draws them)
  if (g_enemyHudOn) EnemyHudUpdate(ram, crom);
  if (g_downLogOn) DownLogUpdate(ram);
  if (g_dmgLogOn) DamageLogUpdate(ram);
  if (g_atkLog) AtkLogUpdate(ram);
  if (g_holdLogOn) HoldLogUpdate(ram);

  timings.syncSize = GPU.SyncSnapshots() + TileGen.SyncSnapshots();
  gpusReady = true;

  timings.syncTicks = GetTicks() - start;
}

// 11/24 (owner): the game difficulty (0 easiest .. 4 hardest) from a Supermodel NVRAM file: its block "93C46" (the
// EEPROM, 64 little-endian 16-bit words) holds the settings ("M3SEGA" at 0, difficulty at 0x21; bytes swapped in pairs).
// -1 when it cannot be read.
static int SpikeoutNvDifficulty(const char *path)
{
  FILE *f = fopen(path, "rb");
  if (!f) return -1;
  int result = -1;
  for (;;)
  {
    UINT32 hdr[3];
    const long at = ftell(f);
    if (fread(hdr, 4, 3, f) != 3 || hdr[0] < 12 || hdr[1] < 1 || hdr[1] > 1025 || hdr[2] > 1025) break;
    char name[1026] = {};
    if (fread(name, 1, hdr[1], f) != hdr[1]) break;
    if (strcmp(name, "93C46") == 0)
    {
      fseek(f, (long) hdr[2], SEEK_CUR);
      UINT8 e[128];
      if (fread(e, 1, sizeof(e), f) == sizeof(e) && e[0 ^ 1] == 'M' && e[1 ^ 1] == '3' && e[2 ^ 1] == 'S' && e[0x21 ^ 1] <= 4)
        result = e[0x21 ^ 1];
      break;
    }
    if (fseek(f, at + (long) hdr[0], SEEK_SET) != 0) break;
  }
  fclose(f);
  return result;
}

void CModel3::RenderFrame(void)
{
  UINT32 start = GetTicks();

  // Call OSD video callbacks
  if (BeginFrameVideo() && gpusReady)
  {
    // Render frame
    TileGen.BeginFrame();
    GPU.BeginFrame();
    TileGen.PreRenderFrame();
    if (m_game.name == "spikeofe")   // 12/03 (owner): the stretched background scrolls with the 3D (Render2D::RenderFrameBottom)
    {
      // The game (0x50834) scrolls the sky by the camera's 16-bit yaw (camera +0x2A, 496 pixels per 13098 = 72 degrees), one
      // frame late - the same value here. Its changes are added up, so that nothing jumps where the yaw goes over 0.
      // Up / down: camera +0x28, 384 lines per 10689 (looking up = the sky lower), one frame late too. What changed since: the lag.
      static float loops = 0.0f, prevLoops = 0.0f; static UINT16 lastYaw = 0, lastPitch = 0; float lagLines = 0.0f;
      float satLoops = 0.0f;   // 12/05: the satellite camera's turn past the game's (loops)
      const UINT32 cam = *(const UINT32 *) &ram[0x104150] & 0x7FFFFF;
      loops = prevLoops;
      if (cam >= 0x100000 && cam < 0x800000 - 0x410)
      {
        const UINT16 yw = *(const UINT16 *) &ram[(cam + 0x2A) ^ 2];
        prevLoops += (float) (INT16) (yw - lastYaw) / 13098.0f; lastYaw = yw;
        const UINT16 pt = *(const UINT16 *) &ram[(cam + 0x28) ^ 2];
        lagLines = (float) (INT16) (pt - lastPitch) * (384.0f / 10689.0f); lastPitch = pt;
        // 12/05 (owner): the satellite draws the 3D with its own camera - the sky moves up / down by the difference between
        // its camera's pitch and the game's (the game scrolled the sky by its own; 10689 per 384 lines, 65536 a turn)
        auto pitchOf = [](const float *e, const float *t) {
          const float dx = t[0] - e[0], dy = t[1] - e[1], dz = t[2] - e[2];
          return std::atan2(dy, std::sqrt(dx * dx + dz * dz));
        };
        float ge[3], gt[3];
        for (int k = 0; k < 3; k++) { ge[k] = *(const float *) &ram[cam + 0x10 + 4 * k]; gt[k] = *(const float *) &ram[cam + 0x404 + 4 * k]; }
        if (g_satView.on && g_satView.inGame && g_satView.cam && g_satView.camValid)
        {
          const float d = pitchOf(g_satView.camEye, g_satView.camTgt) - pitchOf(ge, gt);   // + = the satellite looks higher
          lagLines += d * (65536.0f / 6.2831853f) * (384.0f / 10689.0f);
          // 12/05 (owner: the satellite's sky went across at the 4:3 speed): across too - the turn of its camera past the
          // game's (the game's +0x2A = pi + atan2(dx, dz), x 65536 / 2 pi, same sign: checked 12/05), 13098 per loop
          auto yawOf = [](const float *e, const float *t) { return std::atan2(t[0] - e[0], t[2] - e[2]); };
          float dy = yawOf(g_satView.camEye, g_satView.camTgt) - yawOf(ge, gt);
          while (dy > 3.14159265f) dy -= 6.2831853f;
          while (dy < -3.14159265f) dy += 6.2831853f;
          satLoops = dy * (65536.0f / 6.2831853f) / 13098.0f;   // (the game's +0x28 = this pitch x 65536 / 2 pi, same sign: checked 12/05)
        }
      }
      // in a game, not on the map explanations (their picture is in these layers too and would be cut)
      const int ar = ram[0x10402D ^ 3];
      TileGen.SetSkyScroll(ram[0x104008 ^ 3] == 7 && ar != 22 && ar != 55 && ar != 57 && ar != 59 && ar != 90 && ar != 91 && ar != 93 && ar != 95, loops, prevLoops - loops + satLoops, lagLines);
    }
    TileGen.RenderFrameBottom();
    GPU.RenderFrame();
    if (!(g_satView.on && g_satView.hideUI && g_satView.inGame))   // 11/20 satellite clone: no HUD
      TileGen.RenderFrameTop();
    if (g_satView.on && g_satView.overlay)                        // 11/20 satellite clone: title / name / ticker
      {
        // 11/21 (owner): title and ticker hard-coded. A slot is free when its node is not at the character select / in a
        // game (link state not 2 / 4: a STREAM slot nobody took, or a player whose game is over).
        bool freeSlot = false;
        for (int m = 1; m <= g_satClone.numMachines && m <= 8; m++)
          if (g_satClone.linkState[m] != 2 && g_satClone.linkState[m] != 4) freeSlot = true;
        static const std::string satTitle = "SPIKEOUT FE SATELLITE";
        // 11/24 (owner): "Welcome to Ponmi's *Spikeout* online system. Current status {Stage: Area} - {Participants/Max
        // capacity} ---" (the game font is ASCII: ' and - for the typographic marks). Stage / area of the shown game
        // ("-" outside a game), participants = cabinets at the character select / in a game, max = the cabinets of the link.
        (void) freeSlot;
        int players = 0;
        for (int m = 1; m <= g_satClone.numMachines && m <= 8; m++)
          if (g_satClone.linkState[m] == 2 || g_satClone.linkState[m] == 4) players++;
        char where[48];
        if (g_satView.inGame && g_satView.hud.valid) snprintf(where, sizeof(where), "Stage %d: Area %d", g_satView.hud.stage, g_satView.hud.area);
        else snprintf(where, sizeof(where), "Stage -: Area -");
        char tick[192];
        // 11/24 (owner, 3rd): + the difficulty - the game's settings copy in RAM ("M3SEGA" at 0x100190, difficulty +0x21 =
        // 0x1001B1: 0 easiest .. 4 hardest; checked against the 93C46 EEPROM in a save state). The followed cabinet's value.
        static const char *const kDiff[5] = { "easiest", "easy", "normal", "hard", "hardest" };
        // 11/24 (owner: 'normal but easiest shown'): read 01's NVRAM file (../01/NVRAM/spikeofe.nv, block 93C46, byte
        // 0x21, the 16-bit words byte-swapped) every 10 s - the RAM copy is 0 until the game has booted, and the first
        // ticker pass kept that. The RAM copy (0x1001B1, M3SEGA at 0x100190) only when the file cannot be read.
        static int s_diffNv = -1; static UINT32 s_diffAt = 0; static bool s_diffFirst = true;
        if (s_diffFirst || g_ppcTraceFrame - s_diffAt >= 600) { s_diffFirst = false; s_diffAt = g_ppcTraceFrame; s_diffNv = SpikeoutNvDifficulty("../01/NVRAM/spikeofe.nv"); }
        const bool ramOk = ram[0x100190 ^ 3] == 'M' && ram[0x100191 ^ 3] == '3' && ram[0x100192 ^ 3] == 'S';
        const unsigned diff = s_diffNv >= 0 ? (unsigned) s_diffNv : ramOk ? ram[0x1001B1 ^ 3] : 99u;
        snprintf(tick, sizeof(tick), "Welcome to PonMi's SPIKEOUT FE 8-Link ONLINE SYSTEM. ::: Current status Difficulty %s ::: %s ::: %d/%d Player(s) ...", diff < 5 ? kDiff[diff] : "-", where, players, g_satClone.numMachines);
        TileGen.SatOverlay(g_satView.inGame, satTitle, std::string(tick), &g_satView.hud);
      }
    if (g_enemyHudOn && g_enemyHud.valid)                          // 11/25 (owner): the enemy list, left (satellite: right of its ally list)
      TileGen.EnemyOverlay(&g_enemyHud, (g_satView.on && g_satView.overlay) ? 248 : 4);
    GPU.EndFrame();
    TileGen.EndFrame();
    m_superAA->Draw();
  }

  EndFrameVideo();

  timings.renderTicks = GetTicks() - start;
}

bool CModel3::RunSoundBoardFrame(void)
{
  UINT32 start = GetTicks();
  bool bufferFull = SoundBoard.RunFrame();
  timings.sndTicks = GetTicks() - start;
  return bufferFull;
}

void CModel3::RunDriveBoardFrame(void)
{
  UINT32 start = GetTicks();
  DriveBoard->RunFrame();
  timings.drvTicks = GetTicks() - start;
}

void CModel3::RunBillBoardFrame(void)
{
  UINT32 start = GetTicks();
  BillBoard->RunFrame();
  timings.billTicks = GetTicks() - start;
}

void CModel3::RunNetBoardFrame(void)
{
  NetBoard->RunFrame();
}

bool CModel3::StartThreads(void)
{
  if (startedThreads)
    return true;

  // Reset thread flags
  pauseThreads = false;
  stopThreads = false;

  try
  {
    // Create PPC main board thread, if multi-threading GPU
    if (m_gpuMultiThreaded)
      ppcBrdThread = Thread::Start("MainBoard", [this] { RunMainBoardThread(); });

    // Create sound board thread (sync'd or unsync'd)
    if (syncSndBrdThread)
      sndBrdThread = Thread::Start("SoundBoardSync", [this] { RunSoundBoardThreadSyncd(); });
    else
      sndBrdThread = Thread::Start("SoundBoardNoSync", [this] { RunSoundBoardThread(); });

    // Create drive board thread, if drive board is attached
    if (DriveBoard->IsAttached())
      drvBrdThread = Thread::Start("DriveBoard", [this] { RunDriveBoardThread(); });

    // Create billboard thread, if billboard is attached
    if (BillBoard->IsAttached())
      bilBrdThread = Thread::Start("BillBoard", [this] { RunBillBoardThread(); });
  }
  catch (const std::system_error &e)
  {
    ErrorLog("Unable to create threads: %s\nSwitching back to single-threaded mode.\n", e.what());
    JoinThreads();
    m_multiThreaded = false;
    return false;
  }

  // Set audio callback if sound board thread is unsync'd
  if (!syncSndBrdThread)
  {
    SetAudioCallback(AudioCallback, this);
  }

  startedThreads = true;
  return true;
}

bool CModel3::PauseThreads(void)
{
  if (!startedThreads)
    return true;

  // Let threads know that they should pause and wait for all of them to do so
  std::unique_lock<std::mutex> lock(notifyLock);
  pauseThreads = true;
  while (ppcBrdThreadRunning || sndBrdThreadRunning || drvBrdThreadRunning || bilBrdThreadRunning)
    notifySync.wait(lock);
  return true;
}

bool CModel3::ResumeThreads(void)
{
  if (!startedThreads)
    return true;

  // Let all threads know that they can continue running
  std::lock_guard<std::mutex> lock(notifyLock);
  pauseThreads = false;
  return true;
}

void CModel3::StopThreads(void)
{
  if (!startedThreads)
    return;

  // If sound board thread is unsync'd then remove audio callback
  if (!syncSndBrdThread)
    SetAudioCallback(NULL, NULL);

  // Let threads know that they should pause and wait for all of them to do so
  {
    std::unique_lock<std::mutex> lock(notifyLock);
    pauseThreads = true;
    while (ppcBrdThreadRunning || sndBrdThreadRunning || drvBrdThreadRunning || bilBrdThreadRunning)
      notifySync.wait(lock);
  }

  JoinThreads();
  startedThreads = false;
}

void CModel3::JoinThreads(void)
{
  // Let threads know that they should exit
  {
    std::lock_guard<std::mutex> lock(notifyLock);
    stopThreads = true;
  }

  // Resume each thread in turn and wait for them to exit
  if (ppcBrdThread.joinable())
  {
    ppcBrdThreadSync.Post();
    ppcBrdThread.join();
  }
  if (sndBrdThread.joinable())
  {
    if (syncSndBrdThread)
      sndBrdThreadSync.Post();
    else
      WakeSoundBoardThread();
    sndBrdThread.join();
  }
  if (drvBrdThread.joinable())
  {
    drvBrdThreadSync.Post();
    drvBrdThread.join();
  }
  if (bilBrdThread.joinable())
  {
    bilBrdThreadSync.Post();
    bilBrdThread.join();
  }
}

void CModel3::DumpTimings(void)
{
  printf("PPC:%3ums%c render:%3ums%c sync:%4uK%c%3ums%c snd:%3ums%c drv:%3ums%c bill:%3ums%c frame:%3ums%c\n",
    timings.ppcTicks, (timings.ppcTicks > timings.renderTicks ? '!' : ','),
    timings.renderTicks, (timings.renderTicks > timings.ppcTicks ? '!' : ','),
    timings.syncSize / 1024, (timings.syncSize / 1024 > 128 ? '!' : ','),
    timings.syncTicks, (timings.syncTicks > 1 ? '!' : ','),
    timings.sndTicks, (timings.sndTicks > 10 ? '!' : ','),
    timings.drvTicks, (timings.drvTicks > 10 ? '!' : ','),
    timings.billTicks, (timings.billTicks > 10 ? '!' : ','),
    timings.frameTicks, (timings.frameTicks > 16 ? '!' : ' '));
}

FrameTimings CModel3::GetTimings(void)
{
  return timings;
}

void CModel3::RunMainBoardThread(void)
{
  for (;;)
  {
    bool wait = true;
    bool exit = false;
    while (wait && !exit)
    {
      // Wait on this thread's semaphore
      ppcBrdThreadSync.Wait();

      // Check threads are not being stopped or paused
      std::lock_guard<std::mutex> lock(notifyLock);
      if (stopThreads)
        exit = true;
      else if (!pauseThreads)
      {
        wait = false;
        ppcBrdThreadRunning = true;
      }
    }
    if (exit)
      return;

    // Process a single frame for PPC main board
    RunMainBoardFrame();

    // Let other threads know processing has finished
    std::lock_guard<std::mutex> lock(notifyLock);
    ppcBrdThreadRunning = false;
    ppcBrdThreadDone = true;
    notifySync.notify_all();
  }
}

void CModel3::AudioCallback(void *data)
{
  // Call method on CModel3 to wake sound board thread
  CModel3 *model3 = (CModel3*)data;
  model3->WakeSoundBoardThread();
}

void CModel3::WakeSoundBoardThread(void)
{
  // Holding the sound board notify lock throughout, as the sound board thread does
  std::lock_guard<std::mutex> sndBrdLock(sndBrdNotifyLock);

  // See if sound board thread is currently running
  bool wake;
  {
    std::lock_guard<std::mutex> lock(notifyLock);
    wake = !sndBrdThreadRunning;
  }

  // Only send wake notification to sound board thread if it was not running
  if (wake)
  {
    // Signal to sound board thread that it should start processing again
    sndBrdWakeNotify = true;
    sndBrdNotifySync.notify_one();
  }
}

void CModel3::RunSoundBoardThread(void)
{
  for (;;)
  {
    bool wait = true;
    bool exit = false;
    while (wait && !exit)
    {
      // Wait for notification from audio callback
      std::unique_lock<std::mutex> sndBrdLock(sndBrdNotifyLock);
      while (!sndBrdWakeNotify)
        sndBrdNotifySync.wait(sndBrdLock);
      sndBrdWakeNotify = false;

      // Check threads are not being stopped or paused
      std::lock_guard<std::mutex> lock(notifyLock);
      if (stopThreads)
        exit = true;
      else if (!pauseThreads)
      {
        wait = false;
        sndBrdThreadRunning = true;
      }
    }
    if (exit)
      return;

    // Keep processing frames until pausing or audio buffer is full
    while (true)
    {
      bool paused;
      {
        std::lock_guard<std::mutex> lock(notifyLock);
        paused = pauseThreads;
      }

      if (paused || RunSoundBoardFrame())
        break;
      //printf("Rerunning sound board\n");
    }

    // Let other threads know processing has finished
    std::lock_guard<std::mutex> lock(notifyLock);
    sndBrdThreadRunning = false;
    sndBrdThreadDone = true;
    notifySync.notify_all();
  }
}

void CModel3::RunSoundBoardThreadSyncd(void)
{
  for (;;)
  {
    bool wait = true;
    bool exit = false;
    while (wait && !exit)
    {
      // Wait on this thread's semaphore
      sndBrdThreadSync.Wait();

      // Check threads are not being stopped or paused
      std::lock_guard<std::mutex> lock(notifyLock);
      if (stopThreads)
        exit = true;
      else if (!pauseThreads)
      {
        wait = false;
        sndBrdThreadRunning = true;
      }
    }
    if (exit)
      return;

    // Process a single frame for sound board
    RunSoundBoardFrame();

    // Let other threads know processing has finished
    std::lock_guard<std::mutex> lock(notifyLock);
    sndBrdThreadRunning = false;
    sndBrdThreadDone = true;
    notifySync.notify_all();
  }
}

void CModel3::RunDriveBoardThread(void)
{
  for (;;)
  {
    bool wait = true;
    bool exit = false;
    while (wait && !exit)
    {
      // Wait on this thread's semaphore
      drvBrdThreadSync.Wait();

      // Check threads are not being stopped or paused
      std::lock_guard<std::mutex> lock(notifyLock);
      if (stopThreads)
        exit = true;
      else if (!pauseThreads)
      {
        wait = false;
        drvBrdThreadRunning = true;
      }
    }
    if (exit)
      return;

    // Process a single frame for drive board
    RunDriveBoardFrame();

    // Let other threads know processing has finished
    std::lock_guard<std::mutex> lock(notifyLock);
    drvBrdThreadRunning = false;
    drvBrdThreadDone = true;
    notifySync.notify_all();
  }
}

void CModel3::RunBillBoardThread(void)
{
  for (;;)
  {
    bool wait = true;
    bool exit = false;
    while (wait && !exit)
    {
      // Wait on this thread's semaphore
      bilBrdThreadSync.Wait();

      // Check threads are not being stopped or paused
      std::lock_guard<std::mutex> lock(notifyLock);
      if (stopThreads)
        exit = true;
      else if (!pauseThreads)
      {
        wait = false;
        bilBrdThreadRunning = true;
      }
    }
    if (exit)
      return;

    // Process a single frame for billboard
    RunBillBoardFrame();

    // Let other threads know processing has finished
    std::lock_guard<std::mutex> lock(notifyLock);
    bilBrdThreadRunning = false;
    bilBrdThreadDone = true;
    notifySync.notify_all();
  }
}

void CModel3::Reset(void)
{
  // Clear memory (but do not modify backup RAM!)
  memset(ram, 0, 0x800000);

  // Initial bank is bank 0
  SetCROMBank(0xFF);

  // Reset security device
  securityPtr = 0;
  m_securityFirstRead = true;

  // Reset inputs
  inputBank = 0;
  serialFIFO1 = 0;
  serialFIFO2 = 0;
  adcChannel = 0;

  // MIDI
  midiCtrlPort = 0;

  // Reset all devices
  ppc_reset();
  IRQ.Reset();
  m_uart.Reset();
  m_uart.WriteCTS(0);   // CTS active: the transmitter runs when enabled
  m_uartClockFrac = 0;
  m_holdSoundIRQ = false;
  m_soundWriteCycle = 0;
  PCIBridge.Reset();
  PCIBus.Reset();
  SCSI.Reset();
  RTC.Reset();
  EEPROM.Reset();
  TileGen.Reset();
  GPU.Reset();
  SoundBoard.Reset();
  m_jtag.Reset();

  if (DriveBoard->IsAttached())
    DriveBoard->Reset();
  if (BillBoard->IsAttached())
    BillBoard->Reset();

  m_cryptoDevice.Reset();

  gpusReady = false;

  timings.ppcTicks = 0;
  timings.syncSize = 0;
  timings.syncTicks = 0;
  timings.renderTicks = 0;
  timings.sndTicks = 0;
  timings.drvTicks = 0;
  timings.billTicks = 0;
  timings.netTicks = 0;
  NetBoard->Reset();
  timings.frameTicks = 0;
  timings.frameId = 0;
  
  DebugLog("Model 3 reset\n");
}


/******************************************************************************
 Initialization, Shutdown, and ROM Management
******************************************************************************/

const Game &CModel3::GetGame() const
{
  return m_game;
}

double CModel3::GetNativeRefreshRateHz() const
{
  return REFRESH_RATE_HZ;
}

void CModel3::AttachRenderers(IRender2D *Render2DPtr, IRender3D *Render3DPtr, SuperAA *superAA)
{
  TileGen.AttachRenderer(dynamic_cast<CRender2D *>(Render2DPtr));
  Render3DPtr->SetStepping(m_stepping);
  GPU.AttachRenderer(Render3DPtr);
  m_superAA = superAA;
}

constexpr static int RAM_SIZE			= 0x800000;		//8MB
constexpr static int CROM_SIZE			= 0x800000;		//8MB
constexpr static int CROMxx_SIZE		= 0x8000000;	//128MB
constexpr static int VROM_SIZE			= 0x4000000;	//64MB
constexpr static int BACKUPRAM_SIZE		= 0x20000;		//128KB
constexpr static int SECURITYRAM_SIZE	= 0x20000;		//128KB
constexpr static int SOUNDROM_SIZE		= 0x80000;		//512KB
constexpr static int SAMPLEROM_SIZE		= 0x1000000;	//16MB
constexpr static int DSBPROGROM_SIZE	= 0x20000;		//128KB
constexpr static int DSBMPEGROM_SIZE	= 0x1000000;	//16MB
constexpr static int DRIVEROM_SIZE		= 0x10000;		//64KB
constexpr static int NETBUFFER_SIZE		= 0x20000;		//128KB
constexpr static int NETRAM_SIZE		= 0x10000;		//64KB

constexpr static int MEM_POOL_SIZE		= RAM_SIZE + CROM_SIZE +
                                        CROMxx_SIZE + VROM_SIZE +
                                        BACKUPRAM_SIZE + SECURITYRAM_SIZE +
                                        SOUNDROM_SIZE + SAMPLEROM_SIZE +
                                        DSBPROGROM_SIZE + DSBMPEGROM_SIZE +
                                        DRIVEROM_SIZE + NETBUFFER_SIZE +
                                        NETRAM_SIZE;

constexpr static int RAM_OFFSET			= 0;
constexpr static int CROM_OFFSET		= RAM_OFFSET + RAM_SIZE;
constexpr static int CROMxx_OFFSET		= CROM_OFFSET + CROM_SIZE;
constexpr static int VROM_OFFSET		= CROMxx_OFFSET + CROMxx_SIZE;
constexpr static int BACKUPRAM_OFFSET	= VROM_OFFSET + VROM_SIZE;
constexpr static int SECURITYRAM_OFFSET	= BACKUPRAM_OFFSET + BACKUPRAM_SIZE;
constexpr static int SOUNDROM_OFFSET	= SECURITYRAM_OFFSET + SECURITYRAM_SIZE;
constexpr static int SAMPLEROM_OFFSET	= SOUNDROM_OFFSET + SOUNDROM_SIZE;
constexpr static int DSBPROGROM_OFFSET	= SAMPLEROM_OFFSET + SAMPLEROM_SIZE;
constexpr static int DSBMPEGROM_OFFSET	= DSBPROGROM_OFFSET + DSBPROGROM_SIZE;
constexpr static int DRIVEROM_OFFSET	= DSBMPEGROM_OFFSET + DSBMPEGROM_SIZE;
constexpr static int NETBUFFER_OFFSET	= DRIVEROM_OFFSET + DRIVEROM_SIZE;
constexpr static int NETRAM_OFFSET		= NETBUFFER_OFFSET + NETBUFFER_SIZE;

// Model 3 initialization: memory, devices, ROMs, and the stepping-dependent
// parameters (MPC10x type, etc.)
Result CModel3::Init(const Game &game, const ROMSet &rom_set)
{
  constexpr float memSizeMB = (float)MEM_POOL_SIZE / (float)0x100000;

  // Allocate all memory for ROMs and PPC RAM
  memoryPool = new(std::nothrow) UINT8[MEM_POOL_SIZE];
  if (NULL == memoryPool)
    return ErrorLog("Insufficient memory for Model 3 object (needs %1.1f MB).", memSizeMB);
  memset(memoryPool, 0, MEM_POOL_SIZE);

  // Set up pointers
  ram = &memoryPool[RAM_OFFSET];
  crom = &memoryPool[CROM_OFFSET];
  vrom = &memoryPool[VROM_OFFSET];
  soundROM = &memoryPool[SOUNDROM_OFFSET];
  sampleROM = &memoryPool[SAMPLEROM_OFFSET];
  dsbROM = &memoryPool[DSBPROGROM_OFFSET];
  mpegROM = &memoryPool[DSBMPEGROM_OFFSET];
  backupRAM = &memoryPool[BACKUPRAM_OFFSET];
  securityRAM = &memoryPool[SECURITYRAM_OFFSET];
  driveROM = &memoryPool[DRIVEROM_OFFSET];
  netRAM = &memoryPool[NETRAM_OFFSET];
  netBuffer = &memoryPool[NETBUFFER_OFFSET];

  SetCROMBank(0xFF);

  // Initialize devices (the PowerPC, DSB, drive board, and security board are
  // initialized after the ROMs are loaded)
  IRQ.Init();
  PCIBridge.Init();
  PCIBus.Init();
  SCSI.Init(this,&IRQ,CIRQ::NMI); // SCSI is actually a non-maskable interrupt
  RTC.Init();
  EEPROM.Init();
  if (Result::OKAY != TileGen.Init(&IRQ))
    return Result::FAIL;
  if (Result::OKAY != GPU.Init(vrom,this,&IRQ,CIRQ::NMI,Real3DConfig::Model3(game.stepping))) // same for Real3D DMA interrupt
    return Result::FAIL;
  m_uart.OnTransmit = [](uint8_t) {};   // the bytes go to the sound board when written (Write8)
  m_uart.OnTxRdy = [this](bool) { UpdateSoundIRQ(); };
  m_uart.OnRxRdy = [this](bool) { UpdateSoundIRQ(); };
  if (Result::OKAY != SoundBoard.Init(soundROM,sampleROM))
    return Result::FAIL;

  PCIBridge.AttachPCIBus(&PCIBus);
  PCIBus.AttachDevice(13,&GPU);
  PCIBus.AttachDevice(14,&SCSI);
  PCIBus.AttachDevice(16,this);

  if (m_config["SimulateNet"].ValueAs<bool>())
      NetBoard = new CSimNetBoard(m_config, m_server);
  else
      NetBoard = new CNetBoard(m_config, m_server);

  DebugLog("Initialized Model 3 (allocated %1.1f MB)\n", memSizeMB);

  /*
   * Copy in ROM data with mirroring as necessary for the following cases:
   *
   *  - VROM: 64MB. If <= 32MB, mirror to high 32MB.
   *  - Banked CROM: 128MB. If <= 64MB, mirror to high 64MB.
   *  - Fixed CROM: 8MB. If < 8MB, loaded only in high part of space and low
   *    part is a mirror of (banked) CROM0.
   *  - Sample ROM: 16MB. If <= 8MB, mirror to high 8MB.
   */
  if (rom_set.GetROM("vrom").size <= 32*0x100000)
  {
    rom_set.GetROM("vrom").CopyTo(&vrom[0], 32*100000);
    rom_set.GetROM("vrom").CopyTo(&vrom[32*0x100000], 32*0x100000);
  }
  else
    rom_set.GetROM("vrom").CopyTo(vrom, 64*0x100000);
  if (rom_set.GetROM("banked_crom").size <= 64*0x100000)
  {
    rom_set.GetROM("banked_crom").CopyTo(&crom[8*0x100000 + 0], 64*0x100000);
    rom_set.GetROM("banked_crom").CopyTo(&crom[8*0x100000 + 64*0x100000], 64*0x100000);
  }
  else
    rom_set.GetROM("banked_crom").CopyTo(&crom[8*0x100000 + 0], 128*0x100000);
  size_t crom_size = rom_set.GetROM("crom").size;
  rom_set.GetROM("crom").CopyTo(&crom[8*0x100000 - crom_size], crom_size);
  if (crom_size < 8*0x100000)
    rom_set.GetROM("banked_crom").CopyTo(&crom[0], 8*0x100000 - crom_size);
  if (rom_set.GetROM("sound_samples").size <= 8*0x100000)
  {
    rom_set.GetROM("sound_samples").CopyTo(&sampleROM[0], 8*0x100000);
    rom_set.GetROM("sound_samples").CopyTo(&sampleROM[8*0x100000], 8*0x100000);
  }
  else
    rom_set.GetROM("sound_samples").CopyTo(sampleROM, 16*0x100000);
  rom_set.GetROM("sound_program").CopyTo(soundROM, 512*1024);
  rom_set.GetROM("mpeg_program").CopyTo(dsbROM, 128*1024);
  rom_set.GetROM("mpeg_music").CopyTo(mpegROM, 16*0x100000);
  rom_set.GetROM("driveboard_program").CopyTo(driveROM, 64*1024);

  // Convert PowerPC and 68K ROMs to little endian words
  Util::FlipEndian32(crom, 8*0x100000 + 128*0x100000);
  Util::FlipEndian16(soundROM, 512*1024);
  Util::FlipEndian16(sampleROM, 16*0x100000);

  // Scripted test inputs
  m_testFrame = 0;
  std::string testInputScript = m_config["TestInputScript"].ValueAsDefault<std::string>("");
  if (!testInputScript.empty())
    LoadTestInputScript(testInputScript);
  m_traceEnemyCreate = game.name == "spikeofe" && m_config["TraceEnemyCreate"].ValueAsDefault<bool>(false);
  g_spikeoutEnemyClone = game.name == "spikeofe" && m_config["GreatTyphoon"].ValueAsDefault<bool>(true);   // 12/05 (owner): ini GreatTyphoon 0 / 1 (12/06: generator copies, any player count)
  SpikeoutEnemyCloneReset();
  unsigned traceCall = 0;
  if (sscanf(m_config["TraceCall"].ValueAsDefault<std::string>("").c_str(), "%x", &traceCall) == 1)
    g_ppcTraceCallTarget = traceCall;
  unsigned watchStart = 0, watchLen = 0;
  g_ppcStateTrace = (game.name == "spikeofe" && m_config["StateTrace"].ValueAsDefault<bool>(false));
  g_spikeoutP1Invincible = (game.name == "spikeofe" && m_config["P1Invincible"].ValueAsDefault<bool>(false));
  g_spikeoutTimerStop = (game.name == "spikeofe" && m_config["TimerStop"].ValueAsDefault<bool>(false));
  g_spikeoutSpikeJr = (game.name == "spikeofe" && m_config["SpikeJr"].ValueAsDefault<bool>(false));
  g_spikeoutJumpMul = game.name == "spikeofe" ? m_config["PlayerJumpMul"].ValueAsDefault<float>(1.0f) : 1.0f;   // 11/26
  if (!(g_spikeoutJumpMul >= 1.0f && g_spikeoutJumpMul <= 6.0f)) g_spikeoutJumpMul = 1.0f;
  if (g_spikeoutJumpMul != 1.0f) InfoLog("PlayerJumpMul: players jump x%.2f as high.", g_spikeoutJumpMul);
  g_spikeoutFontDump = game.name == "spikeofe";   // 11/25: Saves/font.st for the launcher / PonUI font
  { extern bool g_costumeSpikeJr; g_costumeSpikeJr = g_spikeoutSpikeJr; }   // 11/23: Real3D CostumeSwap leaves Spike (Jr) in colour 0
  g_spikeoutForceCharP1 = (UINT8) std::max(0, std::min(127, m_config["ForceCharP1"].ValueAsDefault<int>(0)));
  if (g_spikeoutForceCharP1) InfoLog("ForceCharP1: player 1 is character %u with HP 450 every frame.", (unsigned) g_spikeoutForceCharP1);
  g_spikeoutJrChar = (UINT8) std::max(1, std::min(127, m_config["SpikeJrChar"].ValueAsDefault<int>(4)));   // 11/27: 33 = NORAH (the owner's cheat ID)
  if (g_spikeoutSpikeJr) InfoLog("SpikeJr: players who pick Spike play character %u (4 = Spike Jr).", (unsigned) g_spikeoutJrChar);
  if (g_spikeoutTimerStop) InfoLog("TimerStop: countdown timers held at 99 with 1-4 players too (5+ always).");
  g_spikeoutAI = (game.name == "spikeofe" && m_config["AIPlayer"].ValueAsDefault<bool>(false));
  g_nameTagHeight = m_config["NameTagHeight"].ValueAsDefault<float>(0.6f);   // 12/05
  {   // 12/05: how long a satellite target picked with the cursor keys (not locked) is kept = SatelliteInterval (as SimNetBoard)
    const int sec = m_config["SatelliteInterval"].ValueAsDefault<int>(10);
    s_satPickFrames = sec <= 0 ? 0 : (sec < 2 ? 2 : sec) * 60;
  }
  g_nameTagDelay = std::min(3, std::max(0, m_config["NameTagDelay"].ValueAsDefault<int>(0)));
  g_nameTagSmooth = std::max(0.0f, m_config["NameTagSmooth"].ValueAsDefault<float>(0.0f));
  g_spikeoutInputLog = (game.name == "spikeofe" && !g_spikeoutAI && m_config["InputLog"].ValueAsDefault<bool>(false));
  {
    std::string ch = m_config["AIChar"].ValueAsDefault<std::string>("");
    for (char &c : ch) c = (char) tolower((unsigned char) c);
    g_spikeoutAIChar = -1;
    if (ch == "spike" || ch == "0") g_spikeoutAIChar = 0;
    else if (ch == "white" || ch == "1") g_spikeoutAIChar = 1;
    else if (ch == "linda" || ch == "2") g_spikeoutAIChar = 2;
    else if (ch == "tenshin" || ch == "3") g_spikeoutAIChar = 3;
    // 12/20 SBChars: the Spikers Battle characters on their Spikeout bodies
    g_sbBotPick = 0;
    if (ch == "gorn" || ch == "4") { g_spikeoutAIChar = 0; g_sbBotPick = 1; }
    else if (ch == "alberto" || ch == "5") { g_spikeoutAIChar = 1; g_sbBotPick = 1; }
    else if (ch == "hikaru" || ch == "6") { g_spikeoutAIChar = 2; g_sbBotPick = 1; }
    else if (ch == "fengli" || ch == "7") { g_spikeoutAIChar = 3; g_sbBotPick = 1; }
    else if (ch == "rudolf" || ch == "8") { g_spikeoutAIChar = 0; g_sbBotPick = 2; }	// 12/22: the third set
    else if (ch == "raphael" || ch == "9") { g_spikeoutAIChar = 1; g_sbBotPick = 2; }
    else if (ch == "kitty" || ch == "10") { g_spikeoutAIChar = 2; g_sbBotPick = 2; }
    else if (ch == "shenlong" || ch == "11") { g_spikeoutAIChar = 3; g_sbBotPick = 2; }
    else if (ch == "champ" || ch == "12") { g_spikeoutAIChar = 0; g_sbBotPick = 3; }	// 12/22: set 3
    else if (ch == "tsuka" || ch == "13") { g_spikeoutAIChar = 1; g_sbBotPick = 3; }
    else if (ch == "bullet" || ch == "14") { g_spikeoutAIChar = 2; g_sbBotPick = 3; }
    else if (ch == "clay" || ch == "15") { g_spikeoutAIChar = 3; g_sbBotPick = 3; }
    else if (ch == "junior" || ch == "spikejr" || ch == "16") { g_spikeoutAIChar = 0; g_sbBotPick = 4; }	// 12/29
    else if (ch == "akemi" || ch == "minfa" || ch == "17") { g_spikeoutAIChar = 3; g_sbBotPick = 4; }
    g_sbCrom = crom;
    g_sbChars = game.name == "spikeofe" && m_config["SBChars"].ValueAsDefault<bool>(true);
#ifdef PONMI_DEV
    g_sbForceAll = g_sbChars && m_config["SBForceAll"].ValueAsDefault<bool>(false);
#endif
    s_sbOwn = (UINT8) g_sbBotPick;
    g_spikeoutAIRandSel = m_config["AIrandSel"].ValueAsDefault<bool>(true);   // 11/17 (owner); default = as before (random)
  }
  g_spikeoutWaypointRecord = (game.name == "spikeofe" && m_config["WaypointRecord"].ValueAsDefault<bool>(false));
  g_spikeoutScenarioLog = (game.name == "spikeofe" && m_config["ScenarioLog"].ValueAsDefault<bool>(false));
  g_texGhost = (game.name == "spikeofe" && m_config["New3DEngine"].ValueAsDefault<bool>(true));   // 11/12: costumes 4-7 to ghost texture pages
  g_spikeoutItemLog = (game.name == "spikeofe" && m_config["ItemLog"].ValueAsDefault<bool>(false));
  // 11/13: skip the frame-wait polling loops (ppc.cpp ppc_idle_check). IdleSkip=0 turns it off.
  ppc_set_spikeout_idle_skip(game.name == "spikeofe" && m_config["IdleSkip"].ValueAsDefault<bool>(true));
  g_spikeoutIdleLog = (game.name == "spikeofe" && m_config["IdleSkipLog"].ValueAsDefault<bool>(false));
  SpikeoutSoloInit(m_config, game.name == "spikeofe");   // 12/27
  g_floorDump = (game.name == "spikeofe" && m_config["FloorDump"].ValueAsDefault<bool>(false));
  g_startHP = game.name == "spikeofe" ? m_config["StartHP"].ValueAsDefault<int>(0) : 0;   // 12/24
  if (game.name == "spikeofe" && m_config["ArenaTest"].ValueAsDefault<int>(0) > 0 && !g_arena.ok) ArenaLoad();   // 12/23 (Arena.h); 2 = one fry that comes back (12/24)
  g_spikeoutAIShift =(game.name == "spikeofe" && m_config["AIShift"].ValueAsDefault<bool>(false));
  g_spikeoutAIRoute = m_config["AIRoute"].ValueAsDefault<int>(-1);
  if (g_spikeoutAIRoute < 0 || g_spikeoutAIRoute > 3) g_spikeoutAIRoute = -1;
  g_spikeoutAIRoute2 = m_config["AIRoute2"].ValueAsDefault<int>(-1);
  g_spikeoutAIRoute3 = m_config["AIRoute3"].ValueAsDefault<int>(-1);
  if (g_spikeoutAIRoute3 < 0 || g_spikeoutAIRoute3 > 1) g_spikeoutAIRoute3 = -1;
  if (g_spikeoutAIRoute2 < 0 || g_spikeoutAIRoute2 > 1) g_spikeoutAIRoute2 = -1;
  g_spikeoutGateLog = (game.name == "spikeofe" && m_config["GateLog"].ValueAsDefault<bool>(false));
  g_spikeoutAILog = (game.name == "spikeofe" && m_config["AIPlayerLog"].ValueAsDefault<bool>(false));
  g_spikeoutAIProfile = (game.name == "spikeofe" && m_config["AIProfile"].ValueAsDefault<bool>(false));   // 11/23
  g_spikeoutCpicLog = (game.name == "spikeofe" && m_config["CpicLog"].ValueAsDefault<bool>(false));
  g_spikeoutAITargetMarker = (game.name == "spikeofe" && m_config["AITargetMarker"].ValueAsDefault<bool>(false));
  g_spikeoutRyujiOnly = (game.name == "spikeofe" && m_config["RyujiOnly"].ValueAsDefault<bool>(false));
  { extern bool g_posterSwap; g_posterSwap = (game.name == "spikeofe" && m_config["PosterSwap"].ValueAsDefault<bool>(true)); }   // 11/30 (owner): Config\poster.png
  g_spikeoutSenchoOnly = (game.name == "spikeofe" && m_config["SenchoOnly"].ValueAsDefault<bool>(false));   // 11/30
  g_downLogOn = (game.name == "spikeofe" && m_config["DownLog"].ValueAsDefault<bool>(false));
  g_dmgLogOn = (game.name == "spikeofe" && m_config["DamageLog"].ValueAsDefault<bool>(false));
  g_atkLog = game.name == "spikeofe" ? m_config["AtkLog"].ValueAsDefault<int>(0) : 0;
  g_holdLogOn = (game.name == "spikeofe" && m_config["HoldLog"].ValueAsDefault<bool>(false));   // 11/27: holdlog.txt   // 11/26: downlog.txt
  g_enemyHudOn = (game.name == "spikeofe" && m_config["EnemyHud"].ValueAsDefault<bool>(false));   // 11/25: the enemy list on screen
  g_spikeoutBotCanOpenGate = m_config["BotCanOpenGate"].ValueAsDefault<bool>(true);
  if (game.name == "spikeofe" && !g_spikeoutBotCanOpenGate) InfoLog("BotCanOpenGate = 0: the bots do not break gates.");
  g_spikeoutWallView = (game.name == "spikeofe" && m_config["AIWallView"].ValueAsDefault<bool>(false));   // 11/17: walls on screen (bot cabinets)
  {
    extern bool g_texLog;   // Graphics/New3D/R3DShader.cpp (11/15): textures the meshes use in the costume areas -> texlog.txt
    g_texLog = (game.name == "spikeofe" && m_config["TexLog"].ValueAsDefault<bool>(false));
    extern bool g_modelColorLog;   // Graphics/New3D/New3D.cpp (11/26): models and their polygon colours -> modellog.txt
    g_modelColorLog = (game.name == "spikeofe" && m_config["ModelColorLog"].ValueAsDefault<bool>(false));
    // 11/26 (owner): the floating life-up cross (VROM model 0x5A510A: 15 polygons, front FD0000, sides 99/66/4C 0000)
    // drawn green instead of red - its red polygon colours get red and green swapped as the ROM is loaded (ini
    // LifeUpGreen, default on). Only the picture: the CPU never reads VROM. Also the first-aid box on the ground
    // (0x63DA89: 67 polygons, white / grey / blue and the cross FF0000 x10).
    if (game.name == "spikeofe" && m_config["LifeUpGreen"].ValueAsDefault<bool>(true))
    {
      // word addresses in VROM: the box, and the bigger box (0x5AAEE8, the same 67 polygons - 01's save state 11/26 12:43)
      // (11/26 owner: the floating cross 0x5A510A back to red)
      static const uint32_t kModels[] = { 0x63DA89, 0x5AAEE8 };
      for (uint32_t kModel : kModels)
      {
      uint32_t *w = reinterpret_cast<uint32_t *>(vrom) + kModel;
      const uint32_t *end = reinterpret_cast<uint32_t *>(vrom) + 0x4000000 / 4;
      int polys = 0, changed = 0;
      while (w + 7 <= end && w[6] != 0 && polys < 256)
      {
        polys++;
        if (w[1] & 2)   // colour in the header (not the colour table)
        {
          const uint32_t r = w[4] >> 24, g = (w[4] >> 16) & 0xFF, b = (w[4] >> 8) & 0xFF;
          if (r >= 0x30 && g <= r / 4 && b <= r / 4)
          {
            w[4] = (g << 24) | (r << 16) | (b << 8) | (w[4] & 0xFF);
            changed++;
          }
        }
        if (w[1] & 4) break;   // last polygon
        const int verts = (w[0] & 0x40) ? 4 : 3;
        int shared = 0;
        for (int i = 0; i < 4; i++) shared += (w[0] >> i) & 1;
        w += 7 + (verts - shared) * 4;
      }
      InfoLog("LifeUpGreen: model %06X: %d of %d polygons made green.", kModel, changed, polys);
      }
    }
  }
  g_spikeoutAICalib = (game.name == "spikeofe" && m_config["AICalib"].ValueAsDefault<bool>(false));
  g_taskArrayLog = m_config["TaskArrayLog"].ValueAsDefault<bool>(false);
  g_spikeofe8task = (game.name == "spikeofe" && m_config["Spikeout8Link"].ValueAsDefault<bool>(false)
                     && m_config["Spikeout8Players"].ValueAsDefault<bool>(false));
  if (g_spikeofe8task) {
    memset(g_taskShadow, 0, sizeof(g_taskShadow));
    memset(g_taskPcBase, 0, sizeof(g_taskPcBase));
    for (size_t i = 0; i < sizeof(s_spikeofeTaskPc)/sizeof(s_spikeofeTaskPc[0]); i++)
      g_taskPcBase[(s_spikeofeTaskPc[i].pc >> 2) & 0x1FFFF] = s_spikeofeTaskPc[i].base;
  }
  if (sscanf(m_config["WatchWrite"].ValueAsDefault<std::string>("").c_str(), "%x,%x", &watchStart, &watchLen) == 2)
  {
    m_watchStart = watchStart;
    m_watchEnd = watchStart + watchLen;
  }
  // 11/27 fast RAM path in the PPC core (ppc.cpp): only when no RAM hook above is on (they need every access)
  {
    extern UINT8 *g_ppcFastRam;
    extern const unsigned char *g_ppcFastTaskPc;
    bool ramHooks = g_taskArrayLog || g_ppcStateTrace || m_traceEnemyCreate || m_watchEnd > m_watchStart;
    g_ppcFastRam = (ramHooks || !m_config["FastRam"].ValueAsDefault<bool>(true)) ? nullptr : ram;
    g_ppcFastTaskPc = g_spikeofe8task ? g_taskPcBase : nullptr;
    printf("FastRam: %s\n", g_ppcFastRam ? "on" : "off (a RAM hook is on, or FastRam = 0)");
  }

  // Spikeout Final Edition 8-cabinet link patches (see Spikeout8Link.h)
  if (game.name == "spikeofe" && m_config["Spikeout8Link"].ValueAsDefault<bool>(false))
  {
    // Verify every site first so a different ROM revision is never half-patched
    auto applyPatches = [this](const char *name, const Spikeout8LinkPatch *patches, size_t count) -> bool
    {
      for (size_t i = 0; i < count; i++)
      {
        UINT32 value = *(UINT32 *) &crom[0x600000 + patches[i].addr];
        if (value != patches[i].oldValue)
        {
          ErrorLog("%s: unexpected value at %05X (%08X). Patch not applied.", name, patches[i].addr, value);
          return false;
        }
      }
      for (size_t i = 0; i < count; i++)
        *(UINT32 *) &crom[0x600000 + patches[i].addr] = patches[i].newValue;
      g_spk8Applied.insert(g_spk8Applied.end(), patches, patches + count);   // for save-state loads (11/14)
      InfoLog("%s: applied %zu patches.", name, count);
      return true;
    };
    bool linkApplied = applyPatches("Spikeout8Link", s_spikeout8LinkPatches, sizeof(s_spikeout8LinkPatches) / sizeof(s_spikeout8LinkPatches[0]));
    // 12/05 EnemyClone: its hook in the queue routine (copies only come with 5+ players, so only with the 8-link patches)
    g_ppcScHook = nullptr; g_enemyCloneRam = nullptr; g_genStopRam = nullptr; g_costumeRandRam = nullptr; g_selfDownRam = nullptr; g_colourRam = nullptr;
    if (linkApplied && g_spikeoutEnemyClone && applyPatches("EnemyClone", s_enemyClonePatch, sizeof(s_enemyClonePatch) / sizeof(s_enemyClonePatch[0])))
    {
      g_enemyCloneRam = ram;
      g_ppcScHook = SpikeoutEnemyCloneHook;
    }
    // 12/13 (owner) SelfDown: Start held 5 s -> our player down. The cave, and the 0x5ABB4 hook if EnemyClone did not put it in
    if (linkApplied && applyPatches("SelfDown", s_selfDownCave, sizeof(s_selfDownCave) / sizeof(s_selfDownCave[0])))
    {
      static const Spikeout8LinkPatch s_selfDownHook[] = { { 0x5ABB4, 0x806C0048, 0x44000002 } };   // lwz r3,0x48(r12) -> sc
      if (g_enemyCloneRam || applyPatches("SelfDownHook", s_selfDownHook, 1))
      {
        g_selfDownRam = ram;
        g_ppcScHook = SpikeoutEnemyCloneHook;
      }
    }
    // 12/11 (owner): GreatTyphoon = the 4-player enemy lists at any player count (s_fullListPatch)
    g_fullListsOn = linkApplied && g_spikeoutEnemyClone &&
      applyPatches("GreatTyphoonFullLists", s_fullListPatch, sizeof(s_fullListPatch) / sizeof(s_fullListPatch[0]));
    // 12/05 (owner): "stop all generators" beats the live enemies but the bosses (SpikeoutGenStopKill)
    if (linkApplied && applyPatches("GenStopKill", s_genStopPatch, sizeof(s_genStopPatch) / sizeof(s_genStopPatch[0])))
    {
      g_genStopRam = ram;
      g_ppcScHook = SpikeoutEnemyCloneHook;
    }
    // 12/24 (owner) ArenaTest = 2: one fry that comes back (ArenaDummyQueue; it needs the 0x5ABB4 hook)
    g_dummyRam = nullptr;
    if (linkApplied && g_ppcScHook && (g_enemyCloneRam || g_selfDownRam) && g_arena.ok && m_config["ArenaTest"].ValueAsDefault<int>(0) == 2)
      g_dummyRam = ram;
    static const Spikeout8LinkPatch s_sbVoicePatch[] = { { 0x05858, 0x480000B8, 0x44000002 }, { 0x1AC58, 0x4800008C, 0x44000002 }, { 0x1B4B0, 0x7C63202E, 0x44000002 },
      { 0x27BC4, 0x7F551C2E, 0x44000002 }, { 0x27C58, 0x7DD61C2E, 0x44000002 }, { 0x27CA4, 0x7DD61C2E, 0x44000002 },
      { 0x75F10, 0x3C6000A0, 0x44000002 }, { 0x75F60, 0x4BFACD25, 0x44000002 }, { 0x75E18, 0x80710000, 0x44000002 }, { 0x76044, 0x4BF8F7ED, 0x44000002 } };
    g_sbVoiceRam = nullptr;
    g_sbHitScale = m_config["SBHitScale"].ValueAsDefault<float>(1.0f);   // 12/22 (owner): the attack spheres of the Spikers Battle players
    if (linkApplied && g_sbChars && applyPatches("SBVoice", s_sbVoicePatch, sizeof(s_sbVoicePatch) / sizeof(s_sbVoicePatch[0]))) { g_sbVoiceRam = ram; g_sbVoiceCrom = crom; g_ppcScHook = SpikeoutEnemyCloneHook; }
    g_spikeoutFriendly = g_spikeoutFriendlyAll = false;
    if (linkApplied && m_config["Spikeout8Players"].ValueAsDefault<bool>(false))
    {
      const bool p8 = applyPatches("Spikeout8Players", s_spikeout8PlayersPatches, sizeof(s_spikeout8PlayersPatches) / sizeof(s_spikeout8PlayersPatches[0]));
      // 12/11 (owner) FriendlyAttack=1: players 0-3 against 4-7 (s_friendlyPatch) - on top of the 8-player patches (it
      // replaces their target masks; 12/11 later: before them it never went in - "unexpected value")
      // 12/26 (owner): only with the arena on (ArenaTest); 1 = 1-4 against 5-8, 2 = everybody against everybody
      const int friendly = m_config["ArenaTest"].ValueAsDefault<int>(0) > 0 && g_arena.ok ? m_config["FriendlyAttack"].ValueAsDefault<int>(0) : 0;
      if (p8 && friendly == 2)
        g_spikeoutFriendly = g_spikeoutFriendlyAll = applyPatches("FriendlyAttack", s_friendlyAllPatch, sizeof(s_friendlyAllPatch) / sizeof(s_friendlyAllPatch[0]));
      else if (p8 && friendly == 1)
        g_spikeoutFriendly = applyPatches("FriendlyAttack", s_friendlyPatch, sizeof(s_friendlyPatch) / sizeof(s_friendlyPatch[0]));
      printf("FriendlyAttack: %s\n", g_spikeoutFriendlyAll ? "on (everybody)" : g_spikeoutFriendly ? "on (players 1-4 against 5-8)" : "off");
      // 12/29 (owner): the costume colours are counted by character, not by body (SpikeoutColourBody)
      static const Spikeout8LinkPatch s_colourPatch[] = { { 0x034D0, 0x88830025, 0x44000002 }, { 0x7352C, 0x88830025, 0x44000002 },
        { 0x03530, 0x5463077E, 0x44000002 }, { 0x03DD4, 0x7E439378, 0x44000002 } };
      if (p8 && applyPatches("CostumeCount", s_colourPatch, 4)) { g_colourRam = ram; g_ppcScHook = SpikeoutEnemyCloneHook; }
      // 12/06 CostumeRandom (see SpikeoutCostumeRandom): the col8 cave's "li r0,0" -> sc
      static const Spikeout8LinkPatch s_costumeRandPatch[] = { { 0x03DC8, 0x38000000, 0x44000002 }, { 0x03DD4, 0x7E439378, 0x44000002 } };
      g_costumeRandRam = nullptr;
      // 12/06 later (owner: "stop the random colours, back to the 8: pink purple black white red blue green orange"): off
      for (UINT32 k = 0; k < 8; k++) ram[(0x0FE0 + k) ^ 3] = 0;   // no look: the colour byte as before
      if (false && applyPatches("CostumeRandom", s_costumeRandPatch, 2)) { g_costumeRandRam = ram; g_ppcScHook = SpikeoutEnemyCloneHook; }
    }
    // CostumeSwap (11/14, default on with 8 players): slots 4-7 get new costume colours instead of wrapping round to the
    // 4 ROM colours. Real3D.cpp replaces the upload data. 11/17 (owner): the new colours are made at start-up from the
    // ROM costumes below (no pictures in the exe or in a folder any more; CostumeDir is gone).
    if (linkApplied && m_config["Spikeout8Players"].ValueAsDefault<bool>(false) && m_config["CostumeSwap"].ValueAsDefault<bool>(true))
    {
      extern void Real3DCostumeSwapSetup(const uint32_t hdrSlot0[10], const uint32_t hdr[8][10], const uint16_t *const orig[4][4], const uint8_t *ram);
      auto C32 = [this](UINT32 off) { return *(const UINT32 *) &crom[off]; };   // host-order word of the CROM image
      uint32_t h0[10], h47[8][10]; const uint16_t *orig[4][4] = {};   // 11/14 col8: all 8 slots
      for (int i = 0; i < 10; i++) h0[i] = C32(0x600000 + 0xA1924 + 4 * i);   // slot 0's piece headers (the BMP layout)
      bool ok = true;
      for (int s = 0; s < 8; s++)
      {
        UINT32 lst = C32(0x600000 + 0x3548 + 4 * s);                          // 8-slot area table (patched): slots 0-7
        if (lst >= 0x200000) { ok = false; break; }
        for (int i = 0; i < 10; i++) h47[s][i] = C32(0x600000 + lst + 4 * i);
      }
      for (int c = 0; c < 4 && ok; c++)                                        // costume table 0xFFF6C878: [character] -> [colour]
      {
        UINT32 p = C32(0xFFF6C878u - 0xFF800000u + 4 * c);
        if (p < 0xFF800000u) { ok = false; break; }
        for (int k = 0; k < 4; k++)
        {
          UINT32 v = C32(p - 0xFF800000u + 4 * k);
          orig[c][k] = (const uint16_t *) &crom[0x800000 + 7 * 0x800000 + (v & 0x7FFFFC)];   // bank byte 0x0D = banked CROM bank 7 (11/14)
        }
      }
      if (ok)
      {
        // 12/20 (owner: 8 characters): each slot's costume place (page, x, y of its first texel), so the renderer can tell
        // which player a model belongs to from its node's texture offset
        extern int g_spkSlotTex[8][3];
        for (int s = 0; s < 8; s++)
        {
          int px = 4096, py = 4096, pg = 0;
          for (int i = 0; i < 10; i++)
          {
            const UINT32 h = h47[s][i];
            const int x = 32 * (int) (h & 0x3F), y = 32 * (int) ((h >> 7) & 0x1F), p = (int) ((h >> 20) & 1);
            if (p * 1024 + y < pg * 1024 + py || (p * 1024 + y == pg * 1024 + py && x < px)) { px = x; py = y; pg = p; }
          }
          g_spkSlotTex[s][0] = pg; g_spkSlotTex[s][1] = px; g_spkSlotTex[s][2] = py;
          printf("SlotTex: slot %d page %d x %d y %d (h %08X)\n", s, pg, px, py, (unsigned) h47[s][0]);
        }
        Real3DCostumeSwapSetup(h0, h47, orig, ram);
      }
      else ErrorLog("CostumeSwap: unexpected CROM tables, not used.");
    }
    // HudColors (11/14, default on with 8 players): the ally names of slots 4-7 in pink / purple / grey / white. A
    // player's name is drawn from 2D image 0x9A-0x9D by colour number (table 0x8F9CC; the 4 images are the same picture,
    // each with its own palette: count, 0x8000, then the colours, xBGR555). The image tables are full (0xFFD00004:
    // 246 ids, then the images), so both are copied to free CROM space with 4 more ids 0xF6-0xF9 = copies of the red
    // one (0x9A) with the palette recoloured, the 9 places that load the table bases point at the copies, and the 3
    // name sites add 4 to the colour number for slots 4-7 (table of 8 in the cave at 0x3D64). Only the CROM image in
    // memory and the program are changed, as with the other patches. MUST be the same on all 8 cabinets.
    if (linkApplied && m_config["Spikeout8Players"].ValueAsDefault<bool>(false) && m_config["HudColors"].ValueAsDefault<bool>(true))
    {
      auto CW = [this](UINT32 off) -> UINT32 & { return *(UINT32 *) &crom[off]; };   // host-order CROM word
      const UINT32 FIX = 0xFF800000u, BANK13 = 0x800000 + 13 * 0x800000;            // CPU 0xFF8xxxxx -> crom; bank 13 of the 0xFF0xxxxx window
      const UINT32 DESC_OLD = 0xFFD00004u, DESC_NEW = 0xFFD50004u, PAT_NEW = 0x3E0000, IMG_NEW = 0x3E1000, NIDS = 0xF6;
      bool ok = true;
      for (UINT32 i = 0; i < NIDS + 4 && ok; i++)                                   // destinations must be unused (0xFF fill)
        ok = CW(DESC_NEW - FIX + 4 * i) == 0xFFFFFFFFu && CW(BANK13 + PAT_NEW + 4 * i) == 0xFFFFFFFFu;
      UINT32 src = CW(BANK13 + 4 * 0x9A) & 0x7FFFFF, srcEnd = CW(BANK13 + 4 * 0x9B) & 0x7FFFFF;
      UINT32 size = (srcEnd - src + 3) & ~3u;
      ok = ok && CW(DESC_OLD - FIX + 4 * 0x9A) >= 0xFFD00000u && src < srcEnd && size <= 0x800;
      for (UINT32 i = 0; i < 4 * 0x800 / 4 && ok; i++) ok = CW(BANK13 + IMG_NEW + 4 * i) == 0xFFFFFFFFu;
      const UINT32 sites[8] = { 0x9078, 0x9230, 0x9344, 0x9558, 0x99D4, 0x9C04, 0x45280, 0x50A54 };
      for (UINT32 a : sites) ok = ok && (CW(0x600000 + a) & 0xFC1FFFFFu) == 0x3C00FFD0u && CW(0x600000 + a + 4) == (0x38000004u | ((CW(0x600000 + a) & 0x03E00000u) >> 5) | (CW(0x600000 + a) & 0x03E00000u));
      if (!ok) ErrorLog("HudColors: unexpected CROM contents, not used.");
      else
      {
        // descriptor table copy + ids 0xF6-0xF9 -> the same picture as 0x9A-0x9D
        for (UINT32 i = 0; i < NIDS; i++) CW(DESC_NEW - FIX + 4 * i) = CW(DESC_OLD - FIX + 4 * i);
        for (UINT32 k = 0; k < 4; k++) CW(DESC_NEW - FIX + 4 * (NIDS + k)) = CW(DESC_OLD - FIX + 4 * (0x9A + k));
        // pattern pointer table copy (bank 13) + the 4 recoloured copies of 0x9A
        for (UINT32 i = 0; i < NIDS; i++) CW(BANK13 + PAT_NEW + 4 * i) = CW(BANK13 + 4 * i);
        static const struct { float hue, sat, va, vb; } tint[4] = {
          { 330.0f / 360.0f, 0.55f, 0.20f, 0.85f },   // pink
          { 275.0f / 360.0f, 0.85f, 0.00f, 0.95f },   // purple
          { 0.0f,            0.00f, 0.03f, 0.27f },   // grey (almost black)
          { 0.0f,            0.00f, 0.45f, 0.60f },   // white
        };
        for (UINT32 k = 0; k < 4; k++)
        {
          const UINT32 dst = IMG_NEW + 0x800 * k;
          for (UINT32 i = 0; i < size / 4; i++) CW(BANK13 + dst + 4 * i) = CW(BANK13 + src + 4 * i);
          CW(BANK13 + PAT_NEW + 4 * (NIDS + k)) = 0xFF000000u | dst;
          auto H = [&](UINT32 off) -> UINT16 & { return *(UINT16 *) &crom[BANK13 + ((dst + off) ^ 2)]; };   // big-endian halfword in host words
          unsigned n = H(0); if (n > 64) n = 0;
          for (unsigned j = 0; j < n; j++)
          {
            // 11/14 fix: the colours start right after the count (halfword 1: 0x8000 is colour 0). Starting one later
            // recoloured the 0x8039 that follows the palette and broke the image - every cabinet hung when it was drawn.
            UINT16 &p = H(2 + 2 * j);
            float r = (p & 31) / 31.0f, g = ((p >> 5) & 31) / 31.0f, b = ((p >> 10) & 31) / 31.0f;   // xBGR555
            float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b)), v = mx, s = mx > 0 ? (mx - mn) / mx : 0.0f;
            float v2 = std::min(1.0f, tint[k].va + tint[k].vb * v), s2 = std::min(1.0f, s * tint[k].sat), h = tint[k].hue * 6.0f;
            int hi = (int) h % 6; float f = h - (int) h, P = v2 * (1 - s2), Q = v2 * (1 - s2 * f), T = v2 * (1 - s2 * (1 - f));
            float rr = hi == 0 ? v2 : hi == 1 ? Q : hi == 2 ? P : hi == 3 ? P : hi == 4 ? T : v2;
            float gg = hi == 0 ? T : hi == 1 ? v2 : hi == 2 ? v2 : hi == 3 ? Q : hi == 4 ? P : P;
            float bb = hi == 0 ? P : hi == 1 ? P : hi == 2 ? T : hi == 3 ? v2 : hi == 4 ? v2 : Q;
            if ((p & 0x7FFF) == 0) continue;   // black / transparent entries (0x8000, 0x0000) stay
            p = (UINT16) ((p & 0x8000) | (((int) (bb * 31 + 0.5f)) << 10) | (((int) (gg * 31 + 0.5f)) << 5) | (int) (rr * 31 + 0.5f));
          }
        }
        // the program: table bases -> the copies; colour 0-7 -> image via the 8-entry table in the cave (11/14 col8)
        std::vector<Spikeout8LinkPatch> hp;
        for (UINT32 a : sites) hp.push_back({ a, CW(0x600000 + a), (CW(0x600000 + a) & 0xFFFF0000u) | 0xFFD5u });
        hp.push_back({ 0x9080, 0x3D20FF00u, 0x3D20FF3Eu });                       // lis r9,-0x100 -> 0xFF3E (pattern table copy)
        const UINT32 TBL = 0x3D64, CAVE = 0x3D74;
        hp.push_back({ TBL + 0, 0, 0x009A009Bu }); hp.push_back({ TBL + 4, 0, 0x009C009Du });
        hp.push_back({ TBL + 8, 0, 0x00F600F7u }); hp.push_back({ TBL + 12, 0, 0x00F800F9u });
        // 0x2A888: the own name at the top left (slot = byte 0x10065B - 1, in r4; 11/14)
        const struct { UINT32 at; UINT32 slotReg; UINT32 cave; } ns[4] = { { 0x1AC0C, 23, CAVE }, { 0x1C558, 17, CAVE + 20 },
                                                                             { 0x1D20C, 26, CAVE + 40 }, { 0x2A888, 4, 0x3DB4 } };
        for (int s = 0; s < 4; s++)
        {
          const UINT32 c = ns[s].cave, at = ns[s].at;
          hp.push_back({ at, 0x5463083Cu, 0x48000000u | ((c - at) & 0x03FFFFFCu) });            // slwi r3,r3,1 -> b cave
          hp.push_back({ at + 4, 0x3C800009u, 0x3C800000u });                                  // lis r4,9 -> lis r4,0
          hp.push_back({ at + 8, 0x3884F9CCu, 0x38840000u | TBL });                             // addi r4,r4,-0x634 -> TBL
          // 11/14 col8: the colour byte itself is 0-7 now (same-character colours in pick order, any slot), so no
          // slot test any more (was: cmpwi rSlot,4 / blt +8 / addi r3,r3,4)
          (void) ns[s].slotReg;
          hp.push_back({ c + 0, 0, 0x60000000u });                                             // nop
          hp.push_back({ c + 4, 0, 0x60000000u });                                             // nop
          hp.push_back({ c + 8, 0, 0x60000000u });                                             // nop
          hp.push_back({ c + 12, 0, 0x5463083Cu });                                            // slwi r3,r3,1
          hp.push_back({ c + 16, 0, 0x48000000u | ((at + 4 - (c + 16)) & 0x03FFFFFCu) });      // b back
        }
        if (applyPatches("SpikeoutHudColors", hp.data(), hp.size()))
          InfoLog("HudColors: ally names of slots 4-7 in new colours (ids 0xF6-0xF9, image %u bytes).", size);
        // CreditLine (12/05, owner): a new block in the staff roll, "8 PLAYERS & BOT / PROGRAMMER / BackPonBeauty", between
        // DIRECTOR & PRODUCER (count 0x1284) and "Thank you for playing" (0x138C). The roll (0xA0C0) is a list of "when the
        // count 0x187F2C is N, draw rows y.. of picture P at the row r18 below the screen"; nothing else is moved. Picture id
        // 0xFA in the copied tables (layout behind the copy of the table, data behind the name images). It is drawn 64
        // frames early, 8 rows further down (rows 16-22, still off the screen), so that it is loaded when it comes in.
        const UINT32 CR_ID = NIDS + 4, CR_INFO = 0xFFD50404u, CR_DATA = 0x3E3000, CR_CAVE = 0x392C;
        const UINT32 nInfo = sizeof(s_creditInfo) / 4, nData = sizeof(s_creditData) / 4;
        bool crOk = (CW(0x600000 + sites[0]) & 0xFFFFu) == 0xFFD5u;                     // the table copies are in use
        crOk = crOk && CW(DESC_NEW - FIX + 4 * CR_ID) == 0xFFFFFFFFu && CW(BANK13 + PAT_NEW + 4 * CR_ID) == 0xFFFFFFFFu;
        for (UINT32 i = 0; i < nInfo && crOk; i++) crOk = CW(CR_INFO - FIX + 4 * i) == 0xFFFFFFFFu;
        for (UINT32 i = 0; i < nData && crOk; i++) crOk = CW(BANK13 + CR_DATA + 4 * i) == 0xFFFFFFFFu;
        const Spikeout8LinkPatch cr[] = {
          { 0x0B39C, 0x48000030, 0x48000000u | ((CR_CAVE - 0x0B39C) & 0x03FFFFFCu) },   // b 0xB3CC (nothing to draw) -> b cave
          { CR_CAVE + 0x00, 0, 0x2C1012BC },                                            // cmpwi r16,0x12BC   the count
          { CR_CAVE + 0x04, 0, 0x40820000u | (0x0B3CC - (CR_CAVE + 0x04)) },            // bne   0xB3CC
          { CR_CAVE + 0x08, 0, 0x3A520008 },                                            // addi  r18,r18,8    the row
          { CR_CAVE + 0x0C, 0, 0x3A800000u | CR_ID },                                   // li    r20,0xFA     the picture
          { CR_CAVE + 0x10, 0, 0x3A601A07 },                                            // li    r19,0x1A07   from row 0, 26 x 7 tiles
          { CR_CAVE + 0x14, 0, 0x48000000u | (0x0B3A0 - (CR_CAVE + 0x14)) },            // b     0xB3A0       draw
        };
        if (!crOk) ErrorLog("CreditLine: unexpected CROM contents, not used.");
        else if (applyPatches("SpikeoutCreditLine", cr, sizeof(cr) / sizeof(cr[0])))
        {
          for (UINT32 i = 0; i < nInfo; i++) CW(CR_INFO - FIX + 4 * i) = s_creditInfo[i];
          for (UINT32 i = 0; i < nData; i++) CW(BANK13 + CR_DATA + 4 * i) = s_creditData[i];
          CW(DESC_NEW - FIX + 4 * CR_ID) = CR_INFO;
          CW(BANK13 + PAT_NEW + 4 * CR_ID) = 0xFF000000u | CR_DATA;
        }
      }
    }
    // SameStart (default on): every character starts the prologue in the same room. The prologue intro
    // (area 95) picks its spawn spots per character from a 4-pointer table at 0xFFED4A1C (0284 command, one
    // 160-byte block of 4 spots - x, y, z, facing - per character, each block in its own room). All four
    // pointers -> character 1's block, whose spots are moved to one chosen point: everyone appears there.
    // Done in ROM so every cabinet's game places them itself; moving players at run time split the link
    // session. MUST be the same on all 8 cabinets (the exe default keeps it so).
    static const Spikeout8LinkPatch s_spikeoutSameStartPatches[] =
    {
      { 0xD4A20, 0x000D4ACC, 0x000D4A2C },  // character 2 spawn block -> character 1's (55.3, 13, 31.5 ...)
      { 0xD4A24, 0x000D4B6C, 0x000D4A2C },  // character 3 spawn block -> character 1's
      { 0xD4A28, 0x000D4C0C, 0x000D4A2C },  // character 4 spawn block -> character 1's
      // ...and character 1's 4 spots moved onto the last waypoint recorded in area 75 (54.627, 12.646,
      // 47.928; camar 1), 0.6 apart so the four don't stack exactly (facing words left as they were)
      { 0xD4A30, 0x425D3333, 0x425A820C },  // spot 0 x 55.300 -> 54.627
      { 0xD4A34, 0x41500000, 0x414A5604 },  // spot 0 y 13.000 -> 12.646
      { 0xD4A38, 0x41FC0000, 0x423FB646 },  // spot 0 z 31.500 -> 47.928
      { 0xD4A58, 0x42560000, 0x42581BA6 },  // spot 1 x 53.500 -> 54.027
      { 0xD4A5C, 0x41500000, 0x414A5604 },  // spot 1 y 13.000 -> 12.646
      { 0xD4A60, 0x41F80000, 0x423FB646 },  // spot 1 z 31.000 -> 47.928
      { 0xD4A80, 0x425D3333, 0x425A820C },  // spot 2 x 55.300 -> 54.627
      { 0xD4A84, 0x41500000, 0x414A5604 },  // spot 2 y 13.000 -> 12.646
      { 0xD4A88, 0x41F40000, 0x423D4FDF },  // spot 2 z 30.500 -> 47.328
      { 0xD4AA8, 0x42560000, 0x42581BA6 },  // spot 3 x 53.500 -> 54.027
      { 0xD4AAC, 0x41500000, 0x414A5604 },  // spot 3 y 13.000 -> 12.646
      { 0xD4AB0, 0x41F00000, 0x423D4FDF },  // spot 3 z 30.000 -> 47.328
    };
    if (false && linkApplied && m_config["SameStart"].ValueAsDefault<bool>(true))   // kept but disabled (11/07): each character starts in its own room again
      applyPatches("SpikeoutSameStart", s_spikeoutSameStartPatches, sizeof(s_spikeoutSameStartPatches) / sizeof(s_spikeoutSameStartPatches[0]));
    // BossHPx1=1 (11/13, temporary, default off): boss HP x1.0 whatever the number of players. The game raises a
    // boss's HP at spawn (list 0x5D03C / generator 0x5AFF0: class >= 4) by the player count capped at 4 (2p x1.25,
    // 3p x1.375, 4p x1.5), and Spikeout8Link.h's caves 0x3CA0 / 0x3CF0 go on for 5-8 (up to x2.0). Both scaling
    // entries jump straight to the store-less exit instead. MUST be the same on all 8 cabinets (link sync).
    if (linkApplied && m_config["BossHPx1"].ValueAsDefault<bool>(false))
    {
      UINT32 vList = *(UINT32 *) &crom[0x600000 + 0x5D048], vGen = *(UINT32 *) &crom[0x600000 + 0x5AFFC];
      bool okList = (vList == 0x88CDE180 || vList == 0x4BFA6C58);   // lbz r6,-0x1e80(r13) / b 0x3CA0 (8 players)
      bool okGen  = (vGen  == 0x886DE180 || vGen  == 0x4BFA8CF4);   // lbz r3,-0x1e80(r13) / b 0x3CF0 (8 players)
      if (okList && okGen)
      {
        const Spikeout8LinkPatch bossHpPatches[] =
        {
          { 0x5D048, vList, 0x48000048 },   // b 0x5D090: list spawn, HP as listed
          { 0x5AFFC, vGen,  0x48000048 },   // b 0x5B044: generator spawn, HP as listed
        };
        applyPatches("SpikeoutBossHPx1", bossHpPatches, sizeof(bossHpPatches) / sizeof(bossHpPatches[0]));
      }
      else ErrorLog("SpikeoutBossHPx1: unexpected code at 5D048 (%08X) / 5AFFC (%08X). Not applied.", vList, vGen);
      // 11/22 (owner): with BossHPx1 the damage a PLAYER takes is x1 too, whatever the number of players. Its scaling:
      // the callers 0x261A8 / 0x26250 (r4 = r16 = the damage) call 0x22834, which picks a routine from the table
      // 0x8B684 by the player count (0x106180, capped at 4: x1 / x1.25 / x1.5 / x1.75), then a second table (0x8B694,
      // by SDA -0x3FBC - left as it is). Spikeout8Link.h sends 5-8 players to the cave 0x3F44 (up to x2.75) instead.
      // Here: both callers back to 0x22834, and its count read (lbz r3,-0x1e80(r13)) -> li r3,1 = the x1 entry.
      UINT32 vC1 = *(UINT32 *) &crom[0x600000 + 0x261A8], vC2 = *(UINT32 *) &crom[0x600000 + 0x26250], vCnt = *(UINT32 *) &crom[0x600000 + 0x22848];
      if ((vC1 == 0x4BFFC68D || vC1 == 0x4BFDDD9D) && (vC2 == 0x4BFFC5E5 || vC2 == 0x4BFDDCF5) && vCnt == 0x886DE180)
      {
        const Spikeout8LinkPatch dmgPatches[] =
        {
          { 0x261A8, vC1, 0x4BFFC68D },   // bl 0x22834 (not the 5-8 cave)
          { 0x26250, vC2, 0x4BFFC5E5 },   // bl 0x22834
          { 0x22848, vCnt, 0x38600001 },  // li r3, 1: the 1-player scale (x1)
        };
        applyPatches("SpikeoutPlayerDamageX1", dmgPatches, sizeof(dmgPatches) / sizeof(dmgPatches[0]));
      }
      else ErrorLog("SpikeoutPlayerDamageX1: unexpected code at 261A8 (%08X) / 26250 (%08X) / 22848 (%08X). Not applied.", vC1, vC2, vCnt);
    }
    // PlayerAttackMul=N (2..32767, default 1 = off): players' damage to enemies x N. The game's damage routine
    // 0x225B8 (r14 = victim Rob, r4 = damage; HP at +0x3F02 -= r4) is entered with the attacker's slot already
    // in victim+0x1BD0 (stored at hit time, 0x203AC / 0x26118 / 0x2865C). Its first compare (0x225E0) jumps to a
    // cave that multiplies r4 when the victim is an enemy (slot +0x72 >= player count 0x10065A) and the
    // attacker a player (0 <= +0x1BD0 < player count). Done in ROM so every cabinet computes the same damage:
    // MUST be the same on all 8 cabinets.
    // Not in the final area (Michael's rooftop, area 53): the boss fight stays at normal damage (11/08).
    #define SPIKEOUT_ATKMUL_OFF_AREA 53u
    int atkMul = m_config["PlayerAttackMul"].ValueAsDefault<int>(1);
    if (atkMul > 32767) atkMul = 32767;
    if (linkApplied && atkMul >= 2)
    {
      const Spikeout8LinkPatch atkMulPatches[] =
      {
        { 0x225E0, 0x2C840014, 0x4BFE1820 },  // cmpwi cr1,r4,0x14 -> b 0x3E00
        { 0x03E00, 0x00000000, 0x3C600010 },  // lis   r3,0x10
        { 0x03E04, 0x00000000, 0x8863065A },  // lbz   r3,0x65A(r3)      player count
        { 0x03E08, 0x00000000, 0x880E0072 },  // lbz   r0,0x72(r14)      victim slot
        { 0x03E0C, 0x00000000, 0x7C001800 },  // cmpw  r0,r3
        { 0x03E10, 0x00000000, 0x41800030 },  // blt   0x3E40            victim is a player: as is
        { 0x03E14, 0x00000000, 0x880E1BD0 },  // lbz   r0,0x1BD0(r14)    attacker slot
        { 0x03E18, 0x00000000, 0x7C000774 },  // extsb r0,r0
        { 0x03E1C, 0x00000000, 0x2C000000 },  // cmpwi r0,0
        { 0x03E20, 0x00000000, 0x41800020 },  // blt   0x3E40            no attacker
        { 0x03E24, 0x00000000, 0x7C001800 },  // cmpw  r0,r3
        { 0x03E28, 0x00000000, 0x40800018 },  // bge   0x3E40            attacker is an enemy
        { 0x03E2C, 0x00000000, 0x3C600010 },  // lis   r3,0x10
        { 0x03E30, 0x00000000, 0x8863402D },  // lbz   r3,0x402D(r3)     area id (0x10402D)
        { 0x03E34, 0x00000000, 0x2C030000u | SPIKEOUT_ATKMUL_OFF_AREA },   // cmpwi r3,53   Michael's rooftop (final area)
        { 0x03E38, 0x00000000, 0x41820008 },  // beq   0x3E40            there: x1 (11/08)
        { 0x03E3C, 0x00000000, 0x1C840000u | (UINT32) atkMul },   // mulli r4,r4,N
        { 0x03E40, 0x00000000, 0x2C840014 },  // cmpwi cr1,r4,0x14       (the replaced instruction)
        { 0x03E44, 0x00000000, 0x4801E7A0 },  // b     0x225E4
      };
      applyPatches("SpikeoutPlayerAttackMul", atkMulPatches, sizeof(atkMulPatches) / sizeof(atkMulPatches[0]));
    }
    // EnemyKnockMul=X (float, default 1.0 = off, 11/10): enemies fly X times as far / high when hit. The hit physics
    // at 0x266AC (victim Rob r15): mass f3 = weight(+0x58) x 0.15 + 20.25, f13 = power f12 / f3, v = sqrt(f13)
    // (0xC494), then Vy = v sin(t) -> +0x88, Vxz = v cos(t) -> +0x84 / +0x8C. Right after the sqrt (0x266D0, fmr
    // f13,f1) a cave multiplies v by X (a float kept at 0x3EF0) when the victim is an enemy (slot +0x72 >= player
    // count 0x10065A; players 5-8 sit at 0x1B0000 in 8-link, so the slot is compared, not the address). f0 is free
    // there (between two calls). Players are hit as before. MUST be the same on all 8 cabinets.
    // 11/23 (owner): EnemyKnockMulY / EnemyKnockMulXZ split it: Y = up (Vy), XZ = sideways (Vxz). Each defaults to
    // EnemyKnockMul. v is multiplied by XZ (the cave below), and Vy is multiplied again by Y / XZ right at its store
    // (0x266F4 stfs f5,0x88(r15) -> cave 0x3E90; r3 / r0 / f0 are free there: r3 is set at 0x266F8, r0 at 0x26710).
    float knockMul = m_config["EnemyKnockMul"].ValueAsDefault<float>(1.0f);
    if (!(knockMul > 0.0f && knockMul <= 100.0f)) knockMul = 1.0f;
    float knockMulY = m_config["EnemyKnockMulY"].ValueAsDefault<float>(knockMul);
    float knockMulXZ = m_config["EnemyKnockMulXZ"].ValueAsDefault<float>(knockMul);
    if (!(knockMulY > 0.0f && knockMulY <= 100.0f)) knockMulY = knockMul;
    if (!(knockMulXZ > 0.0f && knockMulXZ <= 100.0f)) knockMulXZ = knockMul;
    if (linkApplied && knockMulY != knockMulXZ)
    {
      float ratio = knockMulY / knockMulXZ;
      UINT32 ratioBits; memcpy(&ratioBits, &ratio, 4);
      const Spikeout8LinkPatch knockYPatches[] =
      {
        { 0x266F4, 0xD0AF0088, 0x4BFDD79C },  // stfs f5,0x88(r15) -> b 0x3E90
        { 0x03E90, 0x00000000, 0x3C600010 },  // lis   r3,0x10
        { 0x03E94, 0x00000000, 0x8863065A },  // lbz   r3,0x65A(r3)      player count
        { 0x03E98, 0x00000000, 0x880F0072 },  // lbz   r0,0x72(r15)      victim slot
        { 0x03E9C, 0x00000000, 0x7C001800 },  // cmpw  r0,r3
        { 0x03EA0, 0x00000000, 0x4180000C },  // blt   0x3EAC            a player: as is
        { 0x03EA4, 0x00000000, 0xC0003EB8 },  // lfs   f0,0x3EB8(0)      Y / XZ
        { 0x03EA8, 0x00000000, 0xECA50032 },  // fmuls f5,f5,f0          an enemy: Vy x Y / XZ
        { 0x03EAC, 0x00000000, 0xD0AF0088 },  // stfs  f5,0x88(r15)      (the replaced instruction)
        { 0x03EB0, 0x00000000, 0x48022848 },  // b     0x266F8
        { 0x03EB8, 0x00000000, ratioBits },   // .float Y / XZ
      };
      applyPatches("SpikeoutEnemyKnockMulY", knockYPatches, sizeof(knockYPatches) / sizeof(knockYPatches[0]));
    }
    if (linkApplied && knockMulY != 1.0f && knockMulXZ == 1.0f)
      InfoLog("SpikeoutEnemyKnockMul: enemies knocked up x%.2f, sideways x1.00.", knockMulY);
    knockMul = knockMulXZ;
    if (linkApplied && knockMul != 1.0f)
    {
      UINT32 knockBits; memcpy(&knockBits, &knockMul, 4);
      const Spikeout8LinkPatch knockPatches[] =
      {
        { 0x266D0, 0xFDA00890, 0x4BFDD7F0 },  // fmr f13,f1 -> b 0x3EC0
        { 0x03EC0, 0x00000000, 0x3C600010 },  // lis   r3,0x10
        { 0x03EC4, 0x00000000, 0x8863065A },  // lbz   r3,0x65A(r3)      player count
        { 0x03EC8, 0x00000000, 0x880F0072 },  // lbz   r0,0x72(r15)      victim slot
        { 0x03ECC, 0x00000000, 0x7C001800 },  // cmpw  r0,r3
        { 0x03ED0, 0x00000000, 0x4180000C },  // blt   0x3EDC            a player: as is
        { 0x03ED4, 0x00000000, 0xC0003EF0 },  // lfs   f0,0x3EF0(0)      X
        { 0x03ED8, 0x00000000, 0xEC210032 },  // fmuls f1,f1,f0          an enemy: v x X
        { 0x03EDC, 0x00000000, 0xFDA00890 },  // fmr   f13,f1            (the replaced instruction)
        { 0x03EE0, 0x00000000, 0x480227F4 },  // b     0x266D4
        { 0x03EF0, 0x00000000, knockBits },   // .float X
      };
      if (applyPatches("SpikeoutEnemyKnockMul", knockPatches, sizeof(knockPatches) / sizeof(knockPatches[0])))
        InfoLog("SpikeoutEnemyKnockMul: enemies knocked up x%.2f, sideways x%.2f.", knockMulY, knockMulXZ);
    }
    // 11/26 (owner: "enemies bounce when they hit the ground - make them bounce higher"): EnemyBounceMul=X (float,
    // default 1.0 = off). The bounce is not velocity (Vy is 0 on the ground): it is the down motion's own root height
    // (Rob +0x2408, local, e.g. motion 0946 lies at 0.12 and bounces to 0.90 / 0.65 / 0.30; the Rob's y is the ground
    // + this). It is stored at 0x63570 and 0x65CC8 (stfs f16,0x2408(r14), right after the root is worked out by
    // 0x6392C); both become bl 0xA04. For an enemy (slot +0x72 >= player count) in a motion-driven action (+0x38 = 7)
    // with down (mot_kind 0x00020000), the lowest root height of this motion so far (kept per slot at 0xB04 + slot x 8:
    // +0 float, +4 motion number; -1 = none) is the floor, and the height above it is multiplied by X:
    // y = min + (y - min) x X. So it never pops at the start (a fall from standing starts high) and lands where it
    // did. r0 / r3 / r4 / f0-f2 are free at both sites (written before read after them; LR is kept in r2 there).
    // The code and the table sit in the unused reserved exception vectors 0xA00 / 0xB00. MUST be the same on all
    // cabinets.
    float bounceMul = m_config["EnemyBounceMul"].ValueAsDefault<float>(1.0f);
    if (!(bounceMul > 0.0f && bounceMul <= 20.0f)) bounceMul = 1.0f;
    // 11/26 (owner): EnemyBounceMulChest=Xs (float) - the chest / head landings' multiplier (see below); left out (or out of
    // 0..40): 1 + (X - 1) x 5. It works on its own too (EnemyBounceMul 1.0: only the chest / head landings, walls as before).
    float smallX = m_config["EnemyBounceMulChest"].ValueAsDefault<float>(-1.0f);
    if (!(smallX > 0.0f && smallX <= 40.0f)) smallX = bounceMul > 1.0f ? 1.0f + (bounceMul - 1.0f) * 5.0f : bounceMul;
    if (linkApplied && (bounceMul != 1.0f || smallX != 1.0f))
    {
      UINT32 bounceBits; memcpy(&bounceBits, &bounceMul, 4);
      const float wallE = 1.0f + (bounceMul > 1.0f ? bounceMul - 1.0f : 0.0f);   // 1 + e
      UINT32 wallBits; memcpy(&wallBits, &wallE, 4);
      // 11/26 (owner: "they bounce off the back, not off the chest / head" - DownLog, run00 area 75): two other landings.
      // (a) still in the flying motion (action 6: 411, 150) the enemy hits the floor and bounces a little (0.13 -> 0.30);
      // only action 7 was scaled. Now these two motions (action 6, down) too, but only from the frame their root height is
      // between 0.05 and 0.3 (on the floor; the flight's own arc, 0.76 -> 1.22 in 411, is left alone). By motion number:
      // other action 6 motions are launches from the floor (1076 / 1092 / 1662 start at 0.12 and fly to 4-13 when scaled).
      // (b) the landing motions 407 / 415 bounce only ~0.1 (0.14 -> 0.24), so x X hardly shows. These two kinds get
      // Xs = EnemyBounceMulChest, else 1 + (X - 1) x 5 (X 2.0 -> 6.0: 0.1 -> 0.6, the back landing 2374's 0.78 -> 1.56). Marked in the upper half
      // of the record's +4 (the motion is compared on the lower half now). Code at 0xD04 (the trace vector, unused).
      const float touchHi = 0.3f, touchLo = 0.05f;
      UINT32 smallBits, touchHiBits, touchLoBits;
      memcpy(&smallBits, &smallX, 4); memcpy(&touchHiBits, &touchHi, 4); memcpy(&touchLoBits, &touchLo, 4);
      const Spikeout8LinkPatch bouncePatches[] =
      {
        { 0x63570, 0xD20E2408, 0x4BF9D495 },  // stfs f16,0x2408(r14) -> bl 0xA04
        { 0x65CC8, 0xD20E2408, 0x4BF9AD3D },  // stfs f16,0x2408(r14) -> bl 0xA04
        { 0x00A04, 0x00000000, 0x3C600010 },  // lis   r3,0x10
        { 0x00A08, 0x00000000, 0x8863065A },  // lbz   r3,0x65A(r3)      player count
        { 0x00A0C, 0x00000000, 0x880E0072 },  // lbz   r0,0x72(r14)      slot
        { 0x00A10, 0x00000000, 0x7C001800 },  // cmpw  r0,r3
        { 0x00A14, 0x00000000, 0x41800064 },  // blt   0xA78             a player: as is
        { 0x00A18, 0x00000000, 0x54031838 },  // slwi  r3,r0,3
        { 0x00A1C, 0x00000000, 0x38630B04 },  // addi  r3,r3,0xB04       this slot's record
        { 0x00A20, 0x00000000, 0x880E0038 },  // lbz   r0,0x38(r14)      action
        { 0x00A24, 0x00000000, 0x2C000007 },  // cmpwi r0,7              motion-driven?
        { 0x00A28, 0x00000000, 0x408202DC },  // bne   0xD04             (11/26: not 7 -> the action 6 check, was bne 0xA70)
        { 0x00A2C, 0x00000000, 0x800E0044 },  // lwz   r0,0x44(r14)      mot_kind
        { 0x00A30, 0x00000000, 0x74000002 },  // andis. r0,r0,2          down?
        { 0x00A34, 0x00000000, 0x4182003C },  // beq   0xA70
        { 0x00A38, 0x00000000, 0xA00E003C },  // lhz   r0,0x3C(r14)      motion
        { 0x00A3C, 0x00000000, 0xA0830006 },  // lhz   r4,6(r3)          (11/26: the motion, lower half - was lwz r4,4(r3))
        { 0x00A40, 0x00000000, 0x7C002000 },  // cmpw  r0,r4
        { 0x00A44, 0x00000000, 0x4182000C },  // beq   0xA50
        { 0x00A48, 0x00000000, 0x48000314 },  // b     0xD5C             a new motion (11/26: was stw r0,4(r3); 0xD5C stores it, min, mark)
        { 0x00A4C, 0x00000000, 0xD2030000 },  // stfs  f16,0(r3)         min = y
        { 0x00A50, 0x00000000, 0xC0030000 },  // lfs   f0,0(r3)
        { 0x00A54, 0x00000000, 0xEC300028 },  // fsubs f1,f16,f0
        { 0x00A58, 0x00000000, 0xFC01802E },  // fsel  f0,f1,f0,f16      min = min(min, y)
        { 0x00A5C, 0x00000000, 0xD0030000 },  // stfs  f0,0(r3)
        { 0x00A60, 0x00000000, 0xEC300028 },  // fsubs f1,f16,f0         y - min
        { 0x00A64, 0x00000000, 0x4800031C },  // b     0xD80             X or Xs (11/26: was lfs f2,0xA80(0))
        { 0x00A68, 0x00000000, 0xEE0100BA },  // fmadds f16,f1,f2,f0     y = min + (y - min) x X
        { 0x00A6C, 0x00000000, 0x4800000C },  // b     0xA78
        { 0x00A70, 0x00000000, 0x3800FFFF },  // li    r0,-1             not bouncing: forget the motion
        { 0x00A74, 0x00000000, 0x90030004 },  // stw   r0,4(r3)
        { 0x00A78, 0x00000000, 0xD20E2408 },  // stfs  f16,0x2408(r14)   (the replaced instruction)
        { 0x00A7C, 0x00000000, 0x4E800020 },  // blr
        { 0x00A80, 0x00000000, bounceBits },  // .float X
        // 11/26: chest / head landings (see smallX above)
        { 0x00D04, 0x00000000, 0x2C000006 },  // cmpwi r0,6              flying (action 6)?
        { 0x00D08, 0x00000000, 0x4082FD68 },  // bne   0xA70             no: forget the motion
        { 0x00D0C, 0x00000000, 0x800E0044 },  // lwz   r0,0x44(r14)      mot_kind
        { 0x00D10, 0x00000000, 0x74000002 },  // andis. r0,r0,2          down?
        { 0x00D14, 0x00000000, 0x4182FD5C },  // beq   0xA70
        { 0x00D18, 0x00000000, 0xA00E003C },  // lhz   r0,0x3C(r14)      motion
        { 0x00D1C, 0x00000000, 0x2C00019B },  // cmpwi r0,411            only the flights that land and bounce in themselves: 411 / 150
        { 0x00D20, 0x00000000, 0x4182000C },  // beq   0xD2C
        { 0x00D24, 0x00000000, 0x2C000096 },  // cmpwi r0,150
        { 0x00D28, 0x00000000, 0x4082FD48 },  // bne   0xA70             (a launch from the floor, 1076 / 1092 / 1662, must not be scaled)
        { 0x00D2C, 0x00000000, 0xA0830006 },  // lhz   r4,6(r3)
        { 0x00D30, 0x00000000, 0x7C002000 },  // cmpw  r0,r4
        { 0x00D34, 0x00000000, 0x4182FD1C },  // beq   0xA50             on the floor already in this motion: scale
        { 0x00D38, 0x00000000, 0xC0000DA4 },  // lfs   f0,0xDA4(0)       0.3
        { 0x00D3C, 0x00000000, 0xFC100000 },  // fcmpu cr0,f16,f0
        { 0x00D40, 0x00000000, 0x4080FD30 },  // bge   0xA70             still in the air
        { 0x00D44, 0x00000000, 0xC0000DA8 },  // lfs   f0,0xDA8(0)       0.05
        { 0x00D48, 0x00000000, 0xFC100000 },  // fcmpu cr0,f16,f0
        { 0x00D4C, 0x00000000, 0x4180FD24 },  // blt   0xA70             below the floor line (a one-frame dip): not yet
        { 0x00D50, 0x00000000, 0x90030004 },  // stw   r0,4(r3)          touched down: min = y, small-bounce mark
        { 0x00D54, 0x00000000, 0xD2030000 },  // stfs  f16,0(r3)
        { 0x00D58, 0x00000000, 0x4800001C },  // b     0xD74
        { 0x00D5C, 0x00000000, 0x90030004 },  // stw   r0,4(r3)          (from 0xA48) a new landing motion: min = y
        { 0x00D60, 0x00000000, 0xD2030000 },  // stfs  f16,0(r3)
        { 0x00D64, 0x00000000, 0x2C000197 },  // cmpwi r0,407            the small-bounce landings 407 / 415
        { 0x00D68, 0x00000000, 0x4182000C },  // beq   0xD74
        { 0x00D6C, 0x00000000, 0x2C00019F },  // cmpwi r0,415
        { 0x00D70, 0x00000000, 0x4082FCE0 },  // bne   0xA50
        { 0x00D74, 0x00000000, 0x38000001 },  // li    r0,1
        { 0x00D78, 0x00000000, 0xB0030004 },  // sth   r0,4(r3)          small-bounce mark (upper half of +4)
        { 0x00D7C, 0x00000000, 0x4BFFFCD4 },  // b     0xA50
        { 0x00D80, 0x00000000, 0xA0830004 },  // lhz   r4,4(r3)          (from 0xA64) the mark
        { 0x00D84, 0x00000000, 0xC0400A80 },  // lfs   f2,0xA80(0)       X
        { 0x00D88, 0x00000000, 0x2C040000 },  // cmpwi r4,0
        { 0x00D8C, 0x00000000, 0x4182FCDC },  // beq   0xA68
        { 0x00D90, 0x00000000, 0xC0400DA0 },  // lfs   f2,0xDA0(0)       small bounce: Xs
        { 0x00D94, 0x00000000, 0x4BFFFCD4 },  // b     0xA68
        { 0x00DA0, 0x00000000, smallBits },   // .float Xs
        { 0x00DA4, 0x00000000, touchHiBits }, // .float 0.3
        { 0x00DA8, 0x00000000, touchLoBits }, // .float 0.05
      };
      if (applyPatches("SpikeoutEnemyBounceMul", bouncePatches, sizeof(bouncePatches) / sizeof(bouncePatches[0])))
        InfoLog("SpikeoutEnemyBounceMul: enemies bounce x%.2f (chest / head landings x%.2f).", bounceMul, smallX);
      // the walls only with EnemyBounceMul (11/26: split out so EnemyBounceMulChest alone leaves the walls as they were)
      const Spikeout8LinkPatch wallPatches[] =
      {
        // 11/26 (owner: "they bounce on the floor but not when the head hits a wall - bounce off the wall too"): a flying
        // Rob that touches a wall goes through 0x50594 once per flight (+0x48 bit 31): head or back to the wall -> a
        // wall-hit motion (0x404F / 0x4096 / 0x4097, it sticks and slides down), else Vx / Vz x 0.4. For an enemy moving
        // into the wall, the horizontal velocity is reflected instead, v -= (1 + e) (v.p / p.p) p with p the push-out
        // from the wall (+0x1D28 / +0x1D2C, worked out at 0x51150) and e = X - 1 (2.0: as fast as it came, 1.5: half),
        // and the wall-hit motion is skipped (on to 0x5070C, r31 stays 0, so the flight goes on; also when it is not
        // moving into the wall, e.g. sliding along it: no reflection then, but no sticking either). r0 / r3 / f0-f7 are
        // free there (the callers 0x200D0 / 0x20104 / 0x20758 use no FP register after it).
        { 0x50608, 0x56009801, 0x4BFB047C },  // rlwinm. r0,r16,19,0,0 -> b 0xA84   (11/26 wall)
        { 0x00A84, 0x00000000, 0x3C600010 },  // lis r3, 0x10
        { 0x00A88, 0x00000000, 0x8863065A },  // lbz r3, 0x65a(r3)
        { 0x00A8C, 0x00000000, 0x880E0072 },  // lbz r0, 0x72(r14)
        { 0x00A90, 0x00000000, 0x7C001800 },  // cmpw r0, r3
        { 0x00A94, 0x00000000, 0x41800058 },  // blt 0xaec               a player: as is
        { 0x00A98, 0x00000000, 0xC02E1D28 },  // lfs f1, 0x1d28(r14)
        { 0x00A9C, 0x00000000, 0xC04E1D2C },  // lfs f2, 0x1d2c(r14)
        { 0x00AA0, 0x00000000, 0xEC610072 },  // fmuls f3, f1, f1        p.p (p = the push-out from the wall, +0x1D28 / +0x1D2C)
        { 0x00AA4, 0x00000000, 0xEC6218BA },  // fmadds f3, f2, f2, f3
        { 0x00AA8, 0x00000000, 0xC0001500 },  // lfs f0, 0x1500(0)
        { 0x00AAC, 0x00000000, 0xFC030000 },  // fcmpu cr0, f3, f0
        { 0x00AB0, 0x00000000, 0x4081003C },  // ble 0xaec               no push-out: as is
        { 0x00AB4, 0x00000000, 0xC08E001C },  // lfs f4, 0x1c(r14)
        { 0x00AB8, 0x00000000, 0xC0AE0024 },  // lfs f5, 0x24(r14)
        { 0x00ABC, 0x00000000, 0xECC40072 },  // fmuls f6, f4, f1        v.p (v = Vx / Vz, +0x1C / +0x24)
        { 0x00AC0, 0x00000000, 0xECC530BA },  // fmadds f6, f5, f2, f6
        { 0x00AC4, 0x00000000, 0xFC060000 },  // fcmpu cr0, f6, f0
        { 0x00AC8, 0x00000000, 0x40800020 },  // bge 0xae8               not moving into the wall: no reflection, but no wall-hit motion either
        { 0x00ACC, 0x00000000, 0xECC61824 },  // fdivs f6, f6, f3
        { 0x00AD0, 0x00000000, 0xC0E00AF4 },  // lfs f7, 0xaf4(0)        1 + e
        { 0x00AD4, 0x00000000, 0xECC601F2 },  // fmuls f6, f6, f7
        { 0x00AD8, 0x00000000, 0xEC86207C },  // fnmsubs f4, f6, f1, f4  v -= (1 + e) (v.p / p.p) p
        { 0x00ADC, 0x00000000, 0xECA628BC },  // fnmsubs f5, f6, f2, f5
        { 0x00AE0, 0x00000000, 0xD08E001C },  // stfs f4, 0x1c(r14)
        { 0x00AE4, 0x00000000, 0xD0AE0024 },  // stfs f5, 0x24(r14)
        { 0x00AE8, 0x00000000, 0x4804FC24 },  // b 0x5070c               past the wall-hit motion (r31 stays 0)
        { 0x00AEC, 0x00000000, 0x56009801 },  // rlwinm. r0, r16, 0x13, 0, 0(the replaced instruction)
        { 0x00AF0, 0x00000000, 0x4804FB1C },  // b 0x5060c
        { 0x00AF4, 0x00000000, wallBits },  // .float 1 + e
      };
      if (bounceMul != 1.0f && applyPatches("SpikeoutEnemyBounceWall", wallPatches, sizeof(wallPatches) / sizeof(wallPatches[0])))
        InfoLog("SpikeoutEnemyBounceWall: enemies bounce off walls, e = %.2f.", wallE - 1.0f);
    }
    // 11/27 (owner: NORAH's "ballerina throw" = hold a player from the front, then B+C+J - only seen by players who
    // made NORAH their own character with a cheat). Rob +0x48: 0x00200000 = holding, 0x00100000 = held. While an enemy
    // holds a player (motion 1118, the same front hold as a player's), the AI rule 0x72318 -> 0x72330 asks 0x65AC4 for
    // a follow-up: rand(0..32767) <= table 0xA5670 [class][4] x 30 (x 2 for a boss) - 0 for classes 0-6, so ~1/32768 a
    // frame - then a move from the enemy's AI table's hold group (+8 count; 0x45E = 1118 and any other motion use it):
    // B (02) or C (03) for most enemies, only B for NORAH. B+C+J in 1118 gives motion 1477 (the script at 0xFFF14FE7).
    // NorahBallerina = 1 (default; 0 = the original), NORAH only (AI table +0x22A8 = 0xFFF6CBD0, "BBF"):
    //  - the chance is that of class 7 (80 x 2 x 30 = 4800 / 32768 a frame) instead of 0 (0x65AF0 -> 0x1210)
    //  - her hold group is B / C / B+C+J (one each): her table's list is copied to RAM 0x1280 with the group made
    //    02 03 12, the table's pointer and group count are changed in the CROM image (action 0x12 = B+C+J, inputs at
    //    0x1270 / 0x1274; it was CS,C,C,C, used by no enemy table and set nowhere in the code).
    // (The first version of this, 11/27, hooked the rule 0x7239C - that is NORAH being held, not holding: removed.)
    {
      const int ballerinaOn = m_config["NorahBallerina"].ValueAsDefault<int>(1);
      UINT32 *listPtr = (UINT32 *) &crom[0x76CBD0];         // NORAH's AI table: +0 the list, +8 the hold group's count
      UINT8 &groupCount = crom[0x76CBD8 ^ 3];
      if (ballerinaOn > 0 && *listPtr == 0xFFF6CBDCu && groupCount == 1)
      {
        const UINT32 keys = (UINT32) std::strtoul(m_config["NorahBallerinaKeys"].ValueAsDefault<std::string>("0B").c_str(), nullptr, 16) & 0xFF;
        const UINT32 keyFrames = (UINT32) std::max(1, std::min(60, m_config["NorahBallerinaFrames"].ValueAsDefault<int>(1)));
        // her list: groups 0-3 (2+3+12+4) as in the ROM, then the hold groups 02 03 12 | 02 | 02
        static const UINT16 list[26] = { 0x14, 0x0F, 0x04, 0x0D, 0x1B, 0x17, 0x17, 0x17, 0x17, 0x39, 0x39, 0x39, 0x39,
                                         0x3D, 0x3E, 0x43, 0x40, 0x3D, 0x3E, 0x43, 0x40, 0x02, 0x03, 0x12, 0x02, 0x02 };
        std::vector<Spikeout8LinkPatch> pt =
        {
          { 0x65AF0, 0x1C83001E, 0x4BF9B721 },  // mulli r4,r3,30 -> bl 0x1210
          { 0x01210, 0x00000000, 0x1C83001E },  // mulli r4,r3,30          (as it was)
          { 0x01214, 0x00000000, 0x80AE22A8 },  // lwz   r5,0x22A8(r14)    AI table
          { 0x01218, 0x00000000, 0x3CC0FFF6 },  // lis   r6,0xFFF6
          { 0x0121C, 0x00000000, 0x60C6CBD0 },  // ori   r6,r6,0xCBD0      NORAH's
          { 0x01220, 0x00000000, 0x7C053000 },  // cmpw  r5,r6
          { 0x01224, 0x00000000, 0x4C820020 },  // bnelr
          { 0x01228, 0x00000000, 0x388012C0 },  // li    r4,4800           class 7's chance
          { 0x0122C, 0x00000000, 0x4E800020 },  // blr
          { 0x01270, 0x00000000, (keys << 24) | 0x00FF0000 },  // action 0x12's inputs: B+C+J, end
          { 0x01274, 0x00000000, keyFrames << 24 },            // frames
          { 0x8C0D4, 0x000A56F2, 0x00001270 },  // action 0x12's inputs -> 0x1270
          { 0x8C29C, 0x000A5930, 0x00001274 },  // action 0x12's frames -> 0x1274
        };
        for (int k = 0; k < 13; k++)
          pt.push_back({ (UINT32) (0x1280 + 4 * k), 0x00000000, ((UINT32) list[2 * k] << 16) | list[2 * k + 1] });
        if (applyPatches("NorahBallerina", pt.data(), pt.size()))
        {
          *listPtr = 0x00001280;   // CROM image (not RAM, not in save states): read straight from the ROM by 0x65B80
          groupCount = 3;
          InfoLog("NorahBallerina: when NORAH holds a player from the front she follows up like a class 7 enemy, with B, C or B+C+J (%02X).", keys);
        }
      }
    }
    // 12/28 (owner: two players in a front hold are both "holding": the special throw is that of whoever enters B+C+J). In
    // the characters' scripts "holding + B+C+J" (16 05 07) picks the throw by the motion (0x919 = an ally from the front), but
    // "held + B+C+J" (16 06 07) was always the special for one alone, which broke the hold. It goes by a piece in the empty
    // end of the ROM now: held by an ally from the front (motion 0x91A) -> the throw of 0x919, anything else -> on as before.
    // MUST be the same on all cabinets.
    {
      auto b = [&](UINT32 a) -> UINT8 & { return crom[(a & 0x7FFFFF) ^ 3]; };
      auto p = [&](UINT32 a) { return (UINT32) b(a) << 24 | b(a + 1) << 16 | b(a + 2) << 8 | b(a + 3); };
      UINT32 to = 0x7F0000; int n = 0;
      for (UINT32 a = 0x710000; a < 0x72C000; a++)
      {
        if (b(a) != 0x16 || b(a + 1) != 0x05 || b(a + 2) != 0x07 || b(a + 3) != 0xFF) continue;
        const UINT32 sp = p(a + 3);
        if (p(sp) != 0x1A003C16 || b(sp + 4) != 0x09 || b(sp + 5) != 0x19) continue;
        UINT32 h = a + 7;
        while (h < a + 100 && !(b(h) == 0x16 && b(h + 1) == 0x06 && b(h + 2) == 0x07 && b(h + 3) == 0xFF)) h += 7;
        bool clear = h < a + 100;
        for (UINT32 i = 0; i < 16; i++) clear &= b(to + i) == 0xFF;
        if (!clear) continue;
        const UINT32 thr = p(sp + 6), alone = p(h + 3), at = 0xFF800000 + to;
        // 12/29 (owner: "Junior is Spike"): Junior's script names motion 2182 there, which throws nobody: Spike's throw of an ally, 2930
        for (UINT32 i = thr; i < thr + 21; i++)
          if (p(i) == 0x02080108 && b(i + 4) == 0x86) { b(i + 3) = 0x0B; b(i + 4) = 0x72; }
        const UINT8 code[16] = { 0x1A, 0x00, 0x3C, 0x16, 0x09, 0x1A, (UINT8) (thr >> 24), (UINT8) (thr >> 16), (UINT8) (thr >> 8), (UINT8) thr,
                                 0x14, (UINT8) (alone >> 24), (UINT8) (alone >> 16), (UINT8) (alone >> 8), (UINT8) alone, 0x00 };
        for (UINT32 i = 0; i < 16; i++) b(to + i) = code[i];
        for (UINT32 i = 0; i < 4; i++) b(h + 3 + i) = (UINT8) (at >> (24 - 8 * i));
        to += 16; n++;
      }
      InfoLog("Ally hold: whoever enters B+C+J throws (%d scripts).", n);
    }
    // 11/27 (owner: "area 4's garage shutter opens when the boss comes and stays open, but with 5 or more links it
    // closes and the minions that come out later are shut in - it is the held timer"): area 4's loop script opens the
    // shutters 0 / 1 (the garage, x 57-61 z -8.7) with command 02 03 08 08 when NORAH comes, waits (timer 0x40 and
    // command g1 0F), closes them (08 09, at 0xA865C / 0xA8664), waits for NORAH (g1 0F 01 1CB) and opens them again.
    // A4ShutterOpen = 1 (default; 0 = the original): that close is made an open (08 09 -> 08 08), so once open the
    // garage stays open. The close after the fight (0xA87E8 / 0xA87F0) is left. MUST be the same on all cabinets.
    if (m_config["A4ShutterOpen"].ValueAsDefault<bool>(true))
    {
      const Spikeout8LinkPatch a4Patches[] =
      {
        { 0xA865C, 0x02030809, 0x02030808 },  // shutter 0: close -> open
        { 0xA8664, 0x02030809, 0x02030808 },  // shutter 1: close -> open
      };
      if (applyPatches("A4ShutterOpen", a4Patches, sizeof(a4Patches) / sizeof(a4Patches[0])))
        InfoLog("A4ShutterOpen: area 4's garage shutter stays open once NORAH has opened it.");
    }
    // 11/23 (owner): InfiniteSpecial=1 - the special attack does not use up the lightning (SP, Rob +0x3F25). The only
    // place that takes one away is 0x21FBC..0x21FC8 in the motion-command loop (SP - 1, unless SDA -0x4000 & 0x3000
    // or SP is 0); its store is made a nop. SP is kept per Rob on each cabinet, so it MUST be the same on all cabinets.
    if (m_config["InfiniteSpecial"].ValueAsDefault<bool>(false))
    {
      const Spikeout8LinkPatch infSpPatches[] =
      {
        { 0x21FC8, 0x988E3F25, 0x60000000 },  // stb r4,0x3f25(r14) (SP - 1) -> nop
      };
      if (applyPatches("SpikeoutInfiniteSpecial", infSpPatches, sizeof(infSpPatches) / sizeof(infSpPatches[0])))
        InfoLog("SpikeoutInfiniteSpecial: the special attack does not use up SP.");
    }
    // 11/23 (owner): SpikeJr=1 crashed at the stage start ("CMODEL3 : Unknown R16 (PC=0x5F2A8)", the map was the
    // wrong stage). The stage-start script commands index tables of 4 characters (Spike, White, Linda, Tenshin) with
    // Rob +0x3F00: 0x5E6F0 (start positions, the table at script arg +4 = r17; 0x5E83C / 0x5E878) and 0x5E8F4 (map
    // icon 0xA / 3 + character, 0x5E90C). Jr (4) read past them. These three loads now read the character & 3
    // (4 -> 0 = Spike, 0-3 as is) through tiny caves (bl: both functions keep LR on the stack; cr0 is not used after).
    if (g_spikeoutSpikeJr || g_sbChars)	// 12/29: for the players who picked him (0x0FE8 + slot = 4; SpikeJr = 1: all who picked Spike)
    {
      for (UINT32 k = 0; k < 8; k++) ram[(0x0FE8 + k) ^ 3] = g_spikeoutSpikeJr ? 4 : 0;
      // (11/23: the costume table 0xFFF6C878 has entries for characters 0-3 only; [4] = 0. Jr has no costume of his own.)
      const Spikeout8LinkPatch jrPatches[] =
      {
        { 0x5E83C, 0x88A53F00, 0x4BFA560D },  // lbz r5,0x3f00(r5) -> bl 0x3E48
        { 0x5E878, 0x88A53F00, 0x4BFA55D1 },  // lbz r5,0x3f00(r5) -> bl 0x3E48
        { 0x5E90C, 0x88833F00, 0x4BFA55D9 },  // lbz r4,0x3f00(r3) -> bl 0x3EE4
        { 0x03E48, 0x00000000, 0x88A53F00 },  // lbz   r5,0x3f00(r5)
        { 0x03E4C, 0x00000000, 0x70A50003 },  // andi. r5,r5,3
        { 0x03E50, 0x00000000, 0x4E800020 },  // blr
        { 0x03EE4, 0x00000000, 0x88833F00 },  // lbz   r4,0x3f00(r3)
        { 0x03EE8, 0x00000000, 0x70840003 },  // andi. r4,r4,3
        { 0x03EEC, 0x00000000, 0x4E800020 },  // blr
        // 11/23 (owner, 8 links): right after a join everyone was Spike (the model is made when the Rob is set up;
        // the once-a-frame 0 -> 4 came too late) until a gate scene made the models again. The two places that set
        // a player's character from the link (+0x25) now give 4 for Spike:
        // game start / join 0x7338C (stb r4,0x3f00(r5)), and a (re)spawn 0x5B3AC (the set-up record +0x14; r24
        // itself stays 0, it picks the costume and is compared with the old character just after).
        { 0x7338C, 0x98853F00, 0x4BF903BC },  // stb r4,0x3f00(r5) -> b 0x3748
        { 0x03748, 0x00000000, 0x2C040000 },  // cmpwi r4,0
        { 0x0374C, 0x00000000, 0x40820008 },  // bne   +8
        { 0x03750, 0x00000000, 0x88920FE8 },  // lbz   r4,0x0FE8(r18)     Spike -> 0, or 4 = Jr (r18 = the slot)
        { 0x03754, 0x00000000, 0x98853F00 },  // stb   r4,0x3f00(r5)      (the replaced instruction)
        { 0x03758, 0x00000000, 0x4806FBEC },  // b     0x73344            (the original next instruction)
        { 0x5B3AC, 0x9B030014, 0x4BFA826C },  // stb r24,0x14(r3) -> b 0x3618
        { 0x03618, 0x00000000, 0x2C180000 },  // cmpwi r24,0
        { 0x0361C, 0x00000000, 0x88040FE8 },  // lbz   r0,0x0FE8(r4)      (r4 = the slot)
        { 0x03620, 0x00000000, 0x41820008 },  // beq   +8
        { 0x03624, 0x00000000, 0x7F00C378 },  // mr    r0,r24
        { 0x03628, 0x00000000, 0x98030014 },  // stb   r0,0x14(r3)
        { 0x0362C, 0x00000000, 0x48057D84 },  // b     0x5B3B0
        // 11/23 (8 links): players who joined later were still Spike. The join set-up record (0x73670, r18 = the
        // record, +0x14 = character from the link) is the third place: Spike -> 4 here too.
        { 0x73718, 0x98920014, 0x4BF8FB24 },  // stb r4,0x14(r18) -> b 0x323C
        { 0x0323C, 0x00000000, 0x2C040000 },  // cmpwi r4,0
        { 0x03240, 0x00000000, 0x40820008 },  // bne   +8
        { 0x03244, 0x00000000, 0x88910FE8 },  // lbz   r4,0x0FE8(r17)     (r17 = the slot)
        { 0x03248, 0x00000000, 0x98920014 },  // stb   r4,0x14(r18)     (the replaced instruction)
        { 0x0324C, 0x00000000, 0x480704D0 },  // b     0x7371C
        // 11/23 (owner, 8 links): only 01's Jr looked right. Jr has one texture of his own (one colour) at slot 0's
        // place; a player model is drawn with a per-slot texture offset (the 8-slot table 0x3608 by Rob +4 = slot,
        // 0x34EF4 / 0x36130, and slots 6-7 on page 0 in caves A / B 0x3964 / 0x3994), so slots 1-7 read other
        // costume texels. For a Jr (Rob +0x3F00 = 4) both now take slot 0: offset (0,0), page 1.
        { 0x34EF4, 0x886E0004, 0x4BFCECC9 },  // lbz r3,4(r14) -> bl 0x3BBC
        { 0x36130, 0x886E0004, 0x4BFCDA8D },  // lbz r3,4(r14) -> bl 0x3BBC
        { 0x03964, 0x880E0004, 0x48000271 },  // cave A: lbz r0,4(r14) -> bl 0x3BD4
        { 0x03994, 0x880E0004, 0x48000241 },  // cave B: lbz r0,4(r14) -> bl 0x3BD4
        { 0x03BBC, 0x00000000, 0x886E0004 },  // lbz   r3,4(r14)         slot
        { 0x03BC0, 0x00000000, 0x880E3F00 },  // lbz   r0,0x3f00(r14)    character
        { 0x03BC4, 0x00000000, 0x2C000004 },  // cmpwi r0,4
        { 0x03BC8, 0x00000000, 0x4C820020 },  // bnelr
        { 0x03BCC, 0x00000000, 0x38600000 },  // li    r3,0              Jr: slot 0's offset
        { 0x03BD0, 0x00000000, 0x4E800020 },  // blr
        { 0x03BD4, 0x00000000, 0x880E0004 },  // lbz   r0,4(r14)         slot
        { 0x03BD8, 0x00000000, 0x88AE3F00 },  // lbz   r5,0x3f00(r14)    character (r5 is free here)
        { 0x03BDC, 0x00000000, 0x2C050004 },  // cmpwi r5,4
        { 0x03BE0, 0x00000000, 0x4C820020 },  // bnelr
        { 0x03BE4, 0x00000000, 0x38000000 },  // li    r0,0              Jr: page 1 as slot 0
        { 0x03BE8, 0x00000000, 0x4E800020 },  // blr
      };
      applyPatches("SpikeoutSpikeJr", jrPatches, sizeof(jrPatches) / sizeof(jrPatches[0]));
      const Spikeout8LinkPatch jrColour[] =
      {
        // 11/23 (owner): every Jr in the 1P colour. The costume loader 0x733DC gets the colour from 0x7347C (r3,
        // 0-7 by pick order, kept at fa_player +0xA0 + slot) and loads table[character][colour] (bl 0x3C44). Right
        // after it, the colour is made 0 when the link character (+0x25 of the node record r18) is Spike (0):
        // r3 &= (char == 0 ? 0 : -1). fa_player +0xA0 is left alone, so the name colours stay different.
        { 0x73430, 0x88920025, 0x4BF902F1 },  // lbz r4,0x25(r18) -> bl 0x3720
        { 0x03720, 0x00000000, 0x88920025 },  // lbz   r4,0x25(r18)    (the replaced instruction)
        { 0x03724, 0x00000000, 0x7C0400D0 },  // neg   r0,r4
        { 0x03728, 0x00000000, 0x7C00FE70 },  // srawi r0,r0,31         Spike: 0, others: -1
        { 0x0372C, 0x00000000, 0x7C630038 },  // and   r3,r3,r0
        { 0x03730, 0x00000000, 0x4E800020 },  // blr
        // The same for the one-player costume load at a (re)spawn (0x5B3E0 bl 0x7347C, character r24).
        { 0x5B3E4, 0x38980000, 0x4BFA8351 },  // addi r4,r24,0 -> bl 0x3734
        { 0x03734, 0x00000000, 0x38980000 },  // addi  r4,r24,0         (the replaced instruction)
        { 0x03738, 0x00000000, 0x7C0400D0 },  // neg   r0,r4
        { 0x0373C, 0x00000000, 0x7C00FE70 },  // srawi r0,r0,31
        { 0x03740, 0x00000000, 0x7C630038 },  // and   r3,r3,r0
        { 0x03744, 0x00000000, 0x4E800020 },  // blr
      };
      if (g_spikeoutSpikeJr) applyPatches("SpikeoutSpikeJrColour", jrColour, sizeof(jrColour) / sizeof(jrColour[0]));
    }
    // StartStage=S / StartArea=A (both 1..255, default 0 = off): when the prologue (stage 7 SPKHOME) ends, go to
    // stage S, area A instead of Diesel Town. The stage-change script command (group 1 op 0x17, 0x5CEC8: arg byte 3
    // = stage, byte 4 = area -> pending stage / area 0x10404B / 0x104077) is redirected while the current stage
    // (0x10402C) is 7, so the stage loads through the game's own stage-to-stage path. Starting a new game straight
    // in another stage (0x732B8) broke the screen and the AI (11/08). MUST be the same on all 8 cabinets.
    // Stages: 3 Diesel Town, 4 Roy's Mall, 5 Opera, 6 Shipyard.
    int startStage = m_config["StartStage"].ValueAsDefault<int>(0);
    int startArea = m_config["StartArea"].ValueAsDefault<int>(0);
    if (linkApplied && startStage >= 1 && startStage <= 255 && startArea >= 1 && startArea <= 255)
    {
      const Spikeout8LinkPatch startPatches[] =
      {
        { 0x5CEC8, 0x8A3F0003, 0x4BFA6F98 },  // lbz r17,3(r31) -> b 0x3E60
        { 0x5CEE8, 0x8A5F0004, 0x4BFA6F90 },  // lbz r18,4(r31) -> b 0x3E78
        { 0x03E60, 0x00000000, 0x8A3F0003 },  // lbz   r17,3(r31)        stage from the script
        { 0x03E64, 0x00000000, 0x880DC02C },  // lbz   r0,-0x3FD4(r13)   current stage (0x10402C)
        { 0x03E68, 0x00000000, 0x2C000007 },  // cmpwi r0,7              prologue?
        { 0x03E6C, 0x00000000, 0x40820008 },  // bne   0x3E74
        { 0x03E70, 0x00000000, 0x3A200000u | (UINT32) startStage },   // li r17,S
        { 0x03E74, 0x00000000, 0x48059058 },  // b     0x5CECC
        { 0x03E78, 0x00000000, 0x8A5F0004 },  // lbz   r18,4(r31)        area from the script
        { 0x03E7C, 0x00000000, 0x880DC02C },  // lbz   r0,-0x3FD4(r13)
        { 0x03E80, 0x00000000, 0x2C000007 },  // cmpwi r0,7
        { 0x03E84, 0x00000000, 0x40820008 },  // bne   0x3E8C
        { 0x03E88, 0x00000000, 0x3A400000u | (UINT32) startArea },    // li r18,A
        { 0x03E8C, 0x00000000, 0x48059060 },  // b     0x5CEEC
      };
      applyPatches("SpikeoutStartArea", startPatches, sizeof(startPatches) / sizeof(startPatches[0]));
    }
    // StageTestMenu=1 (default 0, 11/20, owner): the Test button opens the developers' test menu, at STAGE TEST.
    // The game runs on a major state (0x104008, next one in 0x10400A; names at 0x7EEF0, functions at 0xA0458 + n x 4):
    // 16/17 TEST_INT/DSP is the operator test menu, 18/19 DBG_TEST_INT (0x4C38C) / DBG_TEST_DSP (0x4C4E8) the
    // developers' one. DBG_TEST_DSP runs step 0x10400B through 0xB0DF0 (15 tests x {entry, every frame}); STAGE TEST
    // is steps 8/9 (0x68834 / 0x68884: mode 0x31/0x32, screen 0x183E0 / 0x18478). The Test handler (0x12064; with a
    // link it marks the own link record +0xC: bit 1 = DBG_TEST, 4 = TEST, and every cabinet acts on every record at
    // 0x1215C; without a link 0x12220) picks DBG_TEST when bit 0x00800000 of 0x104400 is set and no Service button
    // is held, but nothing in the retail ROM sets that bit (17 other places read it as "debug build"), so only these
    // two branches are opened:
    //   Test -> DBG_TEST at STAGE TEST. Service + Test -> the normal test menu.
    // In a link game all linked cabinets follow (as with the normal test menu).
    // On STAGE TEST: P1 lever right/up = STAGE REQ + 1, left/down = - 1 (0..15, names at 0x8B960), P1 Jump = load
    // that stage (0x10402C = REQ, 0x4F4E8: music + model data; the camera stays where the attract demo left it, so
    // open it on a 3D demo scene - on the "TEAM SPIKEOUT" logo the logo stays in front). MONO AREA (0x104070, names
    // 0xFFF74DD4): P1 Beat + 1, Charge - 1, Shift = load (moved from P2, see below). Start 2 held + P1 down / up:
    // the next / previous test (0x4C530). Checked 11/20 on bin64\host: STAGE TEST text, Jump on BASKET2 over a sea
    // demo scene shows the Diesel Town geometry, SUNSET (1) only turns the background orange.
    // One cabinet only: not on a streaming server (Streaming = 1).
    if (m_config["StageTestMenu"].ValueAsDefault<bool>(false))
    {
      if (m_config["Streaming"].ValueAsDefault<bool>(false))
        InfoLog("SpikeoutStageTest: not on a streaming server (Streaming = 1). Not applied.");
      else
      {
        const Spikeout8LinkPatch dbgTestPatches[] =
        {
          { 0x120B8, 0x4182005C, 0x60000000 },  // link: beq 0x12114 (debug bit clear -> record +0xC bit 4, TEST) -> nop
          { 0x12248, 0x41820034, 0x60000000 },  // no link: beq 0x1227C (debug bit clear -> TEST_INT) -> nop
          { 0x4C4CC, 0x38000000, 0x38000008 },  // DBG_TEST_INT (0x4C38C): first step 0 (unlabelled character test) -> 8 (STAGE TEST)
          // STAGE TEST's MONO AREA keys were on P2, which Spikeout does not wire (no joystick2): moved to P1 buttons
          { 0x6891C, 0x57C04801, 0x57C0B801 },  // MONO + 1: P2 right (0x400000) -> P1 Beat (0x100)
          { 0x68924, 0x57C05001, 0x57C0B801 },  // MONO + 1: P2 up (0x200000) -> P1 Beat
          { 0x68930, 0x57C04001, 0x57C0B001 },  // MONO - 1: P2 left (0x800000) -> P1 Charge (0x200)
          { 0x68938, 0x57C05801, 0x57C0B001 },  // MONO - 1: P2 down (0x100000) -> P1 Charge
          { 0x68968, 0x77C00008, 0x73C00400 },  // MONO load: andis. 0x80000 (P2 Jump) -> andi. 0x400 (P1 Shift)
        };
        applyPatches("SpikeoutStageTest", dbgTestPatches, sizeof(dbgTestPatches) / sizeof(dbgTestPatches[0]));
      }
    }
  }

  // Configure CPU and PCI bridge
  PPC_CONFIG  ppc_config;
  if (game.stepping == Game::Stepping::MODEL3_2_0 || game.stepping == Game::Stepping::MODEL3_2_1)
  {
    ppc_config.pvr = PPC_MODEL_603R;  // 166 MHz
    ppc_config.bus_frequency = BUS_FREQUENCY_66MHZ;
    ppc_config.bus_frequency_multiplier = 0x25; // 2.5X multiplier
    PCIBridge.SetModel(0x106);        // MPC106
  }
  else if (game.stepping == Game::Stepping::MODEL3_1_5)
  {
    ppc_config.pvr = PPC_MODEL_603E;  // 100 MHz
    ppc_config.bus_frequency = BUS_FREQUENCY_66MHZ;
    ppc_config.bus_frequency_multiplier = 0x15; // 1.5X multiplier
    PCIBridge.SetModel(0x105);        // MPC105
  }
  else if (game.stepping == Game::Stepping::MODEL3_1_0)
  {
    ppc_config.pvr = PPC_MODEL_603R;  // 66 MHz
    ppc_config.bus_frequency = BUS_FREQUENCY_66MHZ;
    ppc_config.bus_frequency_multiplier = 0x10; // 1X multiplier
    PCIBridge.SetModel(0x105);        // MPC105
  }
  else
  {
    ErrorLog("Cannot configure Model 3 because game uses unrecognized stepping (%s).", Game::SteppingName(game.stepping));
    return Result::FAIL;
  }

  // Initialize CPU
  ppc_init(&ppc_config);
  ppc_attach_bus(this);
  ppc_set_idle_skip(m_config["IdleSkip"].ValueAs<bool>() ? 0x800000 : 0);  // main RAM: nothing else writes it while the PowerPC runs
  PPCFetchRegions[0].start = 0;
  PPCFetchRegions[0].end = 0x007FFFFF;
  PPCFetchRegions[0].ptr = (UINT32 *) ram;
  PPCFetchRegions[1].start = 0xFF800000;
  PPCFetchRegions[1].end = 0xFFFFFFFF;
  PPCFetchRegions[1].ptr = (UINT32 *) crom;
  PPCFetchRegions[2].start = 0;
  PPCFetchRegions[2].end = 0;
  PPCFetchRegions[2].ptr = NULL;
  ppc_set_fetch(PPCFetchRegions);

  // JTAG scan chain of the stepping
  m_stepping = game.stepping;
  m_jtag.SetStepping(m_stepping);

  // MPEG board (if present)
  if (rom_set.GetROM("mpeg_program").size)
  {
    if (game.mpeg_board == Game::MPEG_BOARD_DSB1)
    {
      DSB = new(std::nothrow) CDSB1(m_config);
      if (NULL == DSB)
        return ErrorLog("Insufficient memory for Digital Sound Board object.");
    }
    else if (game.mpeg_board == Game::MPEG_BOARD_DSB2)
    {
      DSB = new(std::nothrow) CDSB2(m_config);
      if (NULL == DSB)
        return ErrorLog("Insufficient memory for Digital Sound Board object.");
    }
    else
      ErrorLog("No MPEG board type defined in game XML for MPEG ROMs.");
    if (DSB && Result::OKAY != DSB->Init(dsbROM, mpegROM))
      return Result::FAIL;
  }
  SoundBoard.AttachDSB(DSB);

  // Drive board (if present)
  if (game.driveboard_type == Game::DRIVE_BOARD_WHEEL && rom_set.GetROM("driveboard_program").size)
  {
    DriveBoard = new CWheelBoard(m_config);
    if (DriveBoard->Init(driveROM) != Result::OKAY)
      return Result::FAIL;
  }
  else if (game.driveboard_type == Game::DRIVE_BOARD_JOYSTICK && rom_set.GetROM("driveboard_program").size)
  {
    DriveBoard = new CJoyBoard(m_config);
    if (DriveBoard->Init(driveROM) != Result::OKAY)
      return Result::FAIL;
  }
  else if (game.driveboard_type == Game::DRIVE_BOARD_SKI)
  {
    DriveBoard = new CSkiBoard(m_config);
    if (DriveBoard->Init(driveROM) != Result::OKAY) // no actual ROM data loaded (ski feedback is simulated)
      return Result::FAIL;
  }
  else
  {
    // Dummy drive board (presents itself as not attached)
    DriveBoard = new CDriveBoard(m_config);
    if (DriveBoard->Init() != Result::OKAY)
      return Result::FAIL;
  }

  // Billboard (if present). Its program ROM is loaded into the drive board ROM region. All it does is drive
  // the outputs, so it is only emulated when there are outputs to send them to.
  BillBoard = new CBillBoard();
  bool hasBillBoard = game.driveboard_type == Game::DRIVE_BOARD_BILLBOARD && rom_set.GetROM("driveboard_program").size;
  if (BillBoard->Init(hasBillBoard && Outputs ? driveROM : nullptr) != Result::OKAY)
    return Result::FAIL;

  // Security board encryption device
  m_cryptoDevice.Init(game.encryption_key, std::bind(&CModel3::ReadSecurityRAM, this, std::placeholders::_1));

  // Print game information
  std::set<std::string> extra_hw;

  if (DSB)
    extra_hw.insert(Util::Format() << "Digital Sound Board (Type " << (game.mpeg_board == Game::MPEG_BOARD_DSB1 ? 1 : 2) << ")");
  if (DriveBoard->IsAttached())
    extra_hw.insert("Drive Board");
  if (BillBoard->IsAttached())
    extra_hw.insert("Billboard");
  else if (hasBillBoard)
    extra_hw.insert("Billboard (not emulated, outputs are off)");
  if (game.encryption_key)
    extra_hw.insert("Security Board");
  if (game.netboard_present)
    extra_hw.insert("Net Board");
  if (!game.version.empty())
    std::cout << "    Title:          " << game.title << " (" << game.version << ")" << std::endl;
  else
    std::cout << "    Title:          " << game.title << std::endl;
  std::cout << "    ROM Set:        " << game.name << std::endl;
  std::cout << "    Developer:      " << game.manufacturer << std::endl;
  std::cout << "    Year:           " << game.year << std::endl;
  std::cout << "    Hardware:       " << Game::SteppingName(game.stepping) << std::endl;
  if (extra_hw.empty())
    extra_hw.insert("None");
  std::cout << "    Extra Hardware: " << Util::Format(", ").Join(extra_hw) << std::endl;
  std::cout << std::endl;

  m_game = game;
  SoundBoard.SetGameName(m_game.name);

  // Inputs and outputs need the game
  if (Outputs)
  {
    Outputs->SetGame(m_game);
    Outputs->Attached();
  }
  if (DriveBoard->IsAttached())
  {
    DriveBoard->AttachInputs(Inputs, m_game.inputs);
    if (Outputs)
      DriveBoard->AttachOutputs(Outputs);
  }
  if (BillBoard->IsAttached() && Outputs)
    BillBoard->AttachOutputs(Outputs);

  NetBoard->GetGame(m_game);
  if (Result::OKAY != NetBoard->Init(netRAM, netBuffer))
  {
    return Result::FAIL;
  }

  m_runNetBoard = m_game.stepping != Game::Stepping::MODEL3_1_0 && NetBoard->IsAttached();

  return Result::OKAY;
}

CSoundBoard *CModel3::GetSoundBoard(void)
{
  return &SoundBoard;
}

CDriveBoard *CModel3::GetDriveBoard(void)
{
  return DriveBoard;
}

CBillBoard *CModel3::GetBillBoard(void)
{
  return BillBoard;
}

INetBoard *CModel3::GetNetBoard(void)
{
  return NetBoard;
}

CModel3::CModel3(Util::Config::Node &config, CInputs *inputs, COutputs *outputs, std::shared_ptr<CNetServer> server)
  : m_config(config),
    m_multiThreaded(config["MultiThreaded"].ValueAs<bool>()),
    m_gpuMultiThreaded(config["GPUMultiThreaded"].ValueAs<bool>()),
    Inputs(inputs),
    Outputs(outputs),
    sndBrdWakeNotify(false),
    TileGen(config),
    GPU(config),
    SoundBoard(config, REFRESH_RATE_HZ),
    m_jtag(GPU),
    m_superAA(nullptr),
    m_server(std::move(server))
{
  // Initialize pointers so dtor can know whether to free them
  memoryPool = NULL;

  // Various uninitialized pointers
  ram = NULL;
  crom = NULL;
  vrom = NULL;
  soundROM = NULL;
  sampleROM = NULL;
  dsbROM = NULL;
  mpegROM = NULL;
  cromBank = NULL;
  backupRAM = NULL;
  securityRAM = NULL;
  netRAM = NULL;
  netBuffer = NULL;

  DSB = NULL;
  DriveBoard = NULL;
  BillBoard = NULL;

  NetBoard = NULL;
  m_runNetBoard = false;

  securityPtr = 0;

  startedThreads = false;
  pauseThreads = false;
  stopThreads = false;

  ppcBrdThreadRunning = false;
  ppcBrdThreadDone = false;
  sndBrdThreadRunning = false;
  sndBrdThreadDone = false;
  drvBrdThreadRunning = false;
  drvBrdThreadDone = false;
  bilBrdThreadRunning = false;
  bilBrdThreadDone = false;
  sndBrdWakeNotify = false;

  syncSndBrdThread = false;

  m_stepping = Game::Stepping::UNKNOWN;
  inputBank = 0;
  serialFIFO1 = 0;
  serialFIFO2 = 0;
  gunReg = 0;
  adcChannel = 0;

  midiCtrlPort = 0;
  driveROM = nullptr;
  OutputRegister[0] = OutputRegister[1] = 0;
  cromBankReg = 0;
  memset(PPCFetchRegions, 0, sizeof(PPCFetchRegions));
  gpusReady = false;
  memset(&timings, 0, sizeof(FrameTimings));

  DebugLog("Built Model 3\n");
}

// Dumps a memory region to a file for debugging purposes
static void Dump(const char *name, const char *file, uint8_t *buf, size_t size, bool reverse32, bool reverse16)
{
  FILE *fp = fopen(file, "wb");
  if (NULL != fp)
  {
    if (reverse32)
      Util::FlipEndian32(buf, size);
    else if (reverse16)
      Util::FlipEndian16(buf, size);
    fwrite(buf, sizeof(UINT8), size, fp);
    fclose(fp);
    printf("Wrote %s to '%s'\n", name, file);
  }
  else
    ErrorLog("Unable to open '%s' for writing.", file);
}

CModel3::~CModel3(void)
{
  SpikeoutInputLogFlush();   // InputLog: the last < 60 frames
  // Dump memory if requested
  if (m_config["DumpMemory"].ValueAsDefault<bool>(false))
  {
    printf("[EXIT] frame=%u PC=%08X LR=%08X\n", m_testFrame, ppc_get_pc(), ppc_get_lr());
    Dump("RAM", "ram.bin", ram, 0x800000, true, false);
    extern uint32_t g_texUploadMap[64 * 64];
    if (FILE *tf = fopen("texmap.txt", "w"))
    {
      for (int j = 0; j < 64; j++)
      {
        for (int i = 0; i < 64; i++)
        {
          uint32_t n = g_texUploadMap[j * 64 + i];
          fputc(n == 0 ? '.' : n < 10 ? '0' + n : '#', tf);
        }
        fputc(10, tf);
      }
      fclose(tf);
    }
    Dump("VROM", "vrom.bin", vrom, 0x4000000, true, false);
    Dump("CROM", "crom.bin", crom, 0x800000, true, false);
    Dump("banked CROM", "banked_crom.bin", &crom[0x800000], 0x7000000, true, false);
    Dump("sound ROM", "sound_rom.bin", soundROM, 0x80000, false, true);
    Dump("sample ROM", "sample_rom.bin", sampleROM, 0x800000, false, true);
  }

  // Stop all threads
  StopThreads();

  // Free memory
  if (memoryPool != NULL)
  {
    delete [] memoryPool;
    memoryPool = NULL;
  }

  if (DSB != NULL)
  {
    delete DSB;
    DSB = NULL;
  }

  if (DriveBoard != NULL)
  {
      delete DriveBoard;
      DriveBoard = NULL;
  }

  if (BillBoard != NULL)
  {
      delete BillBoard;
      BillBoard = NULL;
  }

  if (NetBoard != NULL)
  {
      delete NetBoard;
      NetBoard = NULL;
  }

  Inputs = NULL;
  Outputs = NULL;
  ram = NULL;
  crom = NULL;
  vrom = NULL;
  soundROM = NULL;
  sampleROM = NULL;
  dsbROM = NULL;
  mpegROM = NULL;
  cromBank = NULL;
  backupRAM = NULL;
  securityRAM = NULL;
  netRAM = NULL;
  netBuffer = NULL;

  DebugLog("Destroyed Model 3\n");
}
