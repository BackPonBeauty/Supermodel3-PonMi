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

#include "Model3/SBPack.h"
#include "New3D.h"
#include "Vec.h"
#include <cmath>
#include <algorithm>
#include <limits>
#include <cstring>
#include <unordered_map>
#include <map>
#include <array>
#include "R3DFloat.h"
#include "Util/BitCast.h"
#include "Stream/Satellite.h"
#include "Arena.h"
#include "DevEnv.h"
#include <thread>
#include <chrono>
#include <filesystem>

#define MAX_RAM_VERTS 300000
#define MAX_ROM_VERTS 1500000

#define BYTE_TO_FLOAT(B)	((2.0f * (B) + 1.0f) * (float)(1.0/255.0))

#define NEAR_PLANE 1e-3f
#include "Graphics/AllyList.h"
#include <functional>

extern bool g_texLog;   // R3DShader.cpp (11/15 TexLog)

extern const UINT8 *g_sbCrom;	// 12/29 (Model3.cpp)
extern volatile UINT8 g_sbColour[8];	// 12/21: the players' costume colours 0-7 (Model3.cpp)
extern volatile INT16 g_sbHand[8][2];	// 12/22: the new characters' hand shapes (Model3.cpp SBGripTick)
extern volatile UINT8 g_sbBody[8]; extern volatile float g_sbPos[8][3]; extern volatile int g_sbSelf;	// 12/22 (Model3.cpp)
extern volatile UINT8 g_sbSlot[8];	// 12/20 SBChars (Model3.cpp / Real3D.cpp)
extern volatile int g_sbSelect; extern unsigned g_ppcTraceFrame; extern volatile bool g_sel8On;
extern int g_spkSlotTex[8][3];
// 2027-01-02: with GPUMultiThreaded the main board's thread is at the next frame while this one is drawn - everything below reads
// the copy made between the two (SBSync, called by CModel3::SyncGPUs)
static struct { UINT8 colour[8], body[8], slot[8]; INT16 hand[8][2]; float pos[8][3]; int self, select; bool sel8On; int slotTex[8][3]; } s_sbShown;
static void SBTakeOver()
{
	auto &d = s_sbShown;
	for (int i = 0; i < 8; i++)
	{
		d.colour[i] = g_sbColour[i]; d.body[i] = g_sbBody[i]; d.slot[i] = g_sbSlot[i];
		for (int k = 0; k < 2; k++) d.hand[i][k] = g_sbHand[i][k];
		for (int k = 0; k < 3; k++) { d.pos[i][k] = g_sbPos[i][k]; d.slotTex[i][k] = g_spkSlotTex[i][k]; }
	}
	d.self = g_sbSelf; d.select = g_sbSelect; d.sel8On = g_sel8On;
}
namespace New3D { void SBSync(void) { SBTakeOver(); } }
#define g_sbColour s_sbShown.colour
#define g_sbBody s_sbShown.body
#define g_sbSlot s_sbShown.slot
#define g_sbHand s_sbShown.hand
#define g_sbPos s_sbShown.pos
#define g_sbSelf s_sbShown.self
#define g_sbSelect s_sbShown.select
#define g_sel8On s_sbShown.sel8On
#define g_spkSlotTex s_sbShown.slotTex

