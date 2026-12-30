/**
 ** Supermodel
 ** A Sega Model Series Arcade Emulator.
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

#include <algorithm>
#include "R3DShader.h"
#include "R3DEffects.h"
#include "R3DShaderQuads.h"
#include "R3DShaderTriangles.h"
#include "R3DShaderCommon.h"

extern bool g_texGhost;   // Model3/Real3D.cpp: Spikeout ghost texture pages on

// 11/15 TexLog=1 (set by Model3.cpp): every different texture a textured mesh uses inside the costume areas (page 1
// y < 256 = slots 0-2, page 1/0 y >= 512 = slots 3-7) goes to texlog.txt once: page (after the ghost move), x, y with
// the texture offset, size, format, wrap modes, alpha flags. To see what 05-08's see-through parts read.
#include <cstdio>
#include <set>
#include <tuple>
bool g_texLog = false;
static void SpikeoutTexLog(const New3D::Mesh *m, int tx, int ty, int pg, bool ghost)
{
	static FILE *f = nullptr; static std::set<std::tuple<int, int, int, int, int, int, int>> seen;
	const int py = ty & 1023;
	if (!((pg & 1) == 1 && py < 256) && py < 512) return;
	if (seen.size() > 5000) return;
	if (!seen.insert(std::make_tuple(pg, tx, ty, m->width, m->height, m->format, (int) m->wrapModeU * 4 + (int) m->wrapModeV)).second) return;
	if (!f) f = fopen("texlog.txt", "w");
	if (!f) return;
	fprintf(f, "pg=%d x=%d y=%d (py=%d) w=%d h=%d fmt=%d wrap=%d/%d texA=%d aTest=%d polyA=%d micro=%d inv=%d ghost=%d\n", pg, tx, ty, py, m->width, m->height,
	        m->format, (int) m->wrapModeU, (int) m->wrapModeV, m->textureAlpha, m->alphaTest, m->polyAlpha, m->microTexture, m->inverted, ghost ? 1 : 0);
	fflush(f);
}

// having 2 sets of shaders to maintain is really less than ideal
// but hopefully not too many breaking changes at this point

namespace New3D {

R3DShader::R3DShader(const Util::Config::Node &config)
	: m_config(config)
{
	m_shaderProgram		= 0;
	m_vertexShader		= 0;
	m_geoShader			= 0;
	m_fragmentShader	= 0;

	Start();	// reset attributes
}

void R3DShader::Start()
{
	m_textured1			= false;
	m_textured2			= false;
	m_textureAlpha		= false;		// use alpha in texture
	m_alphaTest			= false;		// discard fragment based on alpha (ogl does this with fixed function)
	m_lightEnabled		= false;
	m_specularEnabled	= false;
	m_layered			= false;
	m_noLosReturn		= false;
	m_textureInverted	= false;
	m_fixedShading		= false;
	m_smoothShading		= false;
	m_translatorMap		= false;
	m_modelScale		= 1.0f;
	m_nodeAlpha			= 1.0f;
	m_shininess			= 0;
	m_specularValue		= 0;
	m_microTexMinLOD	= 0;
	m_fogIntensity		= 0.0f;
	m_microTexID		= -1;
	m_texturePage		= -1;

	m_baseTexInfo[0]	= -1;
	m_baseTexInfo[1]	= -1;
	m_baseTexInfo[2]	= -1;
	m_baseTexInfo[3]	= -1;

	m_baseTexType		= -1;

	m_transX			= -1;
	m_transY			= -1;
	m_transPage			= -1;

	m_texWrapMode[0]	= 0;
	m_texWrapMode[1]	= 0;

	m_dirtyMesh			= true;			// dirty means all the above are dirty, ie first run
	m_dirtyModel		= true;
}

bool R3DShader::LoadShader(const char* vertexShader, const char* fragmentShader)
{
	bool quads = m_config["QuadRendering"].ValueAs<bool>();

	const char* vShader = vertexShaderR3D;
	const char* gShader = "";
	const char* fShader = fragmentShaderR3D;

	if (quads) {
		vShader = vertexShaderR3DQuads;
		gShader = geometryShaderR3DQuads;
		fShader = fragmentShaderR3DQuads;
	}

	m_shaderProgram		= glCreateProgram();
	m_vertexShader		= glCreateShader(GL_VERTEX_SHADER);
	m_fragmentShader	= glCreateShader(GL_FRAGMENT_SHADER);

	const char* shaderArray[] = { fShader, fragmentShaderR3DCommon };

	glShaderSource(m_vertexShader, 1, (const GLchar **)&vShader, nullptr);
	glShaderSource(m_fragmentShader, (GLsizei)std::size(shaderArray), shaderArray, nullptr);

	glCompileShader(m_vertexShader);
	glCompileShader(m_fragmentShader);

	if (quads) {
		m_geoShader = glCreateShader(GL_GEOMETRY_SHADER);
		glShaderSource(m_geoShader, 1, (const GLchar **)&gShader, nullptr);
		glCompileShader(m_geoShader);
		glAttachShader(m_shaderProgram, m_geoShader);
		PrintShaderResult(m_geoShader);
	}

	PrintShaderResult(m_vertexShader);
	PrintShaderResult(m_fragmentShader);

	glAttachShader(m_shaderProgram, m_vertexShader);
	glAttachShader(m_shaderProgram, m_fragmentShader);
	glLinkProgram(m_shaderProgram);

	PrintProgramResult(m_shaderProgram);

	m_locTextureBank[0]		= glGetUniformLocation(m_shaderProgram, "textureBank[0]");
	m_locTextureBank[1]		= glGetUniformLocation(m_shaderProgram, "textureBank[1]");
	m_locTextureBank[2]		= glGetUniformLocation(m_shaderProgram, "textureBank[2]");
	m_locTextureBank[3]		= glGetUniformLocation(m_shaderProgram, "textureBank[3]");
	m_locTextureBank[4]		= glGetUniformLocation(m_shaderProgram, "textureBank[4]");
	m_locTextureBank[5]		= glGetUniformLocation(m_shaderProgram, "textureBank[5]");	// 12/21 second Spikers Battle sheet
	m_locTextureBank[6]		= glGetUniformLocation(m_shaderProgram, "textureBank[6]");	// 12/21 their clothes, 2 colours a sheet
	m_locTextureBank[7]		= glGetUniformLocation(m_shaderProgram, "textureBank[7]");
	m_locTextureBank[8]		= glGetUniformLocation(m_shaderProgram, "textureBank[8]");
	m_locTextureBank[9]		= glGetUniformLocation(m_shaderProgram, "textureBank[9]");
	for (int i = 10; i < 18; i++) m_locTextureBank[i] = glGetUniformLocation(m_shaderProgram, ("textureBank[" + std::to_string(i) + "]").c_str());	// 12/22 the third set's clothes
	m_locTexturePage		= glGetUniformLocation(m_shaderProgram, "texturePage");
	m_locTexture1Enabled	= glGetUniformLocation(m_shaderProgram, "textureEnabled");
	m_locTexture2Enabled	= glGetUniformLocation(m_shaderProgram, "microTexture");
	m_locTextureAlpha		= glGetUniformLocation(m_shaderProgram, "textureAlpha");
	m_locAlphaTest			= glGetUniformLocation(m_shaderProgram, "alphaTest");
	m_locTransEdge			= glGetUniformLocation(m_shaderProgram, "transEdge");
	m_locMicroTexMinLOD		= glGetUniformLocation(m_shaderProgram, "microTextureMinLOD");
	m_locMicroTexID			= glGetUniformLocation(m_shaderProgram, "microTextureID");
	m_locBaseTexInfo		= glGetUniformLocation(m_shaderProgram, "baseTexInfo");
	m_locBaseTexType		= glGetUniformLocation(m_shaderProgram, "baseTexType");
	m_locTextureInverted	= glGetUniformLocation(m_shaderProgram, "textureInverted");
	m_locTexWrapMode		= glGetUniformLocation(m_shaderProgram, "textureWrapMode");
	m_locLayerDepthBias		= glGetUniformLocation(m_shaderProgram, "layerDepthBias");

	m_locFogIntensity		= glGetUniformLocation(m_shaderProgram, "fogIntensity");
	m_locFogDensity			= glGetUniformLocation(m_shaderProgram, "fogDensity");
	m_locFogStart			= glGetUniformLocation(m_shaderProgram, "fogStart");
	m_locFogColour			= glGetUniformLocation(m_shaderProgram, "fogColour");
	m_locFogAttenuation		= glGetUniformLocation(m_shaderProgram, "fogAttenuation");
	m_locFogAmbient			= glGetUniformLocation(m_shaderProgram, "fogAmbient");

	m_locLighting			= glGetUniformLocation(m_shaderProgram, "lighting");
	m_locLightEnabled		= glGetUniformLocation(m_shaderProgram, "lightEnabled");
	m_locSunClamp			= glGetUniformLocation(m_shaderProgram, "sunClamp");
	m_locIntensityClamp		= glGetUniformLocation(m_shaderProgram, "intensityClamp");
	m_locShininess			= glGetUniformLocation(m_shaderProgram, "shininess");
	m_locSpecularValue		= glGetUniformLocation(m_shaderProgram, "specularValue");
	m_locSpecularEnabled	= glGetUniformLocation(m_shaderProgram, "specularEnabled");
	m_locFixedShading		= glGetUniformLocation(m_shaderProgram, "fixedShading");
	m_locSmoothShading		= glGetUniformLocation(m_shaderProgram, "smoothShading");
	m_locTranslatorMap		= glGetUniformLocation(m_shaderProgram, "translatorMap");

	m_locSpotEllipse		= glGetUniformLocation(m_shaderProgram, "spotEllipse");
	m_locSpotRange			= glGetUniformLocation(m_shaderProgram, "spotRange");
	m_locSpotColor			= glGetUniformLocation(m_shaderProgram, "spotColor");
	m_locSpotFogColor		= glGetUniformLocation(m_shaderProgram, "spotFogColor");
	m_locModelScale			= glGetUniformLocation(m_shaderProgram, "modelScale");
	m_locNodeAlpha			= glGetUniformLocation(m_shaderProgram, "nodeAlpha");

	m_locProjMat			= glGetUniformLocation(m_shaderProgram, "projMat");
	m_locModelMat			= glGetUniformLocation(m_shaderProgram, "modelMat");

	m_locStep15Luminous		= glGetUniformLocation(m_shaderProgram, "step15Luminous");
	m_locTransLayer			= glGetUniformLocation(m_shaderProgram, "transLayer");

	m_locCota				= glGetUniformLocation(m_shaderProgram, "cota");

	m_locShadowMap			= glGetUniformLocation(m_shaderProgram, "shadowMap");
	m_locShadowMat			= glGetUniformLocation(m_shaderProgram, "shadowMat");
	m_locShadowSun			= glGetUniformLocation(m_shaderProgram, "shadowSun");
	m_locWaterMark			= glGetUniformLocation(m_shaderProgram, "waterMark");
	m_locWaterFlow			= glGetUniformLocation(m_shaderProgram, "waterFlow");
	m_locShadowStrength		= glGetUniformLocation(m_shaderProgram, "shadowStrength");
	m_locRoofMat			= glGetUniformLocation(m_shaderProgram, "roofMat");
	m_locRoofUp				= glGetUniformLocation(m_shaderProgram, "roofUp");
	m_locRoofShade			= glGetUniformLocation(m_shaderProgram, "roofShade");
	m_locOvalShadow			= glGetUniformLocation(m_shaderProgram, "ovalShadow");
	m_locPaintedShadow		= glGetUniformLocation(m_shaderProgram, "paintedShadow");

	// always its own unit: two kinds of samplers on one unit make every draw call fail, even with the shadows off
	glUseProgram(m_shaderProgram);
	glUniform1i(m_locShadowMap, R3DEffects::SHADOW_TEX_UNIT);
	glUniform1f(m_locShadowStrength, 0.0f);
	glUseProgram(0);

	return true;
}

void R3DShader::UnloadShader()
{
	// make sure no shader is bound
	glUseProgram(0);

	if (m_vertexShader) {
		glDeleteShader(m_vertexShader);
		m_vertexShader = 0;
	}

	if (m_geoShader) {
		glDeleteShader(m_geoShader);
		m_geoShader = 0;
	}

	if (m_fragmentShader) {
		glDeleteShader(m_fragmentShader);
		m_fragmentShader = 0;
	}

	if (m_shaderProgram) {
		glDeleteProgram(m_shaderProgram);
		m_shaderProgram = 0;
	}
}

GLint R3DShader::GetVertexAttribPos(const std::string& attrib)
{
	if (m_vertexLocCache.count(attrib)==0) {
		auto pos = glGetAttribLocation(m_shaderProgram, attrib.c_str());
		m_vertexLocCache[attrib] = pos;
	}

	return m_vertexLocCache[attrib];
}

void R3DShader::SetShader(bool enable)
{
	if (enable) {
		glUseProgram(m_shaderProgram);
		Start();
	}
	else {
		glUseProgram(0);
	}
}

void R3DShader::SetMeshUniforms(const Mesh* m)
{
	if (m == nullptr) {
		return;			// sanity check
	}

	if (m_dirtyMesh) {
		glUniform1i(m_locTextureBank[0], 0);
		glUniform1i(m_locTextureBank[1], 1);
		glUniform1i(m_locTextureBank[2], 2);
		glUniform1i(m_locTextureBank[3], 3);
		glUniform1i(m_locTextureBank[4], 4);
		glUniform1i(m_locTextureBank[5], 5);
		for (int i = 6; i < 18; i++) glUniform1i(m_locTextureBank[i], i);
	}

	if (m_dirtyMesh || m->textured != m_textured1) {
		glUniform1i(m_locTexture1Enabled, m->textured);
		m_textured1 = m->textured;
	}

	if (m_dirtyMesh || m->microTexture != m_textured2) {
		glUniform1i(m_locTexture2Enabled, m->microTexture);
		m_textured2 = m->microTexture;
	}

	{
		// Spikeout 8 players (11/12): a texture based in a page's mipmap quadrant (x >= 1024, y >= 512) is a
		// slot 4-7 costume, stored in the ghost pages (banks 2-3) by Real3D - see CReal3D::UploadTexture.
		int pg = m->page ^ m_transPage;
		if (g_texGhost && m->textured && (m->x + m_transX) >= 1024 && ((m->y + m_transY) & 1023) >= 512) pg += 2;
		if (m->page >= 4) pg = m->page;	// 12/20: Spikers Battle textures (partover), no slot offset
		if (m->page == 6 || m->page == 10 || m->page == 14) pg += m_modelColour >> 1;	// 12/21: clothes - the player's colour, two 1024x1024 cells a bank
		if (g_texLog && m->textured) SpikeoutTexLog(m, m->x + m_transX, m->y + m_transY, pg, pg >= 2);
		if (m_dirtyMesh || pg != m_texturePage) {
			glUniform1i(m_locTexturePage, pg);
			m_texturePage = pg;
		}
	}

	if (m_dirtyMesh || m->microTextureMinLOD != m_microTexMinLOD) {
		glUniform1f(m_locMicroTexMinLOD, m->microTextureMinLOD);
		m_microTexMinLOD = m->microTextureMinLOD;
	}

	if (m_dirtyMesh || m->microTextureID != m_microTexID) {
		glUniform1i(m_locMicroTexID, m->microTextureID);
		m_microTexID = m->microTextureID;
	}

	if (m_dirtyMesh || (m_baseTexInfo[0] != m->x || m_baseTexInfo[1] != m->y) || m_baseTexInfo[2] != m->width || m_baseTexInfo[3] != m->height) {

		m_baseTexInfo[0] = m->x;
		m_baseTexInfo[1] = m->y;
		m_baseTexInfo[2] = m->width;
		m_baseTexInfo[3] = m->height;

		if (m->page >= 4) glUniform4i(m_locBaseTexInfo, m->x + (m->page == 6 || m->page == 10 || m->page == 14 ? (m_modelColour & 1) * 1024 : 0), m->y, m->width, m->height); else
		glUniform4i(m_locBaseTexInfo, (m->x + m_transX), (m->y + m_transY), m->width, m->height);
	}

	if (m_dirtyMesh || m_baseTexType != m->format) {
		m_baseTexType = m->format;
		glUniform1i(m_locBaseTexType,  m_baseTexType);
	}

	if (m_dirtyMesh || m->inverted != m_textureInverted) {
		glUniform1i(m_locTextureInverted, m->inverted);
		m_textureInverted = m->inverted;
	}

	if (m_dirtyMesh || m->alphaTest != m_alphaTest) {
		glUniform1i(m_locAlphaTest, m->alphaTest);
		m_alphaTest = m->alphaTest;
	}

	if (m_dirtyMesh || m->transEdge != m_transEdge) {
		glUniform1i(m_locTransEdge, m->transEdge);
		m_transEdge = m->transEdge;
	}

	if (m_dirtyMesh || m->textureAlpha != m_textureAlpha) {
		glUniform1i(m_locTextureAlpha, m->textureAlpha);
		m_textureAlpha = m->textureAlpha;
	}

	if (m_dirtyMesh || m->fogIntensity != m_fogIntensity) {
		glUniform1f(m_locFogIntensity, m->fogIntensity);
		m_fogIntensity = m->fogIntensity;
	}

	if (m_dirtyMesh || m->lighting != m_lightEnabled) {
		glUniform1i(m_locLightEnabled, m->lighting);
		m_lightEnabled = m->lighting;
	}

	if (m_dirtyMesh || m->shininess != m_shininess) {
		glUniform1f(m_locShininess, m->shininess);
		m_shininess = m->shininess;
	}

	if (m_dirtyMesh || m->specular != m_specularEnabled) {
		glUniform1i(m_locSpecularEnabled, m->specular);
		m_specularEnabled = m->specular;
	}

	if (m_dirtyMesh || m->specularValue != m_specularValue) {
		glUniform1f(m_locSpecularValue, m->specularValue);
		m_specularValue = m->specularValue;
	}

	if (m_dirtyMesh || m->fixedShading != m_fixedShading) {
		glUniform1i(m_locFixedShading, m->fixedShading);
		m_fixedShading = m->fixedShading;
	}

	if (m_dirtyMesh || m->smoothShading != m_smoothShading) {
		glUniform1i(m_locSmoothShading, m->smoothShading);
		m_smoothShading = m->smoothShading;
	}

	if (m_dirtyMesh || m->translatorMap != m_translatorMap) {
		glUniform1i(m_locTranslatorMap, m->translatorMap);
		m_translatorMap = m->translatorMap;
	}

	if (m_dirtyMesh || m->wrapModeU != m_texWrapMode[0] || m->wrapModeV != m_texWrapMode[1]) {
		m_texWrapMode[0] = m->wrapModeU;
		m_texWrapMode[1] = m->wrapModeV;
		glUniform2iv(m_locTexWrapMode, 1, m_texWrapMode);
	}

	if (m_dirtyMesh || m->transLSelect != m_transLayer) {
		m_transLayer = m->transLSelect;
		glUniform1i(m_locTransLayer, m_transLayer);
	}

	if (m_dirtyMesh || m->noLosReturn != m_noLosReturn) {
		m_noLosReturn = m->noLosReturn;
		glStencilFunc(GL_ALWAYS, m_noLosReturn << 7, 0b10000000);
		glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
		glStencilMask(0b10000000);
	}

	if (m_dirtyMesh || m->layered != m_layered) {
		m_layered = m->layered;
		// i think it should just disable z write, but the polys I think must be written first
		if (m_layered) {
			glStencilFunc(GL_EQUAL, 0, 0b01111111);			// basically stencil test passes if the value is zero
			glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);			// if the stencil test passes, we increment the value
			glStencilMask(0b01111111);

			// only a decal that is actually written marks the pixel. Incrementing on depth fail let hidden
			// decals (e.g. on a tile behind a rise) block visible ones drawn later (Digital Bayou road).

		}
		else {
			glStencilFunc(GL_ALWAYS, m_noLosReturn << 7, 0b10000000);
			glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
			glStencilMask(0b10000000);
		}

		// PRO-1000 layered polygons are decals that must win against coplanar non-layered polygons regardless
		// of draw order. Depth is reverse z (larger = closer), so scale it up slightly for layered polys.
		// Decal vertices are 17.7 fixed point, so they can sit ~1/128 unit off their base plane; at grazing
		// angles that is ~0.1% of depth, often on the losing side. 1/512 (~0.2%) covers it with margin.
		const float layerDepthBias = 1.0f + 1.0f / 512.0f;
		glUniform1f(m_locLayerDepthBias, m_layered ? layerDepthBias : 1.0f);
	}

	m_dirtyMesh = false;
}

void R3DShader::SetViewportUniforms(const Viewport *vp)
{
	//didn't bother caching these, they don't get frequently called anyway
	glUniform1f(m_locFogDensity, vp->fogDensity);
	glUniform1f(m_locFogStart, vp->fogStart);
	glUniform3fv(m_locFogColour, 1, vp->fogColour);
	glUniform1f(m_locFogAttenuation, vp->fogAttenuation);
	glUniform1f(m_locFogAmbient, vp->fogAmbient);

	glUniform3fv(m_locLighting, 2, vp->lightingParams);
	glUniform1i(m_locSunClamp, vp->sunClamp);
	glUniform1i(m_locIntensityClamp, vp->intensityClamp);
	glUniform4fv(m_locSpotEllipse, 1, vp->spotEllipse);
	glUniform2fv(m_locSpotRange, 1, vp->spotRange);
	glUniform3fv(m_locSpotColor, 1, vp->spotColor);
	glUniform3fv(m_locSpotFogColor, 1, vp->spotFogColor);

	glUniformMatrix4fv(m_locProjMat, 1, GL_FALSE, vp->projectionMatrix);

	glUniform1i(m_locStep15Luminous, vp->step15Luminous);

	glUniform1f(m_locCota, vp->cota);
}

void R3DShader::SetShadow(float strength, const float *mat, const float *sun)
{
	glUniform1f(m_locShadowStrength, strength);
	if (strength > 0.0f) {
		glUniformMatrix4fv(m_locShadowMat, 1, GL_FALSE, mat);
		glUniform3fv(m_locShadowSun, 1, sun);
	}
}

void R3DShader::SetRoof(float strength, float margin, bool everywhere, const float *mat, const float *up)
{
	glUniform3f(m_locRoofShade, strength, margin, everywhere ? 1.0f : 0.0f);
	if (strength > 0.0f) {
		glUniformMatrix4fv(m_locRoofMat, 1, GL_FALSE, mat);
		glUniform3fv(m_locRoofUp, 1, up);
	}
}

void R3DShader::SetPaintedShadow(const float painted[3])
{
	if (m_dirtyMesh || painted[0] != m_paintedShadow[0] || painted[1] != m_paintedShadow[1] || painted[2] != m_paintedShadow[2]) {
		glUniform3fv(m_locPaintedShadow, 1, painted);
		std::copy(painted, painted + 3, m_paintedShadow);
	}
}

void R3DShader::SetOvalShadow(bool oval)
{
	if (m_dirtyMesh || oval != m_ovalShadow) {
		glUniform1i(m_locOvalShadow, oval);
		m_ovalShadow = oval;
	}
}

// written to the translucent marker's alpha: which pixels are water (R3DEffects::DrawWater())
void R3DShader::SetWaterMark(float mark)
{
	if (m_dirtyMesh || mark != m_waterMark) {
		glUniform1f(m_locWaterMark, mark);
		m_waterMark = mark;
	}
}

// added to the texture coordinates (R3DEffects::UpdateFlow())
void R3DShader::SetWaterFlow(float u, float v)
{
	if (m_dirtyMesh || u != m_waterFlow[0] || v != m_waterFlow[1]) {
		glUniform2f(m_locWaterFlow, u, v);
		m_waterFlow[0] = u;
		m_waterFlow[1] = v;
	}
}

void R3DShader::SetModelStates(const Model* model)
{
	if (m_dirtyModel || model->scale != m_modelScale) {
		glUniform1f(m_locModelScale, model->scale);
		m_modelScale = model->scale;
	}

	if (m_dirtyModel || model->alpha != m_nodeAlpha) {
		glUniform1f(m_locNodeAlpha, model->alpha);
		m_nodeAlpha = model->alpha;
	}

	m_transX = model->textureOffsetX;
	m_transY = model->textureOffsetY;
	m_transPage = model->page;
	m_modelColour = model->colour & 7;

	// reset texture values
	for (auto& i : m_baseTexInfo) { i = -1; }

	glUniformMatrix4fv(m_locModelMat, 1, GL_FALSE, model->modelMat);

	m_dirtyModel = false;
}

void R3DShader::PrintShaderResult(GLuint shader)
{
	//===========
	GLint result;
	GLint length;
	//===========

	glGetShaderiv(shader, GL_COMPILE_STATUS, &result);

	if (result == GL_FALSE) {

		glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);

		if (length > 0) {
			std::vector<char> msg(length);
			glGetShaderInfoLog(shader, length, NULL, msg.data());
			printf("%s\n", msg.data());
		}
	}
}

void R3DShader::PrintProgramResult(GLuint program)
{
	//===========
	GLint result;
	//===========

	glGetProgramiv(program, GL_LINK_STATUS, &result);

	if (result == GL_FALSE) {

		GLint maxLength = 0;
		glGetProgramiv(program, GL_INFO_LOG_LENGTH, &maxLength);

		//The maxLength includes the NULL character
		std::vector<GLchar> infoLog(maxLength);
		glGetProgramInfoLog(program, maxLength, &maxLength, infoLog.data());
		printf("%s\n", infoLog.data());
	}
}

} // New3D
