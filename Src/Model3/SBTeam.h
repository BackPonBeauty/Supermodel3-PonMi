#pragma once
// 12/22: who plays with whom, for the screens after joining a running game (Model3.cpp -> TileGen.cpp). sb: 1 = a
// Spikers Battle character. The others of our game by cabinet; every running game's players by cabinet (gn, gsb)
// (n others with their flags sb; join: not in the game yet, just coming)
struct SBTeamInfo { int ownSB, n; unsigned char sb[8], body[8]; bool join[8]; bool gameSelect; int ng; unsigned char gn[8], gsb[8][8], gbody[8][8]; };	// gbody: 0 Spike, 1 White, 2 Linda, 3 Tenshin, 255 unknown
extern SBTeamInfo g_sbTeam;