namespace New3D {
static bool s_beside = false;			// 12/28: the node is beside the picture, only wanted for the roof map
static bool s_worldVp = false;			// 12/23 Arena: inside the main 3D world's viewport
static int s_worldNode = -1;			// its place in m_nodes, once its camera is known
static const float *s_arenaCut = nullptr;	// while caching a scenery piece: its place in the world (polygons inside the box are left out)
static int s_arenaTexBase = -1;
static std::vector<int> s_arenaPieces;	// the viewports the scenery pieces near the arena went to, this frame
static bool s_arenaMapDone = false;
static bool s_arenaMap = false;	// while the mini map's big hall is being cached: it takes the arena's shape
static bool s_arenaMake = false;	// while the arena itself is being cached
static bool g_spkEyeCap = false;   // 12/05: take the next node matrix as the main world's camera (RenderViewport)
extern float g_spkEyeMat[17];

CNew3D::CNew3D(const Util::Config::Node &config, const std::string& gameName) : 
	m_gameName(gameName),
	m_blockCulling(false),
	m_cullingRAMLo(nullptr),
	m_cullingRAMHi(nullptr),
	m_polyRAM(nullptr),
	m_vrom(nullptr),
	m_textureRAM(nullptr),
	m_xRatio(0),
	m_yRatio(0),
	m_xOffs(0),
	m_yOffs(0),
	m_xRes(0),
	m_yRes(0),
	m_totalXRes(0),
	m_totalYRes(0),
	m_wideScreen(false),
	m_matrixBasePtr(nullptr),
	m_LODBlendTable(nullptr),
	m_prev{{}},
	m_prevTexCoords{{}},
	m_vao(0),
	m_r3dShader(config),
	m_r3dScrollFog(),
	m_aaTarget(0)
{
	m_sunClamp		= true;
	m_numPolyVerts	= 3;
	m_primType		= GL_TRIANGLES;

	if (config["QuadRendering"].ValueAs<bool>()) {
		m_numPolyVerts	= 4;
		m_primType		= GL_LINES_ADJACENCY;
	}

	m_wideScreen = config["WideScreen"].ValueAs<bool>();
	m_noWhiteFlash = config["NoWhiteFlash"].ValueAs<bool>();

	m_r3dShader.LoadShader();
	glUseProgram(0);

	// setup up our vertex buffer memory

	glGenVertexArrays(1, &m_vao);
	glBindVertexArray(m_vao);
	m_vbo.Create(GL_ARRAY_BUFFER, GL_DYNAMIC_DRAW, sizeof(FVertex) * (MAX_RAM_VERTS + MAX_ROM_VERTS));
	m_vbo.Bind(true);

	glEnableVertexAttribArray(m_r3dShader.GetVertexAttribPos("inVertex"));
	glEnableVertexAttribArray(m_r3dShader.GetVertexAttribPos("inNormal"));
	glEnableVertexAttribArray(m_r3dShader.GetVertexAttribPos("inTexCoord"));
	glEnableVertexAttribArray(m_r3dShader.GetVertexAttribPos("inColour"));
	glEnableVertexAttribArray(m_r3dShader.GetVertexAttribPos("inFaceNormal"));
	glEnableVertexAttribArray(m_r3dShader.GetVertexAttribPos("inFixedShade"));
	glEnableVertexAttribArray(m_r3dShader.GetVertexAttribPos("inTextureNP"));

	// before draw, specify vertex and index arrays with their offsets, offsetof is maybe evil ..
	glVertexAttribPointer(m_r3dShader.GetVertexAttribPos("inVertex"), 4, GL_FLOAT, GL_FALSE, sizeof(FVertex), 0);
	glVertexAttribPointer(m_r3dShader.GetVertexAttribPos("inNormal"), 3, GL_FLOAT, GL_FALSE, sizeof(FVertex), (void*)offsetof(FVertex, base.normal));
	glVertexAttribPointer(m_r3dShader.GetVertexAttribPos("inTexCoord"), 2, GL_FLOAT, GL_FALSE, sizeof(FVertex), (void*)offsetof(FVertex, base.texcoords));
	glVertexAttribPointer(m_r3dShader.GetVertexAttribPos("inColour"), 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(FVertex), (void*)offsetof(FVertex, faceColour));
	glVertexAttribPointer(m_r3dShader.GetVertexAttribPos("inFaceNormal"), 3, GL_FLOAT, GL_FALSE, sizeof(FVertex), (void*)offsetof(FVertex, faceNormal));
	glVertexAttribPointer(m_r3dShader.GetVertexAttribPos("inFixedShade"), 1, GL_FLOAT, GL_FALSE, sizeof(FVertex), (void*)offsetof(FVertex, base.fixedShade));
	glVertexAttribPointer(m_r3dShader.GetVertexAttribPos("inTextureNP"), 1, GL_FLOAT, GL_FALSE, sizeof(FVertex), (void*)offsetof(FVertex, textureNP));

	glBindVertexArray(0);
	m_vbo.Bind(false);
}

CNew3D::~CNew3D()
{
	m_vbo.Destroy();
	if (m_vao) {
		glDeleteVertexArrays(1, &m_vao);
		m_vao = 0;
	}

	m_r3dShader.UnloadShader();
}

// 12/22 (owner: the picture stops for a moment now and then in link play): a partover file is read when its part is first
// drawn, on the game's own thread, and the disk may take long. All of them are read once in the background from the start,
// so that they come from the system's file cache then. Nothing is kept here.
static void WarmPartOver()
{
	static bool s_done = false;
	if (s_done) return;
	s_done = true;
	std::thread([] {
		std::error_code ec;
		std::vector<char> buf(1 << 20);
		unsigned files = 0; unsigned long long bytes = 0;
		const auto t0 = std::chrono::steady_clock::now();
		if (!SBChars::g_pack.file.path.empty())	// 12/24: one file
		{
			if (FILE *f = fopen(SBChars::g_pack.file.path.c_str(), "rb"))
			{
				while (const size_t n = fread(buf.data(), 1, buf.size(), f)) bytes += n;
				fclose(f);
				files = (unsigned) SBChars::g_pack.at.size();
			}
		}
		else
		for (std::filesystem::recursive_directory_iterator it("partover", ec), end; !ec && it != end; it.increment(ec))
		{
			std::error_code e2;
			if (!it->is_regular_file(e2) || it->path().filename().string().find(".bak") != std::string::npos) continue;
			FILE *f = fopen(it->path().string().c_str(), "rb");
			if (!f) continue;
			while (const size_t n = fread(buf.data(), 1, buf.size(), f)) bytes += n;
			fclose(f);
			files++;
		}
		fprintf(stderr, "partover: %u files, %.0f MB read ahead in %.1f s\n", files, bytes / 1048576.0, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count()); fflush(stderr);
	}).detach();
}

void CNew3D::AttachMemory(const UINT32 *cullingRAMLoPtr, const UINT32 *cullingRAMHiPtr, const UINT32 *polyRAMPtr, const UINT32 *vromPtr, const UINT16 *textureRAMPtr)
{
	m_cullingRAMLo	= cullingRAMLoPtr;
	m_cullingRAMHi	= cullingRAMHiPtr;
	m_polyRAM		= polyRAMPtr;
	m_vrom			= vromPtr;
	m_textureRAM	= textureRAMPtr;

	m_textureBank[0].AttachMemory(textureRAMPtr);
	m_textureBank[1].AttachMemory(textureRAMPtr + (2048*1024));
	WarmPartOver();
}

void CNew3D::AttachGhostMemory(const UINT16 *ghostRAMPtr)
{
	if (!ghostRAMPtr) return;
	m_textureBank[2].AttachMemory(ghostRAMPtr);
	m_textureBank[3].AttachMemory(ghostRAMPtr + (2048*1024));
	// 11/23: the ghost pages' reduced levels live in a second 2048x2048 sheet right after (Real3D ghostRAM)
	m_textureBank[2].AttachMipMemory(ghostRAMPtr + (2048*2048));
	m_textureBank[3].AttachMipMemory(ghostRAMPtr + (2048*2048) + (2048*1024));
}

void CNew3D::SetStepping(Game::Stepping stepping)
{
	// The Pro-1000 uses the Step 1.0 formats
	m_step10 = stepping == Game::Stepping::MODEL3_1_0 || Game::IsPro1000Stepping(stepping);
	m_step15 = stepping == Game::Stepping::MODEL3_1_5;

	if (!m_step10) {
		m_offset = 0;							// culling nodes are 10 words
		m_vertexFactor = (1.0f / 2048.0f);		// vertices are in 13.11 format
		m_textureNPFactor = (1.0f / 16384.0f);	// texture NP values are in 10.14 format
	}
	else {
		m_offset = 2;							// 8 words
		m_vertexFactor = (1.0f / 128.0f);		// 17.7
		m_textureNPFactor = (1.0f / 4096.0f);	// 12.12
	}
}

void CNew3D::SetVROMIsPolygonRAM(bool enable)
{
	m_vromIsPolygonRAM = enable;
}

void CNew3D::SetScreenSize(float width, float height)
{
	m_screenWidth  = width;
	m_screenHeight = height;
	// If Init() has run, recalculate ratios immediately so the next frame uses the new values.
	if (m_xRes)
	{
		m_xRatio = m_xRes / m_screenWidth;
		m_yRatio = m_yRes / m_screenHeight;
	}
}

Result CNew3D::Init(unsigned xOffset, unsigned yOffset, unsigned xRes, unsigned yRes, unsigned totalXResParam, unsigned totalYResParam, unsigned aaTarget)
{
	// Scale from native display coordinates to screen pixels.
	// m_screenWidth/Height hold the native coordinate range (496x384 for
	// Model 3, sync-file dependent for Pro-1000).
	m_xRatio	= xRes / m_screenWidth;
	m_yRatio	= yRes / m_screenHeight;
	m_xOffs		= xOffset;
	m_yOffs		= yOffset;
	m_xRes		= xRes;
	m_yRes		= yRes;
	m_totalXRes	= totalXResParam;
	m_totalYRes = totalYResParam;
	m_aaTarget	= aaTarget;

	m_r3dFrameBuffers.DestroyFBO();		// remove any old ones if created

	return m_r3dFrameBuffers.CreateFBO(totalXResParam, totalYResParam);
}

void CNew3D::UploadTextures(unsigned level, unsigned x, unsigned y, unsigned width, unsigned height)
{
	// handle case of entire sheet invalidation
	if (width == 2048 && height == 2048) {

		height = 1024;

		static constexpr int mipXBase[] = { 0, 1024, 1536, 1792, 1920, 1984, 2016, 2032, 2040, 2044, 2046, 2047 };
		static constexpr int mipYBase[] = { 0, 512, 768, 896, 960, 992, 1008, 1016, 1020, 1022, 1023 };

		for (int i = 0; i < m_textureBank[0].GetNumberOfLevels(); i++) {
			for (auto &bank : m_textureBank) {
				if (i > 0 && bank.HasMipMemory()) continue;	// 11/23 ghost pages: their levels 1.. below
				bank.UploadTextures(i, mipXBase[i], mipYBase[i], width, height);
			}
			width = (width > 1) ? width / 2 : 1;
			height = (height > 1) ? height / 2 : 1;
		}
		// 11/23 Spikeout ghost pages (costumes of slots 4-7): their costumes sit in the mipmap quadrant at level 0, so
		// the stored reduced levels of one costume overlap another's - made again from level 0 here (a state load);
		// uploads during play keep the game's own reduced levels
		for (auto &bank : m_textureBank)
			if (bank.HasMipMemory()) bank.UploadMipsFromLevel0();

		return;
	}

	int page;
	TranslateTexture(x, y, width, height, page);

	if (page >= 0 && page < 4) m_textureBank[page].UploadTextures(level, x, y, width, height);	// y 2048-4095: ghost pages
}

// Diesel Town has rainy days: the drops are thin upright quads without a texture, about ten of them, made anew every frame
bool CNew3D::IsRaining()
{
	const float *eye = g_spkEyeMat;
	int drops = 0;
	for (const auto& n : m_nodes) {
		if (!R3DEffects::IsWorldViewport(n.viewport)) {
			continue;
		}
		for (const auto& m : n.models) {
			if (!m.dynamic || m.meshes->size() != 1) {
				continue;
			}
			const Mesh& mesh = m.meshes->front();
			const size_t first = (size_t)(mesh.vboOffset - MAX_ROM_VERTS);
			if (mesh.textured || mesh.vertexCount != 4 || mesh.vboOffset < MAX_ROM_VERTS || first + 4 > m_polyBufferRam.size()) {
				continue;
			}
			// its size in the world
			float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
			for (int i = 0; i < 4; i++) {
				const float *p = m_polyBufferRam[first + i].base.pos, *a = m.modelMat;
				const float v[3] = { a[0]*p[0] + a[4]*p[1] + a[8]*p[2], a[1]*p[0] + a[5]*p[1] + a[9]*p[2], a[2]*p[0] + a[6]*p[1] + a[10]*p[2] };
				for (int k = 0; k < 3; k++) {
					const float w = eye[k*4]*v[0] + eye[k*4+1]*v[1] + eye[k*4+2]*v[2];
					lo[k] = std::min(lo[k], w);
					hi[k] = std::max(hi[k], w);
				}
			}
			const float across = std::max(hi[0] - lo[0], hi[2] - lo[2]);
			if (hi[1] - lo[1] > 0.1f && across < (hi[1] - lo[1]) * 0.35f) {
				drops++;
			}
		}
	}
	return drops >= 3;
}

void CNew3D::DrawScrollFog()
{
	// this is my best guess at the logic based upon what games are doing
	//
	// ocean hunter		- every viewport has scroll fog values set. Must start with lowest priority layers as the higher ones sometimes are garbage
	// scud race		- first viewports in priority layer missing scroll values. The latter ones all contain valid scroll values.
	// daytona			- doesn't seem to use scroll fog at all. Will set scroll values for the first viewports, the end ones contain no scroll values. End credits have scroll fog, but constrained to the viewport
	// vf3				- first viewport only has it set. But set with highest select value ?? Rest of the viewports in priority layer contain a lower select value
	// sega bassfishing	- first viewport in priority 1 sets scroll value. The rest all contain the wrong value + a higher select value ..
	// spikeout final	- 2nd viewport in the priority layer has scroll values set, none of the others do. It also uses the highest select value

	// I think the basic logic is this: the real3d picks the highest scroll fog value, starting from the lowest priority layer. 
	// If it finds a value for priority layer 0 for example, it then bails out looking for any more.
	// Fogging seems to be constrained to whatever the viewport is that is set.
	// Scroll fog needs a density or start value to work, but these can come from another viewport if the fog colour is the same

	// For fullscreen viewports I am fairly certain the fogging aspect is drawn at the mixer level, not directly to the frame buffer, otherwise alpha can't work correctly.
	// For spotlight on fog, I think it must be drawn with the 3d h/w. Think only ECA uses this, maybe ocean hunter

	Node* nodePtr = nullptr;

	for (int i = 0; i < 4 && !nodePtr; i++) {
		for (auto &n : m_nodes) {
			if (n.viewport.priority == i) {
				if (n.viewport.scrollFog > 0.f) {

					// check to see if we have a higher scroll fog value
					if (nodePtr) {
						if (nodePtr->viewport.scrollFog < n.viewport.scrollFog) {
							nodePtr = &n;
						}

						continue;
					}

					nodePtr = &n;
				}
			}
		}
	}

	if (nodePtr) {

		// iterate nodes to see if any viewports with that fog colour actually set a fog density, start or spotlight on fog
		// if all of these are zero fogging is effectively disabled

		for (auto& n : m_nodes) {

			if (nodePtr->viewport.fogColour[0] == n.viewport.fogColour[0] &&
				nodePtr->viewport.fogColour[1] == n.viewport.fogColour[1] &&
				nodePtr->viewport.fogColour[2] == n.viewport.fogColour[2])
			{

				// spotlight on fog is disabled if colour = black
				bool spotOnFogEnabled = false;
				for (auto c : n.viewport.spotFogColor) {
					if (c > 0.0f) {
						spotOnFogEnabled = true;
						break;
					}
				}

				bool fog			= n.viewport.fogDensity > 0.0f || n.viewport.fogStart > 0.0f || n.viewport.scrollAtt > 0.0f;
				bool spotlightFog	= n.viewport.fogAttenuation > 0.0f && spotOnFogEnabled;

				if (fog || spotlightFog) {

					auto& vp = nodePtr->viewport;
					float rgba[4];
					
					rgba[0] = vp.fogColour[0];
					rgba[1] = vp.fogColour[1];
					rgba[2] = vp.fogColour[2];
					rgba[3] = vp.scrollFog;

					float fogAttentuation = (fog && spotlightFog) ? 0.0f : n.viewport.fogAttenuation;	// if regular fog is enabled h/w seems to only apply this and skip the spotlight on fog (ECA)

					glViewport(vp.x, vp.y, vp.width, vp.height);

					m_r3dScrollFog.DrawScrollFog(rgba, fogAttentuation, n.viewport.fogAmbient, n.viewport.spotFogColor, n.viewport.spotEllipse);
					break;
				}
			}
		}
	}
}

void CNew3D::DrawAmbientFog()
{
	// logic here is still not totally understood
	// some games are setting fog ambient which seems to darken the 2d background layer too when scroll fogging is not set
	// The logic is something like tileGenColour * fogAmbient
	// If fogAmbient = 1.0 it's a no-op. Lower values darken the image
	// Does this work with scroll fog? Well technically scroll fog already takes into account the fog ambient as it darkens the fog colour
	// Like scroll fog I am sure this works at the mixer level, rather than drawing into the frame buffer.

	// lemans24 every viewport will set ambient fog, scroll attentuation is sometimes set (for every viewport) for explosion effects from car exhaust. So has no effect on ambient fog
	// otherwise we'll make the ambient fog flash 
	// sega rally will set ambient fog to zero for every viewport in priority layers 1-3 with a fog density set. Disabled viewports with priority zero have ambient fog disabled (1.0). Don't think srally uses ambient fog
	// vf3 almost all viewports in all priority layers have ambient fog set (<1.0)
	// lost world is setting an ambient fog value every every viewport but has no density or fog start value set. Don't think lost world is using ambient fog

	// Let's pick the lowest fog ambient value from only the first priority layer
	// Check for fog density or a fog start value, otherwise the effect seems to be disabled (lost world)

	float fogAmbient = 1.0f;
	Node* nodePtr = nullptr;

	for (int i = 0; i < 4; i++) {

		bool hasPriority = false;

		for (auto& n : m_nodes) {

			auto& vp = n.viewport;

			if (vp.priority == i) {

				hasPriority = true;
				
				if (vp.scrollFog > 0.0f) {
					continue;
				}

				// if we don't have a fog density or fog start skip this viewport
				if (vp.fogDensity <= 0.0f && vp.fogStart <= 0.0f) {
					continue;
				}

				if (vp.fogAmbient < fogAmbient) {
					nodePtr = &n;
					fogAmbient = vp.fogAmbient;
				}
			}
		}

		if (nodePtr || hasPriority) {
			break;
		}

	}

	if (nodePtr) {
		auto& vp = nodePtr->viewport;
		float rgba[] = { 0.0f, 0.0f, 0.0f, 1.0f - fogAmbient };
		glViewport(vp.x, vp.y, vp.width, vp.height);
		m_r3dScrollFog.DrawScrollFog(rgba, 0.0f, 1.0f, vp.spotFogColor, vp.spotEllipse); // we assume spot light is not used
	}
}

bool CNew3D::RenderScene(int priority, bool renderOverlay)
{
	glActiveTexture(GL_TEXTURE0);
	m_textureBank[0].Bind();
	glActiveTexture(GL_TEXTURE1);
	m_textureBank[1].Bind();
	glActiveTexture(GL_TEXTURE2);
	m_textureBank[2].Bind();
	glActiveTexture(GL_TEXTURE3);
	m_textureBank[3].Bind();
	glActiveTexture(GL_TEXTURE4);
	m_textureBank[4].Bind();
	glActiveTexture(GL_TEXTURE5);
	m_textureBank[5].Bind();
	for (int i = 6; i < 18; i++) { glActiveTexture(GL_TEXTURE0 + i); m_textureBank[i].Bind(); }
	if (m_shadowMapDrawn || m_roofShadows) {
		glActiveTexture(GL_TEXTURE0 + R3DEffects::SHADOW_TEX_UNIT);
		glBindTexture(GL_TEXTURE_2D, m_effects.ShadowTexture());
	}
	glActiveTexture(GL_TEXTURE0);

	bool hasOverlay = false;		// (high priority polys)

	for (auto& n : m_nodes) {

		if (n.viewport.priority != priority || n.models.empty()) {
			continue;
		}

		CalcViewport(&n.viewport);
		glViewport(n.viewport.x, n.viewport.y, n.viewport.width, n.viewport.height);

		m_r3dShader.SetViewportUniforms(&n.viewport);
		const bool shadowed = m_shadowMapDrawn && !renderOverlay && R3DEffects::IsWorldViewport(n.viewport);
		m_r3dShader.SetShadow(shadowed ? g_r3dEffects.shadowStrength * (1.0f - 0.6f * m_effects.Mist()) : 0.0f, m_effects.ShadowMatrix(), m_effects.SunView());
		const bool roofed = m_roofShadows && !renderOverlay && R3DEffects::IsWorldViewport(n.viewport);
		m_r3dShader.SetRoof(roofed ? g_r3dEffects.shadowStrength : 0.0f, R3DEffects::RoofMargin(), R3DEffects::IsNight(), m_effects.RoofMatrix(), m_effects.UpView());

		// PRO-1000: layered polygons (decals) go after all non-layered geometry in the viewport, so they are
		// tested against the surface they sit on
		for (int layeredPass = 0; layeredPass < 2; layeredPass++) {

			for (auto& m : n.models) {

				bool matrixLoaded = false;

				if (m.meshes->empty()) {
					continue;
				}

				const bool person = (g_r3dEffects.Finish() || g_r3dEffects.wet || roofed) && g_spkEyeMat[16] != 0 && R3DEffects::IsPerson(m, g_spkEyeMat);

				for (auto& mesh : *m.meshes) {

					if (mesh.highPriority) {
						hasOverlay = true;
					}

					if (mesh.layered != (layeredPass == 1)) continue;
					if (mesh.highPriority != renderOverlay) continue;
					if (mesh.ovalShadow && shadowed && m_effects.HasShadow(m)) continue;	// the sun's shadow takes its place

					if (!matrixLoaded) {
						m_r3dShader.SetModelStates(&m);
						matrixLoaded = true;		// do this here to stop loading matrices we don't need. Ie when rendering non transparent etc
					}

					m_r3dShader.SetOvalShadow(mesh.ovalShadow && roofed);
					m_r3dShader.SetPaintedShadow(R3DEffects::PaintedShadow(mesh, shadowed));
					m_r3dShader.SetWaterMark(mesh.water ? 1.0f : m.shines ? 0.7f : m.lava ? 0.6f : person ? (m.scenery ? 0.35f : 0.2f) : m.scenery ? 0.5f : 0.0f);
					const bool slowed = mesh.flowing && g_r3dEffects.water;
					m_r3dShader.SetWaterFlow(slowed ? m_effects.FlowUV()[0] : 0.0f, slowed ? m_effects.FlowUV()[1] : 0.0f);
					m_r3dShader.SetMeshUniforms(&mesh);
					glDrawArrays(m_primType, mesh.vboOffset, mesh.vertexCount);
				}
			}
		}
	}

	return hasOverlay;
}

bool CNew3D::SkipLayer(int layer)
{
	for (const auto &n : m_nodes) {
		if (n.viewport.priority == layer) {
			if (!n.models.empty()) {
				return false;
			}
		}
	}

	return true;
}

void CNew3D::SetRenderStates()
{
	m_vbo.Bind(true);
	glBindVertexArray(m_vao);

	m_r3dShader.SetShader(true);

	glDepthFunc		(GL_GEQUAL);
	glEnable		(GL_DEPTH_TEST);
	glDepthMask		(GL_TRUE);
	glActiveTexture	(GL_TEXTURE0);
	glDisable		(GL_CULL_FACE);					// we'll emulate this in the shader		

	glEnable		(GL_STENCIL_TEST);
	glStencilMask	(0xFF);

	glBlendFunc		(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glDisable		(GL_BLEND);
}

void CNew3D::DisableRenderStates()
{
	m_vbo.Bind(false);
	glBindVertexArray(0);

	m_r3dShader.SetShader(false);

	glDisable(GL_STENCIL_TEST);
}

// 11/15 TexLog=1 (with texlog.txt): every 600 frames (6 times at most) one whole frame of the culling-node walk under
// a node that sets a costume texture offset (a player model: page 1 y < 256 = slots 0-2, y >= 512 = slots 3-7) goes
// to nodelog.txt - node address, its words 0 and 2, matrix, why it was skipped (discard bits / outside / LOD), and the
// models drawn. To see which part of 05-08's models is not drawn (Linda's skirt flaps).
static FILE *s_nodeLog = nullptr;
static bool s_nodeLogOn = false;
static unsigned s_nodeLogFrame = 0, s_nodeLogDone = 0;
static int s_nodeDepth = 0;
// 12/20 (owner: put Spikers Battle's characters on Spikeout's bones, first trial): partover/XXXXXX.bin replaces the
// VROM model at XXXXXX when it is cached - u32 0xFFFFFFFE, u32 triangle count, then per triangle i32 texture index and
// 3 x (x y z nx ny nz u v) floats; a file holding just u32 0 hides the model. The textures are partover/page.bin (a
// 2048x1024 sheet of Model 3 texels, put in texture bank 4) and partover/texinfo.bin (u32 n, n x i32 x y w h format).
// Lighting and the other mesh settings come from the original model. Kept as 25 floats per triangle (index first).
static std::unordered_map<UINT32, std::shared_ptr<std::vector<float>>> s_partOver;
static std::vector<std::pair<size_t, size_t>> s_pendingDyn;	// polygon-RAM models since the last ROM model (node, model)
static std::vector<UINT16> s_sbPage;
static std::vector<int> s_sbTexInfo;	// 5 ints per texture
static bool s_sbPageUploaded = false;
// 12/21 (owner: the new characters' clothes in the 8 colours too): partover/cpage.bin = 4 sheets (banks 6-9) of two 1024x1024
// cells, cell c = colour c; cinfo.bin = which textures are clothes and their place in a cell (spkrbtl_work/cos_build.py).
// The cell is chosen at draw time (Model::colour, R3DShader::SetMeshUniforms), so the cached meshes serve every player.
static std::vector<UINT16> s_sbClothes3;	// 12/29: Akemi's own model's textures, all of them, in the 8 colours (banks 14-17)
static int s_skinTexBase = -1;	// their first place in s_sbTexInfo
static std::vector<UINT16> s_sbClothes, s_sbClothes2;	// 12/22: 2 = the third set's own four sheets (banks 10-13): cpage2.bin, cinfo2.bin
static std::unordered_map<int, std::pair<int, int>> s_sbClothesAt;	// texture index -> x, y in a cell
static bool s_mapIconsOk = false;
static int s_mapIcons = 0;	// how many icons partover/mapicon.bin has
// 12/29 (owner: "the emulator has the Spikeout ROM, is there anything to extract?"): Akemi's textures are the enemy Akemi's, from the game's
// own CROM (bank 3): eight of 128 x 128 texels, two below each other and four side by side, each followed by its smaller sizes, in tiles of 8 x 8. The trousers are
// made in the 8 colours; red, blue and green are close to the game's own three. out: four sheets of two cells, 1024 x 1024 each
static const int s_akRect[21][4] = { { 448, 0, 64, 64 }, { 320, 0, 64, 128 }, { 256, 0, 64, 128 }, { 0, 128, 64, 128 }, { 384, 128, 64, 64 }, { 128, 64, 64, 64 }, { 0, 0, 128, 128 }, { 384, 192, 64, 64 }, { 192, 64, 32, 64 }, { 224, 64, 32, 64 }, { 64, 192, 64, 32 }, { 128, 128, 128, 64 }, { 128, 192, 128, 64 }, { 448, 128, 64, 128 }, { 64, 128, 64, 64 }, { 256, 128, 128, 128 }, { 64, 224, 64, 32 }, { 448, 64, 64, 64 }, { 384, 0, 64, 64 }, { 384, 96, 64, 32 }, { 128, 0, 128, 64 } };
static bool SBAkemiTextures(std::vector<UINT16> &out)
{
	static const int dec[16] = { 1, 0, 5, 4, 9, 8, 13, 12, 3, 2, 7, 6, 11, 10, 15, 14 };	// two rows of a tile (Real3D.cpp decode8x8)
	static const float kDye[8][4] = { { 0, .75f, 1.15f, 0 }, { .6f, .7f, 1.15f, 0 }, { 0, 0, 0, -1 }, { .135f, .8f, 1.7f, 0 }, { .92f, .5f, 1.7f, 0 }, { .76f, .6f, 1.25f, 0 }, { 0, .03f, .45f, 0 }, { .6f, .04f, 1.9f, .12f } };	// hue, saturation, value x, value + (-1: as it is)
	const UINT16 *src = (const UINT16 *) (g_sbCrom + 0x800000 + 0x1855504);
	std::vector<UINT16> raw(512 * 256);
	for (int s = 0; s < 8; s++, src += 0xAAA0 / 2)
		for (int t = 0; t < 16 * 16; t++)
			for (int i = 0; i < 64; i++)
				raw[(size_t) ((s & 1) * 128 + (t / 16) * 8 + i / 8) * 512 + (s >> 1) * 128 + (t % 16) * 8 + i % 8] = src[t * 64 + (i & ~15) + dec[i & 15]] & 0x7FFF;
	out.assign(2048 * 4096, 0);
	for (int c = 0; c < 8; c++)
		for (int y = 0; y < 256; y++)
			for (int x = 0; x < 512; x++)
			{
				UINT16 v = raw[(size_t) y * 512 + x];
				const bool trousers = (x >= 128 && x < 256 && y >= 128) || (x >= 256 && x < 384 && y < 128);
				const float r = (v >> 10 & 31) / 31.0f, g = (v >> 5 & 31) / 31.0f, b = (v & 31) / 31.0f, hi = std::max({ r, g, b }), lo = std::min({ r, g, b });
				if (trousers && kDye[c][3] >= 0 && hi > 0 && (hi - lo) / hi > .12f)
				{
					const float d = hi - lo, hue = (hi == r ? std::fmod((g - b) / d + 6.0f, 6.0f) : hi == g ? (b - r) / d + 2.0f : (r - g) / d + 4.0f) / 6.0f;
					if (hue > .12f && hue < .36f)
					{
						const float val = std::min(1.0f, kDye[c][3] + hi * kDye[c][2]);
						auto f = [&](float n) { const float k = std::fmod(n + kDye[c][0] * 6.0f, 6.0f); return (UINT16) ((val - val * kDye[c][1] * std::max(0.0f, std::min({ k, 4.0f - k, 1.0f }))) * 31.0f + .5f); };
						v = (UINT16) (f(5) << 10 | f(3) << 5 | f(1));
					}
				}
				out[(size_t) ((c >> 1) * 1024 + y) * 2048 + (c & 1) * 1024 + x] = v;
			}
	return true;
}
// 12/30 (owner: "put hell's cauldron in the middle of the arena"): its seven textures: the place in the texture memory where the opera has
// them, the size, where each lies in the CROM's banks, and its place here (in the 256 x 256 right of the arena's own)
static const struct { int tx, ty, w, h; UINT32 rom; int x, y; } s_kamaTex[] = { { 576, 256, 64, 128, 0x4D30938, 0, 0 }, { 512, 384, 32, 128, 0x4D38540, 64, 0 }, { 1536, 256, 32, 64, 0x4DB05B8, 96, 0 },
	{ 1568, 256, 32, 32, 0x4DB07B8, 96, 64 }, { 384, 384, 64, 64, 0x4D28530, 128, 0 }, { 448, 384, 64, 64, 0x4D28930, 192, 0 }, { 384, 320, 128, 32, 0x4D24528, 128, 64 } };
static void LoadSBTextures()
{
	static bool tried = false;
	if (tried) return;
	tried = true;
	if (Pak::Stream *f = SBFile("partover/page.bin"))
	{
		// 12/21: two sheets (2048x2048: y 1024-2047 is bank 5) since the 8 characters' textures do not fit one
		s_sbPage.assign(2048 * 2048, 0);
		const size_t got = fread(s_sbPage.data(), 2, s_sbPage.size(), f);
		if (got < 2048 * 1024) s_sbPage.clear();
		fclose(f);
		if (Pak::Stream *g = s_sbPage.empty() ? nullptr : SBFile("partover/mapicon.bin"))	// 12/22
		{
			std::vector<UINT16> ic(16 * 32 * 32);	// 12/22: 8 (4-7 the third set); an older file's 4 still serve
			const size_t got = fread(ic.data(), 2, ic.size(), g);
			if (got >= 4 * 32 * 32)
			{
				s_mapIcons = (int) (got / (32 * 32));
				for (int b = 0; b < s_mapIcons && b < 16; b++) for (int j = 0; j < 32; j++) memcpy(&s_sbPage[(size_t) (1984 + j) * 2048 + b * 32], &ic[(size_t) (b * 32 + j) * 32], 64);
				s_mapIconsOk = true;
			}
			fclose(g);
		}
	}
	if (Pak::Stream *f = SBFile("partover/texinfo.bin"))
	{
		unsigned n = 0;
		if (fread(&n, 4, 1, f) == 1 && n < 1024)
		{
			s_sbTexInfo.resize(n * 5);
			if (fread(s_sbTexInfo.data(), 4, n * 5, f) != n * 5) s_sbTexInfo.clear();
		}
		fclose(f);
	}
	if (Pak::Stream *f = SBFile("partover/cpage.bin"))
	{
		s_sbClothes.resize(2048 * 4096);
		if (fread(s_sbClothes.data(), 2, s_sbClothes.size(), f) != s_sbClothes.size()) s_sbClothes.clear();
		fclose(f);
	}
	if (Pak::Stream *f = s_sbClothes.empty() ? nullptr : SBFile("partover/cinfo.bin"))
	{
		unsigned n = 0; int e[3];
		if (fread(&n, 4, 1, f) == 1)
			for (unsigned i = 0; i < n && i < 256 && fread(e, 4, 3, f) == 3; i++) s_sbClothesAt[e[0]] = { e[1], e[2] };
		fclose(f);
	}
	if (Pak::Stream *f = SBFile("partover/cpage2.bin"))
	{
		s_sbClothes2.resize(2048 * 4096);
		if (fread(s_sbClothes2.data(), 2, s_sbClothes2.size(), f) != s_sbClothes2.size()) s_sbClothes2.clear();
		fclose(f);
	}
	if (Pak::Stream *f = s_sbClothes2.empty() ? nullptr : SBFile("partover/cinfo2.bin"))
	{
		unsigned n = 0; int e[3];
		if (fread(&n, 4, 1, f) == 1)
			for (unsigned i = 0; i < n && i < 256 && fread(e, 4, 3, f) == 3; i++) s_sbClothesAt[e[0]] = { e[1], e[2] + 1024 };	// y >= 1024: the second group
		fclose(f);
	}
	if (g_sbCrom && SBAkemiTextures(s_sbClothes3))
	{
		s_skinTexBase = (int) (s_sbTexInfo.size() / 5);
		for (const auto &a : s_akRect) { s_sbClothesAt[(int) (s_sbTexInfo.size() / 5)] = { a[0], a[1] + 2048 }; for (int v : { a[0], a[1], a[2], a[3], 0 }) s_sbTexInfo.push_back(v); }
	}
	if (g_arena.ok)	// 12/23: the arena's textures in the free part of the sheet (y 1728-1983)
	{
		if (s_sbPage.empty()) s_sbPage.assign(2048 * 2048, 0);
		s_arenaTexBase = (int) (s_sbTexInfo.size() / 5);
		const int S = g_arena.texSize;
		for (int t = 0; t < g_arena.texN; t++)
		{
			for (int j = 0; j < S; j++) memcpy(&s_sbPage[(size_t) (1728 + j) * 2048 + t * S], &g_arena.tex[((size_t) t * S + j) * S], S * 2);
			for (int v : { t * S, 1728, S, S, 0 }) s_sbTexInfo.push_back(v);
		}
	}
	if (g_arena.ok && g_arena.kama && g_sbCrom)
		for (const auto &k : s_kamaTex)	// 12/30: hell's cauldron: tiles of 8 x 8, 16 in a row, from the game's own CROM
			for (int y = 0; y < k.h; y++) for (int x = 0; x < k.w; x++)
			{
				static const int dec[16] = { 1, 0, 5, 4, 9, 8, 13, 12, 3, 2, 7, 6, 11, 10, 15, 14 };	// two rows of a tile (Real3D.cpp decode8x8)
				const int i = (y & 7) * 8 + (x & 7);
				s_sbPage[(size_t) (1728 + k.y + y) * 2048 + 1792 + k.x + x] = *(const UINT16 *) (g_sbCrom + 0x800000 + k.rom + (y >> 3) * 0x800 + (x >> 3) * 0x80 + ((i & ~15) + dec[i & 15]) * 2);
			}
	fprintf(stderr, "partover textures: page %s, %u entries, %u clothes\n", s_sbPage.empty() ? "none" : "loaded", (unsigned)(s_sbTexInfo.size() / 5), (unsigned) s_sbClothesAt.size()); fflush(stderr);
}
static const std::vector<float> *s_partOverCur = nullptr;
struct SBTaken { int rect[4]; std::vector<FVertex> v; };
static std::vector<SBTaken> *s_akTake = nullptr;	// CacheModel gives a model's polygons here instead of making it
// 12/22 (owner: a new character's icon on the mini map was the old one's): in link play the others stand on the map as small
// tinted faces, one VROM model per body (0x58D0E0 + 0x2A x body). A Spikers Battle player's is drawn from partover/mapicon.bin
// (4 x 32 x 32 T1RGB5, pasted into our sheet at y 1984) with the same frame and tint.
static int s_mapIcon = -1;	// while such a model is being cached: its body
static bool MapIconsReady() { LoadSBTextures(); return s_mapIconsOk; }
static int s_mapDrawn = 0;	// the slots whose icon this frame has already
static int MapIconSlot(int body)
{
	for (int k = 7; k >= 0; k--)	// the game draws them from the last slot to the first
		if (k != g_sbSelf && g_sbBody[k] == body && !(s_mapDrawn >> k & 1)) { s_mapDrawn |= 1 << k; return k; }
	return -1;
}
// 12/22 (owner: 6 x 2, four more): the sets - 0 partover/base (the bodies' own), 1 partover (the second four), 2 partover/v2 (Shenlong Rudolf Raphael Kitty)
// 3 partover/v3 (12/22: Champ Tsuka Bullet Clay)
static int SBV(int v) { return v == 4 ? 4 : v == 3 ? 3 : v == 2 ? 2 : v ? 1 : 0; }
static const char *SBDirOf(int v) { return v == 4 ? "partover/v4/" : v == 3 ? "partover/v3/" : v == 2 ? "partover/v2/" : v ? "partover/" : "partover/base/"; }
static std::string SBPath(int v, const char *f) { return std::string(SBDirOf(v)) + f; }
static UINT32 SBKey(UINT32 addr, int v) { return addr | (v == 4 ? 0x20000000u : v == 3 ? 0xC0000000u : v == 2 ? 0x80000000u : v ? 0u : 0x40000000u); }
// 12/20 (owner: 8 characters, link play too): the override is drawn only for a player whose slot chose Spikers Battle
// (Model3.cpp g_sbSlot; on the select screen g_sbSelect for every character there). The slot is told by the node's
// texture offset: slot s's costume place minus slot 0's (Real3D.cpp g_spkSlotTex; the page as a toggle).
static int SBSlotOfNode(int tx, int ty, int page)
{
	const bool haveTable = g_spkSlotTex[1][1] != 0 || g_spkSlotTex[1][2] != 0;
	if (!haveTable) return (tx == 0 && ty == 0 && page == 0) ? 0 : -1;
	for (int s = 0; s < 8; s++)
		if (tx == g_spkSlotTex[s][1] - g_spkSlotTex[0][1] && ty == g_spkSlotTex[s][2] - g_spkSlotTex[0][2] && page == (g_spkSlotTex[s][0] ^ g_spkSlotTex[0][0]))
			return s;
	return -1;
}
// 12/21 (owner: Spike, White, Linda and Tenshin become their Spikers Battle selves too): which set a player's node takes -
// 1 = the new character (partover/XXXXXX.bin), 0 = the body's own Spikers Battle self (partover/base/XXXXXX.bin), -1 none
static int SBVariant(int tx, int ty, int page)
{
	const int s = SBSlotOfNode(tx, ty, page);
	if (s < 0) return -1;
	if (g_sbSelect >= 0) return g_sbSelect;	// 12/22: 2 = the third set (partover/v2)
	return g_sbSlot[s];
}
static const std::vector<float> *FindPartOver(UINT32 addr, int variant = 1);
// 12/21 (owner: port Spikers Battle's own way of drawing the joints): SB keeps its parts rigid but welds the joints every
// frame (SB code 0x0C04FD20): for each record, n listed vertices of part B are set to part A's listed vertices as A is
// placed (rel = inverse(B's matrix) * A's matrix; position and normal), in the records' order, so a weld can use an
// earlier one. partover[/base]/sbweld.bin (spkrbtl_work/export8.py): 'SBW1', u32 n parts (u32 addr, u32 name | body << 8),
// u32 n records (u32 body, name A, name B, n, n x u32 byte offset in A, n x u32 byte offset in B); XXXXXX.vof: 'VOF1',
// u32 n, then per triangle vertex of XXXXXX.bin its Spikers Battle vertex (byte offset in the part, -1 none).
struct SBWeldRec { int body = 0, a = 0, b = 0; std::vector<UINT32> src, dst; };
struct SBWeldSet { bool loaded = false; std::unordered_map<UINT32, UINT32> part; std::vector<SBWeldRec> recs; };
static SBWeldSet s_sbWeld[5];
static const SBWeldSet &SBWeldData(int variant)
{
	SBWeldSet &w = s_sbWeld[SBV(variant)];
	if (w.loaded) return w;
	w.loaded = true;
	Pak::Stream *f = SBFile(SBPath(variant, "sbweld.bin").c_str());
	if (!f) return w;
	UINT32 h[2] = {};
	bool ok = fread(h, 4, 2, f) == 2 && h[0] == 0x31574253 && h[1] < 10000;
	for (UINT32 i = 0; ok && i < h[1]; i++)
	{
		UINT32 e[2];
		if (fread(e, 4, 2, f) != 2) ok = false;
		else w.part[e[0]] = e[1];
	}
	UINT32 nr = 0;
	if (ok && (fread(&nr, 4, 1, f) != 1 || nr > 1000)) ok = false;
	for (UINT32 i = 0; ok && i < nr; i++)
	{
		UINT32 r[4];
		if (fread(r, 4, 4, f) != 4 || r[3] > 64) { ok = false; break; }
		SBWeldRec rec;
		rec.body = (int)r[0]; rec.a = (int)r[1]; rec.b = (int)r[2];
		rec.src.resize(r[3]); rec.dst.resize(r[3]);
		if (r[3] && (fread(rec.src.data(), 4, r[3], f) != r[3] || fread(rec.dst.data(), 4, r[3], f) != r[3])) { ok = false; break; }
		w.recs.push_back(std::move(rec));
	}
	fclose(f);
	if (!ok) { w.part.clear(); w.recs.clear(); }
	fprintf(stderr, "sbweld %s: %u parts, %u welds\n", SBDirOf(variant), (unsigned)w.part.size(), (unsigned)w.recs.size()); fflush(stderr);
	return w;
}
static std::unordered_map<UINT32, std::shared_ptr<std::vector<int>>> s_sbVof;
static const std::vector<int> *FindVof(UINT32 addr, int variant)
{
	const UINT32 key = SBKey(addr, variant);
	auto it = s_sbVof.find(key);
	if (it == s_sbVof.end())
	{
		std::shared_ptr<std::vector<int>> v;
		char name[64];
		sprintf(name, "%s%06X.vof", SBDirOf(variant), addr);
		if (Pak::Stream *f = SBFile(name))
		{
			UINT32 h[2] = {};
			if (fread(h, 4, 2, f) == 2 && h[0] == 0x31464F56 && h[1] < 300000)
			{
				v = std::make_shared<std::vector<int>>(h[1]);
				if (fread(v->data(), 4, h[1], f) != h[1]) v.reset();
			}
			fclose(f);
		}
		it = s_sbVof.emplace(key, v).first;
	}
	return it->second.get();
}
struct SBDrawn { size_t node, model; UINT32 addr; int variant, slot; const UINT32 *data; };
static std::vector<SBDrawn> s_sbDrawn;	// this frame's Spikers Battle parts
static bool Invert4(const float *m, float *o)	// column-major 4x4
{
	float inv[16];
	inv[0] = m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
	inv[4] = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
	inv[8] = m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
	inv[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
	inv[1] = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
	inv[5] = m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
	inv[9] = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
	inv[13] = m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
	inv[2] = m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
	inv[6] = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
	inv[10] = m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
	inv[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];
	inv[3] = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
	inv[7] = m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
	inv[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11] - m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
	inv[15] = m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10] + m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];
	const float det = m[0]*inv[0] + m[1]*inv[4] + m[2]*inv[8] + m[3]*inv[12];
	if (std::fabs(det) < 1e-20f) return false;
	for (int i = 0; i < 16; i++) o[i] = inv[i] / det;
	return true;
}
static const std::vector<float> *FindPartOver(UINT32 addr, int variant)
{
	const UINT32 key = SBKey(addr, variant);
	auto it = s_partOver.find(key);
	if (it == s_partOver.end())
	{
		std::shared_ptr<std::vector<float>> v;
		char name[64];
		sprintf(name, "%s%06X.bin", SBDirOf(variant), addr);
		if (Pak::Stream *f = SBFile(name))
		{
			unsigned n = 0;
			if (fread(&n, 4, 1, f) == 1)
			{
				if (n == 0xFFFFFFFEu)
				{
					if (fread(&n, 4, 1, f) == 1 && n < 100000)
					{
						v = std::make_shared<std::vector<float>>(n * 25);
						for (unsigned k = 0; v && k < n; k++)
						{
							int tex = -1;
							float *dst = v->data() + k * 25;
							if (fread(&tex, 4, 1, f) != 1 || fread(dst + 1, sizeof(float), 24, f) != 24) v.reset();
							else dst[0] = (float)tex;
						}
					}
				}
				else if (n < 100000)	// first-trial format: no texture, no uv
				{
					v = std::make_shared<std::vector<float>>(n * 25);
					for (unsigned k = 0; v && k < n; k++)
					{
						float *dst = v->data() + k * 25;
						dst[0] = -1.0f;
						for (int j = 0; j < 3 && v; j++)
						{
							if (fread(dst + 1 + j * 8, sizeof(float), 6, f) != 6) v.reset();
							else dst[1 + j * 8 + 6] = dst[1 + j * 8 + 7] = 0.0f;
						}
					}
				}
			}
			fclose(f);
		}
		if (v) { fprintf(stderr, "partover %06X: %u triangles\n", addr, (unsigned)(v->size() / 25)); fflush(stderr); }
		it = s_partOver.emplace(key, v).first;
	}
	return it->second.get();
}

static bool NodeLogSlotOffset(int tx, int ty, int page)
{
#ifdef PONMI_DEV
	(void) tx; (void) ty; (void) page; return true;	// 12/20: every model
#else
	(void) tx;
	return (page == 1 && ty < 256) || ty >= 512;
#endif
}

void CNew3D::DrawFrame(bool los)
{
	// Our frame: cleared (with the translucent marker), then the fog layers if any, which only write the colour
	m_r3dFrameBuffers.Bind(true);
	glClear(GL_COLOR_BUFFER_BIT);
	m_r3dFrameBuffers.Bind(false);

	DrawAmbientFog();
	DrawScrollFog();								// fog layer if applicable must be drawn here

	// As the Real3D: every polygon in one pass, in the game's order. Translucent pixels are drawn on their layer's
	// half of a checkerboard (see WriteOutputs() in R3DShaderCommon.h) and blended with their neighbours by Draw()
	m_r3dFrameBuffers.Bind(true);

	for (int pri = 0; pri <= 3; pri++) {

		if (SkipLayer(pri)) continue;

		for (int i = 0; i < 2; i++) {

			bool renderOverlay = (i == 1);

			SetRenderStates();

			glClearDepth(0.0);
			glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

			bool hasOverlay = RenderScene(pri, renderOverlay);

			if (!renderOverlay && los) {
				ProcessLos(pri);
			}

			DisableRenderStates();

			// ambient occlusion on the world, while its depth is still there, and bloom, before the 3D HUD is drawn
			if (pri == 0 && !renderOverlay && (g_r3dEffects.ao || g_r3dEffects.bloom || g_r3dEffects.water || g_r3dEffects.lights || g_r3dEffects.wet || g_r3dEffects.Finish()) && s_worldNode >= 0) {
				for (const auto& n : m_nodes) {
					if (R3DEffects::IsWorldViewport(n.viewport) && !n.models.empty()) {
						if (g_r3dEffects.ao) {
							m_effects.DrawAO(m_r3dFrameBuffers.ColourTexture(), m_r3dFrameBuffers.DepthTexture(), m_r3dFrameBuffers.Width(), m_r3dFrameBuffers.Height(), n.viewport);
						}
						if (g_r3dEffects.lights && g_spkEyeMat[16] != 0) {
							m_effects.DrawLights(m_r3dFrameBuffers.ColourTexture(), m_r3dFrameBuffers.MarkTexture(), m_r3dFrameBuffers.DepthTexture(), m_r3dFrameBuffers.Width(), m_r3dFrameBuffers.Height(), n.viewport, g_spkEyeMat);
						}
						const float seconds = (float)(m_effectFrame % 216000) / 60.0f;
						if (g_r3dEffects.wet && g_spkEyeMat[16] != 0 && R3DEffects::HasWetFloor()) {
							m_effects.DrawWater(m_r3dFrameBuffers.ColourTexture(), m_r3dFrameBuffers.MarkTexture(), m_r3dFrameBuffers.DepthTexture(), m_aaTarget,
								m_r3dFrameBuffers.Width(), m_r3dFrameBuffers.Height(), n.viewport, g_spkEyeMat, seconds, true);
						}
						if (g_r3dEffects.water && g_spkEyeMat[16] != 0) {
							const Viewport *water = nullptr;		// the world can be in several nodes: whichever has the water
							for (const auto& w : m_nodes) {
								if (!R3DEffects::IsWorldViewport(w.viewport)) {
									continue;
								}
								for (const auto& m : w.models) {
									for (const auto& mesh : *m.meshes) {
										if (mesh.water) {
											water = &w.viewport;
										}
									}
								}
							}
							if (water) {
								m_effects.DrawWater(m_r3dFrameBuffers.ColourTexture(), m_r3dFrameBuffers.MarkTexture(), m_r3dFrameBuffers.DepthTexture(), m_aaTarget,
									m_r3dFrameBuffers.Width(), m_r3dFrameBuffers.Height(), *water, g_spkEyeMat, seconds);
							}
						}
						if (g_r3dEffects.bloom) {
							m_effects.DrawBloom(m_r3dFrameBuffers.ColourTexture(), m_r3dFrameBuffers.MarkTexture(), m_r3dFrameBuffers.DepthTexture(), m_r3dFrameBuffers.Width(), m_r3dFrameBuffers.Height(), n.viewport);
						}
						if (g_r3dEffects.Finish() && g_spkEyeMat[16] != 0) {
							m_effects.DrawFinish(m_r3dFrameBuffers.ColourTexture(), m_r3dFrameBuffers.MarkTexture(), m_r3dFrameBuffers.DepthTexture(), m_aaTarget,
								m_r3dFrameBuffers.Width(), m_r3dFrameBuffers.Height(), n.viewport, g_spkEyeMat, seconds);
						}
						m_r3dFrameBuffers.Bind(true);
						break;
					}
				}
			}

			if (!hasOverlay) break;								// no high priority polys
		}
	}
}

void CNew3D::RenderFrame(void)
{
	{

		s_nodeLogFrame++;
#ifdef PONMI_DEV
		s_nodeLogOn = ::g_texLog && s_nodeLogDone < 200 && (s_nodeLogFrame % 120) == 60;	// 12/20: more frames for the part dump
#else
		s_nodeLogOn = ::g_texLog && s_nodeLogDone < 6 && (s_nodeLogFrame % 600) == 300;
#endif
		if (s_nodeLogOn)
		{
			if (!s_nodeLog) s_nodeLog = fopen("nodelog.txt", "w");
			if (!s_nodeLog) s_nodeLogOn = false;
			else { fprintf(s_nodeLog, "=== frame %u\n", s_nodeLogFrame); s_nodeLogDone++; }
		}
		s_nodeDepth = 0;
	}
	{
		std::lock_guard<std::mutex> guard(m_losMutex);
		std::swap(m_losBack, m_losFront);
		for (int i = 0; i < 4; i++) {
			m_losBack->value[i] = 0;
		}
	}

	// release any resources from last frame
	m_polyBufferRam.clear();		// clear dynamic model memory buffer
	m_roofModels.clear();
	s_beside = false;
	m_nodes.clear();				// memory will grow during the object life time, that's fine, no need to shrink to fit
	s_pendingDyn.clear();
	s_sbDrawn.clear();
	s_worldNode = -1;
	m_modelMat.Release();			// would hope we wouldn't need this but no harm in checking
	m_nodeAttribs.Reset();

	if (m_blockCulling && !m_noWhiteFlash)		// block culling disables 3D rendering
	{
		if (m_aaTarget) {
			glBindFramebuffer(GL_FRAMEBUFFER, m_aaTarget);		// if we have an AA target draw to it instead of the default back buffer
		}

		// clear screen to white
		glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		
		if (m_aaTarget) {
			glBindFramebuffer(GL_FRAMEBUFFER, 0);
		}

		return;
	}

	RenderViewport(0x800000);						// build model structure
	SBWeldPass();
	ArenaPass();
	HalveMap();
	if (g_satView.on && g_satView.vpLog)		// 11/20 satellite: which viewport is which (satvp.txt)
	{
		static FILE* f = fopen("satvp.txt", "w");
		static unsigned frame = 0;
		if (f && (++frame % 300) == 0)
		{
			fprintf(f, "=== frame %u inGame=%d\n", frame, (int)g_satView.inGame);
			for (const auto& n : m_nodes)
			{
				const Viewport& v = n.viewport;
				fprintf(f, "  vp#%u pri%d sel%d  x%.0f y%.0f w%.0f h%.0f  models=%u  L%.3f R%.3f B%.3f T%.3f\n", (unsigned)v.number, v.priority, v.select,
					v.vpX, v.vpY, v.vpWidth, v.vpHeight, (unsigned)n.models.size(), v.angle_left, v.angle_right, v.angle_bottom, v.angle_top);
			}
			fflush(f);
		}
	}
	
	const bool effects = g_r3dEffects.shadows || g_r3dEffects.ao || g_r3dEffects.bloom || g_r3dEffects.water || g_r3dEffects.lights || g_r3dEffects.wet || g_r3dEffects.Finish();
	if (effects) {
		m_effects.BeginFrame();
	}

	m_vbo.Bind(true);
	m_vbo.BufferSubData(MAX_ROM_VERTS*sizeof(FVertex), m_polyBufferRam.size()*sizeof(FVertex), m_polyBufferRam.data());	// upload all the dynamic data to GPU in one go

	if (!m_polyBufferRom.empty()) {

		// sync rom memory with vbo
		int romBytes	= (int)(m_polyBufferRom.size() * sizeof(FVertex));
		int vboBytes	= m_vbo.GetSize();
		int size		= romBytes - vboBytes;

		if (size) {
			//check we haven't blown up the memory buffers
			//we will lose rom models for 1 frame if this happens, not the end of the world, as probably won't ever happen anyway
			if (m_polyBufferRom.size() >= MAX_ROM_VERTS) {
				m_polyBufferRom.clear();
				m_romMap.clear();
				m_vbo.Reset();
			}
			else {
				m_vbo.AppendData(size, &m_polyBufferRom[vboBytes / sizeof(FVertex)]);
			}
		}
	}

	m_effectFrame++;

	// the sun's shadows (R3DEffects.h): the map, before the scene that looks into it
	m_shadowMapDrawn = false;
	if (g_r3dEffects.shadows || g_r3dEffects.Finish()) {
		m_effects.UpdateMist(m_nodes, g_spkEyeMat[16] != 0 && IsRaining());
	}
	if (g_r3dEffects.shadows && g_r3dEffects.shadowStrength > 0.0f && g_spkEyeMat[16] != 0 && !R3DEffects::IsNight()) {
		m_vbo.Bind(true);
		m_shadowMapDrawn = m_effects.DrawShadowMap(m_nodes, m_roofModels, s_worldNode, g_spkEyeMat, m_numPolyVerts == 4);
	}

	m_roofShadows = false;
	if (g_spkEyeMat[16] != 0 && s_worldNode >= 0 && R3DEffects::NeedsRoofMap()) {
		const bool below = g_r3dEffects.shadows && g_r3dEffects.shadowStrength > 0.0f;
		m_vbo.Bind(true);
		m_effects.DrawRoofMap(m_nodes, m_roofModels, g_spkEyeMat, m_numPolyVerts == 4, below);
		m_roofShadows = below && m_effects.RoofShadows();
	}
	if (g_r3dEffects.water && g_spkEyeMat[16] != 0) {
		m_effects.UpdateFlow(m_nodes, g_spkEyeMat, m_effectFrame);
	}
	if ((g_r3dEffects.lights || g_r3dEffects.haze) && g_spkEyeMat[16] != 0) {
		m_effects.FindScenery(m_nodes, g_spkEyeMat, m_effectFrame);
	}

	const bool demo = effects && g_r3dEffects.demo;
	if (demo) {
		// the right half of the picture, without the effects
		const R3DEffectSettings settings = g_r3dEffects;
		const bool shadowMap = m_shadowMapDrawn, roofShadows = m_roofShadows;
		R3DEffectSettings none;
		none.stage = settings.stage;
		none.area = settings.area;
		g_r3dEffects = none;
		m_shadowMapDrawn = m_roofShadows = false;
		DrawFrame(false);
		m_effects.SaveHalf(m_r3dFrameBuffers.ColourTexture(), m_r3dFrameBuffers.MarkTexture(), m_aaTarget, m_r3dFrameBuffers.Width(), m_r3dFrameBuffers.Height());
		glDisable(GL_DEPTH_TEST);
		g_r3dEffects = settings;
		m_shadowMapDrawn = shadowMap;
		m_roofShadows = roofShadows;
	}

	DrawFrame(true);

	if (demo) {
		m_effects.RestoreHalf(m_r3dFrameBuffers.ColourTexture(), m_r3dFrameBuffers.MarkTexture(), m_aaTarget, m_r3dFrameBuffers.Width(), m_r3dFrameBuffers.Height());
	}

	m_r3dFrameBuffers.Unbind();

	if (m_aaTarget) {
		glBindFramebuffer(GL_FRAMEBUFFER, m_aaTarget);			// if we have an AA target draw to it instead of the default back buffer
	}

	m_r3dFrameBuffers.Draw();
	if (demo) {
		m_effects.DrawDivider(m_r3dFrameBuffers.Width(), m_r3dFrameBuffers.Height());
	}

	if (m_aaTarget) {
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
	}
}

void CNew3D::BeginFrame(void)
{
}

void CNew3D::EndFrame(void)
{
}

/******************************************************************************
Real3D Address Translation

Functions that interpret word-granular Real3D addresses and return pointers.
******************************************************************************/

// Translates 24-bit culling RAM addresses
const UINT32* CNew3D::TranslateCullingAddress(UINT32 addr)
{
	addr &= 0x00FFFFFF;	// caller should have done this already

	if ((addr >= 0x800000) && (addr < 0x840000)) {
		return &m_cullingRAMHi[addr & 0x3FFFF];
	}
	else if (addr < 0x100000) {
		return &m_cullingRAMLo[addr];
	}

	return nullptr;
}

// Translates model references
const UINT32* CNew3D::TranslateModelAddress(UINT32 modelAddr)
{
	modelAddr &= 0x00FFFFFF;	// caller should have done this already

	if (modelAddr < 0x100000) {
		return &m_polyRAM[modelAddr];
	}
	else {
		return &m_vrom[modelAddr];
	}
}

// 11/26 (owner: the life-up cross to green): ini ModelColorLog = 1 (set by Model3.cpp) -> modellog.txt: every model
// address the first time it is drawn, with its polygons: how many, textured, and each different colour (r g b,
// "i" = colour table index instead). Debug only.
} bool g_modelColorLog = false; namespace New3D {   // global (Model3.cpp sets it)
static void ModelColorLog(UINT32 addr, const UINT32 *data, const UINT32 *polyRAM, UINT32 colorTableAddr, int offX, int offY, int page)
{
	static std::unordered_map<UINT32, bool> seen;
	static FILE *f = nullptr;
	if (!data || seen.count(addr)) return;
	seen[addr] = true;
	if (!f) f = fopen("modellog.txt", "w");
	if (!f) return;
	PolyHeader ph(const_cast<UINT32*>(data));
	int n = 0, tex = 0;
	std::unordered_map<UINT32, int> cols;
	std::unordered_map<UINT64, int> rects;
	do {
		if (ph.header[6] == 0) break;
		n++;
		const bool t = ph.TexEnabled();
		if (t) tex++;
		UINT32 c;
		if (ph.PolyColor()) c = (ph.header[4] >> 8) & 0xFFFFFF;
		else c = 0x80000000u | (UINT32)ph.ColorIndex();
		cols[c | (t ? 0x40000000u : 0)]++;
		if (t) rects[((UINT64)ph.X() << 48) | ((UINT64)ph.Y() << 32) | ((UINT64)ph.TexWidth() << 20) | ((UINT64)ph.TexHeight() << 8) | ((UINT64)ph.Page() << 4) | (UINT64)ph.TexFormat()]++;
	} while (ph.NextPoly() && n < 4096);
	fprintf(f, "%06X polys=%d textured=%d nodeoff=%d,%d p%d", addr, n, tex, offX, offY, page);
	for (auto &kv : rects)
		fprintf(f, " tex(x%u y%u %ux%u p%u fmt%u)*%d", (unsigned)(kv.first >> 48), (unsigned)((kv.first >> 32) & 0xFFFF),
			(unsigned)((kv.first >> 20) & 0xFFF), (unsigned)((kv.first >> 8) & 0xFFF), (unsigned)((kv.first >> 4) & 0xF), (unsigned)(kv.first & 0xF), kv.second);
	for (auto &kv : cols) {
		if (kv.first & 0x80000000u) fprintf(f, " i%03X%s*%d", kv.first & 0xFFF, (kv.first & 0x40000000u) ? "t" : "", kv.second);
		else fprintf(f, " %02X%02X%02X%s*%d", (kv.first >> 16) & 0xFF, (kv.first >> 8) & 0xFF, kv.first & 0xFF, (kv.first & 0x40000000u) ? "t" : "", kv.second);
	}
	fprintf(f, "\n");
	fflush(f);
}

const UINT32* CNew3D::ModelMemoryEnd(const UINT32* data) const
{
	if (data >= m_vrom && data < m_vrom + 0x1000000) {
		return m_vrom + 0x1000000;			// VROM buffer: 64 MB (PRO-1000: the whole 64 MB polygon memory)
	}

	return m_polyRAM + 0x100000;			// polygon RAM: 1M words
}

static bool s_mapVp = false;	// the 3D HUD's viewport is being built (priority 3)
void CNew3D::UploadSBTextures()
{
	if (!s_sbPageUploaded)
	{
		LoadSBTextures();
		s_sbPageUploaded = true;
		if (!s_sbPage.empty())
		{
			for (int b = 0; b < 2; b++)
			{
				const UINT16 *sheet = s_sbPage.data() + b * 2048 * 1024;
				m_textureBank[4 + b].AttachMemory(sheet);
				m_textureBank[4 + b].AttachMipMemory(sheet);	// marks it: reduced levels are made from level 0
				m_textureBank[4 + b].UploadTextures(0, 0, 0, 2048, 1024);
				m_textureBank[4 + b].UploadMipsFromLevel0();
			}
		}
		for (int b = 0; b < 4 && !s_sbClothes.empty(); b++)
		{
			const UINT16 *sheet = s_sbClothes.data() + b * 2048 * 1024;
			m_textureBank[6 + b].AttachMemory(sheet);
			m_textureBank[6 + b].AttachMipMemory(sheet);
			m_textureBank[6 + b].UploadTextures(0, 0, 0, 2048, 1024);
			m_textureBank[6 + b].UploadMipsFromLevel0();
		}
		for (int b = 0; b < 4 && !s_sbClothes2.empty(); b++)
		{
			const UINT16 *sheet = s_sbClothes2.data() + b * 2048 * 1024;
			m_textureBank[10 + b].AttachMemory(sheet);
			m_textureBank[10 + b].AttachMipMemory(sheet);
			m_textureBank[10 + b].UploadTextures(0, 0, 0, 2048, 1024);
			m_textureBank[10 + b].UploadMipsFromLevel0();
		}
		for (int b = 0; b < 4 && !s_sbClothes3.empty(); b++)
		{
			const UINT16 *sheet = s_sbClothes3.data() + b * 2048 * 1024;
			m_textureBank[14 + b].AttachMemory(sheet);
			m_textureBank[14 + b].AttachMipMemory(sheet);
			m_textureBank[14 + b].UploadTextures(0, 0, 0, 2048, 1024);
			m_textureBank[14 + b].UploadMipsFromLevel0();
		}
	}
}

// 12/23 Arena: a model's place in the world (the main world's camera taken off). True: a piece of the scenery near the arena.
static bool ArenaPiece(UINT32 modelAddr, const float *m, float *off)
{
	const float *e = g_spkEyeMat;
	float inv[16];
	if (e[16] == 0 || !Invert4(e, inv)) return false;
	for (int i = 0; i < 3; i++) off[i] = inv[i] * m[12] + inv[4 + i] * m[13] + inv[8 + i] * m[14] + inv[12 + i];
	bool same = true;
	for (int c = 0; c < 3; c++) for (int i = 0; i < 3; i++) if (std::fabs(m[c * 4 + i] - e[c * 4 + i]) > 1e-4f) same = false;
	const float *b = g_arena.cut;
	static FILE *f = DevEnv("PONMI_ARENALOG") ? fopen("arenalog.txt", "w") : nullptr;	// what else stands in the building
	if (f && off[0] > b[0] && off[0] < b[3] && off[2] > b[2] && off[2] < b[5])
	{
		static std::map<UINT32, int> seen;
		if (!seen[modelAddr]++) { fprintf(f, "%u %06X %s %.2f %.2f %.2f\n", g_ppcTraceFrame, modelAddr, same ? "piece" : "object", off[0], off[1], off[2]); fflush(f); }
	}
	if (f && same && !(off[0] > b[0] && off[0] < b[3] && off[2] > b[2] && off[2] < b[5]))
	{
		static std::map<UINT32, int> seen;
		if (!seen[modelAddr]++) { fprintf(f, "%u %06X outside %.2f %.2f %.2f\n", g_ppcTraceFrame, modelAddr, off[0], off[1], off[2]); fflush(f); }
	}
	if (modelAddr >= 0x6E5000 && modelAddr < 0x6E6000) return false;	// the way out's door stays
	return same && off[0] > b[0] - 16 && off[0] < b[3] + 16 && off[2] > b[2] - 16 && off[2] < b[5] + 16;
}
// the arena itself: one more model in the main world, placed by its camera
void CNew3D::ArenaPass()
{
	if (!g_arenaNow || s_worldNode < 0 || (size_t) s_worldNode >= m_nodes.size() || g_spkEyeMat[16] == 0) return;
	{
		static FILE *f = DevEnv("PONMI_ARENALOG") ? fopen("arenavp.txt", "w") : nullptr;
		static int n = 0;
		if (f && s_arenaPieces.size() > 20 && ++n > 300 && n < 330)
		{
			fprintf(f, "== %u world %d\n", g_ppcTraceFrame, s_worldNode);
			for (size_t i = 0; i < m_nodes.size(); i++)
			{
				const Viewport &v = m_nodes[i].viewport;
				int cut = 0; for (int c : s_arenaPieces) if (c == (int) i) cut++;
				fprintf(f, "  %d pri %d num %d w %.0f models %d pieces %d sun %.2f %.2f %.2f int %.2f amb %.2f\n", (int) i, v.priority, v.number, v.vpWidth, (int) m_nodes[i].models.size(), cut,
					v.lightingParams[0], v.lightingParams[1], v.lightingParams[2], v.lightingParams[3], v.lightingParams[4]);
			}
			fflush(f);
		}
		// the viewport the stage's own scenery is drawn in (steady light); the last one of the main world is for effects and its
		// light alternates every frame - the whole arena flashed there. None in sight: the one with the most models.
		if (!s_arenaPieces.empty()) s_worldNode = s_arenaPieces[s_arenaPieces.size() / 2];
		else for (size_t i = 0; i < m_nodes.size(); i++)
			if (m_nodes[i].viewport.priority == 0 && m_nodes[i].models.size() > m_nodes[s_worldNode].models.size()) s_worldNode = (int) i;
		s_arenaPieces.clear();
	}
	const UINT32 key = 0x08000000u;
	Model m;
	m.dynamic = false;
	memcpy(m.modelMat, g_spkEyeMat, sizeof(m.modelMat));
	m.meshes = m_romMap[key];
	if (!m.meshes)
	{
		LoadSBTextures();
		static std::vector<float> t;
		t = g_arena.tris;
		for (size_t k = 0; k + 25 <= t.size(); k += 25) t[k] += (float) s_arenaTexBase;
		m.meshes = std::make_shared<std::vector<Mesh>>();
		m_romMap[key] = m.meshes;
		s_partOverCur = &t;
		UploadSBTextures();
		s_arenaMake = true;
		CacheModel(&m, TranslateModelAddress(0x82D5DC));	// lighting etc. as this piece of the stage's ground
		s_arenaMake = false;
		s_partOverCur = nullptr;
	}
	m_nodes[s_worldNode].models.push_back(m);
	if (!g_arena.kama || !g_sbCrom) return;
	// 12/30: hell's cauldron, the opera's own five models (its four pillars are not here: they are higher than the ceiling), y as there
	static const struct { UINT32 addr; float y; } kKama[] = { { 0x5D8ED8, 0.5f }, { 0x5D90E8, -1.5f }, { 0x5D9198, -1.0f }, { 0x5D9360, 0.45f }, { 0x5D9CE0, -0.5f } };
	for (const auto &k : kKama)
	{
		Model c;
		c.dynamic = false;
		memcpy(c.modelMat, g_spkEyeMat, sizeof(c.modelMat));
		for (int i = 0; i < 3; i++) c.modelMat[12 + i] += g_spkEyeMat[i] * g_arena.kamaAt[0] + g_spkEyeMat[4 + i] * (g_arena.kamaAt[1] + k.y) + g_spkEyeMat[8 + i] * g_arena.kamaAt[2];
		c.lava = g_r3dEffects.bloom || g_r3dEffects.lights;
		auto &kept = m_romMap[0x08000000u | k.addr];
		if (!kept)
		{
			kept = std::make_shared<std::vector<Mesh>>();
			c.meshes = kept;
			CacheModel(&c, TranslateModelAddress(k.addr));
			for (Mesh &e : *kept)	// its textures are not in the texture memory here
				for (const auto &t : s_kamaTex) if (e.x == t.tx && e.y == t.ty && e.width == t.w && e.height == t.h) { e.x = 1792 + t.x; e.y = 704 + t.y; e.page = 5; break; }
		}
		c.meshes = kept;
		m_nodes[s_worldNode].models.push_back(c);
	}
}

// a piece of the stage beside the picture, for the roof map only
void CNew3D::DrawRoofModel(UINT32 modelAddr)
{
	const float *c = m_modelMat.currentMatrix;
	for (int i = 0; i < 11; i++) if ((i & 3) != 3 && std::fabs(c[i] - g_spkEyeMat[i]) > 1e-3f) return;	// turned otherwise than the world
	const UINT32* const data = IsVROMModel(modelAddr) ? TranslateModelAddress(modelAddr) : nullptr;
	if (!data || IsDynamicModel((UINT32*)data)) return;
	Model m;
	m.dynamic = false;
	memcpy(m.modelMat, c, sizeof(m.modelMat));
	m.scale = m_nodeAttribs.currentModelScale;
	m.alpha = m_nodeAttribs.currentModelAlpha;
	auto& cached = m_romMap[modelAddr];
	if (!cached) {
		cached = std::make_shared<std::vector<Mesh>>();
		m.meshes = cached;
		CacheModel(&m, data);
	}
	m.meshes = m_romMap[modelAddr];
	m_roofModels.push_back(m);
}

// 12/28 (owner): the first aid boxes and the special stocks shine
static bool IsShiningItem(UINT32 a) { return a == 0x63DA89 || a == 0x63D55C /* the red one */ || a == 0x5AAEE8 || a == 0x5AB62B; }

// 12/29 (owner: "make hell's cauldron glow"): the opera's hell, the pool, its bowl and the ring of flames (the red rock among them is
// not hot, the shader goes by the colour)
static bool IsLava(UINT32 a) { return a >= 0x5D8ED8 && a <= 0x5DABC6; }

// 12/28 (owner: "the punching bag hangs too high"): the hall's bag is drawn this much lower in the arena, as its gallows (make_arena.py BAG)
static const float ARENA_BAG_DOWN = 1.4f;

bool CNew3D::DrawModel(UINT32 modelAddr)
{
	if (s_beside) { DrawRoofModel(modelAddr); return true; }
	if (g_sel8On && modelAddr == 0x4B2785) return true;	// 12/22: the game's own select frame (our 8 faces have Spikers Battle's red one)
	if (g_modelColorLog) ModelColorLog(modelAddr & 0xFFFFFF, TranslateModelAddress(modelAddr), m_polyRAM, m_colorTableAddr, m_nodeAttribs.currentTexOffsetX, m_nodeAttribs.currentTexOffsetY, m_nodeAttribs.currentPage);
	bool cached = false;

	const UINT32* const modelAddress = TranslateModelAddress(modelAddr);

	// create a new model to push onto the vector
	m_nodes.back().models.emplace_back();

	// get the last model in the array
	Model* const m = &m_nodes.back().models.back();

	// 12/20: a Spikers Battle player's parts are cached apart (key bit 31), so the same part of a Spikeout player stays
	{	// TEMP 12/22 MAPLOG: the models of the 3D HUD (priority 3: the mini map), every 60th frame
		static FILE *ml = DevEnv("PONMI_MAPLOG") ? fopen("maplog.txt", "w") : nullptr; static UINT32 lf = 0;
		if (ml && s_mapVp && g_ppcTraceFrame % 60 == 0)
		{
			if (lf != g_ppcTraceFrame) { lf = g_ppcTraceFrame; fprintf(ml, "== %u\n", lf); fflush(ml); }
			const float *q = m_modelMat.currentMatrix;
			fprintf(ml, "%06X tex %d %d %d  at %.3f %.3f %.3f\n", modelAddr, m_nodeAttribs.currentTexOffsetX, m_nodeAttribs.currentTexOffsetY, m_nodeAttribs.currentPage, q[12], q[13], q[14]);
		}
	}
	const int sbVar = IsVROMModel(modelAddr) ? SBVariant(m_nodeAttribs.currentTexOffsetX, m_nodeAttribs.currentTexOffsetY, m_nodeAttribs.currentPage) : -1;
	const bool sbHere = sbVar >= 0 && FindPartOver(modelAddr, sbVar);
	{	// TEMP 12/21 SBOTHER: per second, how many parts of each texture place / variant were drawn
		static FILE *f = DevEnv("PONMI_SBOTHER") ? fopen("sbother.txt", "w") : nullptr;
		if (f && IsVROMModel(modelAddr))
		{
			static std::map<std::tuple<int, int, int, int, int, UINT32>, int> n; static int fr = 0, last = -1;
			const int tx = m_nodeAttribs.currentTexOffsetX, ty = m_nodeAttribs.currentTexOffsetY, pg = m_nodeAttribs.currentPage;
			if (last != (int) s_nodeLogFrame) { last = (int) s_nodeLogFrame; if (++fr % 15 == 0) {
				fprintf(f, "== %d sel %d frame %u sl %d%d%d%d\n", fr, (int) g_sbSelect, g_ppcTraceFrame, g_sbSlot[0], g_sbSlot[1], g_sbSlot[2], g_sbSlot[3]);
				for (auto &e : n) fprintf(f, "%d,%d,%d var %d has %d %06X %d\n", std::get<0>(e.first), std::get<1>(e.first), std::get<2>(e.first), std::get<3>(e.first), std::get<4>(e.first), std::get<5>(e.first), e.second);
				n.clear(); fflush(f); } }
			if (fr % 15 == 14) n[std::make_tuple(tx, ty, pg, sbVar, FindPartOver(modelAddr, 1) ? 1 : 0, modelAddr)]++;
		}
	}
	const int iconBody = s_mapVp && modelAddr >= 0x58D0E0 && modelAddr <= 0x58D15E && (modelAddr - 0x58D0E0) % 0x2A == 0 ? (int) (modelAddr - 0x58D0E0) / 0x2A : -1;
	const int iconSlot = iconBody >= 0 ? MapIconSlot(iconBody) : -1;
	const bool icon = iconSlot >= 0 && g_sbSlot[iconSlot] != 0 && MapIconsReady() && (g_sbSlot[iconSlot] != 4 || s_mapIcons >= 16 || iconBody == 3);	// 12/29: Junior has Spike's, the game's own
	if (iconBody >= 0 && DevEnv("PONMI_MAPLOG"))	// TEMP
	{
		static FILE *f = fopen("mapicon.txt", "w"); static UINT32 lf = 0; static int n = 0;
		if (f && ++n % 97 < 8) { const float *q = m_modelMat.currentMatrix; fprintf(f, "%u body %d slot %d icon %d at %.3f %.3f %.3f |", g_ppcTraceFrame, iconBody, iconSlot, icon ? 1 : 0, q[12], q[13], q[14]); for (int k = 0; k < 8; k++) if (g_sbBody[k] != 0xFF) fprintf(f, " %d:%d%s%s %.2f %.2f %.2f", k, g_sbBody[k], g_sbSlot[k] ? "sb" : "", k == g_sbSelf ? "me" : "", g_sbPos[k][0], g_sbPos[k][1], g_sbPos[k][2]); fprintf(f, "\n"); fflush(f); }
		if (n == 1000) if (FILE *t = fopen("mapicon_tex.bin", "wb"))
		{
			for (int j = 0; j < 32; j++) fwrite(m_textureRAM + (1024 + 96 + j) * 2048 + 1952, 2, 32, t);
			for (int j = 0; j < 32; j++) fwrite(m_textureRAM + (1024 + 832 + j) * 2048 + 768, 2, 32, t);
			fclose(t);
		}
	}
	const int iconN = icon && g_sbSlot[iconSlot] == 4 && s_mapIcons < 16 ? 2 : icon ? iconBody + (g_sbSlot[iconSlot] > 1 && s_mapIcons >= g_sbSlot[iconSlot] * 4 ? (g_sbSlot[iconSlot] - 1) * 4 : 0) : -1;	// 12/22: the third set's own
	// 12/23 Arena: a piece of the scenery (turned as the world is, only moved) near the building is cached apart, without its
	// polygons inside the building
	float arenaOff[3] = {};
	const bool arenaCut = g_arenaNow && s_worldVp && !g_spkEyeCap && !sbHere && IsVROMModel(modelAddr) && ArenaPiece(modelAddr, m_modelMat.currentMatrix, arenaOff);
	if (arenaCut && modelAddr >= 0x821000 && modelAddr < 0x82A000 && arenaOff[0] > 65.0f && arenaOff[0] < 77.0f && arenaOff[2] > 51.0f && arenaOff[2] < 66.0f)	// the garage seen through the east window
	{
		m_nodes.back().models.pop_back();
		return true;
	}
	if (g_arenaNow && s_worldVp && (modelAddr == 0x6E79F2 || modelAddr == 0x6E7A09))	// 12/28 (owner): the pendulum of the clock that went with the hall
	{
		m_nodes.back().models.pop_back();
		return true;
	}
	if (g_arenaNow && s_worldVp && !g_spkEyeCap && modelAddr >= 0x6E2000 && modelAddr < 0x6E5000 && arenaOff[0] > g_arena.cut[0] && arenaOff[0] < g_arena.cut[3]
	    && arenaOff[2] > g_arena.cut[2] && arenaOff[2] < g_arena.cut[5])	// the four rooms' doors
	{
		m_nodes.back().models.pop_back();
		return true;
	}
	if (arenaCut) s_arenaPieces.push_back((int) m_nodes.size() - 1);
	// the mini map's pieces (green in play, green and grey on the loading map, each with a shadow): the hall takes the arena's
	// outline, the four rooms are gone
	bool arenaMap = false;
	if (g_arenaNow && s_mapVp)
	{
		for (UINT32 a : { 0x6E7247u, 0x6EE0C7u, 0x6F0A4Fu, 0x6EDF86u, 0x6EE213u, 0x6EE3ADu, 0x6F090Eu, 0x6F0B9Bu, 0x6F0D35u })
			if (modelAddr == a) { m_nodes.back().models.pop_back(); return true; }
		arenaMap = modelAddr == 0x69FDE6 || modelAddr == 0x6EDE0C || modelAddr == 0x6F0794;
	}
	const UINT32 cacheKey = arenaCut || arenaMap ? (modelAddr | 0x04000000u) : icon ? (modelAddr | (iconN >= 12 ? 0x50000000u : iconN >= 8 ? 0x30000000u : iconN >= 4 ? 0x10000000u : 0x20000000u)) : sbHere ? (modelAddr | (sbVar == 4 ? 0xE0000000u : sbVar == 3 ? 0xD0000000u : sbVar == 2 ? 0xC0000000u : sbVar ? 0x80000000u : 0x40000000u)) : modelAddr;	// 12/22: set 2 its own (Raphael drew Alberto's cached head)
	if (IsVROMModel(modelAddr) && !IsDynamicModel((UINT32*)modelAddress)) {

		// try to find meshes in the rom cache

		m->meshes = m_romMap[cacheKey];	// will create an entry with a null pointer if empty

		if (m->meshes) {
			cached = true;
		}
		else {
			m->meshes = std::make_shared<std::vector<Mesh>>();
			m_romMap[cacheKey] = m->meshes;		// store meshes in our rom map here
		}

		m->dynamic = false;
	}
	else {
		m->meshes = std::make_shared<std::vector<Mesh>>();
	}

	// copy current model matrix
	for (int i = 0; i < 16; i++) {
		m->modelMat[i] = m_modelMat.currentMatrix[i];
	}
	if (g_arenaNow && s_worldVp && g_spkEyeMat[16] != 0 && modelAddr >= 0x67FD00 && modelAddr < 0x681300) {	// the bag and its straps
		for (int i = 0; i < 3; i++) m->modelMat[12 + i] -= g_spkEyeMat[4 + i] * ARENA_BAG_DOWN;
	}
	m->shines = s_worldVp && (g_r3dEffects.bloom || g_r3dEffects.lights) && IsShiningItem(modelAddr);
	m->lava = s_worldVp && (g_r3dEffects.bloom || g_r3dEffects.lights) && IsLava(modelAddr);

	// update texture offsets
	m->textureOffsetX	= m_nodeAttribs.currentTexOffsetX;
	m->textureOffsetY	= m_nodeAttribs.currentTexOffsetY;
	m->page				= m_nodeAttribs.currentPage;
	m->scale			= m_nodeAttribs.currentModelScale;
	m->alpha			= m_nodeAttribs.currentModelAlpha;
	if (sbHere) m->colour = g_sbColour[SBSlotOfNode(m_nodeAttribs.currentTexOffsetX, m_nodeAttribs.currentTexOffsetY, m_nodeAttribs.currentPage) & 7];
	if (s_nodeLogOn && NodeLogSlotOffset(m_nodeAttribs.currentTexOffsetX, m_nodeAttribs.currentTexOffsetY, m_nodeAttribs.currentPage))
		fprintf(s_nodeLog, "%*sMODEL %06X off=%d,%d p%d alpha=%.2f scale=%.3f pos=(%.2f,%.2f,%.2f)\n", s_nodeDepth * 2, "", modelAddr,
		        m_nodeAttribs.currentTexOffsetX, m_nodeAttribs.currentTexOffsetY, m_nodeAttribs.currentPage, m->alpha, m->scale,
		        m->modelMat[12], m->modelMat[13], m->modelMat[14]);

	if (!cached) {
		s_partOverCur = sbHere && !icon ? FindPartOver(modelAddr, sbVar) : nullptr;
		s_mapIcon = iconN;
		if (s_partOverCur || icon) UploadSBTextures();
		s_arenaCut = arenaCut ? arenaOff : nullptr;
		s_arenaMap = arenaMap; s_arenaMapDone = false;
		CacheModel(m, modelAddress);
		s_arenaCut = nullptr; s_arenaMap = false;
		if (arenaCut && DevEnv("PONMI_ARENALOG"))	// what is left of each piece, in the world
		{
			static FILE *f = fopen("arenabox.txt", "w");
			float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }; int n = 0;
			for (const Mesh &me : *m->meshes)
			{
				const std::vector<FVertex> &buf = me.vboOffset >= MAX_ROM_VERTS ? m_polyBufferRam : m_polyBufferRom;
				const int base = me.vboOffset >= MAX_ROM_VERTS ? me.vboOffset - MAX_ROM_VERTS : me.vboOffset;
				for (int k = 0; k < me.vertexCount && base + k < (int) buf.size(); k++, n++)
					for (int c = 0; c < 3; c++) { const float v = buf[base + k].base.pos[c] + arenaOff[c]; lo[c] = std::min(lo[c], v); hi[c] = std::max(hi[c], v); }
			}
			if (f && n) { fprintf(f, "%06X %d  x %.1f %.1f  y %.1f %.1f  z %.1f %.1f\n", modelAddr, n, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]); fflush(f); }
		}
		s_partOverCur = nullptr; s_mapIcon = -1;
	}
	if (sbHere)
		s_sbDrawn.push_back({ m_nodes.size() - 1, m_nodes.back().models.size() - 1, modelAddr, sbVar,
		                      SBSlotOfNode(m_nodeAttribs.currentTexOffsetX, m_nodeAttribs.currentTexOffsetY, m_nodeAttribs.currentPage), modelAddress });
	// 12/20: a character's polygon-RAM joint pieces (made each frame, at changing addresses) are drawn right before its
	// ROM parts - when the next ROM model is a replaced one, those pieces are hidden (they carry the old costume)
	if (m->dynamic)
		s_pendingDyn.emplace_back(m_nodes.size() - 1, m_nodes.back().models.size() - 1);
	else
	{
		if (!s_pendingDyn.empty() && sbHere)
		{
			static const std::shared_ptr<std::vector<Mesh>> s_noMeshes = std::make_shared<std::vector<Mesh>>();
			for (auto &p : s_pendingDyn)
				if (p.first < m_nodes.size() && p.second < m_nodes[p.first].models.size())
					m_nodes[p.first].models[p.second].meshes = s_noMeshes;
		}
		s_pendingDyn.clear();
	}
