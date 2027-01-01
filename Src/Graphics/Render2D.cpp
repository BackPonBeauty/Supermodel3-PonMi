/**
 ** Supermodel
 ** A Sega Model 3 Arcade Emulator.
 ** Copyright 2011-2012 Bart Trzynadlowski, Nik Henson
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
  * Render2D.cpp
  *
  * Implementation of the CRender2D class: OpenGL tile generator graphics.
  *
  * To-Do List
  * ----------
  * - Is there a universal solution to the 'ROLLING START' scrolling bug (Scud
  *   Race) and the scrolling text during Magical Truck Adventure's attract
  *   mode? To fix Scud Race, either the stencil mask or the h-scroll value must
  *   be shifted by 16 pixels. Magical Truck Adventure is similar but opposite.
  *   Perhaps this is a function of timing registers accessed via JTAG?
  * - Is there a better way to handle the overscan regions in wide screen mode?
  *   Is clearing two thin viewports better than one big clear?
  * - Are v-scroll values 9 or 10 bits? (Does it matter?) Lost World seems to
  *   have some scrolling issues.
  * - A proper shut-down function is needed! OpenGL might not be available when
  *   the destructor for this class is called.
  *
  * Tile Generator Hardware Overview
  * --------------------------------
  *
  * Model 3's medium resolution tile generator hardware appears to be derived
  * from the Model 2 and System 24 chipset, but is much simpler. It consists of
  * four 64x64 tile layers, comprised of 8x8 pixel tiles, with configurable
  * priorities. There may be additional features but so far, no known Model 3
  * games use them.
  *
  * VRAM is comprised of 1 MB for tile data and an additional 128 KB for the
  * palette (each color occupies 32 bits). The four tilemap layers are referred
  * to as: A (0), A' (1), B (2), and B' (3). Palette RAM may be located on a
  * separate RAM IC.
  *
  * Registers
  * ---------

	 0xF1180020:         -------- -------- -------- -------- ?
						 -------- -------- x------- -------- Layer 3 bitdepth (0 = 8-bit, 1 = 4-bit)
						 -------- -------- -x------ -------- Layer 2 bitdepth (0 = 8-bit, 1 = 4-bit)
						 -------- -------- --x----- -------- Layer 1 bitdepth (0 = 8-bit, 1 = 4-bit)
						 -------- -------- ---x---- -------- Layer 0 bitdepth (0 = 8-bit, 1 = 4-bit)
						 -------- -------- ----x--- -------- Layer 3 priority (0 = below 3D, 1 = above 3D)
						 -------- -------- -----x-- -------- Layer 2 priority (0 = below 3D, 1 = above 3D)
						 -------- -------- ------x- -------- Layer 1 priority (0 = below 3D, 1 = above 3D)
						 -------- -------- -------x -------- Layer 0 priority (0 = below 3D, 1 = above 3D)

	 0xF1180040:                                             Layer 0 & 1 modulation
						 -------- xxxxxxxx -------- -------- Red component
						 -------- -------- xxxxxxxx -------- Green component
						 -------- -------- -------- xxxxxxxx Blue component

	 0xF1180044:                                             Layer 2 & 3 modulation
						 -------- xxxxxxxx -------- -------- Red component
						 -------- -------- xxxxxxxx -------- Green component
						 -------- -------- -------- xxxxxxxx Blue component

	 0xF1180060:         x------- -------- -------- -------- Layer 0 enable
						 -------x xxxxxxxx -------- -------- Layer 0 Y scroll position
						 -------- -------- x------- -------- Layer 0 X line scroll enable
						 -------- -------- -------x xxxxxxxx Layer 0 X scroll position

	 0xF1180064:         x------- -------- -------- -------- Layer 1 enable
						 -------x xxxxxxxx -------- -------- Layer 1 Y scroll position
						 -------- -------- x------- -------- Layer 1 X line scroll enable
						 -------- -------- -------x xxxxxxxx Layer 1 X scroll position

	 0xF1180068:         x------- -------- -------- -------- Layer 2 enable
						 -------x xxxxxxxx -------- -------- Layer 2 Y scroll position
						 -------- -------- x------- -------- Layer 2 X line scroll enable
						 -------- -------- -------x xxxxxxxx Layer 2 X scroll position

	 0xF118006C:         x------- -------- -------- -------- Layer 3 enable
						 -------x xxxxxxxx -------- -------- Layer 3 Y scroll position
						 -------- -------- x------- -------- Layer 3 X line scroll enable
						 -------- -------- -------x xxxxxxxx Layer 3 X scroll position

  *
  * VRAM Memory Map
  * ---------------
  *
  * The lower 1 MB of VRAM is used for storing tiles, per-line horizontal scroll
  * values, and the stencil mask, which determines which of each pair of layers
  * is displayed on a given line and column.
  *
  *    00000-F5FFF   Tile pattern data
  *    F6000-F63FF   Layer A horizontal scroll table (512 lines)
  *    F6400-F67FF   Layer A' horizontal scroll table
  *    F6800-F6BFF   Layer B horizontal scroll table
  *    F6C00-F6FFF   Layer B' horizontal scroll table
  *    F7000-F77FF   Mask table (assuming 4 bytes per line, 512 lines)
  *    F7800-F7FFF   ?
  *    F8000-F9FFF   Layer A name table
  *    FA000-FBFFF   Layer A' name table
  *    FC000-FDFFF   Layer B name table
  *    FE000-FFFFF   Layer B' name table
  *
  * Tiles may actually address the entire 1 MB space, although in practice,
  * that would conflict with the other fixed memory regions.
  *
  * Palette
  * -------
  *
  * The palette stores 32768 colors. Each entry is a little endian 32-bit word.
  * The upper 16 bits are unused and the lower 16 bits contain the color:
  *
  *    15                 0
  *     tbbb bbgg gggr rrrr
  *
  * The 't' bit is for transparency. When set, pixels of that color are
  * transparent, unless they are the bottom-most layer.
  *
  * Tile Name Table and Pattern Layout
  * ----------------------------------
  *
  * The name table is a 64x64 array of 16-bit words serving as indices for tile
  * pattern data and the palette. The first 64 words correspond to the first
  * row of tiles, the next 64 to the second row, etc. Although 64x64 entries
  * describes a 512x512 pixel screen, only the upper-left 62x48 tiles are
  * visible when the vertical and horizontal scroll values are 0. Scrolling
  * moves the 496x384 pixel 'window' around, with individual wrapping of the
  * two axes.
  *
  * The data is actually arranged in 32-bit chunks in little endian format, so
  * that tiles 0, 1, 2, and 3 will be stored as 1, 0, 3, 2. Fetching two name
  * table entries as a single 32-bit word places the left tile in the high 16
  * bits and the right tile in the low 16 bits.
  *
  * The format of a name table entry in 4-bit color mode is:
  *
  *    15                 0
  *     jkpp pppp pppp iiii
  *
  * The pattern index is '0ppp pppp pppi iiij'. Multiplying by 32 yields the
  * offset in VRAM at which the tile pattern data is stored. Note that the MSB
  * of the name table entry becomes the LSB of the pattern index. This allows
  * for 32768 4-bit tile patterns, each occupying 32 bytes, which means the
  * whole 1 MB VRAM space can be addressed.
  *
  * The 4-bit pattern data is stored as 8 32-bit words. Each word stores a row
  * of 8 pixels:
  *
  *    31                                     0
  *     aaaa bbbb cccc dddd eeee ffff gggg hhhh
  *
  * 'a' is the left-most pixel data. These 4-bit values are combined with bits
  * from the name table to form a palette index, which determines the final
  * color. For example, for pixel 'a', the 15-bit color index is:
  *
  *      14                0
  *     kpp pppp pppp aaaa
  *
  * Note that index bits are re-used to form the palette index, meaning that
  * the pattern address partly determines the color.
  *
  * In 8-bit color mode, the name table entry looks like:
  *
  *    15                 0
  *     ?ppp pppp iiii iiii
  *
  * The low 15 'p' and 'i' bits together form the pattern index, which must be
  * multiplied by 64 to get the offset. The pattern data now consists of 16 32-
  * bit words, each containing four 8-bit pixels:
  *
  *    31                                     0
  *     aaaa aaaa bbbb bbbb cccc cccc dddd dddd
  *
  * 'a' is the left-most pixel. Each line is therefore comprised of two 32-bit
  * words. The palette index for pixel 'a' is now formed from:
  *
  *    14                0
  *     ppp pppp aaaa aaaa
  *
  * Stencil Mask
  * ------------
  *
  * For any pixel position, there are in fact only two visible layers, despite
  * there being four defined layers. The layers are grouped in pairs: A (the
  * 'primary' layer) and A' (the 'alternate') form one pair, and B and B' form
  * the other. Only one of the primary or alternate layers from each group may
  * be visible at a given position. The 'stencil mask' controls this.
  *
  * The mask table is a bit field organized into 512 (or 384?) lines with each
  * bit controlling four columns (32 pixels). The mask does not appear to be
  * affected by scrolling -- that is, it does not scroll with the underlying
  * tiles, which do so independently. The mask remains fixed.
  *
  * Each mask entry is a little endian 32-bit word. The high 16 bits control
  * A/A' and the low 16 bits control B/B'. Each word controls an entire line
  * (32 pixels per bit, 512 pixels per 16-bit line mask, where the first 16
  * pixels are allocated to the overscan region.) If a bit is set to 1, the
  * pixel from the primary layer is used, otherwise the alternate layer is
  * used when the mask is 0. It is important to remember that the layers may
  * have been scrolled independently. The mask operates on the final resultant
  * two pixels that are determined for each location.
  *
  * Example of a line mask:
  *
  *    31                  15                 0
  *     0111 0000 0000 1111 0000 0000 1111 1111
  *
  * These settings would display layer A' for the first 32 pixels of the line,
  * followed by layer A for the next 96 pixels, A' for the subsequent 256
  * pixels, and A for the final 128 pixels. The first 256 pixels of the line
  * would display layer B' and the second 256 pixels would be from layer B.
  *
  * The stencil mask does not affect layer priorities, which are managed
  * separately regardless of mask settings.
  *
  * Scrolling
  * ---------
  *
  * Each of the four layers can be scrolled independently. Vertical scroll
  * values are stored in the appropriate scroll register and horizontal scroll
  * values can be sourced either from the register (in which case the entire
  * layer will be scrolled uniformly) or from a table in VRAM (which contains
  * independent values for each line).
  *
  * The scroll registers are laid out as:
  *
  *    31                                     0
  *     e??? ???y yyyy yyyy h??? ??xx xxxx xxxx
  *
  * The 'e' bit enables the layer when set. The 'y' bits comprise a vertical
  * scroll value in pixels. The 'x' bits form a horizontal scroll value. If 'h'
  * is set, then the VRAM table (line-by-line scrolling) is used, otherwise the
  * 'x' values are applied to every line. It is also possible that the scroll
  * values use more or less bits, but probably no more than 1.
  *
  * Each line must be wrapped back to the beginning of the same line. Likewise,
  * vertical scrolling wraps around back to the top of the tilemap.
  *
  * The horizontal scroll table is a series of 16-bit little endian words, one
  * for each line beginning at 0. It appears all the values can be used for
  * scrolling (no control bits have been observed). The number of bits actually
  * used by the hardware is irrelevant -- wrapping has the effect of making
  * higher order bits unimportant.
  *
  * Layer Priorities
  * ----------------
  *
  * The layer control register (0x20) contains 4 bits that appear to control
  * layer priorities. It is assumed that the 3D graphics, output by the Real3D
  * pixel processors independently of the tile generator, constitute their own
  * 'layer' and that the 2D tilemaps appear in front or behind. There may be a
  * specific function for each priority bit or the field may be interpreted as a
  * single 4-bit value denoting preset layer orders.
  *
  * Color Offsets
  * -------------
  *
  * Color offsets can be applied to the final RGB color value of every pixel.
  * This is used for effects such as fading to a certain color, lightning (Lost
  * World), etc. The current best guess is that the two registers control each
  * pair (A/A' and B/B') of layers. The format appears to be:
  *
  *    31                                     0
  *     ???? ???? rrrr rrrr gggg gggg bbbb bbbb
  *
  * Where 'r', 'g', and 'b' appear to be signed 8-bit color offsets. Because
  * they exceed the color resolution of the palette, they must be scaled
  * appropriately.
  *
  * Color offset registers are handled in TileGen.cpp. Two palettes are computed
  * -- one for A/A' and another for B/B'. These are passed to the renderer.
  */

