#ifndef INCLUDED_ALLYLIST_H
#define INCLUDED_ALLYLIST_H

// 12/29 (owner): the list of the others at the bottom right, at half the size: one font, the names in the colour of the
// clothes (black = grey), the special stock as lightning marks in the HP bar. Model3.cpp fills this once a frame in the
// game's own order; TileGen.cpp finds the game's bars and the map's frame and leaves them out; Render2D.cpp draws them.
struct AllyEntry { int colour, sp; bool help, down; char name[12]; };
struct AllyList { bool on; int n; unsigned frame; AllyEntry e[8]; };	// on: in a game (the 3D map is halved too, New3D.cpp)
extern AllyList g_allyList;

static const float kMiniScale = 0.5f;			// of the map, its frame, its icons and the list, about the picture's bottom right corner

// 12/29 later (owner): the rest of the HUD too. The parts of layer 0 (x, y, w, h) and the point of the picture each is halved about
enum { MINI_LIST = 1, MINI_SELF = 2, MINI_TIME = 4, MINI_ENEMY = 8, MINI_KO = 16, MINI_PLAY = 32, MINI_FRAME = 64 };
struct MiniPart { int bit; float x, y, w, h, ax, ay, sh; };	// sh: the height it is stretched from (0 = h)
static const float kFrameY = 308;	// the enlarged map and its gold frame: halved about 496,308 = 38 lines higher, over the others' list
static const MiniPart kMiniPart[12] = {
	{ MINI_LIST, 416, 304, 64, 72, 496, 384 },		// the others' bars: the right column, the left one
	{ MINI_LIST, 264, 304, 64, 72, 496, 384 },
	{ MINI_FRAME, 336, 224, 160, 16, 496, kFrameY },	// the enlarged map's frame: top, left, the line inside it (the list's names stand on
	{ MINI_FRAME, 336, 240, 8, 136, 496, kFrameY },	// its lower half), right, bottom
	{ MINI_FRAME, 344, 240, 8, 136, 496, kFrameY, 64 },
	{ MINI_FRAME, 480, 240, 16, 136, 496, kFrameY },
	{ MINI_FRAME, 336, 376, 160, 8, 496, kFrameY },
	{ MINI_SELF, 0, 0, 224, 88, 0, 0 },				// our face, name, score, HP bar, special attack
	{ MINI_TIME, 224, 0, 48, 56, 248, 0 },			// (the charge meter under it is 3D: New3D.cpp)
	{ MINI_ENEMY, 272, 16, 224, 120, 496, 0 },		// the bars of those we hit, 5 rows each
	{ MINI_PLAY, 352, 8, 144, 8, 496, 0 },			// FREE PLAY / the credits
	{ MINI_KO, 0, 304, 104, 80, 0, 384 } };

#endif