#ifdef PONMI_DEV
	// 12/20 (owner: build Spikers Battle's characters on Spikeout's bones): on a nodelog frame, every player-slot model
	// also writes its full model-view matrix to nodelog.txt and, once per address, its triangles to partdump/XXXXXX.obj
	if (s_nodeLogOn && NodeLogSlotOffset(m_nodeAttribs.currentTexOffsetX, m_nodeAttribs.currentTexOffsetY, m_nodeAttribs.currentPage))
	{
		fprintf(s_nodeLog, "%*sMAT %06X", s_nodeDepth * 2, "", modelAddr);
		for (int i = 0; i < 16; i++) fprintf(s_nodeLog, " %.5f", m->modelMat[i]);
		fprintf(s_nodeLog, "\n");
		static std::unordered_map<UINT32, bool> dumped;
		if (!dumped[modelAddr])
		{
			dumped[modelAddr] = true;
			char name[64];
			sprintf(name, "partdump/%06X.obj", modelAddr);
			if (FILE *o = fopen(name, "w"))
			{
				int vi = 1;
				for (const Mesh &mesh : *m->meshes)
				{
					const std::vector<FVertex> &buf = mesh.vboOffset >= MAX_ROM_VERTS ? m_polyBufferRam : m_polyBufferRom;
					const int base = mesh.vboOffset >= MAX_ROM_VERTS ? mesh.vboOffset - MAX_ROM_VERTS : mesh.vboOffset;
					if (base < 0 || base + mesh.vertexCount > (int)buf.size()) continue;
					fprintf(o, "g mesh_x%d_y%d_w%d_h%d\n", mesh.x, mesh.y, mesh.width, mesh.height);
					for (int k = 0; k < mesh.vertexCount; k++)
					{
						const Vertex &v = buf[base + k].base;
						fprintf(o, "v %.5f %.5f %.5f\nvt %.5f %.5f\n", v.pos[0], v.pos[1], v.pos[2], v.texcoords[0], v.texcoords[1]);
					}
					const int pv = m_numPolyVerts == 4 ? 4 : 3;	// quads in quad mode, else triangles
					for (int k = 0; k + pv - 1 < mesh.vertexCount; k += pv, vi += pv)
					{
						if (pv == 4) fprintf(o, "f %d/%d %d/%d %d/%d %d/%d\n", vi, vi, vi + 1, vi + 1, vi + 2, vi + 2, vi + 3, vi + 3);
						else fprintf(o, "f %d/%d %d/%d %d/%d\n", vi, vi, vi + 1, vi + 1, vi + 2, vi + 2);
					}
				}
				fclose(o);
			}
		}
	}