#include "DevEnv.h"
#include "Model3/SBPack.h"
#include "Model3/SBTeam.h"
#include "Render2D.h"
#include "Model3/SBLetters.h"
#include "AllyList.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "Pkgs/imgui/imstb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#include <algorithm>

#include "Supermodel.h"
#include "Shader.h"
#include "Shaders2D.h" // fragment and vertex shaders
#include "Stream/Satellite.h"   // 11/20 SatHud (satellite overlay)
#include "stb_image.h"          // 12/01 stage sky pictures (implementation in SuperAA.cpp)
#include "EmbeddedPictures.h"   // 12/01 (owner): the pictures built into the exe
#include <cmath>

/******************************************************************************
 Frame Display Functions
******************************************************************************/

// Set up viewport and OpenGL state for 2D rendering (sets up blending function but disables blending)
void CRender2D::Setup2D(bool isBottom)
{
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);  // alpha of 1.0 is opaque, 0 is transparent

	// Disable Z-buffering
	glDisable(GL_DEPTH_TEST);

	// Clear everything if requested or just overscan areas for wide screen mode
	if (isBottom)
	{
		if (m_aaTarget) {
			glBindFramebuffer(GL_FRAMEBUFFER, m_aaTarget);	// set target if needed
		}

		glClearColor(0.0, 0.0, 0.0, 0.0);
		glViewport	(0, 0, m_totalXPixels, m_totalYPixels);
		glDisable	(GL_SCISSOR_TEST);							// scissor is enabled to fix the 2d/3d miss match problem
		glClear		(GL_COLOR_BUFFER_BIT);						// we want to clear outside the scissored areas so must disable it
		glEnable	(GL_SCISSOR_TEST);

		if (m_aaTarget) {
			glBindFramebuffer(GL_FRAMEBUFFER, 0);			// restore target if needed
		}
	}

	// Set up the viewport and orthogonal projection
	bool stretchBottom = m_config["WideBackground"].ValueAs<bool>() && isBottom;
	if (!stretchBottom)
	{
		glViewport(m_xOffset - m_correction, m_yOffset + m_correction, m_xPixels, m_yPixels); //Preserve aspect ratio of tile layer by constraining and centering viewport
	}
}

void CRender2D::DrawSurface(GLuint textureID)
{
	if (m_aaTarget) {
		glBindFramebuffer(GL_FRAMEBUFFER, m_aaTarget);	// set target if needed
	}

	m_drawShader.EnableShader();

	glEnable			(GL_BLEND);
	glBindVertexArray	(m_vao);
	glActiveTexture		(GL_TEXTURE0); // texture unit 0
	glBindTexture		(GL_TEXTURE_2D, textureID);
	glDrawArrays		(GL_TRIANGLE_STRIP, 0, 4);
	glBindVertexArray	(0);
	glDisable			(GL_BLEND);

	m_drawShader.DisableShader();

	if (m_aaTarget) {
		glBindFramebuffer(GL_FRAMEBUFFER, 0);			// restore target if needed
	}
}

void CRender2D::BeginFrame(void)
{
}

void CRender2D::PreRenderFrame(void)
{
	glPixelStorei(GL_UNPACK_ROW_LENGTH, 512);	// skip the non viewable data

	for (int i = 0; i < 2; i++) {
		if (!m_drawBuffers[i]) continue;		// we don't have a draw buffer yet
		glBindTexture(GL_TEXTURE_2D, m_textureIDs[i]);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 496, 384, GL_RGBA, GL_UNSIGNED_BYTE, m_drawBuffers[i]->data);
	}

	glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
}

// 12/01 (owner): the title pictures, with the game's colour offset of layers 2 / 3 added (its fades: white from red, to black).
static const char s_titleFragmentShader[] = R"glsl(
	#version 410 core
	uniform sampler2D tex1;
	uniform float u0;
	uniform float span;
	uniform float dv;
	uniform float vs;
	uniform vec3 off;   // the layer pair's colour offset (register 0x44), as the game fades the screen with it
	in vec2 fsTexCoord;
	out vec4 fragColor;
	void main()
	{
		vec4 c = texture(tex1, vec2(u0 + fsTexCoord.x * span, (1.0 - fsTexCoord.y) * vs - dv));
		fragColor = vec4(clamp(c.rgb + off, 0.0, 1.0), 1.0);
	}
	)glsl";

// 12/01 (owner): over CharSel.png, the game's own character select texts (the same bottom layers, at the game's 4:3
// place): SELECT A FIGHTER in the top band (rows 0-54) and the moving SELECT BY LEVER & PRESS ANY BUTTON in the bottom
// band (rows 350-383) without their black, TIME and the character's name on the right (x 270-495, rows 66-333) without
// the white; the selected face's square whole (the one in colour). Everything else is the picture.
static const char s_charSelTextShader[] = R"glsl(
	#version 410 core
	uniform sampler2D tex1;
	uniform int sb;
	in vec2 fsTexCoord;
	out vec4 fragColor;
	void main()
	{
		vec4 c = texture(tex1, fsTexCoord);
		float x = fsTexCoord.x * 496.0, y = fsTexCoord.y * 384.0;
		bool band = y < 55.0 || y >= 350.0;
		bool right = x >= 270.0 && y >= 66.0 && y < 334.0;
		// the faces: 2 x 2 squares (x 24-143 / 144-263, rows 63-198 / 199-335). The selected one is in colour in the game: a
		// square with coloured points (8 x 8 samples) is drawn whole from the game.
		if (sb != 0 && x >= 21.0 && x < 268.0 && y >= 62.0 && y < 339.0) { fragColor = vec4(c.rgb, 1.0); return; }   // 12/21: the Spikers Battle four - all from the layer (and the picture's edges)
		if (x >= 24.0 && x < 264.0 && y >= 63.0 && y < 336.0)
		{
			float x0 = x < 144.0 ? 24.0 : 144.0, y0 = y < 199.0 ? 63.0 : 199.0;
			float w = 120.0, h = y < 199.0 ? 136.0 : 137.0;
			int n = 0;
			for (int j = 0; j < 8; j++)
				for (int i = 0; i < 8; i++)
				{
					vec3 s = texture(tex1, vec2((x0 + (float(i) + 0.5) * w / 8.0) / 496.0, (y0 + (float(j) + 0.5) * h / 8.0) / 384.0)).rgb;
					if (max(s.r, max(s.g, s.b)) - min(s.r, min(s.g, s.b)) > 0.08) n++;
				}
			if (n >= 3)
			{
				fragColor = vec4(c.rgb, 1.0);
				return;
			}
			discard;
		}
		if (c.a < 0.5 || (!band && !right))
			discard;
		if (band && max(c.r, max(c.g, c.b)) < 0.04)
			discard;
		if (right && !band && min(c.r, min(c.g, c.b)) > 0.94)
			discard;
		fragColor = vec4(c.rgb, 1.0);
	}
	)glsl";

// 12/01 (owner): the gate before a game (title_gate.png, the screen's size). The game shows it on layer 0: red plates over
// rows 0-87 and 296-383 and the yellow SPIKEOUT FINAL EDITION between them; then the yellow goes and the plates slide out
// (it rewrites the tiles). top / bottom = where the game's plates end now (game lines): the picture's plates are moved to
// there, the middle is the picture's yellow while the game shows yellow (full), else nothing (the 3D shows).
static const char s_gateFragmentShader[] = R"glsl(
	#version 410 core
	uniform sampler2D tex1;
	uniform float u0;
	uniform float span;
	uniform float visH;
	uniform float topE;
	uniform float botE;
	uniform int full;
	uniform vec3 off;
	in vec2 fsTexCoord;
	out vec4 fragColor;
	void main()
	{
		float y = fsTexCoord.y * visH - (visH - 384.0) * 0.5;   // game line (0 = top)
		float py = y;
		if (full == 0)
		{
			if (y < topE) py = y + 88.0 - topE;
			else if (y >= botE) py = y + 296.0 - botE;
			else discard;
		}
		if (py < 0.0 || py >= 384.0)
			discard;
		vec4 c = texture(tex1, vec2(u0 + fsTexCoord.x * span, 1.0 - py / 384.0));
		fragColor = vec4(clamp(c.rgb + off, 0.0, 1.0), 1.0);
	}
	)glsl";

// 12/03 (owner): WideBackground stretches the 4:3 background to the window, so it scrolled faster than the 3D (1.377 times at
// 16:9). The layer is moved back by the part that is too much: a turn then moves it 2D width / window width (72.6% at 16:9,
// 100% in a 4:3 window) = with the 3D. The sky is a loop of 496 pixels, so it wraps.
// 12/03 (owner: no lag behind the camera): the game draws the sky with the previous frame's camera; the turn since then (lagLoops,
// lagLines) is added here, so that it is drawn with the same camera as the 3D.
static const char s_scrollFragmentShader[] = R"glsl(
	#version 410 core
	uniform sampler2D tex1;
	uniform float ua;
	uniform float va;
	in vec2 fsTexCoord;
	out vec4 fragColor;
	void main()
	{
		fragColor = texture(tex1, vec2(fract(ua + fsTexCoord.x), clamp(fsTexCoord.y + va, 0.0, 1.0)));
	}
	)glsl";

void CRender2D::RenderFrameBottom(void)
{
	Setup2D(true);
	if (m_sel8.on && DrawSel8())   // 12/22 (owner): Spikers Battle's select, all 8
		return;
	if (m_charSelOn && DrawTitle(2))   // 12/01 (owner): the character select screen = Config\CharSel.png (all of it, owner)
	{
		DrawCharSelText();   // 12/01 (owner): with the game's texts on it
		return;
	}
	if (m_skyScrollOn)
	{
		if (!m_scrollTried)
		{
			m_scrollTried = true;
			m_scrollOk = m_scrollShader.LoadShaders(s_vertexShader, s_scrollFragmentShader);
			if (m_scrollOk)
			{
				m_scrollShader.GetUniformLocationMap("tex1");
				m_scrollShader.GetUniformLocationMap("ua");
				m_scrollShader.GetUniformLocationMap("va");
			}
		}
		if (m_scrollOk)
		{
			if (m_aaTarget)
				glBindFramebuffer(GL_FRAMEBUFFER, m_aaTarget);
			m_scrollShader.EnableShader();
			glUniform1i(m_scrollShader.uniformLocMap["tex1"], 0);
			const bool wide = m_totalXPixels > m_xPixels && m_config["WideBackground"].ValueAs<bool>();
			const float r = wide ? (float)m_xPixels / (float)m_totalXPixels : 1.0f;             // how fast it has to move in the layer
			const float u = m_skyScrollU * (1.0f - r) - m_skyLagU * r;
			glUniform1f(m_scrollShader.uniformLocMap["ua"], u - std::floor(u));
			glUniform1f(m_scrollShader.uniformLocMap["va"], -m_skyLagV / 384.0f);               // + lines = the picture lower
			glEnable(GL_BLEND);
			glBindVertexArray(m_vao);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, m_textureIDs[0]);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
			glBindVertexArray(0);
			glDisable(GL_BLEND);
			m_scrollShader.DisableShader();
			if (m_aaTarget)
				glBindFramebuffer(GL_FRAMEBUFFER, 0);
			return;
		}
	}
	DrawSurface(m_textureIDs[0]);
}

