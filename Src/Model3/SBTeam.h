#pragma once
// 12/22: who plays with whom, for the screens after joining a running game (Model3.cpp -> TileGen.cpp). sb: 1 = a
// Spikers Battle character. The others of our game by cabinet; every running game's players by cabinet (gn, gsb)
// (n others with their flags sb; join: not in the game yet, just coming)
// 12/29 (owner: 18 characters): the cells of the select: 0-15 = 8 x 2, 16 / 17 = a ninth column (Spike Jr., Akemi)
static const int kSel8Cells = 18, kSel8Cols = 9;
inline int Sel8Col(int c) { return c < 16 ? c % 8 : 8; }
inline int Sel8Row(int c) { return c < 16 ? c / 8 : c - 16; }
inline int Sel8At(int x, int y) { return x < 8 ? y * 8 + x : 16 + y; }
struct SBTeamInfo { int ownSB, n; unsigned char sb[8], body[8]; bool join[8]; bool gameSelect; int ng; unsigned char gn[8], gsb[8][8], gbody[8][8]; };	// gbody: 0 Spike, 1 White, 2 Linda, 3 Tenshin, 255 unknown
extern SBTeamInfo g_sbTeam;