#endif

	return true;
}

/*
	0x00:   x------- -------- -------- --------	Is UF ref
			-x------ -------- -------- --------	Is 3D model
			--x----- -------- -------- --------	Is point
			---x---- -------- -------- --------	Is point ref
			----x--- -------- -------- --------	Is animation
			-----x-- -------- -------- --------	Is billboard
			------x- -------- -------- --------	Child is billboard
			-------x -------- -------- --------	Extra child pointer needed
			-------- xxxxx--- -------- --------	Spare (unknown if used)
			-------- -----xxx xxxxxx-- --------	Node ID
			-------- -------- ------x- --------	Discard 1
			-------- -------- -------x --------	Discard 2

			-------- -------- -------- x-------	Reset matrix
			-------- -------- -------- -x------	Use child pointer
			-------- -------- -------- --x-----	Use sibling pointer
			-------- -------- -------- ---x----	No matrix
			-------- -------- -------- ----x---	Indirect child
			-------- -------- -------- -----x--	Valid color table
			-------- -------- -------- ------xx	Node type(0 = viewport, 1 = root node, 2 = culling node)

	0x01, 0x02 only present on Step 1.5+

	0x01:   xxxxxxxx xxxxxxxx xxxxxxxx xxxxxx--	Model scale (float32) last 2 bits are control words
			-------- -------- -------- ------x- Disable culling
			-------- -------- -------- -------x	Valid model scale

	0x02 :	-------- -------- x------- --------	Texture replace
			-------- -------- -x------ --------	Switch bank
			-------- -------- --xxxxxx x-------	X offset
			-------- -------- -------- -xxxxxxx	Y offset

	0x03 :	xxxxxxxx xxxxx--- -------- --------	Color table address 1
			-------- -----xxx xxxx---- --------	LOD table pointer
			-------- -------- ----xxxx xxxxxxxx	Node matrix

	0x04:   Translation X coordinate
	0x05:   Translation Y coordinate
	0x06:   Translation Z coordinate

	0x07:   xxxx---- -------- -------- -------- Color table address 2
			-----x-- -------- -------- -------- Sibling table
			------x- -------- -------- -------- Point
			-------x -------- -------- -------- Leaf node
			-------- xxxxxxxx xxxxxxxx xxxxxxxx Child pointer

	0x08:   xxxxxxx- -------- -------- -------- Color table address 3
			-------x -------- -------- -------- Null sibling
			-------- xxxxxxxx xxxxxxxx xxxxxxxx Sibling pointer

	0x09:   xxxxxxxx xxxxxxxx -------- -------- Blend radius
			-------- -------- xxxxxxxx xxxxxxxx Culling radius
*/

void CNew3D::DescendCullingNode(UINT32 addr)
{
	enum class NodeType { undefined = -1, viewport = 0, rootNode = 1, cullingNode = 2 };

	const UINT32	*node, *lodPtr;
	UINT32			matrixOffset, child1Ptr, sibling2Ptr;
	UINT16			uCullRadius;
	float			fCullRadius;
	UINT16			uBlendRadius;
	float			fBlendRadius;
	UINT8			lodTablePointer;
	NodeType		nodeType;
	bool			resetMatrix;

	if (m_nodeAttribs.StackLimit()) {
		return;
	}

	node = TranslateCullingAddress(addr);
	if (nullptr == node) {
		return;
	}

	// Extract known fields
	nodeType		= (NodeType)(node[0x00] & 3);
	child1Ptr		= node[0x07 - m_offset] & 0x7FFFFFF;	// mask colour table bits
	sibling2Ptr		= node[0x08 - m_offset] & 0x1FFFFFF;	// mask colour table bits
	matrixOffset	= node[0x03 - m_offset] & 0xFFF;
	resetMatrix		= (node[0x0] & 0x80) > 0;
	lodTablePointer = (node[0x03 - m_offset] >> 12) & 0x7F;

	// check our node type
	if (nodeType == NodeType::viewport) {
		return;												// viewport nodes aren't rendered
	}

	// node discard
	if ((0x300 & node[0]) == 0x300) {						// This allows to set node transparency. If both bits are set object is completely invisible.
		if (s_nodeLogOn && NodeLogSlotOffset(m_nodeAttribs.currentTexOffsetX, m_nodeAttribs.currentTexOffsetY, m_nodeAttribs.currentPage))
			fprintf(s_nodeLog, "%*sDISCARD %06X n0=%08X n2=%08X off=%d,%d p%d\n", s_nodeDepth * 2, "", addr, node[0], m_offset ? 0u : node[2],
			        m_nodeAttribs.currentTexOffsetX, m_nodeAttribs.currentTexOffsetY, m_nodeAttribs.currentPage);
		return;
	}

	// parse siblings 
	// A culling node with a valid colour table (node[0] & 7 == 6) ignores its sibling word unless it is a
	// point ref (bit 28). Model 3 Step 2.x games leave junk there: self references, back links to earlier
	// slots and stale links from reused root nodes (Harley, Ski Champ, ECA, Ocean Hunter; following them
	// loops or draws objects twice). PRO-1000 point light chains (w0 = 10000016) link through it.
	// Tested: VF3, Scud, Lost World, Le Mans 24, Sega Rally 2, Harley, Ski Champ, Spikeout, ECA, Ocean Hunter
	// (no colour-table node with bit 28 set), and every PRO-1000 demo (all 82 such nodes are point refs).
	const bool colourTableNode = (node[0x00] & 0x07) == 0x06;
	const bool pointRef = (node[0x00] & 0x10000000) != 0;

	if (!colourTableNode || pointRef) {
		if (!(sibling2Ptr & 0x1000000) && sibling2Ptr) {
			DescendCullingNode(sibling2Ptr);				// no need to mask bit, would already be zero
		}
	}
	
	if ((node[0x00] & 0x04)) {
		m_colorTableAddr = ((node[0x03 - m_offset] >> 19) << 0) | ((node[0x07 - m_offset] >> 28) << 13) | ((node[0x08 - m_offset] >> 25) << 17);
		if (m_vromIsPolygonRAM) {
			m_colorTableAddr &= 0x00FFFFFF;	// all 24 bits: the table can be anywhere in polygon RAM
		}
		else {
			m_colorTableAddr &= 0x000FFFFF;	// clamp to 4MB (in words) range
		}
	}

	m_nodeAttribs.Push();	// save current attribs

	if (!m_offset) {		// Step 1.5+

		if (node[0x01] & 1)
			m_nodeAttribs.currentModelScale = Util::Uint32AsFloat(node[0x01] & ~3);	// mask out control bits

		if (node[0x01] & 2)
			m_nodeAttribs.currentDisableCulling = true;

		// apply texture offsets, else retain current ones
		if ((node[0x02] & 0x8000))	{
			int tx = 32 * ((node[0x02] >> 7) & 0x3F);
			int ty = 32 * (node[0x02] & 0x1F);
			m_nodeAttribs.currentTexOffsetX	= tx;
			m_nodeAttribs.currentTexOffsetY = ty;
			m_nodeAttribs.currentPage = (node[0x02] & 0x4000) >> 14;
		}
	}

	// Apply matrix and translation
	m_modelMat.PushMatrix();

	// apply translation vector
	if (node[0x00] & 0x10) {
		float centroid_x = Util::Uint32AsFloat(node[0x04 - m_offset]);
		float centroid_y = Util::Uint32AsFloat(node[0x05 - m_offset]);
		float centroid_z = Util::Uint32AsFloat(node[0x06 - m_offset]);
		m_modelMat.Translate(centroid_x, centroid_y, centroid_z);
	}
	// multiply matrix, if specified
	else if (matrixOffset) {
		MultMatrix(matrixOffset,m_modelMat);
		if (g_spkEyeCap) {   // 12/05: the main 3D world's first node matrix = the camera the world is drawn with (see RenderViewport)
			memcpy(g_spkEyeMat, m_modelMat.currentMatrix, sizeof(float) * 16);
			g_spkEyeMat[16] = 1.0f;
			s_worldNode = (int) m_nodes.size() - 1;
			g_spkEyeCap = false;
		}
	}

	if (resetMatrix) {
		ResetMatrix(m_modelMat);
	}

	float& x = m_modelMat.currentMatrix[12];
	float& y = m_modelMat.currentMatrix[13];
	float& z = m_modelMat.currentMatrix[14];

	uCullRadius = node[9 - m_offset] & 0xFFFF;
	fCullRadius = R3DFloat::GetFloat16(uCullRadius) * m_nodeAttribs.currentModelScale;;

	uBlendRadius = node[9 - m_offset] >> 16;
	fBlendRadius = R3DFloat::GetFloat16(uBlendRadius) * m_nodeAttribs.currentModelScale;;

	bool outsideFrustum = false;
	if ((z * m_planes.bnlu - x * m_planes.bnlv * m_planes.correction) > fCullRadius ||
		(z * m_planes.bntu + y * m_planes.bntw) > fCullRadius ||
		(z * m_planes.bnru - x * m_planes.bnrv * m_planes.correction) > fCullRadius ||
		(z * m_planes.bnbu + y * m_planes.bnbw) > fCullRadius)
	{
		outsideFrustum = true;
	}

	// LOD table pointer 0x7F (all bits set) = no LOD table. The PRO-1000 API uses it for point-light billboards
	// (reset_matrix nodes); the table it would index is past the configured tables and holds whatever memory follows.
	const bool noLodTable = (lodTablePointer == 0x7F);

	float LODscale = (m_nodeAttribs.currentDisableCulling || noLodTable) ? std::numeric_limits<float>::max() : (fBlendRadius / std::hypot(x, y, z));
	const LOD * const lod = m_LODBlendTable->table[lodTablePointer].lod;

	LODscale = std::clamp(LODscale, 0.0f, std::numeric_limits<float>::max());

	const bool nlog = s_nodeLogOn && NodeLogSlotOffset(m_nodeAttribs.currentTexOffsetX, m_nodeAttribs.currentTexOffsetY, m_nodeAttribs.currentPage);
	if (nlog)
		fprintf(s_nodeLog, "%*sNODE %06X n0=%08X n2=%08X mat=%03X child=%07X sib=%07X off=%d,%d p%d out=%d lod=%.3f del=%.3f alpha=%.2f%s\n", s_nodeDepth * 2, "",
		        addr, node[0], m_offset ? 0u : node[2], matrixOffset, child1Ptr, sibling2Ptr, m_nodeAttribs.currentTexOffsetX, m_nodeAttribs.currentTexOffsetY,
		        m_nodeAttribs.currentPage, outsideFrustum ? 1 : 0, LODscale, lod[3].deleteSize, m_nodeAttribs.currentModelAlpha,
		        (m_nodeAttribs.currentDisableCulling || (!outsideFrustum && (noLodTable || LODscale >= lod[3].deleteSize))) ? "" : "  SKIPPED");
	s_nodeDepth++;

	// 12/28: a ceiling beside the picture still is the roof over what is in it (around the camera, as far as the map goes)
	const bool wasBeside = s_beside;
	if (outsideFrustum && !m_nodeAttribs.currentDisableCulling && s_worldVp && !g_spkEyeCap && g_spkEyeMat[16] != 0 && !g_arenaNow && R3DEffects::NeedsRoofMap()
	    && std::hypot(x, y, z + 20.0f) < 48.0f + fCullRadius) {
		s_beside = true;
	}

	if (m_nodeAttribs.currentDisableCulling || ((!outsideFrustum || s_beside) && (noLodTable || LODscale >= lod[3].deleteSize))) {

		// Descend down first link
		if ((node[0x00] & 0x08))	// 4-element LOD table
		{
			lodPtr = TranslateCullingAddress(child1Ptr);

			if (nullptr != lodPtr)
			{
				int modelLOD;
				for (modelLOD = 0; modelLOD < 3; modelLOD++)
				{
					if (LODscale >= lod[modelLOD].deleteSize && lodPtr[modelLOD] & 0x1000000)
						break;
				}

				float tempAlpha = m_nodeAttribs.currentModelAlpha;

				float nodeAlpha = lod[modelLOD].blendFactor * (LODscale - lod[modelLOD].deleteSize);
				nodeAlpha = std::clamp(nodeAlpha, 0.0f, 1.0f);
				if (nodeAlpha > (float)(31.0 / 32.0))		// shader discards pixels below 1/32 alpha
					nodeAlpha = 1.0f;
				else if (nodeAlpha < (float)(1.0 / 32.0))
					nodeAlpha = 0.0f;
				m_nodeAttribs.currentModelAlpha *= nodeAlpha;	// alpha of each node multiples by the alpha of its parent
				
				if (!(child1Ptr & 0x01000000)) {
					DescendCullingNode(lodPtr[modelLOD] & 0xFFFFFF);

					if (nodeAlpha < 1.0f && modelLOD != 3)
					{
						m_nodeAttribs.currentModelAlpha = (1.0f - nodeAlpha) * tempAlpha;
						DescendCullingNode(lodPtr[modelLOD+1] & 0xFFFFFF);
					}
				}
				else {
					DrawModel(lodPtr[modelLOD] & 0xFFFFFF);

					if (nodeAlpha < 1.0f && modelLOD != 3)
					{
						m_nodeAttribs.currentModelAlpha = (1.0f - nodeAlpha) * tempAlpha;
						DrawModel(lodPtr[modelLOD + 1] & 0xFFFFFF);
					}
				}
			}
		}
		else {

			float nodeAlpha = noLodTable ? 1.0f : lod[3].blendFactor * (LODscale - lod[3].deleteSize);
			nodeAlpha = std::clamp(nodeAlpha, 0.0f, 1.0f);
			m_nodeAttribs.currentModelAlpha *= nodeAlpha;	// alpha of each node multiples by the alpha of its parent

			DescendNodePtr(child1Ptr);
		}

	}

	s_beside = wasBeside;
	s_nodeDepth--;
	m_modelMat.PopMatrix();

	// Restore old texture offsets
	m_nodeAttribs.Pop();
}

void CNew3D::DescendNodePtr(UINT32 nodeAddr)
{
	// Ignore null links
	if ((nodeAddr & 0x00FFFFFF) == 0) {
		return;
	}

	switch ((nodeAddr >> 24) & 0x5)		// pointer type encoded in upper 8 bits
	{
	case 0x00:
		DescendCullingNode(nodeAddr & 0xFFFFFF);
		break;
	case 0x01:
		DrawModel(nodeAddr & 0xFFFFFF);
		break;
	case 0x04:
		DescendPointerList(nodeAddr & 0xFFFFFF);
		break;
	default:
		break;
	}
}

void CNew3D::DescendPointerList(UINT32 addr)
{
	const UINT32* const list = TranslateCullingAddress(addr);
	if (nullptr == list) {
		return;
	}

	int index = 0;

	while (true) {

		if (!(list[index] & 0x01000000)) {
			DescendCullingNode(list[index] & 0x00FFFFFF);
		}

		if (list[index] & 0x02000000) {
			break;	// list end
		}

		index++;
	}
}

/******************************************************************************
Matrix Stack
******************************************************************************/

// Macro to generate column-major (OpenGL) index from y,x subscripts
#define CMINDEX(y,x)	(x*4+y)

/*
* MultMatrix():
*
* Multiplies the matrix stack by the specified Real3D matrix. The matrix
* index is a 12-bit number specifying a matrix number relative to the base.
* The base matrix MUST be set up before calling this function.
*/
void CNew3D::MultMatrix(UINT32 matrixOffset, Mat4& mat)
{
	GLfloat		m[4*4];
	const float	*src = &m_matrixBasePtr[matrixOffset * 12];

	if (m_matrixBasePtr == NULL)	// LA Machineguns
		return;

	m[CMINDEX(0, 0)] = src[3];
	m[CMINDEX(0, 1)] = src[4];
	m[CMINDEX(0, 2)] = src[5];
	m[CMINDEX(0, 3)] = src[0];
	m[CMINDEX(1, 0)] = src[6];
	m[CMINDEX(1, 1)] = src[7];
	m[CMINDEX(1, 2)] = src[8];
	m[CMINDEX(1, 3)] = src[1];
	m[CMINDEX(2, 0)] = src[9];
	m[CMINDEX(2, 1)] = src[10];
	m[CMINDEX(2, 2)] = src[11];
	m[CMINDEX(2, 3)] = src[2];
	m[CMINDEX(3, 0)] = 0.0;
	m[CMINDEX(3, 1)] = 0.0;
	m[CMINDEX(3, 2)] = 0.0;
	m[CMINDEX(3, 3)] = 1.0;

	mat.MultMatrix(m);
}

// Multiplies the matrix stack by the inverse of a Real3D matrix (rigid transform: [R^T | -R^T t])
void CNew3D::MultInverseMatrix(UINT32 matrixOffset, Mat4& mat)
{
	if (m_matrixBasePtr == nullptr) {
		return;
	}

	const float* src = &m_matrixBasePtr[matrixOffset * 12];		// t = src[0..2], R rows = src[3..5], src[6..8], src[9..11]
	GLfloat inv[16];

	for (int r = 0; r < 3; r++) {
		for (int c = 0; c < 3; c++) {
			inv[c * 4 + r] = src[3 + c * 3 + r];
		}
	}

	for (int r = 0; r < 3; r++) {
		inv[12 + r] = -(src[3 + r] * src[0] + src[6 + r] * src[1] + src[9 + r] * src[2]);
	}

	inv[3] = inv[7] = inv[11] = 0;
	inv[15] = 1;

	mat.MultMatrix(inv);
}

/*
* InitMatrixStack():
*
* Initializes the modelview (model space -> view space) matrix stack and
* Real3D coordinate system. These are the last transforms to be applied (and
* the first to be defined on the stack) before projection.
*
* Model 3 games tend to define the following unusual base matrix:
*
*		0	0	-1	0
*		1	0	0	0
*		0	-1	0	0
*		0	0	0	1
*
* When this is multiplied by a column vector, the output is:
*
*		-Z
*		X
*		-Y
*		1
*
* My theory is that the Real3D GPU accepts vectors in Z,X,Y order. The games
* store everything as X,Y,Z and perform the translation at the end. The Real3D
* also has Y and Z coordinates opposite of the OpenGL convention. This
* function inserts a compensating matrix to undo these things.
*
* NOTE: This function assumes we are in GL_MODELVIEW matrix mode.
*/

void CNew3D::InitMatrixStack(UINT32 matrixBaseAddr, UINT32 envIdx, Mat4& mat)
{
	GLfloat m[4 * 4];

	// This matrix converts vectors back from the weird Model 3 Z,X,Y ordering
	// and also into OpenGL viewspace (-Y,-Z)
	m[CMINDEX(0, 0)] = 0.0;	m[CMINDEX(0, 1)] = 1.0;	m[CMINDEX(0, 2)] = 0.0;	m[CMINDEX(0, 3)] = 0.0;
	m[CMINDEX(1, 0)] = 0.0;	m[CMINDEX(1, 1)] = 0.0;	m[CMINDEX(1, 2)] =-1.0; m[CMINDEX(1, 3)] = 0.0;
	m[CMINDEX(2, 0)] =-1.0; m[CMINDEX(2, 1)] = 0.0;	m[CMINDEX(2, 2)] = 0.0;	m[CMINDEX(2, 3)] = 0.0;
	m[CMINDEX(3, 0)] = 0.0;	m[CMINDEX(3, 1)] = 0.0;	m[CMINDEX(3, 2)] = 0.0;	m[CMINDEX(3, 3)] = 1.0;

	mat.LoadMatrix(m);

	m_matrixBasePtr = (float *)TranslateCullingAddress(matrixBaseAddr);

	// The viewport's environment-to-channel matrix (word 0x15, SDK: env_to_chan_matrix_index).
	// Index 0 (every Model 3 game tested: VF3, Sega Rally 2, Harley, Daytona 2) holds the coordinate-system
	// matrix and is used directly. Any other index (PRO-1000, allocated downwards from 1023, never 0) holds the
	// camera pose, eye -> world, and is used inverted.
	if (envIdx == 0) {
		MultMatrix(0, mat);
		SaveCoordSysRot();			// coordinate system = fix-up x matrix 0
	}
	else {
		SaveCoordSysRot();			// coordinate system = Real3D eye axes
		MultInverseMatrix(envIdx, mat);
	}
}

// what this does is to set the rotation back to zero, whilst keeping the position and scale of the current matrix
void CNew3D::ResetMatrix(Mat4& mat) const
{
	float m[16];
	std::memcpy(m, mat.currentMatrix, 16 * 4);

	// transpose the top 3x3 of the matrix (this effectively inverts the rotation). When we multiply our new matrix it'll effectively cancel out the rotations.
	std::swap(m[1], m[4]);
	std::swap(m[2], m[8]);
	std::swap(m[6], m[9]);

	// set position to zero
	m[12] = 0;
	m[13] = 0;
	m[14] = 0;
	m[15] = 1;

	// normalise columns, this removes the scaling, otherwise we'll apply it twice
	float s1 = std::sqrt((m[0] * m[0]) + (m[1] * m[1]) + (m[2] * m[2]));
	float s2 = std::sqrt((m[4] * m[4]) + (m[5] * m[5]) + (m[6] * m[6]));
	float s3 = std::sqrt((m[8] * m[8]) + (m[9] * m[9]) + (m[10] * m[10]));

	m[0] /= s1;		m[4] /= s2;		m[8] /= s3;
	m[1] /= s1;		m[5] /= s2;		m[9] /= s3;
	m[2] /= s1;		m[6] /= s2;		m[10] /= s3;

	mat.MultMatrix(m);

	// The reset sets the rotation to the viewport's coordinate system, keeping position and scale.
	mat.MultMatrix(m_coordSysRot);
}

void CNew3D::SaveCoordSysRot()
{
	std::memcpy(m_coordSysRot, m_modelMat.currentMatrix, sizeof(m_coordSysRot));
	m_coordSysRot[12] = 0.0f;	// not sure if require to remove pos from matrix base, usually never set
	m_coordSysRot[13] = 0.0f;
	m_coordSysRot[14] = 0.0f;
	m_coordSysRot[15] = 1.0f;
}

// Draws viewports of the given priority
extern float g_spkMainVp[9], g_spkEyeMat[17], g_spkEyeVp[9];   // 12/05 (defined at CalcViewport)
void CNew3D::RenderViewport(UINT32 addr)
{
	static const GLfloat	color[8][3] =
	{											// RGB1 color translation
		{ 0.0f, 0.0f, 0.0f },	// off
		{ 0.0f, 0.0f, 1.0f },	// blue
		{ 0.0f, 1.0f, 0.0f },	// green
		{ 0.0f, 1.0f, 1.0f },	// cyan
		{ 1.0f, 0.0f, 0.0f }, 	// red
		{ 1.0f, 0.0f, 1.0f },	// purple
		{ 1.0f, 1.0f, 0.0f },	// yellow
		{ 1.0f, 1.0f, 1.0f }	// white
	};

	if ((addr & 0x00FFFFFF) == 0) {
		return;
	}

	// Translate address and obtain pointer
	const uint32_t * const vpnode = TranslateCullingAddress(addr);
	if (nullptr == vpnode) {
		return;
	}

	bool vpDisabled = vpnode[0] & 0x20;						// only if viewport enabled

	{
		// create node object 
		m_nodes.emplace_back(Node());
		m_nodes.back().models.reserve(2048);				// create space for models

		// get pointer to its viewport
		Viewport* vp = &m_nodes.back().viewport;

		vp->priority	= (vpnode[0] >> 3) & 0x3;
		vp->select		= (vpnode[0] >> 8) & 0x3;
		vp->number		= (vpnode[0] >> 10);

		// Fetch viewport parameters
		vp->vpX			= ((vpnode[0x1A] & 0xFFFF) * (float)(1.0 / 16.0)) ;		// viewport X (12.4 fixed point)
		vp->vpY			= ((vpnode[0x1A] >> 16) * (float)(1.0 / 16.0));			// viewport Y (12.4)
		vp->vpWidth		= ((vpnode[0x14] & 0xFFFF) * (float)(1.0 / 4.0));		// width (14.2)
		vp->vpHeight	= ((vpnode[0x14] >> 16) * (float)(1.0 / 4.0));			// height (14.2)

		uint32_t matrixBase = vpnode[0x16] & 0xFFFFFF;							// matrix base address

		m_LODBlendTable = (LODBlendTable*)TranslateCullingAddress(vpnode[0x17] & 0xFFFFFF);

		float cv = Util::Uint32AsFloat(vpnode[0x8]);	// 1/(left-right)
		float cw = Util::Uint32AsFloat(vpnode[0x9]);	// 1/(top-bottom)
		float io = Util::Uint32AsFloat(vpnode[0xa]);	// top / bottom (ratio) - ish
		float jo = Util::Uint32AsFloat(vpnode[0xb]);	// left / right (ratio)

		// clipping plane normals
		m_planes.bnlu = Util::Uint32AsFloat(vpnode[0xc]);
		m_planes.bnlv = Util::Uint32AsFloat(vpnode[0xd]);
		m_planes.bntu = Util::Uint32AsFloat(vpnode[0xe]);
		m_planes.bntw = Util::Uint32AsFloat(vpnode[0xf]);
		m_planes.bnru = Util::Uint32AsFloat(vpnode[0x10]);
		m_planes.bnrv = Util::Uint32AsFloat(vpnode[0x11]);
		m_planes.bnbu = Util::Uint32AsFloat(vpnode[0x12]);
		m_planes.bnbw = Util::Uint32AsFloat(vpnode[0x13]);
		m_planes.correction = 1.0f;		// might get changed by the calc viewport method

		vp->angle_left		= (0.0f - jo) / cv;
		vp->angle_right		= (1.0f - jo) / cv;
		vp->angle_bottom	= -(1.0f - io) / cw;
		vp->angle_top		= -(0.0f - io) / cw;

		vp->cota = Util::Uint32AsFloat(vpnode[0x3]);

		CalcViewport(vp);

		// Lighting (note that sun vector points toward sun -- away from vertex)
		vp->lightingParams[0] = Util::Uint32AsFloat(vpnode[0x05]);							// sun X
		vp->lightingParams[1] = -Util::Uint32AsFloat(vpnode[0x06]);							// sun Y (- to convert to ogl cordinate system)
		vp->lightingParams[2] = -Util::Uint32AsFloat(vpnode[0x04]);							// sun Z (- to convert to ogl cordinate system)
		vp->lightingParams[3] = std::max(0.f, std::min(Util::Uint32AsFloat(vpnode[0x07]), 1.0f));	// sun intensity (clamp to 0-1)
		vp->lightingParams[4] = (float)((vpnode[0x24] >> 8) & 0xFF) * (float)(1.0 / 255.0);	// ambient intensity
		vp->lightingParams[5] = 0.0f;	// reserved

		vp->sunClamp = m_sunClamp;
		vp->intensityClamp = m_step10;				// just step 1.0 ?
		vp->step15Luminous = m_step15;

		// Spotlight
		int spotColorIdx = (vpnode[0x20] >> 11) & 7;									// spotlight color index
		int spotFogColorIdx = (vpnode[0x20] >> 8) & 7;									// spotlight on fog color index
		vp->spotEllipse[0] = (float)(INT16)(vpnode[0x1E] & 0xFFFF) * (float)(1.0 / 8.0);// spotlight X position (13.3 fixed point)
		vp->spotEllipse[1] = (float)(INT16)(vpnode[0x1D] & 0xFFFF) * (float)(1.0 / 8.0);// spotlight Y
		vp->spotEllipse[2] = (float)((vpnode[0x1E] >> 16) & 0xFFFF);					// spotlight X size (16-bit)
		vp->spotEllipse[3] = (float)((vpnode[0x1D] >> 16) & 0xFFFF);					// spotlight Y size

		vp->spotRange[0] = 1.0f / Util::Uint32AsFloat(vpnode[0x21]);					// spotlight start
		vp->spotRange[1] = Util::Uint32AsFloat(vpnode[0x1F]);							// spotlight extent

		vp->spotColor[0] = color[spotColorIdx][0];										// spotlight color
		vp->spotColor[1] = color[spotColorIdx][1];
		vp->spotColor[2] = color[spotColorIdx][2];

		vp->spotFogColor[0] = color[spotFogColorIdx][0];								// spotlight color on fog
		vp->spotFogColor[1] = color[spotFogColorIdx][1];
		vp->spotFogColor[2] = color[spotFogColorIdx][2];

		// Spotlight Y is top-referenced. Convert to bottom-referenced.
		vp->spotEllipse[1] = m_screenHeight - vp->spotEllipse[1];

		// Avoid division by zero
		vp->spotEllipse[2] = std::max(1.0f, vp->spotEllipse[2]);
		vp->spotEllipse[3] = std::max(1.0f, vp->spotEllipse[3]);

		vp->spotEllipse[2] = std::roundf(2047.0f / vp->spotEllipse[2]);
		vp->spotEllipse[3] = std::roundf(2047.0f / vp->spotEllipse[3]);

		// Scale the spotlight to the OpenGL viewport
		vp->spotEllipse[0] = vp->spotEllipse[0] * m_xRatio + (float)m_xOffs;
		vp->spotEllipse[1] = vp->spotEllipse[1] * m_yRatio + (float)m_yOffs;
		vp->spotEllipse[2] *= m_xRatio;
		vp->spotEllipse[3] *= m_yRatio;

		// Line of sight position
		vp->losPosX = (int)(((vpnode[0x1c] & 0xFFFF) / 16.0f) + 0.5f);					// x position
		vp->losPosY = (int)(((vpnode[0x1c] >> 16) / 16.0f) + 0.5f);						// y position 0 starts from the top

		// Fog
		vp->fogColour[0]	= (float)((vpnode[0x22] >> 16) & 0xFF) * (float)(1.0 / 255.0);	// fog color R
		vp->fogColour[1]	= (float)((vpnode[0x22] >> 8) & 0xFF) * (float)(1.0 / 255.0);	// fog color G
		vp->fogColour[2]	= (float)((vpnode[0x22] >> 0) & 0xFF) * (float)(1.0 / 255.0);	// fog color B
		vp->fogDensity		= std::abs(Util::Uint32AsFloat(vpnode[0x23]));					// fog density	- ocean hunter uses negative values, but looks the same
		vp->fogStart		= (float)(INT16)(vpnode[0x25] & 0xFFFF) * (float)(1.0 / 255.0);	// fog start
		vp->fogAttenuation	= (float)((vpnode[0x24] >> 16) & 0xFF) * (float)(1.0 / 255.0);	// fog attenuation
		vp->fogAmbient		= (float)((vpnode[0x25] >> 16) & 0xFF) * (float)(1.0 / 255.0);	// fog ambient

		// PRO_Viewport::SetFogRanges(start, end) stores density = 1/(end - start); 
		// If start = end fog is effectively disabled and it writes 99999 instead of Inf
		if (!(vp->fogDensity < 99999.f)) {
			vp->fogDensity = 0;
		}

		vp->scrollFog = (float)(vpnode[0x20] & 0xFF) * (float)(1.0 / 255.0);				// scroll fog
		vp->scrollAtt = (float)(vpnode[0x24] & 0xFF) * (float)(1.0 / 255.0);				// scroll attenuation

		// Clear texture offsets before proceeding
		m_nodeAttribs.Reset();

		// Set up coordinate system and base matrix
		InitMatrixStack(matrixBase, vpnode[0x15] & 0xFFF, m_modelMat);

		// a work around for vf3, when booting it tries to render before the memory is setup correctly and it's matrices are garbage
		// this causes long start up times. The real h/w probably bails out after a fixed number of polys or some other mechanism
		if (std::fpclassify(m_modelMat.currentMatrix[0]) == FP_SUBNORMAL && 
			std::fpclassify(m_modelMat.currentMatrix[1]) == FP_SUBNORMAL && 
			std::fpclassify(m_modelMat.currentMatrix[2]) == FP_SUBNORMAL) {
			vpDisabled = true;
		}

		// 11/20 satellite clone (Stream/Satellite.h): in a game, no priority-3 viewports (Spikeout draws its 3D HUD
		// there - the minimap, the time arc) and our own camera on the 3D world (priority 0): the correction
		// "our view x the game's view^-1" goes between the coordinate system matrix and matrix #0.
		if (g_satView.on && g_satView.inGame)
		{
			if (g_satView.hideUI && vp->priority == 3)
				vpDisabled = true;
			if (g_satView.cam && g_satView.camValid && vp->priority == 0)
			{
				m_modelMat.LoadIdentity();
				GLfloat m[16];
				m[CMINDEX(0, 0)] = 0.0;	m[CMINDEX(0, 1)] = 1.0;	m[CMINDEX(0, 2)] = 0.0;	m[CMINDEX(0, 3)] = 0.0;
				m[CMINDEX(1, 0)] = 0.0;	m[CMINDEX(1, 1)] = 0.0;	m[CMINDEX(1, 2)] = -1.0; m[CMINDEX(1, 3)] = 0.0;
				m[CMINDEX(2, 0)] = -1.0; m[CMINDEX(2, 1)] = 0.0;	m[CMINDEX(2, 2)] = 0.0;	m[CMINDEX(2, 3)] = 0.0;
				m[CMINDEX(3, 0)] = 0.0;	m[CMINDEX(3, 1)] = 0.0;	m[CMINDEX(3, 2)] = 0.0;	m[CMINDEX(3, 3)] = 1.0;
				m_modelMat.LoadMatrix(m);
				m_modelMat.MultMatrix(g_satView.camFix);
				MultMatrix(0, m_modelMat);
				// 2027/01/01 (owner: the shadows move on the satellite): the game gives the sun as its own camera sees it - turned
				// over to ours as the world is, else the sun swung about as the two cameras parted
				const float sf = -vp->lightingParams[2], sr = vp->lightingParams[0], sd = -vp->lightingParams[1];	// Real3D: forward, right, down
				const float *cf = g_satView.camFix;
				vp->lightingParams[0] = cf[1]*sf + cf[5]*sr + cf[9]*sd;
				vp->lightingParams[1] = -(cf[2]*sf + cf[6]*sr + cf[10]*sd);
				vp->lightingParams[2] = -(cf[0]*sf + cf[4]*sr + cf[8]*sd);
			}
		}
		// 12/05 (owner: the name tags must sit on the models, not swim): the world -> eye matrix this frame's 3D world is
		// drawn with and that viewport's frustum - Main.cpp DrawNameTags puts the tags with exactly these. Matrix #0 is only
		// the coordinate system in this game: the camera is the matrix of the first node under the viewport (taken in
		// DescendCullingNode; its eye = the game's camera / the satellite's own, checked 12/05)
		const bool spkEyeVp = !vpDisabled && vp->priority == 0 && vp->vpWidth >= 495 && vp->vpHeight >= 383;
		if (spkEyeVp)
		{
			memcpy(g_spkEyeVp, g_spkMainVp, sizeof(g_spkEyeVp));
			g_spkEyeCap = true;
		}

		// Descend down the node link. Need to start with a culling node because that defines our culling radius.
		if (!vpDisabled) {
			s_worldVp = spkEyeVp;
			s_mapVp = vp->priority == 3; if (s_mapVp) s_mapDrawn = 0;
			UINT32 child = vpnode[0x02];
			DescendNodePtr(child);
		}
		if (spkEyeVp)
			g_spkEyeCap = false;
		s_worldVp = false;
	}
	
	// render next viewport
	if (vpnode[0x01] != 0x01000000) {
		RenderViewport(vpnode[0x01]);
	}
}