// 12/01 (owner): Config\title_white.png (or ../Config, .., here) for the TEAM SPIKEOUT PRESENTS screen. The picture is at
// the game's size: its height = the 512 rows of the 2D layer (384 on screen), its middle = the middle of the screen.
bool CRender2D::TitleAvailable(int idx)
{
	if (idx < 0 || idx > 3)
		return false;
	if (!m_titleTried[idx])
	{
		m_titleTried[idx] = true;
		static const char *kName[4] = { "title_white.png", "title_yellow.png", "CharSel.png", "ai_gate.png" };
		const std::string nm = kName[idx];
		const std::string kPaths[] = { "Config/" + nm, "../Config/" + nm, "../" + nm, nm, "the built-in " + nm };
		stbi_set_flip_vertically_on_load(true);   // (as SuperAA has it) - the picture's last row is v = 0
		for (const std::string &path : kPaths)
		{
			int w = 0, h = 0, n = 0;
			unsigned char *px = nullptr;
			if (path.compare(0, 13, "the built-in ") != 0)
				px = stbi_load(path.c_str(), &w, &h, &n, 4);
			else   // 12/01 (owner): the built-in picture (no file)
			{
				const unsigned char *emb = nullptr; int len = 0;
				if (idx == 0) { emb = kPicTitleWhite; len = sizeof(kPicTitleWhite); }
				else if (idx == 1) { emb = kPicTitleYellow; len = sizeof(kPicTitleYellow); }
				else if (idx == 2) { emb = kPicCharSel; len = sizeof(kPicCharSel); }
				if (emb)
					px = stbi_load_from_memory(emb, len, &w, &h, &n, 4);
			}
			if (!px)
				continue;
			glGenTextures(1, &m_titleTex[idx]);
			glBindTexture(GL_TEXTURE_2D, m_titleTex[idx]);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
			glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
			glBindTexture(GL_TEXTURE_2D, 0);
			stbi_image_free(px);
			m_titleW[idx] = w; m_titleH[idx] = h;
			InfoLog("Title: %s loaded (%dx%d).", path.c_str(), w, h);
			break;
		}
		if (!m_titleTex[idx])
			InfoLog("Title: no %s (Config, ../Config, .. or here) - the game's own screen.", nm.c_str());
		if (m_titleTex[idx] && !m_titleShaderOk)
		{
			m_titleShaderOk = true;
			m_titleShader.LoadShaders(s_vertexShader, s_titleFragmentShader);
			for (const char *u : { "tex1", "u0", "span", "dv", "vs", "off" })
				m_titleShader.GetUniformLocationMap(u);
		}
	}
	return m_titleTex[idx] != 0;
}

// 12/01 (owner): picture 0 / 1 (titles) are at the 2D layer's size (height = its 512 rows, the top 384 on screen); picture 2
// (CharSel.png) is the screen (height = the 384 lines on screen). Both centred across.
bool CRender2D::DrawTitle(int idx)
{
	if (idx < 0 || idx > 2 || !m_titleTex[idx] || !m_xPixels || !m_yPixels)
		return false;
	unsigned vx = 0, vy = 0, vw = m_totalXPixels, vh = m_totalYPixels;
	if (!m_config["WideScreen"].ValueAsDefault<bool>(false))
	{
		vx = m_xOffset; vy = m_yOffset; vw = m_xPixels; vh = m_yPixels;
	}
	if (!vw || !vh)
		return false;
	const float rows = idx == 2 ? 384.0f : 512.0f;                   // game lines the picture's height stands for
	const float scale = rows / (float)m_titleH[idx];                     // game pixels per picture pixel
	const float imgW = (float)m_titleW[idx] * scale;                        // its width in game pixels
	const float visW = (float)vw * 496.0f / (float)m_xPixels;          // game pixels across the view
	const float visH = (float)vh * 384.0f / (float)m_yPixels;          // game lines down the view
	if (m_aaTarget)
		glBindFramebuffer(GL_FRAMEBUFFER, m_aaTarget);
	glViewport(vx, vy, vw, vh);
	m_titleShader.EnableShader();
	glUniform1i(m_titleShader.uniformLocMap["tex1"], 0);
	glUniform1f(m_titleShader.uniformLocMap["u0"], (imgW - visW) * 0.5f / imgW);
	glUniform1f(m_titleShader.uniformLocMap["span"], visW / imgW);
	glUniform1f(m_titleShader.uniformLocMap["vs"], visH / rows);
	glUniform1f(m_titleShader.uniformLocMap["dv"], (visH - 384.0f) * 0.5f / rows - (rows - 384.0f) / rows);   // rows 0-383 of the picture (v counts from its last row)
	glUniform3f(m_titleShader.uniformLocMap["off"], m_titleOff[0], m_titleOff[1], m_titleOff[2]);
	glDisable(GL_BLEND);
	glBindVertexArray(m_vao);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, m_titleTex[idx]);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	glBindVertexArray(0);
	m_titleShader.DisableShader();
	if (m_aaTarget)
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
	return true;
}

// 12/22 (owner: a character select like Spikers Battle's, all 8 characters at once). The places are those of its 640 x 480 screen, the
// pictures its own (sel8.bin, twice as large): white, the names drifting behind in grey, the title, 2 x 4 faces (dim, the chosen one bright in
// the red frame), TIME and the seconds, the name below the figure - which is the game's own 3D, drawn after this.
bool CRender2D::Sel8Available(void)
{
	if (m_sel8State == 0)
	{
		m_sel8State = -1;
		if (Pak::Stream *f = SBFile("partover/sel8.bin"))
		{
			char id[4]; unsigned h[3];
			if (fread(id, 1, 4, f) == 4 && !memcmp(id, "SEL8", 4) && fread(h, 4, 3, f) == 3 && (h[2] == 47 || h[2] == 51) && h[0] <= 4096 && h[1] <= 4096)
			{
				m_sel8W = (int)h[0]; m_sel8H = (int)h[1]; m_sel8Rect.resize(h[2] * 4); m_sel8Px.resize((size_t)h[0] * h[1] * 4);
				if (fread(m_sel8Rect.data(), 4, m_sel8Rect.size(), f) == m_sel8Rect.size() && fread(m_sel8Px.data(), 1, m_sel8Px.size(), f) == m_sel8Px.size()) m_sel8State = 1;
				if (m_sel8State > 0 && h[2] == 47)	// 12/29: Junior and Akemi: Spike's and Hikaru's faces (0, 2) and names of our own
				{
					m_sel8Rect.resize(51 * 4);
					for (int k = 0; k < 4; k++) { m_sel8Rect[47 * 4 + k] = m_sel8Rect[0 * 4 + k]; m_sel8Rect[48 * 4 + k] = m_sel8Rect[2 * 4 + k]; }
					const int ox = 9, letter = 36, rowH = 54;
					m_sel8Px.resize((size_t) m_sel8W * (m_sel8H + 2 * rowH) * 4, 0);
					for (int n = 0; n < 2; n++)
					{
						const char *text = n ? "AKEMI" : "JUNIOR"; const int w = (int) (letter * 0.88f * strlen(text)) + 2 * ox;
						const unsigned q[4] = { 0, (unsigned) (m_sel8H + n * rowH), (unsigned) std::min(w, m_sel8W), 52 };
						for (int k = 0; k < 4; k++) m_sel8Rect[(49 + n) * 4 + k] = q[k];
						for (unsigned y = 0; y < q[3]; y++) for (unsigned x = 0; x < q[2]; x++)
						{
							const float d = SBChars::LetterDistance(text, (x + 0.5f - ox) / letter, (y + 0.5f - 8) / letter) * letter;
							unsigned char *px = &m_sel8Px[((size_t) (q[1] + y) * m_sel8W + x) * 4];
							px[0] = px[1] = px[2] = 255; px[3] = (unsigned char) (std::clamp(4.7f - d, 0.0f, 1.0f) * 255);
						}
					}
					m_sel8H += 2 * rowH;
				}
				if (m_sel8State > 0)	// 12/31 (owner: the names drifting behind all PONMI): sprite 51
				{
					const int ox = 9, letter = 36, rowH = 54; const char *text = "PONMI";
					const unsigned q[4] = { 0, (unsigned) m_sel8H, (unsigned) std::min((int) (letter * 0.88f * strlen(text)) + 2 * ox, m_sel8W), 52 };
					m_sel8Rect.insert(m_sel8Rect.end(), q, q + 4);
					m_sel8Px.resize((size_t) m_sel8W * (m_sel8H + rowH) * 4, 0);
					for (unsigned y = 0; y < q[3]; y++) for (unsigned x = 0; x < q[2]; x++)
					{
						const float d = SBChars::LetterDistance(text, (x + 0.5f - ox) / letter, (y + 0.5f - 8) / letter) * letter;
						unsigned char *px = &m_sel8Px[((size_t) (q[1] + y) * m_sel8W + x) * 4];
						px[0] = px[1] = px[2] = 255; px[3] = (unsigned char) (std::clamp(4.7f - d, 0.0f, 1.0f) * 255);
					}
					m_sel8H += rowH;
				}
			}
			fclose(f);
		}
	}
	return m_sel8State > 0;
}

bool CRender2D::AiFacesAvailable(void)
{
	if (m_aiState == 0)
	{
		m_aiState = -1;
		for (const char *path : { "Config/ai_faces.png", "../Config/ai_faces.png" })
		{
			int w = 0, h = 0, n = 0;
			stbi_set_flip_vertically_on_load(false);
			unsigned char *px = stbi_load(path, &w, &h, &n, 4);
			stbi_set_flip_vertically_on_load(true);   // (as the other pictures have it)
			if (!px) continue;
			if ((w == 1600 || w == 1800) && h == 1112)	// 12/29: a ninth column (Junior, Akemi) if the picture has it
			{
				m_aiCols = w / 200;
				glGenTextures(1, &m_aiTex); glBindTexture(GL_TEXTURE_2D, m_aiTex);
				glPixelStorei(GL_UNPACK_ROW_LENGTH, 0); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
				glBindTexture(GL_TEXTURE_2D, 0);
				m_aiState = 1;
			}
			InfoLog("AI faces: %s %s (%dx%d).", path, m_aiState > 0 ? "loaded" : "has another size than 1600x1112", w, h);
			stbi_image_free(px);
			if (m_aiState > 0) break;
		}
	}
	return m_aiState > 0;
}

bool CRender2D::AiTeamAvailable(void)
{
	if (m_aiTeamState == 0)
	{
		m_aiTeamState = -1;
		for (const char *path : { "Config/ai_team.png", "../Config/ai_team.png" })
		{
			int w = 0, h = 0, n = 0;
			stbi_set_flip_vertically_on_load(false);
			unsigned char *px = stbi_load(path, &w, &h, &n, 4);
			stbi_set_flip_vertically_on_load(true);   // (as the other pictures have it)
			if (!px) continue;
			if ((w == 3328 || w == 3744) && h == 3360)
			{
				m_aiTeamCols = w / 416;
				glGenTextures(1, &m_aiTeamTex); glBindTexture(GL_TEXTURE_2D, m_aiTeamTex);
				glPixelStorei(GL_UNPACK_ROW_LENGTH, 0); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
				glBindTexture(GL_TEXTURE_2D, 0);
				m_aiTeamState = 1;
			}
			InfoLog("AI team: %s %s (%dx%d).", path, m_aiTeamState > 0 ? "loaded" : "has another size than 3328x3360", w, h);
			stbi_image_free(px);
			if (m_aiTeamState > 0) break;
		}
	}
	return m_aiTeamState > 0;
}

