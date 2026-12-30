// 12/23 (owner: "try just one room"): the start building (stage 7, area 75) replaced by our own arena.
// Supermodel.ini ArenaTest=1 (default 0; 2 = with one invincible fry and no boss, 12/24); needs arena/arena.bin next to the exe (made by arena_work/make_arena.py: own
// geometry and own textures, nothing of the game's). In a link it must be the same on every cabinet (floor and walls
// change). The enemies, the script, the spawn points and the way out are the game's own.
//   arena.bin: 'ARN1', u32 textures, u32 size, u32 triangles, u32 walls; f32 floor y, x0 z0 x1 z1 (floor), x0 y0 z0 x1 y1 z1
//   (scenery wholly inside this box is not drawn); walls x 6 f32 (x0 z0 x1 z1 height0 height, free side = (dz, -dx));
//   triangles x 25 f32 (texture | 0x10000 two-sided, 3 x {pos, normal, uv}); textures x size x size T1RGB5;
//   then, if there, 'KAMA' (below).
#ifndef INCLUDED_ARENA_H
#define INCLUDED_ARENA_H
#include <vector>
#include "Types.h"
struct SpkArena
{
	bool ok = false;
	int texN = 0, texSize = 0;
	float floorY = 0, rect[4] = {}, cut[6] = {};
	std::vector<float> walls, tris;
	std::vector<UINT16> tex;
	bool kama = false;                  // 12/30: hell's cauldron stands in it, in a hole of the floor: 'KAMA', u32 outer walls (the others stand round it), f32 x y z
	int outer = 0;
	float kamaAt[3] = {};
};
extern SpkArena g_arena;              // Model3.cpp, filled once before the game runs
extern volatile bool g_arenaNow;      // the changed stage is in RAM: draw the arena
#endif