void CNew3D::CopyVertexData(const R3DPoly& r3dPoly, std::vector<FVertex>& vertexArray)
{
	// both lemans 24 and dirt devils are rendering some totally transparent polys as the first object in each viewport
	// in dirt devils it's parallel to the camera so is completely invisible, but breaks our depth calculation
	// in lemans 24 its a sort of diamond shape, but never leaves a hole in the transparent geometry so must be being skipped by the h/w
	if (r3dPoly.faceColour[3] == 0) {
		return;
	}

	if (m_numPolyVerts==4) {
		if (r3dPoly.number == 4) {
			vertexArray.emplace_back(r3dPoly, 0);		// construct directly inside container without copy
			vertexArray.emplace_back(r3dPoly, 1);
			vertexArray.emplace_back(r3dPoly, 2);
			vertexArray.emplace_back(r3dPoly, 3);

			// check for identical points (i.e. forced triangle), as the quad code can be inprecise for these:
			// the quad shader detects them and draws just the triangle
			FVertex* v = (&vertexArray.back()) - 3;

			for (int i = 0; i < 4; i++) {

				int next1 = (i + 1) % 4;

				if (FVertex::Equal(v[i], v[next1])) {
					v[next1] = v[i];
					std::rotate(v, v + (next1 + 1) % 4, v + 4);	// copy to slot 3, after its original in slot 2, as the quad shader looks for it there
					break;
				}
			}
		}
		else {
			vertexArray.emplace_back(r3dPoly, 0);
			vertexArray.emplace_back(r3dPoly, 1);
			vertexArray.emplace_back(r3dPoly, 2);
			vertexArray.emplace_back(r3dPoly, 2);		// last point is a copy of 2 (the quad shader detects this and draws just the triangle)
		}
	}
	else {
		vertexArray.emplace_back(r3dPoly, 0);
		vertexArray.emplace_back(r3dPoly, 1);
		vertexArray.emplace_back(r3dPoly, 2);

		if (r3dPoly.number == 4) {
			vertexArray.emplace_back(r3dPoly, 0);
			vertexArray.emplace_back(r3dPoly, 2);
			vertexArray.emplace_back(r3dPoly, 3);
		}
	}
}

void CNew3D::GetCoordinates(int width, int height, UINT16 uIn, UINT16 vIn, float uvScale, float& uOut, float& vOut) const
{
	uOut = (uIn * uvScale) / width;
	vOut = (vIn * uvScale) / height;
}

int CNew3D::GetTexFormat(int originalFormat, bool contour) const
{
	if (!contour) {
		return originalFormat;	// the same
	}

	switch (originalFormat)
	{
	case 1:
	case 2:
	case 3:
	case 4:
		return originalFormat + 7;		// these formats are identical to 1-4, except they lose the 4 bit alpha part when contour is enabled
	default:
		return originalFormat;
	}
}

void CNew3D::SetMeshValues(SortingMesh *currentMesh, PolyHeader &ph)
{
	//copy attributes
	currentMesh->textured		= ph.TexEnabled();
	currentMesh->alphaTest		= ph.AlphaTest();
	currentMesh->transEdge		= ph.EdgeOnTranslucency();
	currentMesh->textureAlpha	= ph.TextureAlpha();
	currentMesh->polyAlpha		= ph.PolyAlpha();
	currentMesh->lighting		= ph.LightEnabled();
	currentMesh->fixedShading	= ph.FixedShading() && !ph.SmoothShading();
	currentMesh->highPriority	= ph.HighPriority();
	currentMesh->transLSelect	= ph.TranslucencyPatternSelect();
	currentMesh->layered		= ph.Layered();
	currentMesh->specular		= ph.SpecularEnabled();
	currentMesh->shininess		= ph.Shininess();
	currentMesh->specularValue	= ph.SpecularValue();
	currentMesh->fogIntensity	= ph.LightModifier();
	currentMesh->translatorMap	= ph.TranslatorMap();
	currentMesh->noLosReturn	= ph.NoLosReturn();
	currentMesh->smoothShading	= ph.SmoothShading();

	if (currentMesh->textured) {

		currentMesh->format = GetTexFormat(ph.TexFormat(), ph.AlphaTest());

		if (currentMesh->format == 7) {
			currentMesh->alphaTest = false;	// alpha test is a 1 bit test, this format needs a lower threshold, since it has 16 levels of transparency
		}

		currentMesh->x				= ph.X();
		currentMesh->y				= ph.Y();
		currentMesh->width			= ph.TexWidth();
		currentMesh->height			= ph.TexHeight();
		currentMesh->microTexture	= ph.MicroTexture();
		currentMesh->inverted		= ph.TranslatorMapOffset() == 2;
		currentMesh->page			= ph.Page();

		{
			bool smoothU = ph.TexSmoothU();
			bool smoothV = ph.TexSmoothV();

			if (ph.AlphaTest()) {
				smoothU = false;	// smooth wrap makes no sense for alpha tested polys with pixel dilate
				smoothV = false;	// this is a hack, it's not arcade accurate, see scud attract. Safe to remove if you want
			}

			if (ph.TexUMirror()) {
				if (smoothU)	currentMesh->wrapModeU = Mesh::TexWrapMode::mirror;
				else			currentMesh->wrapModeU = Mesh::TexWrapMode::mirrorClamp;
			}
			else {
				if (smoothU)	currentMesh->wrapModeU = Mesh::TexWrapMode::repeat;
				else			currentMesh->wrapModeU = Mesh::TexWrapMode::repeatClamp;
			}

			if (ph.TexVMirror()) {
				if (smoothV)	currentMesh->wrapModeV = Mesh::TexWrapMode::mirror;
				else			currentMesh->wrapModeV = Mesh::TexWrapMode::mirrorClamp;
			}
			else {
				if (smoothV)	currentMesh->wrapModeV = Mesh::TexWrapMode::repeat;
				else			currentMesh->wrapModeV = Mesh::TexWrapMode::repeatClamp;
			}
		}

		if (currentMesh->microTexture) {

			currentMesh->microTextureID = ph.MicroTextureID();
			currentMesh->microTextureMinLOD = (float)ph.MicroTextureMinLOD();
		}
	}
}

void CNew3D::CacheModel(Model *m, const UINT32 *data)
{
	if (data == nullptr) {
		return;
	}

	UINT16			texCoords[4][2];
	PolyHeader		ph;
	UINT64			lastHash	= -1;
	SortingMesh*	currentMesh = nullptr;
	
	std::unordered_map<UINT64, SortingMesh> sMap;

	ph = data; 
	ph.SetEnd(ModelMemoryEnd(data));
	if (!ph.InBounds()) {
		return;
	}

	int numTriangles = ph.NumTrianglesTotal();

	// Cache all polygons
	do {

		R3DPoly		p;					// current polygon
		float		uvScale;

		if (ph.header[6] == 0) {
			break;
		}

		// create a hash value based on poly attributes -todo add more attributes
		auto hash = ph.Hash();

		if (hash != lastHash) {

			if (sMap.count(hash) == 0) {

				currentMesh = &sMap.insert({hash, SortingMesh()}).first->second;

				//make space for our vertices
				currentMesh->verts.reserve(numTriangles * 3);

				//set mesh values
				SetMeshValues(currentMesh, ph);
			}
			else
				currentMesh = &sMap[hash];
		}

		// Obtain basic polygon parameters
		p.number	= ph.NumVerts();
		uvScale		= ph.UVScale();

		ph.FaceNormal(p.faceNormal);

		// Fetch reused vertices according to bitfield, then new verts
		int j = 0;
		for (int i = 0; i < 4; i++)		// up to 4 reused vertices
		{
			if (ph.SharedVertex(i))
			{
				p.v[j] = m_prev[i];

				texCoords[j][0] = m_prevTexCoords[i][0];
				texCoords[j][1] = m_prevTexCoords[i][1];

				//check if we need to recalc tex coords - will only happen if tex tiles are different + sharing vertices
				if (hash != lastHash) {
					if (currentMesh->textured) {
						GetCoordinates(currentMesh->width, currentMesh->height, texCoords[j][0], texCoords[j][1], uvScale, p.v[j].texcoords[0], p.v[j].texcoords[1]);
					}
				}

				j++;
			}
		}

		lastHash = hash;

		// copy face attributes

		if (!ph.PolyColor()) {
			int colorIdx = ph.ColorIndex();
			UINT32 colorAddr = m_colorTableAddr + colorIdx;
			if (m_vromIsPolygonRAM) {
				colorAddr &= 0x00FFFFFF;	// stay inside the 64 MB polygon RAM
			}
			p.faceColour[2] = (m_polyRAM[colorAddr] & 0xFF);
			p.faceColour[1] = ((m_polyRAM[colorAddr] >> 8) & 0xFF);
			p.faceColour[0] = ((m_polyRAM[colorAddr] >> 16) & 0xFF);
		}
		else {
			p.faceColour[0] = ((ph.header[4] >> 24));
			p.faceColour[1] = ((ph.header[4] >> 16) & 0xFF);
			p.faceColour[2] = ((ph.header[4] >> 8) & 0xFF);
		}

		p.faceColour[3] = ph.Transparency();

		if (ph.Discard1() && !ph.Discard2()) {
			p.faceColour[3] /= 2;
		}

		// if we have flat shading, we can't re-use normals from shared vertices
		for (int i = 0; i < p.number && !ph.SmoothShading(); i++) {
			p.v[i].normal[0] = p.faceNormal[0];
			p.v[i].normal[1] = p.faceNormal[1];
			p.v[i].normal[2] = p.faceNormal[2];
		}

		p.textureNP = ph.TextureNP() * m_textureNPFactor;

		UINT32* vData = ph.StartOfData();	// vertex data starts here

		// remaining vertices are new and defined here
		for (; j < p.number; j++)	
		{
			// Fetch vertices
			UINT32 ix = vData[0];
			UINT32 iy = vData[1];
			UINT32 iz = vData[2];
			UINT32 it = vData[3];

			// Decode vertices
			p.v[j].pos[0] = (((INT32)ix) >> 8) * m_vertexFactor;
			p.v[j].pos[1] = (((INT32)iy) >> 8) * m_vertexFactor;
			p.v[j].pos[2] = (((INT32)iz) >> 8) * m_vertexFactor;
			p.v[j].pos[3] = 1.0f;

			// Per vertex normals
			if (ph.SmoothShading()) {
				p.v[j].normal[0] = BYTE_TO_FLOAT((INT8)(ix & 0xFF));
				p.v[j].normal[1] = BYTE_TO_FLOAT((INT8)(iy & 0xFF));
				p.v[j].normal[2] = BYTE_TO_FLOAT((INT8)(iz & 0xFF));
			}

			if (ph.FixedShading() && !ph.SmoothShading()) {			// fixed shading seems to be disabled if actual normals are set

				//==========
				float shade;
				//==========

				// If specular is enabled fixed shading values are treated as unsigned
				if (ph.SpecularEnabled()) {
					shade = (ix & 0xFF) * (float)(1.0 / 255.0);
				}
				else {
					shade = BYTE_TO_FLOAT((INT8)(ix & 0xFF));
				}
				
				p.v[j].fixedShade = shade;
			}

			float texU = 0;
			float texV = 0;

			// tex coords
			if (currentMesh->textured) {
				GetCoordinates(currentMesh->width, currentMesh->height, (UINT16)(it >> 16), (UINT16)(it & 0xFFFF), uvScale, texU, texV);
			}

			p.v[j].texcoords[0] = texU;
			p.v[j].texcoords[1] = texV;

			//cache un-normalised tex coordinates
			texCoords[j][0] = (UINT16)(it >> 16);
			texCoords[j][1] = (UINT16)(it & 0xFFFF);

			vData += 4;
		}

		bool arenaGone = s_arenaCut != nullptr;	// 12/23: wholly inside the building the arena replaces
		for (int i = 0; arenaGone && i < p.number; i++)
			for (int c = 0; c < 3; c++)
				if (p.v[i].pos[c] + s_arenaCut[c] < g_arena.cut[c] || p.v[i].pos[c] + s_arenaCut[c] > g_arena.cut[c + 3]) arenaGone = false;

		if (s_arenaMap)	// the arena's outline (the ends of its walls) round the hall's centre, in the colour of the first polygon
		{
			if (!s_arenaMapDone)
			{
				s_arenaMapDone = true;
				const std::vector<float> &W = g_arena.walls;
				for (size_t k = 6; k + 6 <= W.size() && k < (size_t) g_arena.outer * 6; k += 6)
				{
					const float c[3][2] = { { W[0], W[1] }, { W[k], W[k + 1] }, { W[k + 2], W[k + 3] } };
					R3DPoly t = p;
					t.number = 3;
					for (int i = 0; i < 3; i++)
					{
						t.v[i] = p.v[0];
						t.v[i].pos[0] = c[i][0] - 51.775f; t.v[i].pos[1] = -(c[i][1] - 45.0f); t.v[i].pos[2] = p.v[0].pos[2]; t.v[i].pos[3] = 1.0f;
					}
					const float a = (t.v[1].pos[0] - t.v[0].pos[0]) * (t.v[2].pos[1] - t.v[0].pos[1]) - (t.v[1].pos[1] - t.v[0].pos[1]) * (t.v[2].pos[0] - t.v[0].pos[0]);
					if (std::fabs(a) < 1e-4f) continue;
					if ((a < 0) != (p.faceNormal[2] < 0)) std::swap(t.v[1], t.v[2]);
					t.v[3] = t.v[2];
					CopyVertexData(t, currentMesh->verts);
					if (ph.DoubleSided())
					{
						V3::inverse(t.faceNormal);
						for (int i = 0; i < 4; i++) V3::inverse(t.v[i].normal);
						CopyVertexData(t, currentMesh->verts);
					}
				}
			}
			arenaGone = true;
		}

		// check if we need to double up vertices for two sided lighting
		if (ph.DoubleSided() && !ph.Discard() && !arenaGone) {

			R3DPoly tempP = p;

			// flip normals
			V3::inverse(tempP.faceNormal);

			for (int i2 = 0; i2 < tempP.number; i2++) {
				V3::inverse(tempP.v[i2].normal);
			}

			CopyVertexData(tempP, currentMesh->verts);
		}

		// Copy this polygon into the model buffer
		if (!ph.Discard() && !arenaGone) {
			CopyVertexData(p, currentMesh->verts);
		}
		
		// Copy current vertices into previous vertex array
		for (int i = 0; i < 4; i++) {
			m_prev[i] = p.v[i];
			m_prevTexCoords[i][0] = texCoords[i][0];
			m_prevTexCoords[i][1] = texCoords[i][1];
		}

	} while (ph.NextPoly());

	if (s_akTake)	// 12/29: only its polygons are wanted (SBAkemiSkin)
	{
		for (const auto &it : sMap) s_akTake->push_back({ { it.second.x, it.second.y, it.second.width, it.second.height }, it.second.verts });
		return;
	}
	if (s_partOverCur)
	{
		SortingMesh base;
		if (!sMap.empty()) base = sMap.begin()->second;	// lighting etc. from the original
		base.verts.clear();
		base.textured = base.textureAlpha = base.alphaTest = base.microTexture = base.polyAlpha = base.transEdge = false;
		if (s_arenaMake)	// 12/23: the ground piece's gloss made the whole floor flash as the camera turned
		{
			fprintf(stderr, "ArenaTest: base light %d fixed %d spec %d %.2f shin %.0f layered %d high %d transl %d fog %.2f\n", base.lighting, base.fixedShading, base.specular, base.specularValue, base.shininess, base.layered, base.highPriority, base.translatorMap, base.fogIntensity);
			base.specular = base.fixedShading = base.layered = base.highPriority = base.translatorMap = false;
			base.lighting = true;
		}
		std::map<int, SortingMesh> byTex;	// one mesh per Spikers Battle texture (-1: untextured)
		const std::vector<float> &t = *s_partOverCur;
		for (size_t k = 0; k + 25 <= t.size(); k += 25)
		{
			// the index word: bits 0-15 texture, bit 16 double-sided, bit 17 texture alpha used (12/20)
			const int word = (int)t[k];
			const bool twoSided = word >= 0 && (word & 0x10000);
			const bool useAlpha = word >= 0 && (word & 0x20000);
			int tex = word < 0 ? -1 : (word & 0xFFFF);
			if (tex < 0 || s_sbPage.empty() || (size_t)tex * 5 + 5 > s_sbTexInfo.size()) tex = -1;
			else if (useAlpha) tex |= 0x10000;	// a separate mesh
			auto mit = byTex.find(tex);
			if (mit == byTex.end())
			{
				SortingMesh nm = base;
				if (tex >= 0)
				{
					const int *ti = &s_sbTexInfo[(tex & 0xFFFF) * 5];
					nm.textured = true;
					nm.x = ti[0]; nm.y = ti[1] & 1023; nm.width = ti[2]; nm.height = ti[3]; nm.format = ti[4];
					nm.page = ti[1] >= 1024 ? 5 : 4;
					const auto cl = s_sbClothesAt.find(tex & 0xFFFF);
					if (cl != s_sbClothesAt.end()) { nm.page = cl->second.second >= 2048 ? 14 : cl->second.second >= 1024 ? 10 : 6; nm.x = cl->second.first; nm.y = cl->second.second & 1023; }	// clothes: 8 colours
					nm.inverted = false;
					nm.wrapModeU = nm.wrapModeV = Mesh::TexWrapMode::repeat;
					if (tex & 0x10000) { nm.textureAlpha = true; nm.alphaTest = true; }
				}
				mit = byTex.emplace(tex, nm).first;
			}
			SortingMesh &sm = mit->second;
			R3DPoly p;
			p.number = 3;
			for (int j = 0; j < 3; j++)
			{
				const float *s = &t[k + 1 + j * 8];
				p.v[j].pos[0] = s[0]; p.v[j].pos[1] = s[1]; p.v[j].pos[2] = s[2]; p.v[j].pos[3] = 1.0f;
				p.v[j].normal[0] = s[3]; p.v[j].normal[1] = s[4]; p.v[j].normal[2] = s[5];
				p.v[j].texcoords[0] = s[6]; p.v[j].texcoords[1] = s[7];
				p.v[j].fixedShade = 1.0f;
			}
			float e1[3], e2[3], n[3];
			for (int i = 0; i < 3; i++) { e1[i] = p.v[1].pos[i] - p.v[0].pos[i]; e2[i] = p.v[2].pos[i] - p.v[0].pos[i]; }
			n[0] = e1[1] * e2[2] - e1[2] * e2[1]; n[1] = e1[2] * e2[0] - e1[0] * e2[2]; n[2] = e1[0] * e2[1] - e1[1] * e2[0];
			const float avg = (p.v[0].normal[0] + p.v[1].normal[0] + p.v[2].normal[0]) * n[0] + (p.v[0].normal[1] + p.v[1].normal[1] + p.v[2].normal[1]) * n[1] + (p.v[0].normal[2] + p.v[1].normal[2] + p.v[2].normal[2]) * n[2];
			if (avg < 0) { std::swap(p.v[1], p.v[2]); n[0] = -n[0]; n[1] = -n[1]; n[2] = -n[2]; }	// wind it to face along its vertex normals
			const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
			if (len <= 0) continue;
			for (int i = 0; i < 3; i++) p.faceNormal[i] = n[i] / len;
			const UINT8 grey = sm.textured ? 255 : 200;
			p.faceColour[0] = p.faceColour[1] = p.faceColour[2] = grey; p.faceColour[3] = 255;
			p.textureNP = 1.0f;
			p.v[3] = p.v[2];
			CopyVertexData(p, sm.verts);
			if (twoSided)	// as New3D does for a double-sided Model 3 polygon: the same polygon with flipped normals
			{
				R3DPoly q = p;
				V3::inverse(q.faceNormal);
				for (int i = 0; i < 4; i++) V3::inverse(q.v[i].normal);
				CopyVertexData(q, sm.verts);
			}
		}
		sMap.clear();
		for (auto &bt : byTex)
			if (!bt.second.verts.empty()) sMap.emplace((UINT64)(bt.first + 1), bt.second);
	}
	if (s_mapIcon >= 0)
		for (auto &it : sMap)
			if (it.second.textured) { it.second.page = 5; it.second.x = s_mapIcon * 32; it.second.y = 960; it.second.width = it.second.height = 32; it.second.format = 0; it.second.inverted = false; }
	//sorted the data, now copy to main data structures

	// we know how many meshes we have to reserve appropriate space
	m->meshes->reserve(sMap.size());

	for (auto& it : sMap) {

		if (m->dynamic) {

			// calculate VBO values for current mesh
			it.second.vboOffset		= (int)m_polyBufferRam.size() + MAX_ROM_VERTS;
			it.second.vertexCount	= (int)it.second.verts.size();

			// copy poly data to main buffer
			m_polyBufferRam.insert(m_polyBufferRam.end(), it.second.verts.begin(), it.second.verts.end());
		}
		else {
			// calculate VBO values for current mesh
			it.second.vboOffset		= (int)m_polyBufferRom.size();
			if (!it.second.verts.empty()) {
				float lo[3], hi[3], d = 0;
				for (int c = 0; c < 3; c++) { lo[c] = hi[c] = it.second.verts[0].base.pos[c]; }
				for (const auto& v : it.second.verts) {
					for (int c = 0; c < 3; c++) { lo[c] = std::min(lo[c], v.base.pos[c]); hi[c] = std::max(hi[c], v.base.pos[c]); }
				}
				for (int c = 0; c < 3; c++) { d += (hi[c] - lo[c]) * (hi[c] - lo[c]); }
				it.second.extent = std::sqrt(d);
				it.second.water = R3DEffects::IsWater(it.second, it.second.verts);
				if (it.second.water) R3DEffects::FindFlow(it.second, it.second.verts);
				it.second.ovalShadow = R3DEffects::IsOvalShadow(it.second, it.second.verts);
			}
			it.second.vertexCount	= (int)it.second.verts.size();

			// copy poly data to main buffer
			m_polyBufferRom.insert(m_polyBufferRom.end(), it.second.verts.begin(), it.second.verts.end());
		}

		//copy the temp mesh into the model structure
		//this will lose the associated vertex data, which is now copied to the main buffer anyway
		m->meshes->push_back(it.second);
	}
}