// THE NEW TEAM's pictures. wide: the game's screen is stretched over the window; the people in the pictures are not
void CRender2D::DrawAiTeam(bool wide)
{
	if (!m_aiTeamN || !m_aiTeamShown || !m_xPixels || !m_yPixels || !m_totalYPixels || !AiTeamAvailable() || !Sel8Program()) return;
	const float f = wide ? std::max(1.0f, ((float)m_totalXPixels / m_totalYPixels) / ((float)m_xPixels / m_yPixels)) : 1.0f;
	if (m_aaTarget) glBindFramebuffer(GL_FRAMEBUFFER, m_aaTarget);
	glUseProgram(m_sel8Prog);
	glUniform1i(m_sel8U[4], 0);
	glBindVertexArray(m_vao);
	glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, m_aiTeamTex);
	glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE);
	glUniform4f(m_sel8U[2], 1, 1, 1, 1);
	glUniform4f(m_sel8U[3], m_aiTeamOff[0], m_aiTeamOff[1], m_aiTeamOff[2], 1.0f);
	auto quad = [&](float x, float y, float w, float h, float sx, float sy, float sw, float sh)
	{
		glUniform4f(m_sel8U[0], x / 248.0f - 1.0f, 1.0f - y / 192.0f, (x + w) / 248.0f - 1.0f, 1.0f - (y + h) / 192.0f);
		glUniform4f(m_sel8U[1], (sx + 0.5f) / (m_aiTeamCols * 416.0f), (sy + 0.5f) / 3360.0f, (sx + sw - 0.5f) / (m_aiTeamCols * 416.0f), (sy + sh - 0.5f) / 3360.0f);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	};
	for (int i = 0; i < m_aiTeamN; i++)
	{
		const AiPic &p = m_aiPic[i]; const float cx = Sel8Col(p.cell) * 416.0f, cy = (float) Sel8Row(p.cell);
		if (p.cell < 0) { quad(p.x, p.y, p.w, p.h, 416, 2592, 164, 768); continue; }	// the "&" on its white
		if (p.body)
		{
			quad(p.x, p.y, p.w, p.h, 0, 2592, 416, 768);
			quad(p.x + p.w * (1 - 1 / f) * 0.5f, p.y, p.w / f, p.h, cx, cy * 768, 416, 768);
		}
		else
		{
			const float a = p.w * f / p.h;	// how wide the place is on the window, by its height
			float sw = 340, sh = sw / a; if (sh > 500) { sh = 500; sw = sh * a; }
			quad(p.x, p.y, p.w, p.h, cx + (416 - sw) * 0.5f, 1536 + cy * 528 + 8, sw, sh);
		}
	}
	glDisable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glBindTexture(GL_TEXTURE_2D, 0); glBindVertexArray(0); glUseProgram(0);
	if (m_aaTarget) glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void CRender2D::SetMini(int parts, const uint32_t *px, const int (*at)[2], int n, float r, float g, float b)
{
	m_next.miniParts = parts; m_next.miniN = parts ? std::min(n, 8) : 0;
	if (parts) m_next.miniPx.assign(px, px + 496 * 384);
	for (int i = 0; i < m_next.miniN; i++) { m_next.miniAt[i][0] = at[i][0]; m_next.miniAt[i][1] = at[i][1]; }
	m_next.miniOff[0] = r; m_next.miniOff[1] = g; m_next.miniOff[2] = b;
}

void CRender2D::CommitPictures(void)
{
	const auto &n = m_next;
	m_titleIdx = n.titleIdx; m_charSelOn = n.charSelOn; m_charSelSB = n.charSelSB; m_sel8 = n.sel8;
	m_aiHud = n.aiHud; m_aiTeamN = n.aiTeamN; m_aiTeamShown = n.aiTeamShown;
	memcpy(m_aiPic, n.aiPic, sizeof(m_aiPic)); memcpy(m_aiOff, n.aiOff, sizeof(m_aiOff)); memcpy(m_aiTeamOff, n.aiTeamOff, sizeof(m_aiTeamOff));
	m_miniParts = n.miniParts; m_miniN = n.miniN; memcpy(m_miniAt, n.miniAt, sizeof(m_miniAt)); memcpy(m_miniOff, n.miniOff, sizeof(m_miniOff));
	if (m_miniParts) m_miniPx = n.miniPx;
}

// a picture with a black edge from how much of each pixel is inside (0-255), white inside
static GLuint MiniTexture(const std::vector<unsigned char> &in, int w, int h, int edge)
{
	std::vector<unsigned char> px(w * h * 4);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
		{
			int o = 0;
			for (int j = std::max(0, y - edge); j <= std::min(h - 1, y + edge); j++)
				for (int i = std::max(0, x - edge); i <= std::min(w - 1, x + edge); i++)
					if ((i - x) * (i - x) + (j - y) * (j - y) <= edge * edge) o = std::max(o, (int) in[j * w + i]);
			unsigned char *p = &px[(y * w + x) * 4]; p[0] = p[1] = p[2] = in[y * w + x]; p[3] = (unsigned char) o;
		}
	GLuint t = 0; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
	glPixelStorei(GL_UNPACK_ROW_LENGTH, 0); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
	glGenerateMipmap(GL_TEXTURE_2D);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	return t;
}

// a name in the one font of the list, made once
const CRender2D::MiniText &CRender2D::MiniName(const char *s)
{
	for (const MiniText &t : m_miniText) if (t.s == s) return t;
	if (m_miniFont.empty())
	{
		for (const char *fn : { "C:/Windows/Fonts/impact.ttf", "C:/Windows/Fonts/arialbd.ttf", "C:/Windows/Fonts/meiryob.ttc" })
			if (FILE *f = fopen(fn, "rb"))
			{
				fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
				m_miniFont.resize(n > 0 ? n : 0);
				const bool ok = n > 0 && fread(m_miniFont.data(), 1, n, f) == (size_t) n && stbtt_GetFontOffsetForIndex(m_miniFont.data(), 0) >= 0;
				fclose(f);
				if (ok) break;
				m_miniFont.clear();
			}
		if (m_miniFont.empty()) m_miniFont.assign(1, 0);
	}
	MiniText t = { s, 0, 0.0f }; stbtt_fontinfo fi;
	if (m_miniFont.size() > 1 && stbtt_InitFont(&fi, m_miniFont.data(), stbtt_GetFontOffsetForIndex(m_miniFont.data(), 0)))
	{
		const int H = 64, edge = 6;
		int x0, y0, x1, y1; stbtt_GetCodepointBox(&fi, 'H', &x0, &y0, &x1, &y1);
		const float k = (H - 2 * edge - 2) / (float) std::max(1, y1); float w = 2 * edge + 2;	// the capitals fill the height
		for (const char *c = s; *c; c++) { int a, l; stbtt_GetCodepointHMetrics(&fi, *c, &a, &l); w += a * k + 2; }
		const int W = (int) w + 1; std::vector<unsigned char> in(W * H, 0); float x = edge + 1;
		for (const char *c = s; *c; c++)
		{
			int a, l, gw = 0, gh = 0, ox = 0, oy = 0; stbtt_GetCodepointHMetrics(&fi, *c, &a, &l);
			unsigned char *g = stbtt_GetCodepointBitmap(&fi, k, k, *c, &gw, &gh, &ox, &oy);
			for (int j = 0; g && j < gh; j++)
				for (int i = 0; i < gw; i++)
				{
					const int px = (int) x + ox + i, py = H - edge - 1 + oy + j;
					if (px >= 0 && px < W && py >= 0 && py < H) in[py * W + px] = std::max(in[py * W + px], g[j * gw + i]);
				}
			if (g) stbtt_FreeBitmap(g, nullptr);
			x += a * k + 2;
		}
		t.tex = MiniTexture(in, W, H, edge); t.w = W / (float) H;
	}
	m_miniText.push_back(t);
	return m_miniText.back();
}

void CRender2D::DrawMini(void)
{
	if (!m_miniParts || !Sel8Program()) return;
	if (!m_miniTex)
	{
		glGenTextures(1, &m_miniTex); glBindTexture(GL_TEXTURE_2D, m_miniTex);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 496, 384, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		// the lightning mark: 48 x 80, the shape of the name tags' one
		static const float b[6][2] = { { 0.62f, 0.0f }, { 0.08f, 0.56f }, { 0.44f, 0.56f }, { 0.30f, 1.0f }, { 0.92f, 0.42f }, { 0.54f, 0.42f } };
		const int W = 48, H = 80, edge = 6; std::vector<unsigned char> in(W * H);
		for (int y = 0; y < H; y++)
			for (int x = 0; x < W; x++)
			{
				int n = 0;
				for (int q = 0; q < 16; q++)
				{
					const float px = (x + (q % 4 + 0.5f) / 4 - edge) / (W - 2 * edge), py = (y + (q / 4 + 0.5f) / 4 - edge) / (H - 2 * edge); bool is = false;
					for (int i = 0, j = 5; i < 6; j = i++) if ((b[i][1] > py) != (b[j][1] > py) && px < (b[j][0] - b[i][0]) * (py - b[i][1]) / (b[j][1] - b[i][1]) + b[i][0]) is = !is;
					n += is;
				}
				in[y * W + x] = (unsigned char) (n * 255 / 16);
			}
		m_boltTex = MiniTexture(in, W, H, edge);
	}
	const AllyList a = g_allyList;
	if (m_aaTarget) glBindFramebuffer(GL_FRAMEBUFFER, m_aaTarget);
	glActiveTexture(GL_TEXTURE0);
	MiniName("HELP!!"); for (int i = 0; i < m_miniN && i < a.n; i++) MiniName(a.e[i].name);	// (made before the drawing)
	glBindTexture(GL_TEXTURE_2D, m_miniTex);
	glPixelStorei(GL_UNPACK_ROW_LENGTH, 0); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 496, 384, GL_RGBA, GL_UNSIGNED_BYTE, m_miniPx.data());
	glUseProgram(m_sel8Prog);
	glUniform1i(m_sel8U[4], 0);
	glBindVertexArray(m_vao);
	glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE);
	glUniform4f(m_sel8U[1], 0, 0, 1, 1);
	auto quad = [&](GLuint tex, float x, float y, float w, float h, float r, float g, float b, bool fade)	// at the game's pixels, put at half the size
	{
		auto X = [](float v) { return (496.0f - (496.0f - v) * kMiniScale) / 248.0f - 1.0f; };
		auto Y = [](float v) { return 1.0f - (384.0f - (384.0f - v) * kMiniScale) / 192.0f; };
		glBindTexture(GL_TEXTURE_2D, tex);
		glUniform4f(m_sel8U[0], X(x), Y(y), X(x + w), Y(y + h));
		glUniform4f(m_sel8U[2], r, g, b, 1);
		glUniform4f(m_sel8U[3], fade ? m_miniOff[0] : 0.0f, fade ? m_miniOff[1] : 0.0f, fade ? m_miniOff[2] : 0.0f, 1.0f);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	};
	glBindTexture(GL_TEXTURE_2D, m_miniTex);	// (the layer's palette has the fade in it)
	glUniform4f(m_sel8U[2], 1, 1, 1, 1); glUniform4f(m_sel8U[3], 0, 0, 0, 1);
	for (const MiniPart &p : kMiniPart)
	{
		if (!(m_miniParts & p.bit)) continue;
		const float x = p.ax + (p.x - p.ax) * kMiniScale, y = p.ay + (p.y - p.ay) * kMiniScale;
		glUniform4f(m_sel8U[1], p.x / 496.0f, p.y / 384.0f, (p.x + p.w) / 496.0f, (p.y + (p.sh > 0 ? p.sh : p.h)) / 384.0f);
		glUniform4f(m_sel8U[0], x / 248.0f - 1.0f, 1.0f - y / 192.0f, (x + p.w * kMiniScale) / 248.0f - 1.0f, 1.0f - (y + p.h * kMiniScale) / 192.0f);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	}
	glUniform4f(m_sel8U[1], 0, 0, 1, 1);
	// the colours of the clothes: red blue green orange pink purple black (= grey) white
	static const float kCol[8][3] = { { 1.0f, 0.25f, 0.2f }, { 0.35f, 0.55f, 1.0f }, { 0.3f, 0.85f, 0.35f }, { 1.0f, 0.6f, 0.15f }, { 1.0f, 0.5f, 0.78f }, { 0.74f, 0.45f, 1.0f }, { 0.62f, 0.62f, 0.62f }, { 1.0f, 1.0f, 1.0f } };
	for (int i = 0; i < m_miniN && i < a.n; i++)
	{
		const AllyEntry &e = a.e[i]; const float bx = (float) m_miniAt[i][0], by = (float) m_miniAt[i][1];
		const bool help = e.help && (a.frame & 16);
		const MiniText &t = MiniName(help ? "HELP!!" : e.name);
		static const float kHelp[3] = { 1.0f, 0.9f, 0.1f }; const float *c = help ? kHelp : kCol[e.colour & 7];
		if (t.tex && !(e.down && (a.frame & 4))) quad(t.tex, bx - 72.0f, by, std::min(70.0f, 16.0f * t.w), 16.0f, c[0], c[1], c[2], true);
		for (int k = 0; k < e.sp; k++) quad(m_boltTex, bx + 53.0f - 9.0f * k, by + 1.5f, 8.0f, 13.0f, 1.0f, 0.86f, 0.12f, true);	// from the right end
	}
	glDisable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glBindTexture(GL_TEXTURE_2D, 0); glBindVertexArray(0); glUseProgram(0);
	if (m_aaTarget) glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

