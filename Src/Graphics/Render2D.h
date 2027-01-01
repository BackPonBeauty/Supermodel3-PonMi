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
  * Render2D.h
  *
  * Header file defining the CRender2D class: OpenGL tile generator graphics.
  */

#ifndef INCLUDED_RENDER2D_H
#define INCLUDED_RENDER2D_H

#include <GL/glew.h>
#include <memory>
#include "Supermodel.h"
#include "Util/NewConfig.h"
#include "New3D/GLSLShader.h"
#include "FBO.h"
#include "../Model3/TileGenBuffer.h"
#include <string>
#include <vector>
#include "IRender2D.h"

  /*
   * CRender2D:
   *
   * Tile generator graphics engine. This must be constructed and initialized
   * before being attached to any objects that want to make use of it. Apart from
   * the constructor, all members assume that a global GL device
   * context is available and that GL functions may be called.
   */
class CRender2D : public IRender2D
{
public:
	/*
	 * BeginFrame(void):
	 *
	 * Prepare to render a new frame. Must be called once per frame prior to
	 * drawing anything.
	 */
	void BeginFrame(void) override;

	/*
	 * PreRenderFrame(void):
	 *
	 * Draws the all top layers (above 3D graphics) and bottom layers (below 3D
	 * graphics) but does not yet display them. May send data to the GPU.
	 */
	void PreRenderFrame(void) override;

	/*
	 * RenderFrameBottom(void):
	 *
	 * Overwrites the color buffer with bottom surface that was pre-rendered by
	 * the last call to PreRenderFrame().
	 */
	void RenderFrameBottom(void) override;

	/*
	 * RenderFrameTop(void):
	 *
	 * Draws the top surface (if it exists) that was pre-rendered by the last
	 * call to PreRenderFrame(). Previously drawn graphics layers will be visible
	 * through transparent regions.
	 */
	void RenderFrameTop(void) override;

	/*
	 * 11/20 satellite clone (Stream/Satellite.h): our own top layer, in the game's 8x8 font (ASCII tiles 0x20-0x7E
	 * of the 8-bit tile set, palette bank 0): a title at the top centre, the followed player's name cut out of the
	 * game's HUD (top surface, x 40-96 y 8-24) below it while in a game, and a line scrolling at the bottom.
	 */
	void RenderSatelliteOverlay(const uint32_t *vramP, const uint32_t *pal, bool inGame, const std::string &title, const std::string &ticker, const struct SatHud *hud = nullptr);
	void RenderEnemyOverlay(const uint32_t *vramP, const uint32_t *pal, const struct EnemyHud *hud, int x0);   // 11/25 ini EnemyHud
	void SetSkyScroll(bool on, float loops, float lagLoops, float lagLines) { m_skyScrollOn = on; m_skyScrollU = loops; m_skyLagU = lagLoops; m_skyLagV = lagLines; }   // 12/03 (owner): the stretched background moves with the 3D
	// 2027-01-02 (owner: THE NEW TEAM's pictures black with GPUMultiThreaded): the pictures are made into textures here, by the render
	// thread, before the first frame - the first ask comes from the main board's thread, which has no OpenGL.
	void LoadPictures(void) { for (int i = 0; i < 4; i++) TitleAvailable(i); AiFacesAvailable(); AiTeamAvailable(); Sel8Available(); }
	// What the main board's thread sets for a frame (SetTitle ... SetCharSelSB, SetMini) is taken over here, while it stands still.
	void CommitPictures(void);
	bool TitleAvailable(int idx);                                // 12/01 (owner): picture idx (0 title_white.png, 1 title_yellow.png, 2 CharSel.png) found (loaded on the first ask)
	void SetTitle(int idx) { m_next.titleIdx = idx; }                 // -1 = none
	// 12/22 (owner: a character select like Spikers Battle's): all 8 at once from partover/sel8.bin (spkrbtl_work/sel8_gen.py)
	struct Sel8 { bool on = false, faces = false, flash = false, cont = false; float contY = 0.0f; int cell = 0, time = -1; unsigned frame = 0; float off[3] = {}; };
	bool Sel8Available(void);
	// 12/28 (owner: the pictures made with AI on the select, the gate and the HUD): Config\ai_faces.png (8 x 2 select faces of 200 x 306, below them
	// 8 x 2 HUD faces of 200 x 250, in the select's order) and Config\ai_gate.png. Without the files everything is as before.
	bool AiFacesAvailable(void);
	void SetAiHud(int cell, float r, float g, float b) { m_next.aiHud = cell; m_next.aiOff[0] = r; m_next.aiOff[1] = g; m_next.aiOff[2] = b; }	// -1 = none
	// 12/28 (owner: THE NEW TEAM too): Config\ai_team.png (3328 x 3360: 8 x 2 whole figures of 416 x 768, 8 x 2 busts of 416 x 528, the backdrop
	// of the figure 416 x 768). They are drawn under the top surface, where the layer's lines leave them open.
	struct AiPic { int cell; bool body; float x, y, w, h; };
	bool AiTeamAvailable(void);
  int AiTeamCols(void) const { return m_aiTeamCols; }
	void SetAiTeamShown(bool on) { m_next.aiTeamShown = on; }	// the lines were really left open in this frame
	void SetAiTeam(const AiPic *p, int n, float r, float g, float b) { m_next.aiTeamN = n; for (int i = 0; i < n; i++) m_next.aiPic[i] = p[i]; m_next.aiTeamOff[0] = r; m_next.aiTeamOff[1] = g; m_next.aiTeamOff[2] = b; }
	void SetSel8(const Sel8 &s) { m_next.sel8 = s; }
	// 12/29 (owner): the HUD at half the size (AllyList.h): parts = MINI_ bits, px = 496 x 384 with the game's own pixels of them,
	// at = where the n bars stood, in the list's order
	void SetMini(int parts, const uint32_t *px, const int (*at)[2], int n, float r, float g, float b);
	void SetCharSel(bool on) { m_next.charSelOn = on; }
	void SetCharSelSB(bool on) { m_next.charSelSB = on; }	// 12/21: the faces are all the game layer's (the Spikers Battle four)
	void SetGate(bool on, int top, int bottom, bool full, bool gate) { m_gateOn = on; m_gateReal = gate; m_gateTop = top; m_gateBot = bottom; m_gateFull = full; }   // 12/01 (owner): the gate before a game -> title_gate.png               // 12/01 (owner): the character select screen (bottom layers) -> CharSel.png
	void SetTitleOffset(float r, float g, float b) { m_titleOff[0] = r; m_titleOff[1] = g; m_titleOff[2] = b; }
	void SetGateOffset(float r, float g, float b) { m_gateOff[0] = r; m_gateOff[1] = g; m_gateOff[2] = b; }   // 12/01 (owner): layers 2 / 3 colour offset (fades)