// 12/21: Spikers Battle's swinging accessories (SB code 0x0C04CA30; type 1 = Hikaru's two braids). Each chain of nodes
// hangs from an anchor on kao (kao's SB frame, then translate and Rz Ry Rx Ry). Every frame, per node after the first:
// velocity *= damping, position += velocity; pulled towards its rest point (anchor * rest) by pull, the pull falling by
// pull decay per node; pushed out of a cylinder along the local x of mune (the last two nodes: the chain's own thigh,
// moved by y) to its radius; set back to its length from the node before, that move also added to the velocity. Segment i
// is drawn from node i, its y pointing back up the chain and its x level across the up axis (here kao's z).
// partover[/base]/sbbraid.bin, sbpart.bin, XXXXXX.brd: spkrbtl_work/export8.py. SB's small y drift (0.0027 a frame) is
// used for Shenlong's queue only.
struct SBBraidDef { int body = -1, nchain = 0, nnode = 0, nseg = 0, flags = 0, anchorName = 2; float damp = 0, pull = 0, decay = 0, momoDy = 0; std::vector<float> anchor, node; int coll = 0; std::vector<float> cdata; };	// coll: SBCollide
struct SBBraidSet { bool loaded = false; std::vector<SBBraidDef> defs; std::unordered_map<UINT32, std::array<float, 3>> partC; };
static SBBraidSet s_sbBraid[5];
static const SBBraidSet &SBBraidData(int variant)
{
	SBBraidSet &b = s_sbBraid[SBV(variant)];
	if (b.loaded) return b;
	b.loaded = true;
	if (Pak::Stream *f = SBFile(SBPath(variant, "sbbraid.bin").c_str()))
	{
		UINT32 h[2] = {};
		bool ok = fread(h, 4, 2, f) == 2 && h[0] == 0x32424253 && h[1] < 16;
		for (UINT32 i = 0; ok && i < h[1]; i++)
		{
			UINT32 u[6]; float p[4];
			if (fread(u, 4, 6, f) != 6 || fread(p, 4, 4, f) != 4 || u[1] < 1 || u[1] > 16 || u[2] < 2 || u[2] > 8 || u[3] >= u[2] || u[5] >= 19) { ok = false; break; }
			SBBraidDef d;
			d.body = (int)u[0]; d.nchain = (int)u[1]; d.nnode = (int)u[2]; d.nseg = (int)u[3]; d.flags = (int)u[4]; d.anchorName = (int)u[5];
			d.damp = p[0]; d.pull = p[1]; d.decay = p[2]; d.momoDy = p[3];
			d.anchor.resize(d.nchain * 11); d.node.resize(d.nchain * d.nnode * 5);
			for (int c = 0; ok && c < d.nchain; c++)
				if (fread(&d.anchor[c * 11], 4, 11, f) != 11 || fread(&d.node[c * d.nnode * 5], 4, d.nnode * 5, f) != (size_t)(d.nnode * 5)) ok = false;
			if (ok) b.defs.push_back(std::move(d));
		}
		if (ok && fread(h, 4, 1, f) == 1 && h[0] == 0x31434253)	// 12/22 'SBC1': per set its Spikers Battle collider (SBCollide) and table
			for (SBBraidDef &d : b.defs)
			{
				UINT32 c[2];
				if (fread(c, 4, 2, f) != 2 || c[1] > 256) break;
				std::vector<float> t(c[1]);
				if (fread(t.data(), 4, c[1], f) != c[1]) break;
				d.coll = (int) c[0]; d.cdata = std::move(t);
			}
		fclose(f);
		if (!ok) b.defs.clear();
	}
	if (Pak::Stream *f = SBFile(SBPath(variant, "sbpart.bin").c_str()))
	{
		UINT32 n = 0;
		if (fread(&n, 4, 1, f) == 1 && n < 10000)
			for (UINT32 i = 0; i < n; i++)
			{
				UINT32 e[2]; std::array<float, 3> c;
				if (fread(e, 4, 2, f) != 2 || fread(c.data(), 4, 3, f) != 3) break;
				b.partC[e[0]] = c;
			}
		fclose(f);
	}
	fprintf(stderr, "sbbraid %s: %u chains sets, %u parts\n", SBDirOf(variant), (unsigned)b.defs.size(), (unsigned)b.partC.size()); fflush(stderr);
	return b;
}
struct SBBrdV { int seg; float v[6]; };
static std::unordered_map<UINT32, std::shared_ptr<std::vector<SBBrdV>>> s_sbBrd;
static const std::vector<SBBrdV> *FindBrd(UINT32 addr, int variant)
{
	const UINT32 key = SBKey(addr, variant);
	auto it = s_sbBrd.find(key);
	if (it == s_sbBrd.end())
	{
		std::shared_ptr<std::vector<SBBrdV>> v;
		char name[64];
		sprintf(name, "%s%06X.brd", SBDirOf(variant), addr);
		if (Pak::Stream *f = SBFile(name))
		{
			UINT32 h[2] = {};
			if (fread(h, 4, 2, f) == 2 && h[0] == 0x31445242 && h[1] < 300000)
			{
				v = std::make_shared<std::vector<SBBrdV>>(h[1]);
				for (auto &x : *v)
					if (fread(&x.seg, 4, 1, f) != 1 || fread(x.v, 4, 6, f) != 6) { v.reset(); break; }
			}
			fclose(f);
		}
		it = s_sbBrd.emplace(key, v).first;
	}
	return it->second.get();
}
struct SBBraidState { int body = -1, variant = -1; UINT64 frame = 0; float eye[16] = {}; bool hasEye = false; float root[16][3] = {}, pos[16][8][3] = {}, vel[16][8][3] = {}, tilt[16][8] = {}; };	// 12/22: 16 chains (Gorn's leg fringe)
static SBBraidState s_sbBraidState[8][4];
static UINT64 s_sbFrame = 0;
static void Mul4(const float *a, const float *b, float *o)	// column-major: o = a * b
{
	float t[16];
	for (int c = 0; c < 4; c++)
		for (int r = 0; r < 4; r++)
			t[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] + a[12 + r] * b[c * 4 + 3];
	memcpy(o, t, sizeof(t));
}
static void Pt4(const float *m, const float *p, float *o)
{
	float t[3];
	for (int r = 0; r < 3; r++) t[r] = m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2] + m[12 + r];
	o[0] = t[0]; o[1] = t[1]; o[2] = t[2];
}
static void Move4(float *m, float x, float y, float z)	// m = m * translate
{
	const float t[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, x,y,z,1 };
	Mul4(m, t, m);
}
static void Turn4(float *m, int axis, float s, float c)	// m = m * rotate (SB 0x0C0866C0 x, 0x0C086870 y, 0x0C086930 z)
{
	float r[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
	if (axis == 0) { r[5] = c; r[6] = s; r[9] = -s; r[10] = c; }
	else if (axis == 1) { r[0] = c; r[2] = -s; r[8] = s; r[10] = c; }
	else { r[0] = c; r[1] = s; r[4] = -s; r[5] = c; }
	Mul4(m, r, m);
}

// 12/22 (owner: the swinging parts must not sink into the body): Spikers Battle's own colliders (SB 0x0C04D970, by the swing
// slot's byte 2; the sizes are those its setup 0x0C04BBA0 writes into the nodes). p = node k of chain c, view space; A = the
// chain's anchor frame, thighs with their y moved by 0.02, all sizes in metres of the character.
//  3 Gorn's fringe: not nearer the anchor's x axis than its rest point;  4 Gorn's hair: a cylinder on the head's z axis, then one
//  on the chest's;  5 Alberto's collar: a cylinder per chain (table 0x0C0C6DCC);  6 his sleeve puffs: kept within 0.02 of rest (0.1
//  along the arm);  8 Shenlong's cloth: the front in front of its rest, the back behind, both out of the thighs;  9 Rudolf's
//  skirt: no farther from the chain beside it than the cloth is wide (table 0x0C0C942C), out of the hips (two cylinders 0.1
//  apart) and the thighs;  10 Raphael's coat: behind the hips' back plane, the row turned when one edge would go in.
// SB slides 8's vertices and 9's nodes along the cloth when a thigh cuts a row; here they are pushed straight out.
struct SBCollFrames { const float *A, *iA, *MM, *iM, *MH, *iH, *MT[2], *iT[2]; };	// null = the part is not drawn
static bool SBPushOut(const float *M, const float *iM, float *p, int a, int b, float ca, float cb, float r, float x0, float x1)
{
	if (!M) return false;
	float l[3]; Pt4(iM, p, l);
	if (l[0] <= x0 || l[0] >= x1) return false;
	const float da = l[a] - ca, db = l[b] - cb, d2 = da * da + db * db;
	if (d2 >= r * r || d2 < 1e-12f) return false;
	const float f = r / std::sqrt(d2);
	l[a] = ca + da * f; l[b] = cb + db * f;
	Pt4(M, l, p);
	return true;
}
static float SBCollide(const SBBraidDef &bd, const SBCollFrames &F, const SBBraidState &st, int c, int k, float *p, float sc)
{
	const float INF = 1e9f;
	const int i = (bd.flags & 4) ? k : k - 1;	// SB counts the moving nodes
	const float *rest = &bd.node[(c * bd.nnode + k) * 5];
	float l[3];
	switch (bd.coll)
	{
	case 3: SBPushOut(F.A, F.iA, p, 1, 2, 0, 0, std::sqrt(rest[1] * rest[1] + rest[2] * rest[2]), -INF, INF); break;
	case 4:
		SBPushOut(F.A, F.iA, p, 0, 1, 0, 0, 0.135f, -INF, INF);
		SBPushOut(F.MM, F.iM, p, 0, 1, 0.478f, 0.0625f, 0.132f, -INF, INF);
		break;
	case 5:
		if ((size_t) c * 4 + 4 <= bd.cdata.size()) SBPushOut(F.A, F.iA, p, 1, 2, bd.cdata[c * 4 + 1], bd.cdata[c * 4 + 2], bd.cdata[c * 4 + 3], -INF, INF);
		break;
	case 6:
	{
		Pt4(F.iA, p, l);
		const float r = 0.02f, dy = l[1] - rest[1], dz = l[2] - rest[2], d = std::sqrt(dy * dy + dz * dz);
		l[0] = std::max(rest[0] - 5 * r, std::min(rest[0] + 5 * r, l[0]));
		if (d > r) { l[1] = rest[1] + dy * r / d; l[2] = rest[2] + dz * r / d; }
		Pt4(F.A, l, p);
		break;
	}
	case 8:
		if (i < 2)
		{
			Pt4(F.iA, p, l);
			if (c < bd.nchain / 2 ? l[1] < rest[1] + 0.01f : l[1] > rest[1] - 0.01f) { l[1] = rest[1] + (c < bd.nchain / 2 ? 0.01f : -0.01f); Pt4(F.A, l, p); }
		}
		if (i > 0) for (int t = 0; t < 2; t++) SBPushOut(F.MT[t], F.iT[t], p, 1, 2, 0, 0, i == 2 || i == 3 ? 0.2125f : 0.2f, -0.05f, 0.5f);
		break;
	case 9:
	{
		const int n = bd.nnode - 1, e = (c * n + i) * 2;
		if (i > 0 && c > 0 && (size_t) e + 2 <= bd.cdata.size())
		{
			const int o = (int) bd.cdata[e + 1];
			if (o >= 0 && o < c * n)
			{
				const float *q = st.pos[o / n][o % n + 1], d[3] = { p[0] - q[0], p[1] - q[1], p[2] - q[2] };
				const float dl = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), mx = bd.cdata[e] * sc;
				if (dl > mx && dl > 1e-9f) for (int j = 0; j < 3; j++) p[j] = q[j] + d[j] * mx / dl;
			}
		}
		const float r = i ? 0.165f + 0.01f * i : 0.155f, x1 = i ? 0.25f : INF;
		SBPushOut(F.A, F.iA, p, 1, 2, 0, -0.05f, r, -INF, x1);
		SBPushOut(F.A, F.iA, p, 1, 2, 0, 0.05f, r, -INF, x1);
		if (i > 0) for (int t = 0; t < 2; t++) SBPushOut(F.MT[t], F.iT[t], p, 1, 2, 0, 0, 0.16f, 0.05f, 0.5f);
		break;
	}
	case 10:
	{
		if (!F.MH) break;
		const float r = i == 0 ? 0.13f : i == 1 ? 0.19f : 0.24f;
		Pt4(F.iH, p, l);
		if (l[1] > -r) { l[1] = -r; Pt4(F.MH, l, p); }
		float m[3], e[2][3], h[2][3];
		Pt4(F.iA, p, m);
		for (int s = 0; s < 2; s++) { float q[3] = { m[0], m[1], m[2] + (s ? 0.15f : -0.15f) }; Pt4(F.A, q, e[s]); Pt4(F.iH, e[s], h[s]); }
		const int s = h[1][1] > h[0][1] ? 1 : 0;	// the edge that is deeper in
		if (h[s][1] <= -r) return 0;
		h[s][1] = -r;
		Pt4(F.MH, h[s], e[s]); Pt4(F.iA, e[s], l);
		const float g = s ? 1.0f : -1.0f;
		return std::atan2((l[1] - m[1]) * g, (l[2] - m[2]) * g);
	}
	default: break;
	}
	return 0;
}

// 12/22 (owner: part 3): Clay's hose (SB 0x0C04F720, spkrbtl_work/sbset3_braid.py). 18 points: 0 on the hips, the end on the chest,
// 8 by the right thigh - a fifth of the way a frame to its place (0.15 out from where it lies at rest), not farther than 0.2 from
// 0.25 out; the others on Hermite curves over 0-8-18 in the chest's frame. cdata: hip point, chest point, x y z x (slope out of 0,
// into 8, out of 8, into 18), the rest place of 8 in the thigh's frame.
static void SBPipe(const SBBraidDef &bd, SBBraidState &st, bool reset, float sc, const float *MM, const float *iM, const float *MH, const float *MR, const float *iR)
{
	const float *cd = bd.cdata.data();
	float p0[3], p8[3], w[3];
	if (MH) { Pt4(MH, cd, w); Pt4(iM, w, p0); } else for (int j = 0; j < 3; j++) p0[j] = bd.node[j];
	float *m = st.pos[1][0];	// point 8, view space (kept from frame to frame)
	if (MR)
	{
		const float to[3] = { cd[18], cd[19], cd[20] + 0.15f }, ce[3] = { cd[18], cd[19], cd[20] + 0.25f };
		Pt4(MR, to, w);
		for (int j = 0; j < 3; j++) m[j] = reset ? w[j] : m[j] * 0.8f + w[j] * 0.2f;
		Pt4(MR, ce, w);
		float d[3] = { m[0] - w[0], m[1] - w[1], m[2] - w[2] };
		const float dl = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), r = 0.2f * sc;
		if (dl > r) for (int j = 0; j < 3; j++) m[j] = w[j] + d[j] * r / dl;
	}
	else Pt4(MM, &bd.node[8 * 5], m);
	Pt4(iM, m, p8);
	for (int i = 0; i < 18; i++)
	{
		if (i == 8) continue;
		const bool a = i < 8; const float dt = a ? 8.0f : 10.0f, u = (a ? i : i - 8) / dt, u2 = u * u, u3 = u2 * u;
		float q[3];
		for (int j = 0; j < 3; j++)
		{
			const float v0 = a ? p0[j] : p8[j], v1 = a ? p8[j] : cd[3 + j], *s = &cd[6 + j * 4], s0 = a ? s[0] : s[2], s1 = a ? s[1] : s[3];
			q[j] = (1 - 3 * u2 + 2 * u3) * v0 + (3 * u2 - 2 * u3) * v1 + dt * ((u - 2 * u2 + u3) * s0 + (u3 - u2) * s1);
		}
		Pt4(MM, q, st.pos[i / 8][i % 8]);
	}
}

// 12/21 (owner: the shoulders are too wide): Spikers Battle's own skeleton. The parts were placed to overlap the
// Spikeout parts, which hang on other points (Spikeout's chest turns at mid-torso): the head and arms sat 13 cm low on
// the chest (SB RAM: kao 0.40 above mune, the arms at 0.35; here 0.26 and 0.22). Each part's frame is built again from
// kosi down Spikers Battle's chain (its position from its parent's frame and the character's skeleton table
// partover[/base]/sbskel_B.bin, K0..K21), keeping its own turn. Owner: the fists looked small - te sat 5 cm into the
// forearm (0.26 along it; SB 0.31, 0.02, -0.07), and toe 7 cm into the foot.
// SB RAM checks: mune at kosi; kao = mune (K0 + K1: the neck's own joint, 12/22: 0 for Spikeout's four, Gorn 0.054); waki = mune (K0 + K3 / K8); kata = waki K4 / K9; ude = kata K5 / K10;
// momo = kosi (K13 + K14 / K18); hiza = momo K15 / K19; asi = hiza K16 / K20; te = ude (K6 + K7 / K11 + K12);
// toe = asi K17 / K21.
static const float *SBSkelK(int variant, int body)
{
	static std::unordered_map<int, std::shared_ptr<std::array<float, 66>>> s_k;
	const int key = body * 8 + SBV(variant);
	auto it = s_k.find(key);
	if (it == s_k.end())
	{
		std::shared_ptr<std::array<float, 66>> k;
		char name[64];
		sprintf(name, "%ssbskel_%d.bin", SBDirOf(variant), body);
		if (Pak::Stream *f = SBFile(name))
		{
			UINT32 h = 0;
			k = std::make_shared<std::array<float, 66>>();
			if (fread(&h, 4, 1, f) != 1 || h != 0x314B5342 || fread(k->data(), 4, 66, f) != 66) k.reset();
			fclose(f);
		}
		it = s_k.emplace(key, k).first;
	}
	return it->second ? it->second->data() : nullptr;
}

// 12/29 (owner: Akemi's own model): one skin over all the bones. 2 hanging chains (the head's axis their level follows, how many nodes, their
// places in the head's frame: the fixed root, then the nodes); vertices: u v, then 4 x (our part name or 19 20 21 = the chains' nodes,
// weight, position, normal in that one's frame); groups: kind (0 always, 1 / 2 the hands nm 14 / 13), shape (0 fist, 1, 2 open), n x (texture |
// flags, 3 vertices)
struct SBSkin
{
	struct Chain { UINT32 axis = 0, n = 0; float p[3][3] = {}; } chain[2];
	struct Group { UINT32 kind = 0, shape = 0; std::vector<int> t; };
	std::vector<std::array<float, 34>> v;
	std::vector<Group> g;
};
// 12/30 (owner: "Akemi's lower body as Hikaru's, the textures Akemi's"): Hikaru's hip, legs and feet (her own set in sbchars.pak; Akemi stands on
// her bones) in Akemi's textures. Trousers: the game has a picture of the front and one of the back; each goes round its half of the cloth,
// from side to side, and down it by the height. Shoes: each triangle takes the plane of Akemi's nearest one. Hikaru's own welds close the
// joints: a welded vertex is the other part's. S, t: Akemi's skin with her own legs, which are taken out. false = as it was
static bool SBAkemiLegs(SBSkin &S, std::vector<int> &t)
{
	static const struct { int name; UINT32 addr; } kLeg[] = { { 0, 0x16AD40 }, { 3, 0x16B159 }, { 4, 0x16AFBD }, { 5, 0x16967A }, { 6, 0x1693CF }, { 7, 0x16915C }, { 8, 0x168EDE }, { 15, 0x16BB5A }, { 16, 0x16BA2E } };
	struct Tri { int tex; float p[3][3], n[3][3]; int vof[3]; };
	std::vector<Tri> T[19];
	const SBBraidSet &PS = SBBraidData(1); const SBWeldSet &W = SBWeldData(1); const float *K = SBSkelK(1, 2);
	if (!K) return false;
	for (const auto &l : kLeg)
	{
		const std::vector<float> *v = FindPartOver(l.addr, 1); const std::vector<int> *vo = FindVof(l.addr, 1); const auto c = PS.partC.find(l.addr);
		if (!v || v->empty() || !vo || vo->size() * 25 != v->size() * 3 || c == PS.partC.end()) return false;
		for (size_t i = 0; i < v->size() / 25; i++)
		{
			const float *f = v->data() + i * 25; Tri a; a.tex = (int) f[0];
			for (int k = 0; k < 3; k++) { for (int j = 0; j < 3; j++) { a.p[k][j] = f[1 + k * 8 + j] - c->second[j]; a.n[k][j] = f[4 + k * 8 + j]; } a.vof[k] = (*vo)[i * 3 + k]; }
			T[l.name].push_back(a);
		}
	}
	// where a part's vertex (its place in Hikaru's data) really is: part, position, normal
	struct At { int name; float v[6]; };
	std::unordered_map<int, At> at[19];
	for (const auto &l : kLeg) for (const Tri &a : T[l.name]) for (int k = 0; k < 3; k++) if (a.vof[k] >= 0)
		{ At q; q.name = l.name; for (int j = 0; j < 3; j++) { q.v[j] = a.p[k][j]; q.v[3 + j] = a.n[k][j]; } at[l.name].emplace(a.vof[k], q); }
	for (const SBWeldRec &w : W.recs)
		if (w.body == 2 && w.a < 19 && w.b < 19)
			for (size_t i = 0; i < w.src.size(); i++) { const auto s = at[w.a].find((int) w.src[i]); if (s != at[w.a].end()) { const At q = s->second; at[w.b][(int) w.dst[i]] = q; } }
	auto face = [](const float p[3][3], const float n[3][3], float *o)	// the triangle's own normal, to the side its vertices' point to
	{
		float a[3], c[3], l = 0, d = 0;
		for (int j = 0; j < 3; j++) { a[j] = p[1][j] - p[0][j]; c[j] = p[2][j] - p[0][j]; }
		for (int j = 0; j < 3; j++) { const int e = (j + 1) % 3, f = (j + 2) % 3; o[j] = a[e] * c[f] - a[f] * c[e]; l += o[j] * o[j]; d += o[j] * (n[0][j] + n[1][j] + n[2][j]); }
		l = std::sqrt(l); if (l < 1e-12f) l = 1; if (d < 0) l = -l;
		for (int j = 0; j < 3; j++) o[j] /= l;
	};
	std::vector<int> keep; std::vector<std::array<float, 34>> v2 = S.v;
	struct Shoe { float p[3][3], uv[3][2], n[3], c[3]; }; std::vector<Shoe> shoe[2];
	for (size_t i = 0; i < t.size(); i += 4)
	{
		const int nm = (int) S.v[t[i + 1]][2];
		if (nm == 7 || nm == 8)
		{
			Shoe s; float n[3][3];
			for (int k = 0; k < 3; k++) { const auto &a = S.v[t[i + 1 + k]]; for (int j = 0; j < 3; j++) { s.p[k][j] = a[4 + j]; n[k][j] = a[7 + j]; } s.uv[k][0] = a[0]; s.uv[k][1] = a[1]; }
			face(s.p, n, s.n); for (int j = 0; j < 3; j++) s.c[j] = (s.p[0][j] + s.p[1][j] + s.p[2][j]) / 3;
			shoe[nm - 7].push_back(s);
		}
		if ((nm == 0 && t[i] != 10) || (nm >= 3 && nm <= 8)) continue;	// (10: the skin above the trousers)
		keep.insert(keep.end(), t.begin() + i, t.begin() + i + 4);
	}
	if (shoe[0].empty() || shoe[1].empty()) return false;
	auto add = [&](const Tri &a, int nm, int tex, const float uv[3][2])
	{
		keep.push_back(tex | 0x10000);	// 12/31 (owner: Akemi's inner thighs are not there): both sides, as Hikaru's own; bent at the hip a triangle can turn against its vertices' normals
		for (int k = 0; k < 3; k++)
		{
			std::array<float, 34> o = {};
			o[0] = uv[k][0]; o[1] = uv[k][1]; o[2] = (float) nm; o[3] = 1.0f; o[10] = o[18] = o[26] = -1.0f;
			for (int j = 0; j < 3; j++) { o[4 + j] = a.p[k][j]; o[7 + j] = a.n[k][j]; }
			const auto q = at[nm].find(a.vof[k]);
			if (a.vof[k] >= 0 && q != at[nm].end()) { o[2] = (float) q->second.name; for (int j = 0; j < 6; j++) o[4 + j] = q->second.v[j]; }
			keep.push_back((int) v2.size()); v2.push_back(o);
		}
	};
	for (int nm : { 0, 3, 4, 5, 6 })
		for (const Tri &a : T[nm])
		{
			float n[3], uv[3][2];
			face(a.p, a.n, n);
			const float side = n[1] > 0 ? 1.0f : -1.0f;
			for (int k = 0; k < 3; k++)
			{
				const float x = a.p[k][0];
				float lo[2] = { 9, 9 }, hi[2] = { -9, -9 };	// how wide the part is there
				for (const Tri &b : T[nm]) for (int e = 0; e < 3; e++)
				{
					const float *p = b.p[e], *q = b.p[(e + 1) % 3];
					if (b.tex < 0 || (p[0] - x) * (q[0] - x) > 0) continue;
					for (int h = 0; h < 2; h++)
					{
						const float f = p[0] != q[0] ? (x - p[0]) / (q[0] - p[0]) : (float) h;
						for (int j = 0; j < 2; j++) { const float z = p[1 + j] + f * (q[1 + j] - p[1 + j]); lo[j] = std::min(lo[j], z); hi[j] = std::max(hi[j], z); }
					}
				}
				float w = std::atan2((a.p[k][1] - (hi[0] + lo[0]) / 2) / std::max((hi[0] - lo[0]) / 2, 1e-4f) * side, (a.p[k][2] - (hi[1] + lo[1]) / 2) / std::max((hi[1] - lo[1]) / 2, 1e-4f));
				if (w < -1.5707963f) w += 6.2831853f;
				uv[k][0] = std::clamp(0.06f + 0.88f * w / 3.1415927f, 0.02f, 0.98f);
				uv[k][1] = std::clamp(nm == 0 ? (x - 0.022f) / 0.308f : nm < 5 ? 0.08f + x * 1.1316f : 0.555f + x * 0.7107f, 0.01f, 0.99f);
				if (a.tex < 0) { uv[k][0] = 0.3f + a.p[k][2]; uv[k][1] = 0.5f + a.p[k][1]; }	// the inside of the waist
			}
			add(a, nm, nm == 0 ? (side > 0 && a.tex >= 0 ? 12 : 11) : side > 0 ? 1 : 2, uv);
		}
	for (int f = 0; f < 2; f++)
		for (int nm : { 7 + f, 15 + f })
			for (const Tri &a : T[nm])
			{
				float p[3][3], n[3], c[3], uv[3][2];
				for (int k = 0; k < 3; k++) for (int j = 0; j < 3; j++) p[k][j] = a.p[k][j] + (nm >= 15 ? K[(f ? 21 : 17) * 3 + j] : 0);
				face(p, a.n, n); for (int j = 0; j < 3; j++) c[j] = (p[0][j] + p[1][j] + p[2][j]) / 3;
				const Shoe *best = nullptr; float bd = 1e9f;
				for (const Shoe &s : shoe[f])
				{
					float d = 0, e = 1;
					for (int j = 0; j < 3; j++) { d += (s.c[j] - c[j]) * (s.c[j] - c[j]); e -= s.n[j] * n[j]; }
					d = std::sqrt(d) + 0.3f * e;
					if (d < bd) { bd = d; best = &s; }
				}
				float e1[3], e2[3], a11 = 0, a12 = 0, a22 = 0;
				for (int j = 0; j < 3; j++) { e1[j] = best->p[1][j] - best->p[0][j]; e2[j] = best->p[2][j] - best->p[0][j]; a11 += e1[j] * e1[j]; a12 += e1[j] * e2[j]; a22 += e2[j] * e2[j]; }
				const float D = std::max(a11 * a22 - a12 * a12, 1e-12f);
				for (int k = 0; k < 3; k++)
				{
					float r1 = 0, r2 = 0;
					for (int j = 0; j < 3; j++) { r1 += (p[k][j] - best->p[0][j]) * e1[j]; r2 += (p[k][j] - best->p[0][j]) * e2[j]; }
					const float s = (r1 * a22 - r2 * a12) / D, u = (r2 * a11 - r1 * a12) / D;
					for (int i = 0; i < 2; i++) uv[k][i] = std::clamp(best->uv[0][i] + s * (best->uv[1][i] - best->uv[0][i]) + u * (best->uv[2][i] - best->uv[0][i]), 0.02f, 0.98f);
				}
				add(a, nm, 0, uv);
			}
	S.v = std::move(v2); t = std::move(keep);
	return true;
}
// Akemi from the game's own ROM (owner: "Akemi's parts and looks, Hikaru's base and stance, Shenlong's moves"): the enemy Akemi's parts (her
// elbows and forearms are apart). The place is where a part's joint is in it (measured from the game's own drawing); her bones are not as long
// as Hikaru's, on whose skeleton she stands, so each part is made longer or shorter along its bone
static const SBSkin *SBAkemiSkin(const std::function<void(UINT32)> &cache)
{
	struct Part { UINT32 addr; int name; float joint[3]; };
	static const Part kPart[] = { { 0x167BA4, 8, { -0.0007f, 0.0637f, 0.0702f } }, { 0x167C92, 7, { 0.0003f, 0.0638f, 0.0702f } }, { 0x167D80, 6, { -0.2687f, 0.0216f, -0.0031f } }, { 0x167E39, 5, { -0.2687f, 0.0216f, 0.0027f } }, { 0x167EF2, 2, { 0.0151f, 0.0000f, -0.1149f } }, { 0x16827D, 10, { -0.1181f, 0.0040f, 0.0011f } }, { 0x16843F, 9, { -0.1182f, 0.0045f, -0.0016f } }, { 0x168601, 0, { -0.1156f, 0.0144f, 0.0000f } }, { 0x168779, 4, { -0.2105f, -0.0010f, 0.0081f } }, { 0x168881, 3, { -0.2105f, -0.0010f, -0.0085f } }, { 0x168989, 1, { -0.1135f, 0.0469f, -0.0000f } }, { 0x168BC8, 14, { -0.0540f, 0.0053f, 0.0325f } }, { 0x168C8E, 13, { -0.0534f, 0.0053f, -0.0330f } }, { 0x168D54, 12, { -0.0277f, 0.0128f, 0.0391f } }, { 0x168DAF, 12, { -0.1287f, 0.0048f, 0.0401f } }, { 0x168E19, 11, { -0.0271f, 0.0128f, -0.0396f } }, { 0x168E74, 11, { -0.1281f, 0.0048f, -0.0406f } } };
	static const float kFit[15][3] = { { 1.36f, 1, .95f }, { 1.28f, 1, .95f }, { 1, 1, 1 }, { .836f, 1, 1 }, { .836f, 1, 1 }, { 1.009f, 1, 1 }, { 1.009f, 1, 1 }, { 1, .72f, 1 }, { 1, .72f, 1 },
		{ 1.02f, 1, 1 }, { 1.02f, 1, 1 }, { .92f, 1, 1 }, { .92f, 1, 1 }, { 1, 1, 1 }, { 1, 1, 1 } };
	static SBSkin s_skin; static int s_state = 0;
	if (s_state) return s_state > 0 ? &s_skin : nullptr;
	s_state = -1;
	LoadSBTextures();
	if (s_skinTexBase < 0) return nullptr;
	for (int c = 0; c < 2; c++) { s_skin.chain[c].axis = c ? 0 : 1; s_skin.chain[c].n = 2; s_skin.chain[c].p[1][0] = -.05f; }	// no hanging hair: nothing hangs on them
	SBSkin::Group g;
	for (const Part &p : kPart)
	{
		std::vector<SBTaken> T;
		s_akTake = &T; cache(p.addr); s_akTake = nullptr;
		for (const SBTaken &t : T)
		{
			int tex = -1; float lo[2] = { 1e9f, 1e9f };
			for (int k = 0; k < 21; k++) if (!memcmp(s_akRect[k], t.rect, sizeof(t.rect))) tex = k;
			if (tex < 0) { printf("Akemi: another texture in part %06X (%d %d %d %d)\n", p.addr, t.rect[0], t.rect[1], t.rect[2], t.rect[3]); return nullptr; }	// not the ROM we know
			for (const FVertex &v : t.v) for (int j = 0; j < 2; j++) lo[j] = std::min(lo[j], v.base.texcoords[j]);
			for (size_t q = 0; q + 4 <= t.v.size(); q += 4)
				for (int half = 0; half < 2; half++)
				{
					const Vertex *V[3] = { &t.v[q].base, &t.v[q + 1 + half].base, &t.v[q + 2 + half].base };
					if (Vertex::Equal(*V[0], *V[1]) || Vertex::Equal(*V[1], *V[2]) || Vertex::Equal(*V[0], *V[2])) continue;
					g.t.push_back(tex);
					for (const Vertex *w : V)
					{
						std::array<float, 34> o = {};
						for (int j = 0; j < 2; j++) o[j] = w->texcoords[j] - std::floor(lo[j]);
						o[2] = (float) p.name; o[3] = 1.0f; o[10] = o[18] = o[26] = -1.0f;
						for (int j = 0; j < 3; j++) { o[4 + j] = (w->pos[j] - p.joint[j]) * kFit[p.name][j]; o[7 + j] = w->normal[j]; }
						g.t.push_back((int) s_skin.v.size()); s_skin.v.push_back(o);
					}
				}
		}
	}
	if (g.t.empty()) return nullptr;
	if (!SBAkemiLegs(s_skin, g.t)) printf("Akemi: her own legs (Hikaru's are not in the pack)\n");
	s_skin.g.push_back(std::move(g)); s_state = 1;
	printf("Akemi: %u triangles from the game's ROM\n", (unsigned) (s_skin.g[0].t.size() / 4));
	return &s_skin;
}
struct SBSkinState { float rel[19][16] = {}; bool known[19] = {}; UINT64 frame = 0; float eye[16] = {}; float pos[2][3][3] = {}, vel[2][3][3] = {}; };
static SBSkinState s_sbSkinState[8];
// The skin's triangles as partover floats in the frame "to", from the bones' frames (view space); has: which of 0-18 there are
static bool SBSkinTriangles(const SBSkin &S, int slot, const float (*bone)[16], const bool *has, const float *to, std::vector<float> &out)
{
	static const int up[19] = { -1, 0, 1, 0, 0, 3, 4, 5, 6, 1, 1, 9, 10, 11, 12, 7, 8, 1, 1 };	// a bone the distant figures lack: the one before it
	float iT[16], M[22][16];
	SBSkinState &st = s_sbSkinState[slot & 7];
	if (!Invert4(to, iT)) return false;
	// The game leaves out parts outside the picture: such a bone stands to its neighbour as it last did
	static float s_rel[19][16];
	static bool s_known[19] = {};
	bool ok[19];
	for (int nm = 0; nm < 19; nm++) { ok[nm] = has[nm]; if (ok[nm]) memcpy(M[nm], bone[nm], sizeof(M[nm])); }
	for (int nm = 1; nm < 19; nm++)
	{
		float iU[16];
		if (!ok[nm] || !ok[up[nm]] || !Invert4(M[up[nm]], iU)) continue;
		Mul4(iU, M[nm], st.rel[nm]); memcpy(s_rel[nm], st.rel[nm], sizeof(s_rel[nm]));
		st.known[nm] = s_known[nm] = true;
	}
	for (int pass = 0; pass < 6; pass++)	// first towards the hip, then out to the ends
		for (int nm = 1; nm < 19; nm++)
		{
			const int u = up[nm];
			const float *rel = st.known[nm] ? st.rel[nm] : s_known[nm] ? s_rel[nm] : nullptr;
			float iR[16];
			if (ok[nm] == ok[u]) continue;
			if (ok[u]) { if (rel) Mul4(M[u], rel, M[nm]); else memcpy(M[nm], M[u], sizeof(M[nm])); ok[nm] = true; }
			else if (rel && Invert4(rel, iR)) { Mul4(M[nm], iR, M[u]); ok[u] = true; }
		}
	for (int nm = 0; nm < 19; nm++) if (!ok[nm]) return false;
	const float *H = M[2], sc = std::sqrt(H[0] * H[0] + H[1] * H[1] + H[2] * H[2]);
	float iE[16], cam[16], iC[16];
	static const float s_still[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };	// the character select: a camera that stands still
	const float *eye = g_spkEyeMat[16] != 0 ? (const float *) g_spkEyeMat : s_still;
	bool reset = st.frame + 1 != s_sbFrame || !Invert4(st.eye, iE);
	if (!reset) Mul4(eye, iE, cam);
	const bool chest = Invert4(M[1], iC);
	for (int c = 0; c < 2; c++)
	{
		const SBSkin::Chain &C = S.chain[c];
		float len[3] = {}, rest[3][3];
		for (UINT32 i = 0; i < C.n; i++)
		{
			Pt4(H, C.p[i], rest[i]);
			if (i) for (int j = 0; j < 3; j++) len[i] += (C.p[i][j] - C.p[i - 1][j]) * (C.p[i][j] - C.p[i - 1][j]);
			len[i] = std::sqrt(len[i]) * sc;
		}
		if (!reset)	// what was kept follows the camera's own move
			for (UINT32 i = 0; i < C.n; i++)
			{
				float q[3]; const float *V = st.vel[c][i];
				Pt4(cam, st.pos[c][i], q); memcpy(st.pos[c][i], q, sizeof(q));
				for (int r = 0; r < 3; r++) q[r] = cam[r] * V[0] + cam[4 + r] * V[1] + cam[8 + r] * V[2];
				memcpy(st.vel[c][i], q, sizeof(q));
				if (!std::isfinite(st.pos[c][i][0] + st.pos[c][i][1] + st.pos[c][i][2] + q[0] + q[1] + q[2])) reset = true;
			}
		float d2 = 0;
		for (int j = 0; j < 3; j++) d2 += (rest[0][j] - st.pos[c][0][j]) * (rest[0][j] - st.pos[c][0][j]);
		if (reset || d2 > 0.25f * sc * sc) { memcpy(st.pos[c], rest, sizeof(rest)); memset(st.vel[c], 0, sizeof(st.vel[c])); }
		memcpy(st.pos[c][0], rest[0], sizeof(rest[0]));
		for (UINT32 i = 1; i < C.n; i++)
		{
			float *P = st.pos[c][i], *V = st.vel[c][i]; const float *Q = st.pos[c][i - 1];
			float p[3], d[3], l[3];
			const float *Y = &eye[4], yl = std::sqrt(Y[0] * Y[0] + Y[1] * Y[1] + Y[2] * Y[2]);
			for (int j = 0; j < 3; j++) p[j] = P[j] + V[j] * 0.90f - (yl > 0 ? Y[j] / yl * 0.0110f * sc : 0.0f);
			for (int j = 0; j < 3; j++) p[j] = p[j] * 0.95f + rest[i][j] * 0.05f;
			if (chest)	// not into the neck and the back
			{
				Pt4(iC, p, l);
				if (c == 0 && l[1] < 0.13f) { l[1] = 0.13f; Pt4(M[1], l, p); }
			}
			float hc[3];	// nor into the head: a ball of 13 cm, and no farther than 60 degrees from where the hair is tied
			const float hp[3] = { 0.0f, 0.0f, 0.13f }, hr = 0.13f * sc;
			Pt4(H, hp, hc);
			for (int j = 0; j < 3; j++) d[j] = p[j] - hc[j];
			const float hd = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
			if (hd > 1e-9f && hd < hr) for (int j = 0; j < 3; j++) p[j] = hc[j] + d[j] / hd * hr;
			for (int j = 0; j < 3; j++) { d[j] = p[j] - Q[j]; l[j] = (rest[i][j] - rest[i - 1][j]) / len[i]; }
			float dl = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
			if (dl > 1e-9f)
			{
				for (int j = 0; j < 3; j++) d[j] /= dl;
				const float along = d[0] * l[0] + d[1] * l[1] + d[2] * l[2];
				if (along < 0.5f)
				{
					float s[3];
					for (int j = 0; j < 3; j++) s[j] = d[j] - along * l[j];
					const float sl = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
					for (int j = 0; j < 3; j++) d[j] = 0.5f * l[j] + (sl > 1e-6f ? 0.8660254f * s[j] / sl : 0.0f);
				}
				for (int j = 0; j < 3; j++) p[j] = Q[j] + d[j] * len[i];
			}
			for (int j = 0; j < 3; j++) { V[j] = p[j] - P[j]; P[j] = p[j]; }
		}
		// the nodes' frames: x along the chain, y as level with the head's axis as it can be
		for (UINT32 i = 1; i < C.n; i++)
		{
			const UINT32 a = i + 1 < C.n ? i : i - 1;
			float x[3], y[3], z[3], r[3];
			for (int j = 0; j < 3; j++) { x[j] = st.pos[c][a + 1][j] - st.pos[c][a][j]; r[j] = H[C.axis * 4 + j]; }
			auto unit = [](float *v) { const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 1e-12f) for (int j = 0; j < 3; j++) v[j] /= l; };
			auto cross = [](const float *a, const float *b, float *o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; };
			unit(x); cross(x, r, z); unit(z); cross(z, x, y);
			float *m = M[c == 0 ? 18 + i : 21];
			for (int j = 0; j < 3; j++) { m[j] = x[j] * sc; m[4 + j] = y[j] * sc; m[8 + j] = z[j] * sc; m[12 + j] = st.pos[c][i][j]; }
			m[3] = m[7] = m[11] = 0; m[15] = 1;
		}
	}
	st.frame = s_sbFrame; memcpy(st.eye, eye, sizeof(st.eye));
	float R[22][16];
	for (int i = 0; i < 22; i++) Mul4(iT, M[i], R[i]);
	static std::vector<std::array<float, 8>> s_v;
	s_v.resize(S.v.size());
	for (size_t k = 0; k < S.v.size(); k++)
	{
		const auto &v = S.v[k]; auto &o = s_v[k];
		o = { 0, 0, 0, 0, 0, 0, v[0], v[1] };
		for (int b = 0; b < 4; b++)
		{
			const float *e = &v[2 + b * 8]; const int nm = (int) e[0]; const float w = e[1];
			if (nm < 0 || nm >= 22 || w <= 0) continue;
			const float *m = R[nm];
			for (int r = 0; r < 3; r++)
			{
				o[r] += w * (m[r] * e[2] + m[4 + r] * e[3] + m[8 + r] * e[4] + m[12 + r]);
				o[3 + r] += w * (m[r] * e[5] + m[4 + r] * e[6] + m[8 + r] * e[7]);
			}
		}
		const float l = std::sqrt(o[3] * o[3] + o[4] * o[4] + o[5] * o[5]);
		if (l > 0) for (int j = 3; j < 6; j++) o[j] /= l;
	}
	out.clear();
	for (const auto &g : S.g)
	{
		if (g.kind)	// the hands' shapes come as 12 steps from the fist to the open hand
		{
			const int v = g_sbHand[slot & 7][g.kind - 1], step = v < 0 || (v & 0x100) ? 0 : v & 0xFF;
			if (g.shape != (step < 3 ? 0u : step < 8 ? 1u : 2u)) continue;
		}
		for (size_t k = 0; k + 4 <= g.t.size(); k += 4)
		{
			out.push_back((float) (g.t[k] + s_skinTexBase));
			for (int j = 1; j < 4; j++) out.insert(out.end(), s_v[g.t[k + j]].begin(), s_v[g.t[k + j]].end());
		}
	}
	return !out.empty();
}