// the own face on the HUD (32 x 40 at 8,16 of the game's 496 x 384), inside the game's black edge (26 x 36)
void CRender2D::DrawAiHud(void)
{
	if (m_aiHud < 0 || m_aiHud >= kSel8Cells || !AiFacesAvailable() || Sel8Col(m_aiHud) >= m_aiCols || !Sel8Program()) return;
	if (m_aaTarget) glBindFramebuffer(GL_FRAMEBUFFER, m_aaTarget);
	glUseProgram(m_sel8Prog);
	glUniform1i(m_sel8U[4], 0);
	glBindVertexArray(m_vao);
	glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, m_aiTex);
	glDisable(GL_BLEND);
	const float k = m_miniParts & MINI_SELF ? kMiniScale : 1.0f;	// 12/29: with the HUD
	glUniform4f(m_sel8U[0], 11 * k / 248.0f - 1.0f, 1.0f - 18 * k / 192.0f, 37 * k / 248.0f - 1.0f, 1.0f - 54 * k / 192.0f);
	const float x = Sel8Col(m_aiHud) * 200 + 10.0f, y = 612 + Sel8Row(m_aiHud) * 250 + 0.5f;
	glUniform4f(m_sel8U[1], x / (m_aiCols * 200.0f), y / 1112.0f, (x + 180) / (m_aiCols * 200.0f), (y + 249) / 1112.0f);
	glUniform4f(m_sel8U[2], 1, 1, 1, 1);
	glUniform4f(m_sel8U[3], m_aiOff[0], m_aiOff[1], m_aiOff[2], 1.0f);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	glBindVertexArray(0); glUseProgram(0);
	if (m_aaTarget) glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

bool CRender2D::Sel8Program(void)
{
	if (!m_sel8Prog)
	{
		static const char *vs = "#version 410 core\nuniform vec4 dst; uniform vec4 src; out vec2 uv;\n"
			"void main() { vec2 p = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); uv = mix(src.xy, src.zw, p); gl_Position = vec4(mix(dst.xy, dst.zw, p), 0.0, 1.0); }\n";
		static const char *fs = "#version 410 core\nuniform sampler2D tex1; uniform vec4 col; uniform vec4 off; in vec2 uv; out vec4 o;\n"	// off.w: 1 = the picture, 2 = its negative, 0 = plain colour
			"void main() { vec4 c = off.w > 0.5 ? texture(tex1, uv) : vec4(1.0); if (off.w > 1.5) c.rgb = 1.0 - c.rgb; c *= col; o = vec4(clamp(c.rgb + off.rgb, 0.0, 1.0), c.a); }\n";
		auto sh = [](GLenum t, const char *src) { GLuint s = glCreateShader(t); glShaderSource(s, 1, &src, nullptr); glCompileShader(s); return s; };
		const GLuint v = sh(GL_VERTEX_SHADER, vs), f = sh(GL_FRAGMENT_SHADER, fs);
		m_sel8Prog = glCreateProgram(); glAttachShader(m_sel8Prog, v); glAttachShader(m_sel8Prog, f); glLinkProgram(m_sel8Prog); glDeleteShader(v); glDeleteShader(f);
		GLint ok = 0; glGetProgramiv(m_sel8Prog, GL_LINK_STATUS, &ok);
		if (!ok) { m_sel8State = -1; m_aiState = -1; return false; }
		const char *u[5] = { "dst", "src", "col", "off", "tex1" };
		for (int i = 0; i < 5; i++) m_sel8U[i] = glGetUniformLocation(m_sel8Prog, u[i]);
	}
	return true;
}

bool CRender2D::DrawSel8(void)
{
	if (!Sel8Available() || !m_xPixels || !m_yPixels || !Sel8Program()) return false;
	const bool aiAny = AiFacesAvailable(); auto ai = [&](int c) { return aiAny && Sel8Col(c) < m_aiCols; };
	if (!m_sel8Tex)
	{
		glGenTextures(1, &m_sel8Tex); glBindTexture(GL_TEXTURE_2D, m_sel8Tex);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_sel8W, m_sel8H, 0, GL_RGBA, GL_UNSIGNED_BYTE, m_sel8Px.data());
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
	}
	unsigned vx = 0, vy = 0, vw = m_totalXPixels, vh = m_totalYPixels;
	if (!m_config["WideScreen"].ValueAsDefault<bool>(false)) { vx = m_xOffset; vy = m_yOffset; vw = m_xPixels; vh = m_yPixels; }
	const float visW = (float)vw * 640.0f / (float)m_xPixels, visH = (float)vh * 480.0f / (float)m_yPixels;	// Spikers Battle pixels in the view
	if (m_aaTarget) glBindFramebuffer(GL_FRAMEBUFFER, m_aaTarget);
	glViewport(vx, vy, vw, vh);
	glUseProgram(m_sel8Prog);
	glUniform1i(m_sel8U[4], 0);
	glBindVertexArray(m_vao);
	glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, m_sel8Tex);
	glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE);
	auto quad = [&](int sp, float x, float y, float w, float h, float r, float g, float b, float a, float mode)	// sp -1: plain
	{
		glUniform4f(m_sel8U[0], (x - 320.0f) / (visW * 0.5f), (240.0f - y) / (visH * 0.5f), (x + w - 320.0f) / (visW * 0.5f), (240.0f - y - h) / (visH * 0.5f));
		const int ac = sp >= 1000 ? sp - 1000 : -1;	// 12/28: a cell's AI picture
		if (ac >= 0)
		{
			glBindTexture(GL_TEXTURE_2D, m_aiTex);
			const float ax = Sel8Col(ac) * 200 + 0.5f, ay = Sel8Row(ac) * 306 + 0.5f, aw = m_aiCols * 200.0f; glUniform4f(m_sel8U[1], ax / aw, ay / 1112.0f, (ax + 199) / aw, (ay + 305) / 1112.0f);
		}
		else if (sp >= 0) { const unsigned *q = &m_sel8Rect[sp * 4]; glUniform4f(m_sel8U[1], q[0] / (float)m_sel8W, q[1] / (float)m_sel8H, (q[0] + q[2]) / (float)m_sel8W, (q[1] + q[3]) / (float)m_sel8H); }
		glUniform4f(m_sel8U[2], r, g, b, a);
		glUniform4f(m_sel8U[3], m_sel8.off[0], m_sel8.off[1], m_sel8.off[2], mode);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		if (ac >= 0) glBindTexture(GL_TEXTURE_2D, m_sel8Tex);
	};
	// 12/22 (owner: 6 x 2): cell = y * 6 + x; columns 0-3 the first 8 (sprites 0-7, names 23-30), 4-5 the third set (31-34, names 35-38)
	// 12/22 (owner: 4 more): 8 x 2, columns 6-7 set 3 (39-42, names 43-46)
		// 12/29: 16, 17 = Junior, Akemi (47, 48, names 49, 50)
	auto faceSp = [](int c) { if (c >= 16) return 31 + c; const int x = c % 8, y = c / 8; return x < 4 ? y * 4 + x : x < 6 ? 31 + y * 2 + x - 4 : 39 + y * 2 + x - 6; };
	auto nameSp = [](int c) { if (c >= 16) return 33 + c; const int x = c % 8, y = c / 8; return x < 4 ? 23 + y * 4 + x : x < 6 ? 35 + y * 2 + x - 4 : 43 + y * 2 + x - 6; };
	auto end = [&]() { glDisable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glBindVertexArray(0); glUseProgram(0); if (m_aaTarget) glBindFramebuffer(GL_FRAMEBUFFER, 0); return true; };
	if (m_sel8.cont)	// 12/22 (owner: the continue too): over the stage, all 8 in one row where the game has its 4
	{
		const float k = 31.0f / 79.0f, y = m_sel8.contY - 32.0f;	// 12/22: 16 in the row, 12/29: 18
		auto face = [&](int c)
		{
			const float x = 24.0f + c * 33.0f; const bool me = c == m_sel8.cell; const float g = me ? 1.0f : m_sel8.faces ? 0.64f : 0.35f;
			quad(-1, x - 1, y - 1, 79 * k + 2, 126 * k + 2, 0.12f, 0.12f, 0.12f, 1, 0);
			quad(ai(c) ? 1000 + c : faceSp(c), x, y, 79 * k, 126 * k, g, me ? 1.0f : g * 0.93f, me ? 1.0f : g * 0.87f, 1, me && m_sel8.flash ? 2.0f : 1.0f);
			if (me) quad(8, x - 4.5f * k, y - 4.5f * k, 88 * k, 135 * k, 1, 1, 1, 1, 1);
		};
		for (int c = 0; c < kSel8Cells; c++) if (c != m_sel8.cell) face(c);
		if (m_sel8.cell >= 0) face(m_sel8.cell);
		return end();
	}
	static const bool s_bg = DevEnv("PONMI_SELBG") != nullptr;	// dev: only green behind the figure (the source of the team pictures)
	if (s_bg) { quad(-1, 320.0f - visW, 240.0f - visH, visW * 2, visH * 2, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f); return end(); }
	auto W = [&](int sp) { return m_sel8Rect[sp * 4 + 2] * 0.5f; }; auto H = [&](int sp) { return m_sel8Rect[sp * 4 + 3] * 0.5f; };
	quad(-1, 320.0f - visW, 240.0f - visH, visW * 2, visH * 2, 0.99f, 0.995f, 0.985f, 1.0f, 0.0f);
	// the names behind: name (its height counts), y, size, speed (pixels a frame), start. 12/31 (owner): all of them say PONMI (51), as wide as the names were
	static const struct { int n; float y, s, v, x0; } kBack[] = {
		{ 5, 90, 1.9f, 0.55f, 0 }, { 0, 118, 1.35f, -0.35f, 300 }, { 5, 140, 2.4f, -0.8f, 520 }, { 7, 190, 1.5f, 0.45f, 700 }, { 3, 170, 1.7f, 0.7f, 150 },
		{ 1, 235, 2.1f, -0.5f, 60 }, { 2, 262, 1.9f, 0.6f, 420 }, { 6, 285, 2.0f, -0.4f, 610 }, { 4, 330, 2.3f, 0.75f, 200 }, { 4, 356, 1.3f, -0.6f, 480 }, { 0, 400, 1.8f, 0.5f, 90 }, { 7, 425, 2.2f, -0.7f, 330 } };
	const float left = 320.0f - visW * 0.5f;
	for (const auto &k : kBack)
	{
		const float h = H(23 + k.n) * k.s, w = h * 1.45f * W(51) / H(51), span = visW + w; float x = std::fmod(k.x0 + k.v * (float)m_sel8.frame, span); if (x < 0) x += span;
		quad(51, left - w + x, k.y, w, h, 0.78f, 0.79f, 0.78f, 0.55f, 1.0f);
	}
	quad(9, 27, 16, W(9), H(9), 0, 0, 0, 1, 1); quad(10, 237, 16, W(10), H(10), 0, 0, 0, 1, 1); quad(11, 298, 16, W(11), H(11), 0, 0, 0, 1, 1);
	if (m_sel8.faces)
	{
		const float k = 0.5f;	// 12/22 (owner): 8 x 2, smaller; 12/29: 9 x 2
		for (int c = 0; c < kSel8Cells; c++)
		{
			const float x = 22.0f + Sel8Col(c) * 42.5f, y = 106.0f + Sel8Row(c) * 71.0f; const bool me = c == m_sel8.cell; const int sp = faceSp(c);
			quad(-1, x - 1, y - 1, W(sp) * k + 2, H(sp) * k + 2, 0.12f, 0.12f, 0.12f, 1, 0);
			quad(ai(c) ? 1000 + c : sp, x, y, W(sp) * k, H(sp) * k, me ? 1.0f : 0.64f, me ? 1.0f : 0.59f, me ? 1.0f : 0.55f, 1, me && m_sel8.flash ? 2.0f : 1.0f);
		}
		const int c = m_sel8.cell; if (c >= 0) quad(8, 22.0f + Sel8Col(c) * 42.5f - 4.5f * k, 106.0f + Sel8Row(c) * 71.0f - 4.5f * k, W(8) * k, H(8) * k, 1, 1, 1, 1, 1);
	}
	if (m_sel8.time >= 0)
	{
		quad(12, 23, 378, W(12), H(12), 0, 0, 0, 1, 1);
		const int t = m_sel8.time % 100; float x = 138.0f;
		if (t >= 10) { quad(13 + t / 10, x, 374, W(13 + t / 10), H(13 + t / 10), 0, 0, 0, 1, 1); x += 74.0f; }
		quad(13 + t % 10, x + (68.0f - W(13 + t % 10)) * 0.5f, 374 + (95.0f - H(13 + t % 10)) * 0.5f, W(13 + t % 10), H(13 + t % 10), 0, 0, 0, 1, 1);
	}
	const int nm = m_sel8.cell >= 0 ? nameSp(m_sel8.cell) : 23; if (m_sel8.cell >= 0) quad(nm, 492.0f - W(nm) * 0.5f, 428, W(nm), H(nm), 0, 0, 0, 1, 1);
	return end();
}