	/*
	 * EndFrame(void):
	 *
	 * Signals the end of rendering for this frame. Must be called last during
	 * the frame.
	 */
	void EndFrame(void) override;

	/*
	 * WriteVRAM(addr, data):
	 *
	 * Indicates what will be written next to the tile generator's RAM. The
	 * VRAM address must not have yet been updated, to allow the renderer to
	 * check for changes. Data is accepted in the same form as the tile
	 * generator: the MSB is what was written to addr+3. This function is
	 * intended to facilitate on-the-fly decoding of tiles and palette data.
	 *
	 * Parameters:
	 *    addr  Address in tile generator RAM. Caller must ensure it is
	 *          clamped to the range 0x000000 to 0x11FFFF because this
	 *          function does not.
	 *    data  The data to write.
	 */
	void WriteVRAM(unsigned addr, uint32_t data);

	/*
	 * AttachRegisters(regPtr):
	 *
	 * Attaches tile generator registers. This must be done prior to any
	 * rendering otherwise the program may crash with an access violation.
	 *
	 * Parameters:
	 *    regPtr  Pointer to the base of the tile generator registers. There
	 *        are assumed to be 64 in all.
	 */
	void AttachRegisters(const uint32_t* regPtr);

	/*
	 * AttachPalette(palPtr):
	 *
	 * Attaches tile generator palettes. This must be done prior to any
	 * rendering.
	 *
	 * Parameters:
	 *    palPtr  Pointer to two palettes. The first is for layers A/A' and
	 *        the second is for B/B'.
	 */
	void AttachPalette(const uint32_t* palPtr[2]);

	/*
	 * AttachVRAM(vramPtr):
	 *
	 * Attaches tile generator RAM. This must be done prior to any rendering
	 * otherwise the program may crash with an access violation.
	 *
	 * Parameters:
	 *    vramPtr   Pointer to the base of the tile generator RAM (0x120000
	 *              bytes). VRAM is assumed to be in little endian format.
	 */
	void AttachVRAM(const uint8_t* vramPtr);

	/*
	* AttachDrawBuffers(bottom,top):
	*
	* The tilegen is double buffered (for threading). We attach the current draw buffer for drawing.
	*
	* Parameters:
	*    bottom		Bottom surface
	*    top		Top surface	
	*/
	void AttachDrawBuffers(std::shared_ptr<TileGenBuffer> bottom, std::shared_ptr<TileGenBuffer> top);

	/*
	 * Init(xOffset, yOffset, xRes, yRes, totalXRes, totalYRes);
	 *
	 * One-time initialization of the context. Must be called before any other
	 * members (meaning it should be called even before being attached to any
	 * other objects that want to use it).
	 *
	 * Parameters:
	 *    xOffset   X offset of the viewable area within OpenGL display
	 *              surface, in pixels.
	 *    yOffset   Y offset.
	 *    xRes      Horizontal resolution of the viewable area.
	 *    yRes      Vertical resolution.
	 *    totalXRes Horizontal resolution of the complete display area.
	 *    totalYRes Vertical resolution.
	 *
	 * Returns:
	 *    OKAY is successful, otherwise FAILED if a non-recoverable error
	 *    occurred. Prints own error messages.
	 */
	Result Init(unsigned xOffset, unsigned yOffset, unsigned xRes, unsigned yRes, unsigned totalXRes, unsigned totalYRes, unsigned aaTarget, UpscaleMode upscaleMode) override;