// 12/21 (owner, 8 linked: a gap at the four new characters' shoulders): the levels of detail that play with many players
// have no bone for SB's shoulder caps (waki), which were fixed to the trunk (mune) at a mean turn, without their welds.
// partover[/base]/XXXXXX.lwk (export8.py) marks them in the trunk's triangles: 'LWK1', u32 n vertices, 2 x (u32 name, 9 f32
// mean turn by rows), n x i32 (-1 or cap 0/1 << 24 | vertex in the cap's own .bin)
struct SBCaps { UINT32 name[2]; float R[2][9]; std::vector<int> v; };
static const SBCaps *FindCaps(UINT32 addr, int variant)
{
	static std::unordered_map<UINT32, std::shared_ptr<SBCaps>> s_caps;
	const UINT32 key = SBKey(addr, variant);
	auto it = s_caps.find(key);
	if (it == s_caps.end())
	{
		std::shared_ptr<SBCaps> c;
		char name[64];
		sprintf(name, "%s%06X.lwk", SBDirOf(variant), addr);
		if (Pak::Stream *f = SBFile(name))
		{
			UINT32 h[2] = {};
			c = std::make_shared<SBCaps>();
			bool ok = fread(h, 4, 2, f) == 2 && h[0] == 0x314B574C && h[1] < 300000;
			for (int i = 0; i < 2 && ok; i++) ok = fread(&c->name[i], 4, 1, f) == 1 && c->name[i] < 32 && fread(c->R[i], 4, 9, f) == 9;
			if (ok) { c->v.resize(h[1]); ok = fread(c->v.data(), 4, h[1], f) == h[1]; }
			if (!ok) c.reset();
			fclose(f);
		}
		it = s_caps.emplace(key, c).first;
	}
	return it->second.get();
}
// 12/21: after the scene is built, each Spikers Battle player's welded parts (see SBWeldData) are made again for this
// frame from a copy of their partover triangles with the welded vertices moved, as dynamic models (polygon-RAM buffer)
void CNew3D::SBWeldPass()
{
	s_sbFrame++;
	if (s_sbDrawn.empty()) return;
	static std::unordered_map<UINT64, std::unordered_map<UINT32, int>> s_vofIndex;	// (addr, variant) -> SB offset -> first vertex
	for (int slot = 0; slot < 8; slot++)
	{
		int byName[32];
		for (int &x : byName) x = -1;
		int variant = -1, body = -1;
		for (size_t i = 0; i < s_sbDrawn.size(); i++)
		{
			const SBDrawn &e = s_sbDrawn[i];
			if (e.slot != slot) continue;
			if (variant < 0) variant = e.variant;
			if (e.variant != variant) continue;
			const SBWeldSet &W = SBWeldData(variant);
			auto it = W.part.find(e.addr);
			if (it == W.part.end()) continue;
			const int nm = (int)(it->second & 255);
			body = (int)(it->second >> 8);
			if (nm < 32 && byName[nm] < 0) byName[nm] = (int)i;
		}
		if (variant < 0 || body < 0) continue;
		const SBWeldSet &W = SBWeldData(variant);
		// the caps drawn as triangles of the trunk: their part and place, as if drawn by themselves
		const SBCaps *caps = byName[1] >= 0 ? FindCaps(s_sbDrawn[byName[1]].addr, variant) : nullptr;
		UINT32 capAddr[2] = {};
		float capMat[2][16];
		bool capOk[2] = {};
		if (const float *K = SBSkelK(variant, body))
		{
			const SBBraidSet &PS = SBBraidData(variant);	// its sbpart.bin: each part's c (its SB origin in the part)
			auto frameOf = [&](int nm, float *F) -> bool
			{
				if (nm >= 32 || byName[nm] < 0) return false;
				const SBDrawn &e = s_sbDrawn[byName[nm]];
				auto c = PS.partC.find(e.addr);
				if (c == PS.partC.end()) return false;
				memcpy(F, m_nodes[e.node].models[e.model].modelMat, 16 * sizeof(float));
				Move4(F, c->second[0], c->second[1], c->second[2]);
				return true;
			};
			float oldF[32][16], newF[32][16];
			bool has[32] = {}, done[32] = {};
			for (int nm = 0; nm < 19; nm++) has[nm] = frameOf(nm, oldF[nm]);
			static FILE *hl = DevEnv("PONMI_HANDLOG") ? fopen("handlog.txt", "w") : nullptr;	// TEMP 12/21: the hands' scale
			if (hl && (s_sbFrame % 20) == 0)
			{
				auto len3 = [](const float *m, int c) { return std::sqrt(m[c * 4] * m[c * 4] + m[c * 4 + 1] * m[c * 4 + 1] + m[c * 4 + 2] * m[c * 4 + 2]); };
				fprintf(hl, "%llu s%d b%d", (unsigned long long)s_sbFrame, slot, body);
				for (int nm : { 1, 11, 12, 13, 14 })
					if (has[nm]) fprintf(hl, " %d:%06X %.3f %.3f %.3f", nm, s_sbDrawn[byName[nm]].addr, len3(oldF[nm], 0), len3(oldF[nm], 1), len3(oldF[nm], 2));
					else fprintf(hl, " %d:-", nm);
				int nte = 0;
				for (size_t i = 0; i < s_sbDrawn.size(); i++)
				{
					const SBDrawn &e = s_sbDrawn[i];
					auto it = W.part.find(e.addr);
					if (e.slot == slot && it != W.part.end() && ((it->second & 255) == 13 || (it->second & 255) == 14))
					{
						nte++;
						const float *M = m_nodes[e.node].models[e.model].modelMat;
						fprintf(hl, " [%06X %.3f %.3f %.3f]", e.addr, len3(M, 0), len3(M, 1), len3(M, 2));
					}
				}
				fprintf(hl, " te_copies %d\n", nte);
				fflush(hl);
			}
			// child, parent, then up to two skeleton entries (-1 none); -2: keep the place against the parent
			static const int chain[][4] = {
				{ 1, 0, -1, -1 }, { 2, 1, 0, 1 }, { 18, 1, 0, 3 }, { 17, 1, 0, 8 }, { 10, 18, 4, -1 }, { 9, 17, 9, -1 },
				{ 12, 10, 5, -1 }, { 11, 9, 10, -1 }, { 14, 12, 6, 7 }, { 13, 11, 11, 12 },
				{ 3, 0, 13, 14 }, { 4, 0, 13, 18 }, { 5, 3, 15, -1 }, { 6, 4, 19, -1 }, { 7, 5, 16, -1 }, { 8, 6, 20, -1 },
				{ 15, 7, 17, -1 }, { 16, 8, 21, -1 } };
			if (has[0]) { memcpy(newF[0], oldF[0], sizeof(newF[0])); done[0] = true; }
			for (const auto &ch : chain)
			{
				const int c = ch[0], p = ch[1];
				// the cap goes from the trunk's joint to the arm's: the mean turn, and the smallest turn that brings its end there
				if (caps && (c == 9 || c == 10) && has[c] && has[1] && done[1] && !done[p])
				{
					const int w = caps->name[0] == (UINT32) p ? 0 : 1;
					const float *k0 = K, *k1 = K + (p == 18 ? 3 : 8) * 3, *k2 = K + ch[2] * 3, *R = caps->R[w];
					for (const auto &pr : W.part) if (pr.second == ((UINT32) p | ((UINT32) body << 8))) { capAddr[w] = pr.first; break; }
					auto pc = PS.partC.find(capAddr[w]);
					float iM[16], d[3], a[3];
					if (caps->name[w] == (UINT32) p && pc != PS.partC.end() && Invert4(oldF[1], iM))
					{
						Pt4(iM, &oldF[c][12], d);
						for (int j = 0; j < 3; j++) { d[j] -= k0[j] + k1[j]; a[j] = R[j * 3] * k2[0] + R[j * 3 + 1] * k2[1] + R[j * 3 + 2] * k2[2]; }
						const float ld = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), la = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
						const float co = ld > 0 && la > 0 ? (d[0] * a[0] + d[1] * a[1] + d[2] * a[2]) / (ld * la) : -1.0f;
						if (co > -0.9f)
						{
							for (int j = 0; j < 3; j++) { d[j] /= ld; a[j] /= la; }
							const float v[3] = { a[1] * d[2] - a[2] * d[1], a[2] * d[0] - a[0] * d[2], a[0] * d[1] - a[1] * d[0] }, q = 1.0f / (1.0f + co);
							const float T[9] = { co + q * v[0] * v[0], q * v[0] * v[1] - v[2], q * v[0] * v[2] + v[1],
								q * v[0] * v[1] + v[2], co + q * v[1] * v[1], q * v[1] * v[2] - v[0],
								q * v[0] * v[2] - v[1], q * v[1] * v[2] + v[0], co + q * v[2] * v[2] };
							float L[16] = {};
							for (int r = 0; r < 3; r++)
							{
								for (int j = 0; j < 3; j++) L[j * 4 + r] = T[r * 3] * R[j] + T[r * 3 + 1] * R[3 + j] + T[r * 3 + 2] * R[6 + j];
								L[12 + r] = k0[r] + k1[r];
							}
							L[15] = 1.0f;
							Mul4(newF[1], L, newF[p]);
							done[p] = true;
							memcpy(capMat[w], newF[p], sizeof(capMat[w]));
							Move4(capMat[w], -pc->second[0], -pc->second[1], -pc->second[2]);
							capOk[w] = true;
						}
					}
				}
				if (!has[c] || !done[p]) continue;
				if (ch[2] == -2)
				{
					float ip[16];
					if (!Invert4(oldF[p], ip)) continue;
					Mul4(ip, oldF[c], newF[c]);
					Mul4(newF[p], newF[c], newF[c]);
				}
				else
				{
					float o[3] = { 0, 0, 0 };
					for (int k = 2; k < 4; k++)
						if (ch[k] >= 0) for (int j = 0; j < 3; j++) o[j] += K[ch[k] * 3 + j];
					memcpy(newF[c], oldF[c], sizeof(newF[c]));
					Pt4(newF[p], o, &newF[c][12]);
				}
				done[c] = true;
			}
			if (const SBSkin *skin = variant != 4 || body != 3 ? nullptr : SBAkemiSkin([this](UINT32 a) { Model m; m.meshes = std::make_shared<std::vector<Mesh>>(); m.dynamic = true; CacheModel(&m, TranslateModelAddress(a)); }))	// 12/29: one skin in place of all the parts
			{
				for (int nm = 0; nm < 19; nm++)	// cut off from the hip by a part outside the picture: as the game has it
					if (has[nm] && !done[nm]) { memcpy(newF[nm], oldF[nm], sizeof(newF[nm])); done[nm] = true; }
				int anchor = -1;	// the part whose place in the picture's list the skin takes
				for (int nm : { 1, 0, 2, 3, 4, 9, 10, 17, 18, 5, 6, 11, 12, 13, 14, 7, 8, 15, 16 }) if (byName[nm] >= 0 && done[nm]) { anchor = byName[nm]; break; }
				const SBDrawn &b = s_sbDrawn[anchor >= 0 ? anchor : 0];
				float at[16];
				memcpy(at, m_nodes[b.node].models[b.model].modelMat, sizeof(at));
				static std::vector<float> s_t;
				if (anchor >= 0 && SBSkinTriangles(*skin, slot, newF, done, at, s_t))
				{
					static const auto s_none = std::make_shared<std::vector<Mesh>>();
					Model &m = m_nodes[b.node].models[b.model];
					m.meshes = std::make_shared<std::vector<Mesh>>();
					m.dynamic = true;
					s_partOverCur = &s_t;
					CacheModel(&m, b.data);
					s_partOverCur = nullptr;
					for (size_t i = 0; i < s_sbDrawn.size(); i++)
					{
						const SBDrawn &e = s_sbDrawn[i];
						if ((int) i == anchor || e.slot != slot || e.variant != variant) continue;
						auto it = W.part.find(e.addr);
						if (it == W.part.end()) continue;
						Model &o = m_nodes[e.node].models[e.model];
						const bool copy = (it->second & 255) == 1;	// the trunk drawn a second time: the same skin
						o.meshes = copy ? m.meshes : s_none;
						o.dynamic = true;
						if (copy) memcpy(o.modelMat, at, sizeof(at));
					}
					continue;
				}
			}
			static FILE *pl = DevEnv("PONMI_PLACELOG") ? fopen("placelog.txt", "w") : nullptr;	// TEMP 12/22: each part's joint: the game's place and ours
			if (pl && (s_sbFrame % 30) == 0)
			{
				fprintf(pl, "%llu s%d b%d v%d", (unsigned long long) s_sbFrame, slot, body, variant);
				for (int nm = 0; nm < 19; nm++) if (has[nm] && done[nm]) fprintf(pl, " | %d %.4f %.4f %.4f %.4f %.4f %.4f", nm, oldF[nm][12], oldF[nm][13], oldF[nm][14], newF[nm][12], newF[nm][13], newF[nm][14]);
				fprintf(pl, "\n"); fflush(pl);
			}
			// 12/24 (owner: the hands of Spikeout's four look thin, small when they walk and run): Spikers Battle's fist is thinner
			// from the back to the palm (its z) than Spikeout's own. As thick as that one here: x kFist for the fist, down to
			// x1 at 40% of the way to the open hand (measured: thick.py; the hand models of a grip lie in a row, fist first)
			if (variant == 0 && body < 4)
			{
				static const float kFist[4] = { 1.41f, 1.25f, 1.29f, 1.23f };
				static const UINT32 kGrip[4][2][2] = { { { 0x2B19C6, 0x2B7D23 }, { 0x2B804F, 0x2BE3AC } }, { { 0x2BE6D8, 0x2C4B5A }, { 0x2C4E98, 0x2CB31A } },
					{ { 0x2DDC8E, 0x2E41E9 }, { 0x2E4529, 0x2EAA84 } }, { { 0x2CB658, 0x2D1B29 }, { 0x2D1E61, 0x2D8324 } } };
				for (int nm : { 13, 14 })
					if (done[nm])
					{
						const UINT32 a = s_sbDrawn[byName[nm]].addr;
						float open = 0;
						for (const auto &g : kGrip[body]) if (a >= g[0] && a <= g[1]) open = (float) (a - g[0]) / (float) (g[1] - g[0]);
						const float t = 1.0f + (kFist[body] - 1.0f) * std::max(0.0f, 1.0f - open / 0.4f);
						for (int j = 8; j < 11; j++) newF[nm][j] *= t;
					}
			}
			for (size_t i = 0; i < s_sbDrawn.size(); i++)	// every drawn copy of a part (its own c)
			{
				const SBDrawn &e = s_sbDrawn[i];
				if (e.slot != slot || e.variant != variant) continue;
				auto it = W.part.find(e.addr);
				auto c = PS.partC.find(e.addr);
				if (it == W.part.end() || c == PS.partC.end()) continue;
				const int nm = (int)(it->second & 255);
				if (nm >= 32 || !done[nm] || nm == 0) continue;
				float *mm = m_nodes[e.node].models[e.model].modelMat;
				memcpy(mm, newF[nm], 16 * sizeof(float));
				Move4(mm, -c->second[0], -c->second[1], -c->second[2]);
			}
		}
		std::unordered_map<UINT32, std::array<float, 6>> ov[32];	// per part name: SB offset -> welded position, normal
		UINT32 nmAddr[32] = {};
		const float *nmMat[32] = {};
		for (int nm = 0; nm < 32; nm++)
			if (byName[nm] >= 0) { const SBDrawn &e = s_sbDrawn[byName[nm]]; nmAddr[nm] = e.addr; nmMat[nm] = m_nodes[e.node].models[e.model].modelMat; }
		for (int w = 0; w < 2; w++)
			if (capOk[w]) { nmAddr[caps->name[w]] = capAddr[w]; nmMat[caps->name[w]] = capMat[w]; }
		for (const SBWeldRec &r : W.recs)
		{
			if (r.body != body || r.a >= 32 || r.b >= 32 || !nmMat[r.a] || !nmMat[r.b]) continue;
			const UINT32 aAddr = nmAddr[r.a];
			const std::vector<float> *ta = FindPartOver(aAddr, variant);
			const std::vector<int> *va = FindVof(aAddr, variant);
			if (!ta || !va || va->size() * 25 != ta->size() * 3) continue;
			auto &idx = s_vofIndex[(UINT64)aAddr | ((UINT64)variant << 32)];
			if (idx.empty())
				for (size_t k = 0; k < va->size(); k++)
					if ((*va)[k] >= 0 && !idx.count((UINT32)(*va)[k])) idx[(UINT32)(*va)[k]] = (int)k;
			const float *MA = nmMat[r.a], *MB = nmMat[r.b];
			float iB[16], rel[16];
			if (!Invert4(MB, iB)) continue;
			for (int c = 0; c < 4; c++)
				for (int rr = 0; rr < 4; rr++)
					rel[c * 4 + rr] = iB[rr] * MA[c * 4] + iB[4 + rr] * MA[c * 4 + 1] + iB[8 + rr] * MA[c * 4 + 2] + iB[12 + rr] * MA[c * 4 + 3];
			for (size_t i = 0; i < r.src.size(); i++)
			{
				std::array<float, 6> s;
				auto o = ov[r.a].find(r.src[i]);
				if (o != ov[r.a].end()) s = o->second;
				else
				{
					auto f = idx.find(r.src[i]);
					if (f == idx.end()) continue;
					const float *v = &(*ta)[(f->second / 3) * 25 + 1 + (f->second % 3) * 8];
					for (int j = 0; j < 6; j++) s[j] = v[j];
				}
				std::array<float, 6> d;
				for (int j = 0; j < 3; j++)
				{
					d[j] = rel[j] * s[0] + rel[4 + j] * s[1] + rel[8 + j] * s[2] + rel[12 + j];
					d[3 + j] = rel[j] * s[3] + rel[4 + j] * s[4] + rel[8 + j] * s[5];
				}
				const float len = std::sqrt(d[3] * d[3] + d[4] * d[4] + d[5] * d[5]);
				if (len > 0) for (int j = 3; j < 6; j++) d[j] /= len;
				ov[r.b][r.dst[i]] = d;
			}
		}
		std::vector<std::pair<int, std::array<float, 6>>> bov[32];	// per part: swinging vertices (triangle vertex, position + normal)
		const SBBraidSet &BS = SBBraidData(variant);
		int di = -1;
		for (const SBBraidDef &bdr : BS.defs)
		{
			if (bdr.body != body) continue;
			if (++di >= 4) break;	// 12/22: Alberto has three (collar, both sleeves)
			const SBBraidDef *bd = &bdr;
			const bool skin = bd->flags & 1, rope = (bd->flags & 2) != 0, first = (bd->flags & 4) != 0, plane = (bd->flags & 8) != 0;
			// 12/24 (SB type 7, Shenlong's queue; 0x0C04CA30, drawn at 0x0C04D584): only the root is the head's, the nodes' rest
			// points are the chest's (mune); SB's fall of 0.0027 a frame; the first node at its length, the next no farther than
			// its; the vertices turn with their node's link (as modelled the queue stands out straight behind the head, -x)
			const bool queue = (bd->flags & 128) != 0;
			const bool noCol = (bd->flags & 16) != 0, half = (bd->flags & 32) != 0;	// 12/22 (SB type 3, Gorn's fringe): no collider; SB moves half the chains a frame (slot byte 3)
			const int an = bd->anchorName;
			const SBDrawn *ek = (an < 32 && byName[an] >= 0) ? &s_sbDrawn[byName[an]] : nullptr;
			const std::vector<SBBrdV> *brd = ek ? FindBrd(ek->addr, variant) : nullptr;
			if (!ek || !brd || byName[1] < 0) continue;
			auto cOf = [&](int nm, float *m) -> bool	// the part's SB frame in view space
			{
				if (nm >= 32 || byName[nm] < 0) return false;
				const SBDrawn &e = s_sbDrawn[byName[nm]];
				auto c = BS.partC.find(e.addr);
				if (c == BS.partC.end()) return false;
				memcpy(m, m_nodes[e.node].models[e.model].modelMat, 16 * sizeof(float));
				Move4(m, c->second[0], c->second[1], c->second[2]);
				return true;
			};
			float MK[16], MM[16], MR[16], ML[16], iM[16], iR[16], iL[16];
			bool ok = cOf(an, MK) && cOf(1, MM) && Invert4(MM, iM);
			const bool thighs = bd->coll == 8 || bd->coll == 9 || bd->coll == 13 || (!plane && !noCol);
			bool okR = ok && thighs && cOf(3, MR), okL = ok && thighs && cOf(4, ML);
			float MH[16], iH[16];	// kosi
			const bool okH = ok && (bd->coll == 10 || bd->coll == 13) && cOf(0, MH) && Invert4(MH, iH);
			if (okR) { Move4(MR, 0, bd->momoDy, 0); okR = Invert4(MR, iR); }
			if (okL) { Move4(ML, 0, bd->momoDy, 0); okL = Invert4(ML, iL); }
			const float sc = std::sqrt(MK[0] * MK[0] + MK[1] * MK[1] + MK[2] * MK[2]);
			float iK[16];
			if (!ok || sc <= 0 || !Invert4(m_nodes[ek->node].models[ek->model].modelMat, iK)) continue;
			SBBraidState &st = s_sbBraidState[slot][di];
			bool reset = st.body != body || st.variant != variant || st.frame + 1 != s_sbFrame;
			const int nn = bd->nnode;
			for (int c = 0; c < bd->nchain && !reset; c++)	// 12/21: a lost state (not a number) starts again from the rest pose
				for (int i = 0; i < nn && !reset; i++)
					for (int j = 0; j < 3; j++)
						if (!std::isfinite(st.pos[c][i][j]) || !std::isfinite(st.vel[c][i][j])) { reset = true; break; }
			// 12/21: SB keeps the chain in the world; the matrices here are in view space, so what was kept from the last
			// frame first follows the camera's own move (else the turning camera drags the chain)
			float iE[16], cam[16];
			static const bool s_tasOld = DevEnv("PONMI_TASOLD") != nullptr;	// TEMP
			if (!reset && !s_tasOld && st.hasEye && g_spkEyeMat[16] != 0 && Invert4(st.eye, iE))
			{
				Mul4(g_spkEyeMat, iE, cam);
				for (int c = 0; c < bd->nchain; c++)
				{
					float q[3];
					Pt4(cam, st.root[c], q); memcpy(st.root[c], q, sizeof(q));
					for (int i = 0; i < nn; i++)
					{
						Pt4(cam, st.pos[c][i], q); memcpy(st.pos[c][i], q, sizeof(q));
						const float *V = st.vel[c][i];
						for (int r = 0; r < 3; r++) q[r] = cam[r] * V[0] + cam[4 + r] * V[1] + cam[8 + r] * V[2];
						memcpy(st.vel[c][i], q, sizeof(q));
					}
				}
			}
			st.hasEye = g_spkEyeMat[16] != 0;
			memcpy(st.eye, g_spkEyeMat, sizeof(st.eye));
			float A[16][16];
			for (int c = 0; c < bd->nchain; c++)
			{
				const float *a = &bd->anchor[c * 11];
				memcpy(A[c], MK, sizeof(MK));
				Move4(A[c], a[0], a[1], a[2]);
				Turn4(A[c], 2, a[3], a[4]); Turn4(A[c], 1, a[5], a[6]); Turn4(A[c], 0, a[7], a[8]); Turn4(A[c], 1, a[9], a[10]);
				const float dx = A[c][12] - st.root[c][0], dy = A[c][13] - st.root[c][1], dz = A[c][14] - st.root[c][2];
				if (dx * dx + dy * dy + dz * dz > 0.25f * sc * sc) reset = true;	// a cut: half a metre in one frame
			}
			const bool pipe = bd->coll == 13 && bd->cdata.size() >= 21 && bd->nchain * nn >= 18 && nn == 8;
			if (pipe) SBPipe(*bd, st, reset, sc, MM, iM, okH ? MH : nullptr, okR ? MR : nullptr, iR);
			for (int c = 0; c < bd->nchain && !pipe; c++)
			{
				const float *nd = &bd->node[c * nn * 5];
				for (int j = 0; j < 3; j++) st.root[c][j] = A[c][12 + j];
				float iA[16];
				const bool coll = bd->coll && Invert4(A[c], iA);
				const SBCollFrames F = { A[c], iA, MM, iM, okH ? MH : nullptr, iH, { okR ? MR : nullptr, okL ? ML : nullptr }, { iR, iL } };
				if (reset)
					for (int i = 0; i < nn; i++)
					{
						Pt4(queue && i > 0 ? MM : A[c], &nd[i * 5], st.pos[c][i]);
						st.vel[c][i][0] = st.vel[c][i][1] = st.vel[c][i][2] = 0; st.tilt[c][i] = 0;
					}
				if (half && !reset && (c < bd->nchain / 2) != ((s_sbFrame & 1) == 0)) continue;	// SB 0x0C04CAD0: even frames the first half, odd the rest
				if (!first) Pt4(A[c], &nd[0], st.pos[c][0]);
				float k = bd->pull;
				for (int i = first ? 0 : 1; i < nn; i++)
				{
					float *P = st.pos[c][i], *V = st.vel[c][i];
					const float *Q = i ? st.pos[c][i - 1] : st.root[c];
					float v[3], p[3], t[3];
					for (int j = 0; j < 3; j++) { v[j] = V[j] * bd->damp; p[j] = P[j] + v[j]; }
					if (queue && g_spkEyeMat[16] != 0)	// (the world's y in view space)
					{
						const float *Y = &g_spkEyeMat[4], yl = std::sqrt(Y[0] * Y[0] + Y[1] * Y[1] + Y[2] * Y[2]);
						if (yl > 0) for (int j = 0; j < 3; j++) { const float g = Y[j] / yl * 0.0027222f * sc; v[j] -= g; p[j] -= g; }
					}
					Pt4(queue ? MM : A[c], &nd[i * 5], t);
					for (int j = 0; j < 3; j++) p[j] = p[j] * (1 - k) + t[j] * k;
					k *= bd->decay;
					float l[3];
					const float r = nd[i * 5 + 4];
					if (coll) { const float a = SBCollide(*bd, F, st, c, i, p, sc); st.tilt[c][i] = a == 0 ? 0 : (st.tilt[c][i] + a) / 2; }
					else if (noCol) {}
					else if (plane)	// SB 0x0C04DA00: kept on the back side of mune's plane (local y >= r)
					{
						Pt4(iM, p, l);
						if (r > l[1]) { l[1] = r; Pt4(MM, l, p); }
					}
					else
					{
						const float *cm = MM, *ci = iM;	// the cylinder: mune, the last two nodes the chain's thigh
						if (i >= nn - 2)
						{
							if (c == 1 && okL) { cm = ML; ci = iL; }
							else if (c == 0 && okR) { cm = MR; ci = iR; }
						}
						Pt4(ci, p, l);
						const float d2 = l[1] * l[1] + l[2] * l[2];
						if (r * r > d2 && d2 > 1e-12f)
						{
							const float f = r / std::sqrt(d2);
							l[1] *= f; l[2] *= f;
							Pt4(cm, l, p);
						}
					}
					float d[3] = { p[0] - Q[0], p[1] - Q[1], p[2] - Q[2] };
					const float dl = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), len = nd[i * 5 + 3] * sc;
					if (dl > 1e-9f && (!(rope || (queue && i > 1)) || dl > len))
						for (int j = 0; j < 3; j++)
						{
							const float np = Q[j] + d[j] / dl * len;
							v[j] += np - p[j]; p[j] = np;
						}
					for (int j = 0; j < 3; j++) { P[j] = p[j]; V[j] = v[j]; }
				}
			}
			st.body = body; st.variant = variant; st.frame = s_sbFrame;
			if (static FILE *tl = DevEnv("PONMI_TASLOG") ? fopen("taslog.txt", "w") : nullptr; tl && skin)	// TEMP
			{
				fprintf(tl, "%llu s%d r%d", (unsigned long long)s_sbFrame, slot, reset);
				for (int c = 0; c < bd->nchain; c++) for (int i = 0; i < nn; i++)
				{
					float l[3], rr[3], rl[3]; Pt4(iM, st.pos[c][i], l); Pt4(A[c], &bd->node[(c * nn + i) * 5], rr); Pt4(iM, rr, rl);
					fprintf(tl, " (%.3f %.3f %.3f|%.3f %.3f %.3f)", l[0], l[1], l[2], rl[0], rl[1], rl[2]);
				}
				fprintf(tl, "\n");
			}
			std::vector<std::array<float, 16>> L;
			if (queue)	// each node's frame: the link in the head's frame, turned about its y (atan2(x, z) + 90 degrees), then its z
			{
				L.resize(bd->nchain * nn);
				for (int c = 0; c < bd->nchain; c++)
				{
					float iA[16], a[3], b[3];
					memcpy(L[c * nn].data(), A[c], sizeof(A[c]));
					const bool inv = Invert4(A[c], iA);
					if (inv) Pt4(iA, st.pos[c][0], a);
					for (int i = 1; i < nn; i++)
					{
						float *F = L[c * nn + i].data();
						memcpy(F, A[c], sizeof(A[c]));
						if (!inv) continue;
						Pt4(iA, st.pos[c][i], b);
						const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2], h = std::sqrt(dx * dx + dz * dz), l = std::sqrt(h * h + dy * dy);
						Move4(F, b[0], b[1], b[2]);
						if (h > 1e-6f) Turn4(F, 1, dz / h, -dx / h);
						if (l > 1e-6f) Turn4(F, 2, -dy / l, h / l);
						memcpy(a, b, sizeof(a));
					}
				}
			}
			if (!skin)
			{
				float up[3] = { MK[8], MK[9], MK[10] }, side[3] = { MK[0], MK[1], MK[2] };
				L.resize(bd->nchain * bd->nseg);
				for (int c = 0; c < bd->nchain; c++)
					for (int j = 0; j < bd->nseg; j++)
					{
						const float *p = st.pos[c][j], *q = st.pos[c][j + 1];
						float Y[3] = { p[0] - q[0], p[1] - q[1], p[2] - q[2] };
						float yl = std::sqrt(Y[0] * Y[0] + Y[1] * Y[1] + Y[2] * Y[2]);
						if (yl < 1e-9f) { Y[0] = -up[0]; Y[1] = -up[1]; Y[2] = -up[2]; yl = sc; }
						for (float &x : Y) x /= yl;
						auto cross = [](const float *a, const float *b, float *o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; };
						float X[3], Z[3];
						cross(up, Y, X);
						float xl = std::sqrt(X[0] * X[0] + X[1] * X[1] + X[2] * X[2]);
						if (xl < 1e-6f * sc) { cross(side, Y, X); xl = std::sqrt(X[0] * X[0] + X[1] * X[1] + X[2] * X[2]); }
						if (xl > 0) for (float &x : X) x /= xl;
						cross(X, Y, Z);
						const float S[16] = { X[0] * sc, X[1] * sc, X[2] * sc, 0, Y[0] * sc, Y[1] * sc, Y[2] * sc, 0, Z[0] * sc, Z[1] * sc, Z[2] * sc, 0, p[0], p[1], p[2], 1 };
						Mul4(iK, S, L[c * bd->nseg + j].data());
					}
			}
			for (size_t k2 = 0; k2 < brd->size(); k2++)
			{
				const SBBrdV &b = (*brd)[k2];
				if (b.seg < 0) continue;
				std::array<float, 6> o;
				if (skin)	// SB 0x0C04D3A0: the vertex = its node + (x, 0, z) in the anchor's frame; the anchor row as modelled
				{
					if (!(b.seg & 0x10000)) continue;
					const int c = (b.seg >> 8) & 255, nd2 = b.seg & 255;
					if (c >= bd->nchain || (nd2 != 255 && nd2 >= nn)) continue;
					const float *M = queue && nd2 != 255 ? L[c * nn + nd2].data() : A[c];
					float w[3];
					if (nd2 == 255) Pt4(M, b.v, w);
					else
					{
						const float ti = st.tilt[c][nd2], cs = std::cos(ti), sn = std::sin(ti), vy = b.v[1] * cs + b.v[2] * sn, vz = b.v[2] * cs - b.v[1] * sn;	// Raphael's coat: the row turned
						for (int r = 0; r < 3; r++) w[r] = st.pos[c][nd2][r] + M[r] * b.v[0] + M[4 + r] * vy + M[8 + r] * vz;
						if (bd->coll == 8 && nd2 > 1)	// Shenlong's cloth: SB keeps the row's own vertices out of the thighs too
						{
							SBPushOut(okR ? MR : nullptr, iR, w, 1, 2, 0, 0, nd2 == 3 || nd2 == 4 ? 0.2125f : 0.2f, -0.05f, 0.5f);
							SBPushOut(okL ? ML : nullptr, iL, w, 1, 2, 0, 0, nd2 == 3 || nd2 == 4 ? 0.2125f : 0.2f, -0.05f, 0.5f);
						}
					}
					Pt4(iK, w, o.data());
					float n[3];
					for (int r = 0; r < 3; r++) n[r] = M[r] * b.v[3] + M[4 + r] * b.v[4] + M[8 + r] * b.v[5];
					for (int r = 0; r < 3; r++) o[3 + r] = iK[r] * n[0] + iK[4 + r] * n[1] + iK[8 + r] * n[2];
				}
				else
				{
					if (b.seg >= (int)L.size()) continue;
					const float *M = L[b.seg].data();
					Pt4(M, b.v, o.data());
					for (int r = 0; r < 3; r++) o[3 + r] = M[r] * b.v[3] + M[4 + r] * b.v[4] + M[8 + r] * b.v[5];
				}
				const float nl = std::sqrt(o[3] * o[3] + o[4] * o[4] + o[5] * o[5]);
				if (nl > 0) for (int j = 3; j < 6; j++) o[j] /= nl;
				bov[an].emplace_back((int)k2, o);
			}
		}
		// 12/22 (owner: SB's hands open and close): the hand's shape from Spikers Battle's grip (Model3.cpp SBGripTick): the Spikeout
		// hand model whose partover holds that shape (partover/sbhand.bin, spkrbtl_work/mkhand.py), at its own origin
		UINT32 subst[32] = {};
		if (variant >= 1 && variant <= 4 && body >= 0 && body < 4)	// 12/22: the third set too
		{
			struct HandTab { bool ok = false; std::vector<UINT32> k[4][2]; UINT32 gf[4][2] = {}; };
			static HandTab s_ht[4];
			static bool s_hls[4] = {};
			HandTab &s_h = s_ht[variant - 1];
			bool &s_hl = s_hls[variant - 1];
			if (!s_hl)
			{
				s_hl = true;
				if (Pak::Stream *f = SBFile(SBPath(variant, "sbhand.bin").c_str()))
				{
					UINT32 h = 0, n = 0;
					bool ok = fread(&h, 4, 1, f) == 1 && h == 0x31484253;
					for (int b = 0; ok && b < 4; b++)
						for (int w = 0; ok && w < 2; w++)
						{
							ok = fread(&n, 4, 1, f) == 1 && n >= 1 && n < 64;
							if (!ok) break;
							s_h.k[b][w].resize(n);
							ok = fread(s_h.k[b][w].data(), 4, n, f) == n && fread(&s_h.gf[b][w], 4, 1, f) == 1;
						}
					s_h.ok = ok;
					fclose(f);
				}
			}
			const SBBraidSet &PS = SBBraidData(variant);
			for (int w = 0; w < 2 && s_h.ok; w++)
			{
				const int nm = w == 0 ? 14 : 13, v = g_sbHand[slot & 7][w];
				if (v < 0 || byName[nm] < 0) continue;
				const int k = v & 0xFF;
				const std::vector<UINT32> &L = s_h.k[body][w];
				const UINT32 S = (v & 0x100) && k > 0 && s_h.gf[body][w] ? s_h.gf[body][w] : L[std::min<size_t>((size_t) k, L.size() - 1)];
				const SBDrawn &e = s_sbDrawn[byName[nm]];
				auto ce = PS.partC.find(e.addr), cs = PS.partC.find(S);
				if (!S || ce == PS.partC.end() || cs == PS.partC.end() || !FindPartOver(S, variant) || !FindVof(S, variant)) continue;
				subst[nm] = S;
				if (S != e.addr) Move4(m_nodes[e.node].models[e.model].modelMat, ce->second[0] - cs->second[0], ce->second[1] - cs->second[1], ce->second[2] - cs->second[2]);
			}
		}
		const SBBraidSet &PS2 = SBBraidData(variant);
		for (int nm = 0; nm < 32; nm++)
		{
			const bool withCaps = nm == 1 && (capOk[0] || capOk[1]);
			if ((ov[nm].empty() && bov[nm].empty() && !withCaps && !subst[nm]) || byName[nm] < 0) continue;
			const SBDrawn &e = s_sbDrawn[byName[nm]];
			const UINT32 useAddr = subst[nm] ? subst[nm] : e.addr;
			const std::vector<float> *t = FindPartOver(useAddr, variant);
			const std::vector<int> *vo = FindVof(useAddr, variant);
			if (!t || !vo || vo->size() * 25 != t->size() * 3) continue;
			std::vector<float> copy(*t);
			for (size_t k = 0; k < vo->size(); k++)
			{
				if ((*vo)[k] < 0) continue;
				auto o = ov[nm].find((UINT32)(*vo)[k]);
				if (o == ov[nm].end()) continue;
				float *v = &copy[(k / 3) * 25 + 1 + (k % 3) * 8];
				for (int j = 0; j < 6; j++) v[j] = o->second[j];
			}
			if (withCaps && caps->v.size() == vo->size())
				for (int w = 0; w < 2; w++)
				{
					float iB[16], rel[16];
					const std::vector<float> *tw = capOk[w] ? FindPartOver(capAddr[w], variant) : nullptr;
					const std::vector<int> *vw = tw ? FindVof(capAddr[w], variant) : nullptr;
					if (!vw || vw->size() * 25 != tw->size() * 3 || !Invert4(nmMat[1], iB)) continue;
					Mul4(iB, capMat[w], rel);
					for (size_t k = 0; k < caps->v.size(); k++)
					{
						const int s = caps->v[k], i = s & 0xFFFFFF;
						if (s < 0 || (s >> 24) != w || (size_t) i >= vw->size()) continue;
						const float *p = &(*tw)[(i / 3) * 25 + 1 + (i % 3) * 8];
						auto o = (*vw)[i] >= 0 ? ov[caps->name[w]].find((UINT32) (*vw)[i]) : ov[caps->name[w]].end();
						if (o != ov[caps->name[w]].end()) p = o->second.data();
						float *v = &copy[(k / 3) * 25 + 1 + (k % 3) * 8];
						Pt4(rel, p, v);
						for (int r = 0; r < 3; r++) v[3 + r] = rel[r] * p[3] + rel[4 + r] * p[4] + rel[8 + r] * p[5];
						const float nl = std::sqrt(v[3] * v[3] + v[4] * v[4] + v[5] * v[5]);
						if (nl > 0) for (int j = 3; j < 6; j++) v[j] /= nl;
					}
				}
			for (const auto &b : bov[nm])
				{
					if ((size_t)b.first >= vo->size()) continue;
					float *v = &copy[(b.first / 3) * 25 + 1 + (b.first % 3) * 8];
					for (int j = 0; j < 6; j++) v[j] = b.second[j];
				}
			Model &m = m_nodes[e.node].models[e.model];
			m.meshes = std::make_shared<std::vector<Mesh>>();
			m.dynamic = true;
			s_partOverCur = &copy;
			CacheModel(&m, e.data);
			s_partOverCur = nullptr;
			// 12/24 (owner: a second queue that does not move): every other drawn copy of the part takes the same shape
			auto cp = PS2.partC.find(useAddr);
			for (size_t i = 0; i < s_sbDrawn.size(); i++)
			{
				const SBDrawn &o = s_sbDrawn[i];
				if ((int) i == byName[nm] || o.slot != slot || o.variant != variant) continue;
				auto it = W.part.find(o.addr);
				auto co = PS2.partC.find(o.addr);
				if (it == W.part.end() || (int) (it->second & 255) != nm || (int) (it->second >> 8) != body || cp == PS2.partC.end() || co == PS2.partC.end()) continue;
				Model &m2 = m_nodes[o.node].models[o.model];
				m2.meshes = m.meshes;
				m2.dynamic = true;
				Move4(m2.modelMat, co->second[0] - cp->second[0], co->second[1] - cp->second[1], co->second[2] - cp->second[2]);
#ifdef PONMI_DEV
				if (nm == 2)	// which scenes draw a head twice (first 300)
				{
					static FILE *hl = fopen("headtwice.txt", "w");
					static int left = 300;
					if (hl && left > 0) { left--; fprintf(hl, "%llu s%d b%d v%d %06X %06X (%.3f %.3f %.3f)(%.3f %.3f %.3f)\n", (unsigned long long) s_sbFrame, slot, body, variant, e.addr, o.addr, m.modelMat[12], m.modelMat[13], m.modelMat[14], m2.modelMat[12], m2.modelMat[13], m2.modelMat[14]); fflush(hl); }
				}
#endif
			}
		}
	}
}