void CRender2D::DrawCharSelText(void)
{
	if (!m_cstShaderOk)
	{
		m_cstShaderOk = true;
		m_cstShader.LoadShaders(s_vertexShader, s_charSelTextShader);
		m_cstShader.GetUniformLocationMap("tex1");
		m_cstShader.GetUniformLocationMap("sb");
	}
	if (m_aaTarget)
		glBindFramebuffer(GL_FRAMEBUFFER, m_aaTarget);
	glViewport(m_xOffset - m_correction, m_yOffset + m_correction, m_xPixels, m_yPixels);   // the game's 4:3 place (not stretched)
	m_cstShader.EnableShader();
	glUniform1i(m_cstShader.uniformLocMap["tex1"], 0);
	glUniform1i(m_cstShader.uniformLocMap["sb"], m_charSelSB ? 1 : 0);
	glDisable(GL_BLEND);
	glBindVertexArray(m_vao);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, m_textureIDs[0]);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	glBindVertexArray(0);
	m_cstShader.DisableShader();
	if (m_aaTarget)
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

bool CRender2D::DrawGate(void)
{
	if (!m_titleTex[3] || !m_xPixels || !m_yPixels)
		return false;
	if (!m_gateShaderOk)
	{
		m_gateShaderOk = true;
		m_gateShader.LoadShaders(s_vertexShader, s_gateFragmentShader);
		for (const char *u : { "tex1", "u0", "span", "visH", "topE", "botE", "full", "off" })
			m_gateShader.GetUniformLocationMap(u);
	}
	unsigned vx = 0, vy = 0, vw = m_totalXPixels, vh = m_totalYPixels;
	if (!m_config["WideScreen"].ValueAsDefault<bool>(false))
	{
		vx = m_xOffset; vy = m_yOffset; vw = m_xPixels; vh = m_yPixels;
	}
	if (!vw || !vh)
		return false;
	const float imgW = (float)m_titleW[3] * 384.0f / (float)m_titleH[3];
	const float visW = (float)vw * 496.0f / (float)m_xPixels;
	const float visH = (float)vh * 384.0f / (float)m_yPixels;
	if (m_aaTarget)
		glBindFramebuffer(GL_FRAMEBUFFER, m_aaTarget);
	glViewport(vx, vy, vw, vh);
	m_gateShader.EnableShader();
	glUniform1i(m_gateShader.uniformLocMap["tex1"], 0);
	glUniform1f(m_gateShader.uniformLocMap["u0"], (imgW - visW) * 0.5f / imgW);
	glUniform1f(m_gateShader.uniformLocMap["span"], visW / imgW);
	glUniform1f(m_gateShader.uniformLocMap["visH"], visH);
	glUniform1f(m_gateShader.uniformLocMap["topE"], (float)m_gateTop);
	glUniform1f(m_gateShader.uniformLocMap["botE"], (float)m_gateBot);
	glUniform1i(m_gateShader.uniformLocMap["full"], m_gateFull ? 1 : 0);
	glUniform3f(m_gateShader.uniformLocMap["off"], m_gateOff[0], m_gateOff[1], m_gateOff[2]);
	glDisable(GL_BLEND);
	glBindVertexArray(m_vao);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, m_titleTex[3]);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	glBindVertexArray(0);
	m_gateShader.DisableShader();
	if (m_aaTarget)
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
	return true;
}

void CRender2D::RenderFrameTop(void)
{
	if (m_gateOn)   // 12/01 (owner, 2nd): the gate - the game's own top layers stretched over the whole window (no picture)
	{
		if (m_gateReal && TitleAvailable(3) && DrawGate()) return;	// 12/28 (owner): Config\ai_gate.png, when it is there
		Setup2D(false);
		const bool wideAll = m_config["WideScreen"].ValueAsDefault<bool>(false);
		if (wideAll)
			glViewport(0, 0, m_totalXPixels, m_totalYPixels);
		DrawAiTeam(wideAll);
		DrawSurface(m_textureIDs[1]);
		if (m_miniParts) { Setup2D(false); DrawMini(); }
		return;
	}
	if (m_titleIdx >= 0)
		DrawTitle(m_titleIdx);   // 12/01 (owner): under layer 0's text (layer 2 is left out of the top surface)
	Setup2D(false);
	DrawAiTeam(false);
	DrawSurface(m_textureIDs[1]);
	DrawMini();
	DrawAiHud();
	if (m_sel8.cont) DrawSel8();
}