	/*
	 * CRender2D(config):
	 * ~CRender2D(void):
	 *
	 * Constructor and destructor.
	 *
	 * Parameters:
	 *    config  Run-time configuration.
	 */
	CRender2D(const Util::Config::Node& config);
	~CRender2D(void) override;

private:

	void	Setup2D			(bool isBottom);
	void	DrawSurface		(GLuint textureID);

	// Run-time configuration
	const Util::Config::Node& m_config;

	// OpenGL data
	unsigned  m_xPixels = 496;  // display surface resolution
	unsigned  m_yPixels = 384;  // ...
	unsigned  m_xOffset = 0;    // offset
	unsigned  m_yOffset = 0;
	unsigned  m_totalXPixels = 0;   // total display surface resolution
	unsigned  m_totalYPixels = 0;
	unsigned  m_correction = 0;
	GLuint m_aaTarget = 0;
	UpscaleMode m_upscaleMode = UpscaleMode::Biquintic;

	GLuint m_vao;
	GLuint m_textureIDs[2];
	GLSLShader m_drawShader;
	std::shared_ptr<TileGenBuffer> m_drawBuffers[2];
	GLuint m_satTex = 0;
	std::vector<uint32_t> m_satBuf;
	unsigned m_satFrame = 0;
	GLuint m_enemyTex = 0;                   // 11/25: the enemy list layer (RenderEnemyOverlay)
	// 12/03 (owner): WideBackground - the scroll of the stretched background
	bool   m_skyScrollOn = false, m_scrollTried = false, m_scrollOk = false;
	float  m_skyScrollU = 0.0f, m_skyLagU = 0.0f, m_skyLagV = 0.0f;
	GLSLShader m_scrollShader;
	// 12/01 (owner): the TEAM SPIKEOUT PRESENTS picture (title_white.png)
	bool   DrawTitle(int idx);
	int    m_titleIdx = -1;
	bool   m_charSelOn = false;
	bool   m_charSelSB = false;
	Sel8   m_sel8;
	bool   DrawSel8(void);
	bool   Sel8Program(void);
	void   DrawAiHud(void);
	void   DrawAiTeam(bool wide);
	struct	// set for the next frame (CommitPictures)
	{
		int titleIdx = -1, aiHud = -1, aiTeamN = 0;
		bool charSelOn = false, charSelSB = false, aiTeamShown = false;
		Sel8 sel8; AiPic aiPic[8] = {}; float aiOff[3] = {}, aiTeamOff[3] = {};
		int miniParts = 0, miniN = 0, miniAt[8][2] = {}; float miniOff[3] = {};
		std::vector<uint32_t> miniPx;
	} m_next;
	bool   m_aiTeamShown = false;
	int    m_aiCols = 8, m_aiTeamCols = 8, m_aiTeamState = 0, m_aiTeamN = 0;
	GLuint m_aiTeamTex = 0;
	AiPic  m_aiPic[8] = {};
	float  m_aiTeamOff[3] = {};
	int    m_aiState = 0, m_aiHud = -1;      // 0 not tried, 1 there, -1 none
	GLuint m_aiTex = 0;
	float  m_aiOff[3] = {};
	bool   m_gateReal = false;               // the gate before a game itself, not another whole-screen picture
	int    m_sel8State = 0;                  // 0 not tried, 1 there, -1 none
	std::vector<unsigned char> m_sel8Px;
	std::vector<unsigned> m_sel8Rect;        // x, y, w, h of every sprite
	int    m_sel8W = 0, m_sel8H = 0;
	GLuint m_sel8Tex = 0, m_sel8Prog = 0;
	GLint  m_sel8U[5] = {};
	int    m_miniParts = 0, m_miniN = 0, m_miniAt[8][2] = {}; float m_miniOff[3] = {};
	std::vector<uint32_t> m_miniPx;
	GLuint m_miniTex = 0, m_boltTex = 0;
	struct MiniText { std::string s; GLuint tex; float w; };	// w: its width when it is 1 high
	std::vector<MiniText> m_miniText;
	std::vector<unsigned char> m_miniFont;
	const MiniText &MiniName(const char *s);
	void   DrawMini(void);
	void   DrawCharSelText(void);            // 12/01 (owner): the game's texts on CharSel.png
	bool   m_cstShaderOk = false;
	GLSLShader m_cstShader;
	bool   m_titleTried[4] = {};
	GLuint m_titleTex[4] = {};
	int    m_titleW[4] = {}, m_titleH[4] = {};
	bool   m_gateOn = false, m_gateFull = true;
	float  m_gateOff[3] = { 0.0f, 0.0f, 0.0f };
	int    m_gateTop = 88, m_gateBot = 296;
	bool   DrawGate(void);
	bool   m_gateShaderOk = false;
	GLSLShader m_gateShader;
	float  m_titleOff[3] = { 0.0f, 0.0f, 0.0f };
	bool   m_titleShaderOk = false;
	GLSLShader m_titleShader;
	std::vector<uint32_t> m_enemyBuf;
};


#endif  // INCLUDED_RENDER2D_H