bool CNew3D::IsDynamicModel(UINT32 *data) const
{
	if (data == nullptr) {
		return false;
	}

	PolyHeader p(data, ModelMemoryEnd(data));
	if (!p.InBounds()) {
		return false;
	}

	do {

		if ((p.header[1] & 2) == 0) {		// model has rgb colour palette 
			return true;
		}

	} while (p.NextPoly());

	return false;
}

bool CNew3D::IsVROMModel(UINT32 modelAddr) const
{
	// Without VROM, models at these addresses are in polygon RAM and can change
	return !m_vromIsPolygonRAM && modelAddr >= 0x100000;
}

// 11/15 Spikeout AITargetMarker: the full-screen 3D viewport of the last frame - frustum tangents (left, right,
// bottom, top at distance 1, wide-screen correction applied) and its GL window rectangle (x, y, w, h) - for the
// OSD overlay that marks a bot's target (Main.cpp). [8] = 1 once set.
float g_spkMainVp[9] = { 0 };
float g_spkEyeMat[17] = { 0 };   // 12/05: the main 3D world's world -> eye matrix (column major), [16] = 1 once set
float g_spkEyeVp[9] = { 0 };     // its g_spkMainVp

// 12/29 (owner): the map at the bottom right at half the size, its faces and S / G signs with it. The map has a whole-screen
// viewport of priority 3 to itself; the stage's arc at the top has others (184 and 180 across), which are not there while
// the map is explained on the whole screen before an area - it stays as it is there.
void CNew3D::HalveMap(void)
{
	if (!g_allyList.on) return;
	bool play = false;
	for (const auto &n : m_nodes) play = play || (n.viewport.priority == 3 && n.viewport.vpX > 0 && !n.models.empty());
	if (!play) return;
	for (auto &n : m_nodes)
	{
		Viewport &v = n.viewport;
		if (v.priority != 3) continue;
		if (v.vpX == 0 && v.vpY == 0 && v.vpWidth >= 495 && v.vpHeight >= 383) v.half = 1;
		else if (v.vpX >= 248 && v.vpY >= 192) v.half = 2;	// the opera's: a viewport of its own, inside the gold frame
		else if (v.vpX > 0 && v.vpX + v.vpWidth < 400 && v.vpY == 0 && v.vpHeight < 200) v.half = 3;	// the charge meter under TIME
	}
}

void CNew3D::CalcViewport(Viewport* vp)
{
	float l = vp->angle_left;	// we need to calc the shape of the projection frustum for culling
	float r = vp->angle_right;
	float t = vp->angle_top;
	float b = vp->angle_bottom;

	vp->projectionMatrix.LoadIdentity();	// reset matrix

	if (m_wideScreen && (vp->vpX == 0) && (vp->vpWidth >= m_screenWidth - 1) && (vp->vpY == 0) && (vp->vpHeight >= m_screenHeight - 1)) {

		/*
		 * Compute aspect ratio correction factor. "Window" refers to the full GL
		 * viewport (i.e., totalXRes x totalYRes). "Viewable area" is the effective
		 * Model 3 screen (xRes x yRes). In non-wide-screen, non-stretch mode, this
		 * is intended to replicate the 496x384 display and may in general be 
		 * smaller than the window. The rest of the window appears to have a
		 * border, which is created by a scissor box.
		 *
		 * In wide-screen mode, we want to expand the frustum horizontally to fill
		 * the window. We want the aspect ratio to be correct. To accomplish this,
		 * the viewable area is set *the same* as in non-wide-screen mode (e.g.,
		 * often smaller than the window) but glScissor() is set by the OSD layer's
		 * screen setup code to reveal the entire window.
		 *
		 * In stretch mode, the window and viewable area are both set the same,
		 * which means there will be no aspect ratio correction and the display
		 * will stretch to fill the entire window while keeping the view frustum
		 * the same as a 496x384 Model 3 display. The display will be distorted.
		 */
		float windowAR = (float)m_totalXRes / (float)m_totalYRes;
		float viewableAreaAR = (float)m_xRes / (float)m_yRes;
		
		// Will expand horizontal frustum planes only in non-stretch mode (wide-
		// screen and non-wide-screen modes have identical resolution parameters
		// and only their scissor box differs)
		float correction = windowAR / viewableAreaAR;
		m_planes.correction = 1.0f / correction;

		vp->x		= 0;
		vp->y		= m_yOffs + (int)((m_screenHeight - (vp->vpY + vp->vpHeight))*m_yRatio);
		vp->width	= m_totalXRes;
		vp->height = (int)(vp->vpHeight*m_yRatio);

		vp->projectionMatrix.FrustumRZ(l*correction, r*correction, b, t, NEAR_PLANE);
		float sv[9] = { l * correction, r * correction, b, t, (float) vp->x, (float) vp->y, (float) vp->width, (float) vp->height, 1.0f };
		memcpy(g_spkMainVp, sv, sizeof(sv));
	}
	else {

		vp->x		= m_xOffs + (int)(vp->vpX*m_xRatio);
		vp->y		= m_yOffs + (int)((m_screenHeight - (vp->vpY + vp->vpHeight))*m_yRatio);
		vp->width	= (int)(vp->vpWidth*m_xRatio);
		vp->height	= (int)(vp->vpHeight*m_yRatio);

		vp->projectionMatrix.FrustumRZ(l, r, b, t, NEAR_PLANE);
		if (vp->vpWidth >= 495 && vp->vpHeight >= 383)   // full screen (Spikeout's main 3D view)
		{
			float sv[9] = { l, r, b, t, (float) vp->x, (float) vp->y, (float) vp->width, (float) vp->height, 1.0f };
			memcpy(g_spkMainVp, sv, sizeof(sv));
		}
	}

	if (vp->half == 1)	// 12/29: the map (HalveMap): the picture's bottom right corner stays
	{
		const float c = m_wideScreen ? ((float)m_totalXRes / (float)m_totalYRes) / ((float)m_xRes / (float)m_yRes) : 1.0f, k = 1.0f / kMiniScale;
		vp->projectionMatrix.LoadIdentity();
		vp->projectionMatrix.FrustumRZ(r + (l * c - r) * k, r + (r * c - r) * k, b, b + (t - b) * k, NEAR_PLANE);
	}
	else if (vp->half >= 2)	// (3: the middle of the top edge stays)
	{
		const float x1 = m_xOffs + m_xRatio * (vp->half == 3 ? 248.0f : 496.0f), y0 = m_yOffs + (vp->half == 3 ? m_yRatio * 384.0f : m_yRatio * (384.0f - kFrameY));
		vp->x = (int)(x1 + (vp->x - x1) * kMiniScale + 0.5f); vp->y = (int)(y0 + (vp->y - y0) * kMiniScale + 0.5f);
		vp->width = (int)(vp->width * kMiniScale + 0.5f); vp->height = (int)(vp->height * kMiniScale + 0.5f);
	}
}

void CNew3D::TranslateTexture(unsigned& x, unsigned& y, int width, int height, int& page) const
{
	page = y / 1024;

	// remove page from y coordinate
	y -= (page * 1024);
}

void CNew3D::SetSunClamp(bool enable)
{
	m_sunClamp = enable;
}

void CNew3D::SetBlockCulling(bool enable)
{
	m_blockCulling = enable;
}

float CNew3D::GetLosValue(int layer)
{
	// we always write to the 'back' buffer, and the software reads from the front
	// then they get swapped
	std::lock_guard<std::mutex> guard(m_losMutex);
	return m_losFront->value[layer];
}

void CNew3D::TranslateLosPosition(int inX, int inY, int& outX, int& outY) const
{
	// Convert from top-referenced to bottom-referenced Y.
	inY = (int)m_screenHeight - inY;

	outX = m_xOffs + int(inX * m_xRatio);
	outY = m_yOffs + int(inY * m_yRatio);
}

bool CNew3D::ProcessLos(int priority)
{
	for (const auto &n : m_nodes) {
		if (n.viewport.priority == priority) {
			if (n.viewport.losPosX || n.viewport.losPosY) {

				int losX, losY;
				TranslateLosPosition(n.viewport.losPosX, n.viewport.losPosY, losX, losY);

				float range[2];
				glReadPixels(losX, losY, 1, 1, GL_DEPTH_STENCIL, GL_FLOAT_32_UNSIGNED_INT_24_8_REV, range);
				GLubyte stencilVal = Util::FloatAsInt32(range[1]);

				float zVal = range[0] / NEAR_PLANE;

				// apply our mask to stencil, because layered poly attributes use the lower bits
				stencilVal &= 0x80;

				// if the stencil val is zero that means we've hit sky or whatever, if it hits a 1 we've hit geometry
				// the real3d returns 1 in the top bit of the float if the line of sight test passes (ie doesn't hit geometry)

				auto zValP = reinterpret_cast<unsigned char*>(&zVal);	// this is legal in c++, casting to int technically isn't

				if (stencilVal == 0) {
					zValP[0] |= 1;		// set first bit to 1
				}
				else {
					zValP[0] &= 0xFE;	// set first bit to zero
				}

				m_losBack->value[priority] = zVal;

				return true;
			}
		}
	}

	return false;
}

} // New3D