void CRender2D::RenderSatelliteOverlay(const uint32_t *vramP, const uint32_t *pal, bool inGame, const std::string &title, const std::string &ticker, const SatHud *hud)
{
	const int W = 496, H = 384, S = 512;
	if (!vramP || !pal)
		return;
	if (!m_satTex)
	{
		glGenTextures(1, &m_satTex);
		glBindTexture(GL_TEXTURE_2D, m_satTex);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, m_upscaleMode == UpscaleMode::Nearest ? GL_NEAREST : GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, m_upscaleMode == UpscaleMode::Nearest ? GL_NEAREST : GL_LINEAR);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	}
	m_satBuf.assign(W * H, 0);
	// 11/21 (owner: LOADING... never showed): our text uses the game's own font tiles and palette in VRAM, which are
	// replaced while an area / stage loads - so keep a copy taken in plain play and draw from that.
	{
		static uint32_t fontCopy[0x800], palCopy[256]; static bool haveFont = false;
		if (!haveFont && inGame && hud && hud->valid && !hud->loading && (vramP['A' * 16] | vramP['A' * 16 + 4] | vramP['A' * 16 + 8]))
		{
			memcpy(fontCopy, vramP, sizeof(fontCopy));
			memcpy(palCopy, pal, sizeof(palCopy));
			haveFont = true;
		}
		if (haveFont) { vramP = fontCopy; pal = palCopy; }
	}
	auto put = [&](int x, int y, uint32_t c) { if (x >= 0 && x < W && y >= 0 && y < H) m_satBuf[y * W + x] = c; };
	auto glyph = [&](int ch, int x0, int y0)
	{
		if (ch >= 'a' && ch <= 'z')
			ch -= 32;
		if (ch <= 0x20 || ch >= 0x7F)
			return;
		for (int y = 0; y < 8; y++)
			for (int x = 0; x < 8; x++)
			{
				uint32_t w = vramP[ch * 16 + y * 2 + x / 4];
				uint32_t c = pal[(w >> ((3 - (x % 4)) * 8)) & 0xFF];
				if (c >= 0x1000000)
				{
					put(x0 + x, y0 + y, c);
					if (y == 0) put(x0 + x, y0 - 1, 0xFF000000u);   // 11/24: the black top edge the tiles lack
				}
			}
	};
	auto text = [&](const std::string &t, int x, int y) { for (char ch : t) { glyph((unsigned char) ch, x, y); x += 8; } };
	// 11/21: text at sc x size; col != 0 paints the font's bright pixels in that colour (its dark edge stays dark)
	auto textC = [&](const std::string &t, int x0, int y0, int sc, uint32_t col)
	{
		for (size_t i = 0; i < t.size(); i++)
		{
			int ch = (unsigned char) t[i];
			if (ch >= 'a' && ch <= 'z') ch -= 32;
			if (ch <= 0x20 || ch >= 0x7F) continue;
			for (int y = 0; y < 8; y++)
				for (int x = 0; x < 8; x++)
				{
					uint32_t w = vramP[ch * 16 + y * 2 + x / 4];
					uint32_t c = pal[(w >> ((3 - (x % 4)) * 8)) & 0xFF];
					if (c < 0x1000000) continue;
					if (col)
					{
						int lum = (int) (c & 0xFF) + (int) ((c >> 8) & 0xFF) + (int) ((c >> 16) & 0xFF);
						c = lum < 200 ? 0xFF000000u : col;
					}
					for (int dy = 0; dy < sc; dy++)
						for (int dx = 0; dx < sc; dx++)
						{
							put(x0 + ((int) i * 8 + x) * sc + dx, y0 + y * sc + dy, c);
							if (y == 0) put(x0 + ((int) i * 8 + x) * sc + dx, y0 - sc + dy, 0xFF000000u);   // 11/24: top edge
						}
				}
		}
	};
	// 11/21 (owner): each player's name colour, learnt from the HUD while we follow them (slot 0-7; 0 = not seen yet)
	static uint32_t s_slotCol[8] = {};

	// title, top centre
	// 11/21 (owner): the title 3x tall, as wide as fits (up to 3x)
	{
		const int sy = 3, n = (int) title.size();
		const float sx = n > 0 ? std::min(3.0f, (float) (W - 8) / (float) (n * 8)) : 3.0f;
		const int tx0 = (W - (int) (n * 8 * sx)) / 2;
		for (int i = 0; i < n; i++)
		{
			int ch = (unsigned char) title[i];
			if (ch >= 'a' && ch <= 'z') ch -= 32;
			if (ch <= 0x20 || ch >= 0x7F) continue;
			for (int y = 0; y < 8; y++)
				for (int x = 0; x < 8; x++)
				{
					uint32_t w = vramP[ch * 16 + y * 2 + x / 4];
					uint32_t c = pal[(w >> ((3 - (x % 4)) * 8)) & 0xFF];
					if (c < 0x1000000) continue;
					const int px0 = tx0 + (int) ((i * 8 + x) * sx), px1 = tx0 + (int) ((i * 8 + x + 1) * sx);
					for (int dy = 0; dy < sy; dy++)
						for (int px = px0; px < px1; px++)
						{
							put(px, 4 + y * sy + dy, c);
							if (y == 0) put(px, 4 - sy + dy, 0xFF000000u);   // 11/24: top edge
						}
				}
		}
	}

	// the followed player's name, centred below the title. 11/21 (owner): drawn as text from the name table (SatHud::name)
	// at 3x, in the player's colour: the most common bright colour of the FIRST letter of the game's own HUD name (x 40-127,
	// y 8-23 of the top layer). Cut out of the HUD as a picture, an old longer name's tail stayed (LINDA + TENSHIN's "IN").
	const int nameY = 32, nameSc = 3;   // 11/21: below the 3x title (4-27)
	if (inGame && hud && hud->valid && hud->name[0])
	{
		uint32_t col = 0xFFFFFFFFu;
		// 11/22 (owner: the name was pale): the colour of the game's name image for that player (as the ally list) first;
		// the HUD sample below only when it is not known yet (the HUD shows the clone's own player, not the shown one).
		if (hud->selfCol) col = hud->selfCol | 0xFF000000u;   // (not kept as the player's fallback: it is the boss's while a boss is shown)
		else if (m_drawBuffers[1])
		{
			const uint32_t *src = m_drawBuffers[1]->data;
			int fx = -1;
			for (int x = 40; x < 128 && fx < 0; x++)
				for (int y = 8; y < 24; y++)
					if (src[y * S + x] >= 0x1000000) { fx = x; break; }
			if (fx >= 0)
			{
				uint32_t cs[8] = {}; int cn[8] = {}, nc = 0;
				for (int y = 8; y < 24; y++)
					for (int x = fx; x < fx + 7; x++)
					{
						uint32_t c = src[y * S + x];
						if (c < 0x1000000) continue;
						int lum = (int) (c & 0xFF) + (int) ((c >> 8) & 0xFF) + (int) ((c >> 16) & 0xFF);
						if (lum < 200) continue;                           // the dark outline
						int k = 0;
						while (k < nc && cs[k] != c) k++;
						if (k == nc) { if (nc == 8) continue; cs[nc] = c; cn[nc++] = 0; }
						cn[k]++;
					}
				int best = -1;
				for (int k = 0; k < nc; k++) if (best < 0 || cn[k] > cn[best]) best = k;
				if (best >= 0) col = cs[best] | 0xFF000000u;
				if (best >= 0 && hud->self >= 1 && hud->self <= 8) s_slotCol[hud->self - 1] = col;
			}
		}
		const std::string nm = std::string(hud->name) + (hud->selfBot ? "_BOT" : "");   // 11/21: "_BOT" for a bot cabinet
		const int x0 = (W - (int) nm.size() * 8 * nameSc) / 2;
		for (size_t i = 0; i < nm.size(); i++)
		{
			int ch = (unsigned char) nm[i];
			if (ch >= 'a' && ch <= 'z') ch -= 32;
			if (ch <= 0x20 || ch >= 0x7F) continue;
			for (int y = 0; y < 8; y++)
				for (int x = 0; x < 8; x++)
				{
					uint32_t w = vramP[ch * 16 + y * 2 + x / 4];
					uint32_t c = pal[(w >> ((3 - (x % 4)) * 8)) & 0xFF];
					if (c < 0x1000000) continue;
					int lum = (int) (c & 0xFF) + (int) ((c >> 8) & 0xFF) + (int) ((c >> 16) & 0xFF);
					uint32_t o = lum < 200 ? 0xFF000000u : col;        // the font's dark edge stays dark, the rest in the colour
					for (int dy = 0; dy < nameSc; dy++)
						for (int dx = 0; dx < nameSc; dx++)
						{
							put(x0 + ((int) i * 8 + x) * nameSc + dx, nameY + y * nameSc + dy, o);
							if (y == 0) put(x0 + ((int) i * 8 + x) * nameSc + dx, nameY - nameSc + dy, 0xFF000000u);   // 11/24: top edge
						}
				}
		}
	}

	// 11/20 (owner): STAGE - AREA top left, the followed player's life under the name, the bosses above the ticker.
	// Colours are 0xAABBGGRR (the buffer goes up as RGBA bytes).
	auto bar = [&](int x0, int y0, int w, int h, int v, int vMax, uint32_t fill)
	{
		if (vMax <= 0)
			return;
		int f = (int) ((long long) (v < 0 ? 0 : v > vMax ? vMax : v) * (w - 2) / vMax);
		for (int y = y0; y < y0 + h; y++)
			for (int x = x0; x < x0 + w; x++)
			{
				bool edge = y == y0 || y == y0 + h - 1 || x == x0 || x == x0 + w - 1;
				put(x, y, edge ? 0xFFD8D8D8u : (x - x0 - 1 < f ? fill : 0xC0000000u));
			}
	};
	if (inGame && hud && hud->valid)
	{
		std::string sa = "STAGE " + std::to_string(hud->stage) + " - AREA " + std::to_string(hud->area);
		text(sa, 4, 66);   // 11/21: under the name / life bar row (a 3x "TENSHIN_BOT" reaches the left side)

		const int bw = 128;
		int r = hud->hpMax > 0 ? hud->hp * 100 / hud->hpMax : 0;
		uint32_t col = r > 50 ? 0xFF40E040u : r > 25 ? 0xFF20D0F0u : 0xFF3030F0u;   // green / yellow / red
		bar((W - bw) / 2, nameY + 8 * nameSc + 4, bw, 6, hud->hp, hud->hpMax, col);   // 11/21: under the 3x name

		// 11/21 (owner): the other players on the left - name, then a life bar (same colours as the followed one)
		for (int i = 0; i < hud->nAlly && i < 8; i++)   // 11/22: 8 (all players while a boss is shown)
		{
			const SatHudBoss &a = hud->ally[i];
			const int ay = 80 + i * 12;   // 11/21: below STAGE - AREA
			const int as = hud->allySlot[i];
			const uint32_t ac0 = hud->allyCol[i] ? hud->allyCol[i] : ((as >= 0 && as < 8) ? s_slotCol[as] : 0u);
			textC(std::string(a.name) + (hud->allyBot[i] ? "_BOT" : ""), 4, ay, 1, ac0);   // 11/21: their colour, "_BOT" for bots
			int ar = a.hpMax > 0 ? a.hp * 100 / a.hpMax : 0;
			uint32_t ac = ar > 50 ? 0xFF40E040u : ar > 25 ? 0xFF20D0F0u : 0xFF3030F0u;
			bar(4 + 12 * 8, ay + 1, 64, 6, a.hp, a.hpMax, ac);   // 11/21: after up to 11 letters (TENSHIN_BOT)
			// 11/21 (owner): their special stock as lightning marks after the bar - drawn here (the game's font has no such
			// mark): 8x8, yellow with a dark edge, one per stock (5 at most).
			{
				static const char *bolt[8] = {
					"...##...",
					"..##....",
					".##.....",
					"#####...",
					"...##...",
					"..##....",
					".##.....",
					"##......" };
				const int sp = hud->allySp[i] < 0 ? 0 : hud->allySp[i] > 5 ? 5 : hud->allySp[i];
				for (int k = 0; k < sp; k++)
				{
					const int bx = 4 + 12 * 8 + 64 + 4 + k * 8, by = ay;
					for (int y = 0; y < 8; y++)
						for (int x = 0; x < 8; x++)
						{
							if (bolt[y][x] != '#') continue;
							for (int oy = -1; oy <= 1; oy++)   // dark edge round the mark
								for (int ox = -1; ox <= 1; ox++)
								{
									int nx = x + ox, ny = y + oy;
									bool inside = nx >= 0 && nx < 8 && ny >= 0 && ny < 8 && bolt[ny][nx] == '#';
									if (!inside && bx + nx >= 0 && bx + nx < W && by + ny >= 0 && by + ny < H && m_satBuf[(by + ny) * W + bx + nx] == 0)
										put(bx + nx, by + ny, 0xFF000000u);
								}
							put(bx + x, by + y, 0xFF20E0FFu);   // yellow (0xAABBGGRR)
						}
				}
			}
		}

		const int bbw = 144, rowH = 22, top = H - 20 - 2 - 4;   // above the 2x ticker band; 11/22: two lines a boss (was 12)
		for (int i = 0; i < hud->nBoss && i < 4; i++)
		{
			const SatHudBoss &b = hud->boss[i];
			std::string nm = b.name;
			int tw = (int) nm.size() * 8, gap = nm.empty() ? 0 : 6;
			int x = (W - (tw + gap + bbw)) / 2, y = top - rowH * (hud->nBoss - i);
			text(nm, x, y);
			bar(x + tw + gap, y + 1, bbw, 6, b.hp, b.hpMax, 0xFF2058F0u);   // orange-red
			// 11/22 (owner): its move under the bar - the action number, then its steps (^ v < > for the lever, then
			// +B +C +S +J; "-" = let go), centred. The step it is on in yellow; the rest white, red while its attack is out.
			const int n = hud->bossMvN[i] < 0 ? 0 : hud->bossMvN[i] > 16 ? 16 : hud->bossMvN[i];
			if (n > 0)
			{
				char an[8]; snprintf(an, sizeof(an), "%02X ", (unsigned) hud->bossMvAct[i] & 0xFF);
				std::vector<std::string> st;
				for (int k = 0; k < n; k++)
				{
					const uint8_t v = hud->bossMvSeq[i][k];
					std::string s;
					if (v & 0x20) s += '^';
					if (v & 0x10) s += 'v';
					if (v & 0x80) s += '<';
					if (v & 0x40) s += '>';
					const char *bn[4] = { "B", "C", "S", "J" };
					for (int q = 0; q < 4; q++) if (v & (1 << q)) { if (!s.empty()) s += '+'; s += bn[q]; }
					st.push_back(s.empty() ? "-" : s);
				}
				int len = (int) strlen(an);
				for (int k = 0; k < n; k++) len += (int) st[k].size() + (k ? 1 : 0);
				int mx = (W - len * 8) / 2;
				const int my = y + 10;
				const uint32_t base = hud->bossMvAtk[i] ? 0xFF3030F0u : 0xFFFFFFFFu;   // red while the attack is out
				textC(an, mx, my, 1, 0xFFC0C0C0u); mx += (int) strlen(an) * 8;
				for (int k = 0; k < n; k++)
				{
					if (k) { textC(",", mx, my, 1, 0xFFC0C0C0u); mx += 8; }
					textC(st[k], mx, my, 1, k == hud->bossMvStep[i] ? 0xFF20E0FFu : base);   // yellow = the step now
					mx += (int) st[k].size() * 8;
				}
			}
		}
	}

	// a line scrolling right to left at the bottom, on a dark band
	if (!ticker.empty())
	{
		// 11/21 (owner): 2x
		// 11/24: the text can change (stage / area / players): it is taken at the start of each pass and kept to its end
		static std::string pass; static unsigned passStart = 0;
		if (pass.empty() || m_satFrame - passStart >= (unsigned) (W + (int) pass.size() * 16)) { pass = ticker; passStart = m_satFrame; }
		int by = H - 20;
		for (int y = by - 2; y < by + 18; y++)
			for (int x = 0; x < W; x++)
				put(x, y, 0x90000000u);
		int x = W - (int) (m_satFrame - passStart);
		textC(pass, x, by, 2, 0);
	}
	// 11/21 (owner): LOADING... in the middle, white, 4x (a join / an area or stage change)
	if (inGame && hud && hud->valid && hud->loading)
	{
		const std::string ld = "LOADING...";
		textC(ld, (W - (int) ld.size() * 32) / 2, (H - 32) / 2, 4, 0xFFFFFFFFu);
	}
	m_satFrame++;

	glBindTexture(GL_TEXTURE_2D, m_satTex);
	glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
	glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, m_satBuf.data());
	Setup2D(false);
	DrawSurface(m_satTex);
}

// 11/25 (owner): every enemy on the field, live, in one column on the left (as the satellite's ally list): two lines each -
//   1: slot, name, life bar, hp/max, the player it goes for (>P n, ">ME" in red = us), distance, its state words
//   2: object no. (OB), class, type (Rob +0x3F00), action (+0x38), motion (+0x3C), its AI action:step (+0x22C2 / +0x227A), height
// The game's 8x8 font (VRAM tiles 0x20-0x7E, palette set 0), a copy taken in plain play as the satellite does.
void CRender2D::RenderEnemyOverlay(const uint32_t *vramP, const uint32_t *pal, const EnemyHud *hud, int x0)
{
	const int W = 496, H = 384;
	if (!vramP || !pal || !hud || !hud->valid)
		return;
	if (!m_enemyTex)
	{
		glGenTextures(1, &m_enemyTex);
		glBindTexture(GL_TEXTURE_2D, m_enemyTex);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, m_upscaleMode == UpscaleMode::Nearest ? GL_NEAREST : GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, m_upscaleMode == UpscaleMode::Nearest ? GL_NEAREST : GL_LINEAR);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	}
	m_enemyBuf.assign(W * H, 0);
	{
		static uint32_t fontCopy[0x800], palCopy[256]; static bool haveFont = false;
		if (!haveFont && hud->n > 0 && (vramP['A' * 16] | vramP['A' * 16 + 4] | vramP['A' * 16 + 8]))
		{
			memcpy(fontCopy, vramP, sizeof(fontCopy));
			memcpy(palCopy, pal, sizeof(palCopy));
			haveFont = true;
		}
		if (haveFont) { vramP = fontCopy; pal = palCopy; }
	}
	auto put = [&](int x, int y, uint32_t c) { if (x >= 0 && x < W && y >= 0 && y < H) m_enemyBuf[y * W + x] = c; };
	// text in colour col (the font's dark edge stays dark), with the black top edge the tiles lack; returns the end x
	auto textC = [&](const std::string &t, int x0_, int y0, uint32_t col) -> int
	{
		for (size_t i = 0; i < t.size(); i++)
		{
			int ch = (unsigned char) t[i];
			if (ch >= 'a' && ch <= 'z') ch -= 32;
			if (ch <= 0x20 || ch >= 0x7F) continue;
			for (int y = 0; y < 8; y++)
				for (int x = 0; x < 8; x++)
				{
					uint32_t w = vramP[ch * 16 + y * 2 + x / 4];
					uint32_t c = pal[(w >> ((3 - (x % 4)) * 8)) & 0xFF];
					if (c < 0x1000000) continue;
					int lum = (int) (c & 0xFF) + (int) ((c >> 8) & 0xFF) + (int) ((c >> 16) & 0xFF);
					put(x0_ + (int) i * 8 + x, y0 + y, lum < 200 ? 0xFF000000u : col);
					if (y == 0) put(x0_ + (int) i * 8 + x, y0 - 1, 0xFF000000u);
				}
		}
		return x0_ + (int) t.size() * 8;
	};
	auto bar = [&](int bx, int by, int w, int h, int v, int vMax, uint32_t fill)
	{
		if (vMax <= 0)
			return;
		int f = (int) ((long long) (v < 0 ? 0 : v > vMax ? vMax : v) * (w - 2) / vMax);
		for (int y = by; y < by + h; y++)
			for (int x = bx; x < bx + w; x++)
			{
				bool edge = y == by || y == by + h - 1 || x == bx || x == bx + w - 1;
				put(x, y, edge ? 0xFFD8D8D8u : (x - bx - 1 < f ? fill : 0xC0000000u));
			}
	};
	// colours 0xAABBGGRR
	const uint32_t WHITE = 0xFFFFFFFFu, GREY = 0xFFB0B0B0u, RED = 0xFF3030F0u, YELLOW = 0xFF20E0FFu, ORANGE = 0xFF2058F0u,
	               CYAN = 0xFFF0D040u, PURPLE = 0xFFF060C0u, MAGENTA = 0xFFC040F0u, GREEN = 0xFF40E040u, BLUE = 0xFFF0A060u;
	const int rowH = 20, top = 94;   // below the game's own SPECIAL ATTACK line and its special stock marks
	char buf[96];
	int yNext = top;
	// 11/25 (owner): the stage and area on the top line
	if (hud->stage >= 0 && hud->area >= 0)
	{
		snprintf(buf, sizeof(buf), "STAGE %d  AREA %d", hud->stage, hud->area);
		textC(buf, x0, yNext, CYAN);
		yNext += 12;
	}
	for (int i = 0; i < hud->n && i < 12; i++)
	{
		const EnemyHudRow &e = hud->e[i];
		const int nMv = e.mvN < 0 ? 0 : e.mvN > 16 ? 16 : e.mvN;
		const int y = yNext;
		yNext += rowH + (nMv > 0 ? 9 : 0);   // 11/25: a 3rd line while it has a move on
		if (y + 17 >= H) break;
		// line 1
		snprintf(buf, sizeof(buf), "%02d", e.slot);
		int x = textC(buf, x0, y, GREY) + 8;
		std::string nm = e.name[0] ? e.name : "?";
		if (nm.size() > 10) nm.resize(10);
		textC(nm, x, y, e.cls >= 4 ? ORANGE : WHITE);
		x = x0 + 14 * 8;
		const int r = e.hpMax > 0 ? e.hp * 100 / e.hpMax : 0;
		bar(x, y + 1, 56, 6, e.hp, e.hpMax, e.cls >= 4 ? ORANGE : (r > 50 ? GREEN : r > 25 ? YELLOW : RED));
		x += 56 + 4;
		snprintf(buf, sizeof(buf), "%d/%d", e.hp, e.hpMax);
		x = textC(buf, x, y, WHITE) + 8;
		if (e.target >= 0)
		{
			const bool me = hud->self >= 1 && e.target == hud->self - 1;
			if (me) snprintf(buf, sizeof(buf), ">ME");
			else snprintf(buf, sizeof(buf), ">P%d", e.target + 1);
			x = textC(buf, x, y, me ? RED : WHITE) + 8;
		}
		snprintf(buf, sizeof(buf), "D%.1f", e.dist);
		x = textC(buf, x, y, GREY) + 8;
		struct St { uint32_t bit; bool k2; const char *w; uint32_t col; };
		static const St st[] = {
			{ 0x00800000u, false, "ATK", 0 }, { 0x00040000u, false, "GRD", 0 }, { 0x00004000u, false, "YAR", 0 },
			{ 0x00000800u, false, "PIYO", 0 }, { 0x00020000u, false, "DOWN", 0 }, { 0x00008000u, false, "LIE", 0 },
			{ 0x00010000u, false, "RISE", 0 }, { 0x00080000u, false, "JMP", 0 }, { 0x08000000u, false, "AIR", 0 },
			{ 0x00000001u, false, "MUT", 0 }, { 0x00400000u, false, "KAM", 0 },
			{ 0x00100000u, true, "HELD", 0 }, { 0x00200000u, true, "HOLD", 0 },
		};
		for (const St &s : st)
		{
			if (!((s.k2 ? e.k2 : e.k1) & s.bit)) continue;
			uint32_t c = s.bit == 0x00800000u && !s.k2 ? RED : s.bit == 0x00040000u ? CYAN : s.bit == 0x00004000u ? YELLOW :
			             s.bit == 0x00000800u ? YELLOW : s.k2 ? MAGENTA : s.bit == 0x00000001u ? PURPLE :
			             s.bit == 0x00400000u ? GREY : BLUE;
			x = textC(s.w, x, y, c) + 8;
		}
		if (e.inv > 0) { snprintf(buf, sizeof(buf), "INV%d", e.inv); x = textC(buf, x, y, PURPLE) + 8; }
		// line 2
		char step[8];
		if (e.aiStep == 0xFF) snprintf(step, sizeof(step), "--"); else snprintf(step, sizeof(step), "%02X", (unsigned) e.aiStep & 0xFF);
		snprintf(buf, sizeof(buf), "OB%d C%d T%02X A%08X M%d AI%02X:%s H%+.1f", e.obj, e.cls, (unsigned) e.chr & 0xFF, (unsigned) e.act,
		         e.mot, (unsigned) e.aiAct & 0xFF, step, e.dy);
		textC(buf, x0 + 3 * 8, y + 9, GREY);
		// line 3 (11/25, owner: as the satellite's boss line): its move - the action number, then its steps (^ v < > for the
		// lever, then +B +C +S +J; "-" = let go). The step it is on in yellow; the rest white, red while its attack is out.
		if (nMv > 0 && y + 26 < H)
		{
			char an[8]; snprintf(an, sizeof(an), "%02X ", (unsigned) e.mvAct & 0xFF);
			int mx = textC(an, x0 + 3 * 8, y + 18, GREY);
			const uint32_t base = e.mvAtk ? RED : WHITE;
			for (int k = 0; k < nMv; k++)
			{
				const uint8_t v = e.mvSeq[k];
				std::string s;
				if (v & 0x20) s += '^';
				if (v & 0x10) s += 'v';
				if (v & 0x80) s += '<';
				if (v & 0x40) s += '>';
				static const char *bn[4] = { "B", "C", "S", "J" };
				for (int q = 0; q < 4; q++) if (v & (1 << q)) { if (!s.empty()) s += '+'; s += bn[q]; }
				if (s.empty()) s = "-";
				if (k) mx = textC(",", mx, y + 18, GREY);
				mx = textC(s, mx, y + 18, k == e.mvStep ? YELLOW : base);
			}
		}
	}
	glBindTexture(GL_TEXTURE_2D, m_enemyTex);
	glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
	glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, m_enemyBuf.data());
	Setup2D(false);
	DrawSurface(m_enemyTex);
}

void CRender2D::EndFrame(void)
{
}


/******************************************************************************
 Emulation Callbacks
******************************************************************************/

// Deprecated
void CRender2D::WriteVRAM(unsigned addr, uint32_t data)
{
}


/******************************************************************************
 Configuration, Initialization, and Shutdown
******************************************************************************/

void CRender2D::AttachRegisters(const uint32_t* regPtr)
{
}

void CRender2D::AttachPalette(const uint32_t* palPtr[2])
{
}

void CRender2D::AttachVRAM(const uint8_t* vramPtr)
{
}

void CRender2D::AttachDrawBuffers(std::shared_ptr<TileGenBuffer> bottom, std::shared_ptr<TileGenBuffer> top)
{
	m_drawBuffers[0] = bottom;
	m_drawBuffers[1] = top;
}

Result CRender2D::Init(unsigned xOffset, unsigned yOffset, unsigned xRes, unsigned yRes, unsigned totalXRes, unsigned totalYRes, unsigned aaTarget, UpscaleMode upscaleMode)
{
	// Resolution
	m_xPixels		= xRes;
	m_yPixels		= yRes;
	m_xOffset		= xOffset;
	m_yOffset		= yOffset;
	m_totalXPixels	= totalXRes;
	m_totalYPixels	= totalYRes;
	m_correction	= (UINT32)(((yRes / 384.) * 2.) + 0.5);		// for some reason the 2d layer is 2 pixels off the 3D
	m_aaTarget		= aaTarget;
	m_upscaleMode	= (m_xPixels == 496 && m_yPixels == 384) ? UpscaleMode::Nearest : upscaleMode;

	std::string um = "#define UPSCALEMODE " + std::to_string((int)m_upscaleMode) + '\n';

	m_drawShader.LoadShaders(s_vertexShader, (std::string(s_fragmentShaderHeader) + um + s_fragmentShader).c_str());
	m_drawShader.GetUniformLocationMap("tex1");
	// init uniform memory
	m_drawShader.EnableShader();
	glUniform1i(m_drawShader.uniformLocMap["tex1"], 0);	// texture bound to texture unit 0
	m_drawShader.DisableShader();

	// allocate storage
	for (auto& t : m_textureIDs) {
		glBindTexture(GL_TEXTURE_2D, t);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, m_upscaleMode == UpscaleMode::Nearest ? GL_NEAREST : GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, m_upscaleMode == UpscaleMode::Nearest ? GL_NEAREST : GL_LINEAR);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 496, 384, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	}

	return Result::OKAY;
}

CRender2D::CRender2D(const Util::Config::Node& config)
	: m_config(config),
	m_vao(0)
{
	glGenVertexArrays(1, &m_vao);
	glBindVertexArray(m_vao);
	// no states needed since we do it in the shader
	glBindVertexArray(0);

	// create textures
	glGenTextures(2, m_textureIDs);
}

CRender2D::~CRender2D(void)
{
	if (m_vao) {
		glDeleteVertexArrays(1, &m_vao);
		m_vao = 0;
	}

	for (auto& t : m_textureIDs) {
		glDeleteTextures(1, &t);
		t = 0;
	}
	if (m_satTex) {
		glDeleteTextures(1, &m_satTex);
		m_satTex = 0;
	}
	if (m_enemyTex) {
		glDeleteTextures(1, &m_enemyTex);
		m_enemyTex = 0;
	}
}
