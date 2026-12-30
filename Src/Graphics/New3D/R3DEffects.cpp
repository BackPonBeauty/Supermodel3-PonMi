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

#include "R3DEffects.h"
#include "Arena.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <string>

R3DEffectSettings g_r3dEffects;

void SetEffectStage(int stage, int area, bool rain)
{
	g_r3dEffects.stage = stage;
	g_r3dEffects.area = area;
	g_r3dEffects.rain = rain;
}

namespace New3D {

static const int	SHADOW_SIZE		= 4096;
static const float	SHADOW_RADIUS	= 26.0f;		// what the map covers, in the game's units (metres)
static const float	SHADOW_AHEAD	= 18.0f;		// its centre, in front of the camera
static const float	BLOCK_REACH		= 45.0f;		// DrawShadowMap()
static const float	SHADOW_DEPTH	= 90.0f;		// casters up to this far towards the sun
static const float	SUN_MIN_HEIGHT	= 0.34f;		// the sine of the sun's lowest angle (20 degrees)
static const float	SCENERY_SIZE	= 2.0f;			// IsScenery()
static const int	ROOF_SIZE		= 2048;
static const int	BLOCK_SIZE		= 2048;			// the stage as the sun sees it: what keeps it out
static const float	ROOF_RADIUS		= 34.0f;		// what the map from above covers
static const float	ROOF_AHEAD		= 20.0f;		// its centre, in front of the camera
static const float	ROOF_HEIGHT		= 30.0f;		// what is this far above the camera is no roof any more
static const float	ROOF_ABOVE		= 1.8f;			// a person fits below: a roof
enum { CAST_SUN, CAST_STAGE, CAST_PEOPLE, CAST_BLOCK };		// DrawCasters()
static const int	MAX_QUADS		= 16384;		// a draw call's quads (index buffer)

// column-major 4x4 matrices, as OpenGL's: r = a * b
static void Mul(const float *a, const float *b, float *r)
{
	float t[16];
	for (int c = 0; c < 4; c++) {
		for (int i = 0; i < 4; i++) {
			t[c*4+i] = a[i]*b[c*4] + a[4+i]*b[c*4+1] + a[8+i]*b[c*4+2] + a[12+i]*b[c*4+3];
		}
	}
	std::memcpy(r, t, sizeof(t));
}

static float Dot(const float *a, const float *b)
{
	return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}

static bool Normalise(float *v)
{
	const float l = std::sqrt(Dot(v, v));
	if (!(l > 1e-6f)) {
		return false;
	}
	for (int i = 0; i < 3; i++) {
		v[i] /= l;
	}
	return true;
}

static void Cross(const float *a, const float *b, float *r)
{
	r[0] = a[1]*b[2] - a[2]*b[1];
	r[1] = a[2]*b[0] - a[0]*b[2];
	r[2] = a[0]*b[1] - a[1]*b[0];
}

R3DEffects::~R3DEffects()
{
	for (GLuint fbo : { m_shadowFBO, m_aoFBO, m_colourFBO, m_bloomFBO, m_bloomOutFBO, m_waterFBO, m_roofFBO }) {
		if (fbo) glDeleteFramebuffers(1, &fbo);
	}
	for (GLuint tex : { m_shadowTex, m_aoTex, m_waterTex, m_skyTex, m_roofTex }) {
		if (tex) glDeleteTextures(1, &tex);
	}
	for (GLuint vao : { m_shadowVAO, m_emptyVAO, m_bloomVAO, m_waterVAO }) {
		if (vao) glDeleteVertexArrays(1, &vao);
	}
	if (m_quadEBO) glDeleteBuffers(1, &m_quadEBO);
	m_shadowShader.UnloadShaders();
	m_aoShader.UnloadShaders();
	m_aoBlurShader.UnloadShaders();
	if (m_bloomTex[0]) glDeleteTextures(BLOOM_LEVELS, m_bloomTex);
	m_waterShader.UnloadShaders();
	m_brightShader.UnloadShaders();
	m_downShader.UnloadShaders();
	m_upShader.UnloadShaders();
}

bool R3DEffects::IsWorldViewport(const Viewport& vp)
{
	return vp.priority == 0 && vp.vpWidth >= 495 && vp.vpHeight >= 383;		// the whole screen
}

// To ask the driver for a state makes it finish everything it was given so far, so only once, while it has little to do
void R3DEffects::BeginFrame()
{
	m_scissor = glIsEnabled(GL_SCISSOR_TEST);
	glGetIntegerv(GL_SCISSOR_BOX, m_scissorBox);
	m_skyCopied = false;
}

// The right half of a picture (a texture, or a frame buffer if fromTex / toTex is 0) into another
void R3DEffects::CopyHalf(GLuint fromTex, GLuint fromFBO, GLuint toTex, GLuint toFBO, int width, int height)
{
	glBindFramebuffer(GL_READ_FRAMEBUFFER, fromTex ? m_halfFBO[0] : fromFBO);
	if (fromTex) {
		glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fromTex, 0);
	}
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, toTex ? m_halfFBO[1] : toFBO);
	if (toTex) {
		glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, toTex, 0);
	}
	glBlitFramebuffer(width / 2, 0, width, height, width / 2, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

void R3DEffects::SaveHalf(GLuint colourTex, GLuint markTex, GLuint target, int width, int height)
{
	if (!m_halfFBO[0]) {
		glGenFramebuffers(2, m_halfFBO);
		glGenTextures(3, m_halfTex);
	}
	if (width != m_halfWidth || height != m_halfHeight) {
		glActiveTexture(GL_TEXTURE0);
		for (GLuint tex : m_halfTex) {
			glBindTexture(GL_TEXTURE_2D, tex);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		}
		glBindTexture(GL_TEXTURE_2D, 0);
		m_halfWidth = width;
		m_halfHeight = height;
	}
	const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
	glDisable(GL_SCISSOR_TEST);
	CopyHalf(colourTex, 0, m_halfTex[0], 0, width, height);
	CopyHalf(markTex, 0, m_halfTex[1], 0, width, height);
	CopyHalf(0, target, m_halfTex[2], 0, width, height);
	if (scissor) {
		glEnable(GL_SCISSOR_TEST);
	}
}

void R3DEffects::RestoreHalf(GLuint colourTex, GLuint markTex, GLuint target, int width, int height)
{
	const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
	glDisable(GL_SCISSOR_TEST);
	CopyHalf(m_halfTex[0], 0, colourTex, 0, width, height);
	CopyHalf(m_halfTex[1], 0, markTex, 0, width, height);
	CopyHalf(m_halfTex[2], 0, 0, target, width, height);
	if (scissor) {
		glEnable(GL_SCISSOR_TEST);
	}
}

void R3DEffects::DrawDivider(int width, int height)
{
	const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
	GLint box[4];
	glGetIntegerv(GL_SCISSOR_BOX, box);
	const int thick = std::max(height / 400, 1);
	const float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	glEnable(GL_SCISSOR_TEST);
	glScissor(width / 2 - thick / 2, 0, thick, height);
	glClearBufferfv(GL_COLOR, 0, white);
	glScissor(box[0], box[1], box[2], box[3]);
	if (!scissor) {
		glDisable(GL_SCISSOR_TEST);
	}
}

// A copy of the 2D layers behind the 3D. They stay as they are until DrawFinish(), so one a frame is enough
void R3DEffects::CopySky(GLuint target, int width, int height)
{
	if (m_skyCopied) {
		return;
	}
	glActiveTexture(GL_TEXTURE0);
	if (!m_skyTex || width != m_skyWidth || height != m_skyHeight) {
		if (!m_skyTex) {
			glGenTextures(1, &m_skyTex);
		}
		glBindTexture(GL_TEXTURE_2D, m_skyTex);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		m_skyWidth = width;
		m_skyHeight = height;
	}
	glBindFramebuffer(GL_FRAMEBUFFER, target);
	glBindTexture(GL_TEXTURE_2D, m_skyTex);
	glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
	m_skyCopied = true;
}

// ---------------------------------------------------------------------------
// Shadows
// ---------------------------------------------------------------------------

// The scene's vertex buffer must be bound
void R3DEffects::InitShadow()
{
	static const char *vs = R"glsl(
	#version 410 core

	uniform mat4 lightMat;			// view space -> the map's clip space
	uniform mat4 modelMat;
	uniform vec3 sun;				// towards the sun, view space
	uniform bool roof;				// from above: every side of everything
	uniform bool block;				// as the sun sees the stage
	uniform vec4 cut;				// block: only what is below this height in the world
	out float gl_ClipDistance[1];

	in vec4 inVertex;
	in vec3 inFaceNormal;

	void main()
	{
		gl_ClipDistance[0] = 1.0;
		// Only the polygons that face the sun cast a shadow: a ceiling or a sky seen from inside doesn't
		if (!roof && dot(mat3(modelMat) * inFaceNormal, sun) <= 0.0) {
			gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
			return;
		}
		gl_Position = lightMat * (modelMat * inVertex);
		if (block) {
			gl_ClipDistance[0] = cut.w - dot(cut.xyz, (modelMat * inVertex).xyz);
		}
		if (!roof) {
			gl_Position.z = max(gl_Position.z, -1.0);	// nearer the sun than the map: still casts
		}
	}
	)glsl";

	static const char *fs = R"glsl(
	#version 410 core
	void main() {}
	)glsl";

	m_shadowShader.LoadShaders(vs, fs);
	m_shadowShader.uniformLoc[0] = m_shadowShader.GetUniformLocation("lightMat");
	m_shadowShader.uniformLoc[1] = m_shadowShader.GetUniformLocation("modelMat");
	m_shadowShader.uniformLoc[2] = m_shadowShader.GetUniformLocation("sun");
	m_shadowShader.uniformLoc[3] = m_shadowShader.GetUniformLocation("roof");
	m_shadowShader.uniformLoc[4] = m_shadowShader.GetUniformLocation("block");
	m_shadowShader.uniformLoc[5] = m_shadowShader.GetUniformLocation("cut");
	const int locVertex = m_shadowShader.GetAttributeLocation("inVertex");
	const int locNormal = m_shadowShader.GetAttributeLocation("inFaceNormal");

	// two triangles for each quad
	std::vector<GLuint> index;
	index.reserve(MAX_QUADS * 6);
	for (GLuint q = 0; q < (GLuint)MAX_QUADS; q++) {
		for (GLuint i : { 0u, 1u, 2u, 0u, 2u, 3u }) {
			index.push_back(q * 4 + i);
		}
	}

	glGenVertexArrays(1, &m_shadowVAO);
	glBindVertexArray(m_shadowVAO);
	glEnableVertexAttribArray(locVertex);
	glEnableVertexAttribArray(locNormal);
	glVertexAttribPointer(locVertex, 4, GL_FLOAT, GL_FALSE, sizeof(FVertex), 0);
	glVertexAttribPointer(locNormal, 3, GL_FLOAT, GL_FALSE, sizeof(FVertex), (void*)offsetof(FVertex, faceNormal));
	glGenBuffers(1, &m_quadEBO);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_quadEBO);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, index.size() * sizeof(GLuint), index.data(), GL_STATIC_DRAW);
	glBindVertexArray(0);

	// the map from the sun, and above it the two from straight above (one texture: every unit but this one is taken)
	static_assert(ROOF_SIZE * 2 == SHADOW_SIZE && BLOCK_SIZE * 2 == SHADOW_SIZE, "the shader counts on it");
	glActiveTexture(GL_TEXTURE0);
	glGenTextures(1, &m_shadowTex);
	glBindTexture(GL_TEXTURE_2D, m_shadowTex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, SHADOW_SIZE, SHADOW_SIZE + ROOF_SIZE + BLOCK_SIZE, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
	glBindTexture(GL_TEXTURE_2D, 0);

	glGenFramebuffers(1, &m_shadowFBO);
	glBindFramebuffer(GL_FRAMEBUFFER, m_shadowFBO);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_shadowTex, 0);
	glDrawBuffer(GL_NONE);
	glReadBuffer(GL_NONE);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);

	m_shadowReady = true;
}

// A big piece of the stage: turned as the world is, only moved (people and what they throw are turned). These cast no
// shadow: indoors the walls and the ceiling would leave everything in the dark, and the stages' own shadows are painted
// on their textures. Small things (chairs, crates) do.
static bool IsScenery(const Model& m, const float *eye)
{
	for (int i = 0; i < 11; i++) {
		if ((i & 3) != 3 && std::fabs(m.modelMat[i] - eye[i]) > 1e-3f) {
			return false;
		}
	}
	for (const auto& mesh : *m.meshes) {
		if (mesh.extent > SCENERY_SIZE) {
			return true;
		}
	}
	return false;
}

// How misty the air is: by how much the game's fog hides what is 25 m away. Only its density: its start value is a colour over
// everything (dawn in the prologue, a flash). Rain is as much, with or without fog. Slowly, a hit changes the fog for a moment too
void R3DEffects::UpdateMist(const std::vector<Node>& nodes, bool rain)
{
	const Node *main = nullptr;
	for (const auto& n : nodes) {
		if (IsWorldViewport(n.viewport) && !n.models.empty() && (!main || n.models.size() > main->models.size())) {
			main = &n;
		}
	}
	if (!main) {
		m_mist = -1.0f;
		return;
	}
	// Looking down there is no drop in the picture, for many seconds at times. In Diesel Town the game itself says when it rains
	// and when it stops
	if (g_r3dEffects.stage == 3) {
		rain = g_r3dEffects.rain;
	}
	float mist = std::clamp((main->viewport.fogDensity * 25.0f - 0.05f) / 0.35f, 0.0f, 1.0f);
	mist = rain ? 1.0f : mist * mist * (3.0f - 2.0f * mist);
	m_mist = m_mist < 0.0f ? mist : m_mist + (mist - m_mist) * 0.04f;
}

// The scene's vertex buffer must be bound
bool R3DEffects::DrawShadowMap(const std::vector<Node>& nodes, const std::vector<Model>& more, int worldNode, const float *eye, bool quads)
{
	if (worldNode < 0 || (size_t)worldNode >= nodes.size()) {
		return false;
	}

	// the light of the viewport with the most in it (others are for effects)
	const Node *main = nullptr;
	for (const auto& n : nodes) {
		if (IsWorldViewport(n.viewport) && !n.models.empty() && (!main || n.models.size() > main->models.size())) {
			main = &n;
		}
	}
	if (!main) {
		return false;
	}

	float sun[3] = { main->viewport.lightingParams[0], main->viewport.lightingParams[1], main->viewport.lightingParams[2] };
	float right[3] = { eye[0], eye[4], eye[8] }, up[3] = { eye[1], eye[5], eye[9] }, back[3] = { eye[2], eye[6], eye[10] };	// the view's axes in the world
	if (!Normalise(sun) || !Normalise(right) || !Normalise(up) || !Normalise(back)) {
		return false;
	}

	// the sun in the world
	float s[3];
	for (int i = 0; i < 3; i++) {
		s[i] = right[i]*sun[0] + up[i]*sun[1] + back[i]*sun[2];
	}

	// The sun is as high as the game has it (dawn in the prologue: 22 degrees). Sometimes it is nearly at the horizon (it only shades the models), which would make endless shadows: for these
	// it stands at least this high, in the same direction
	const float across = std::sqrt(s[0]*s[0] + s[2]*s[2]);
	if (s[1] < SUN_MIN_HEIGHT && across > 1e-4f) {
		const float k = std::sqrt(1.0f - SUN_MIN_HEIGHT*SUN_MIN_HEIGHT) / across;
		s[0] *= k;
		s[1] = SUN_MIN_HEIGHT;
		s[2] *= k;
		sun[0] = Dot(right, s);
		sun[1] = Dot(up, s);
		sun[2] = Dot(back, s);
	}

	// the map's axes, fixed in the world while the sun is, so that the shadows' edges don't crawl as the camera moves
	const float ref[3] = { std::fabs(s[0]) < 0.9f ? 1.0f : 0.0f, 0.0f, std::fabs(s[0]) < 0.9f ? 0.0f : 1.0f };
	float x[3], y[3];
	Cross(ref, s, y);
	if (!Normalise(y)) {
		return false;
	}
	Cross(y, s, x);
	Normalise(x);

	// the camera in the world, and the centre of the map
	float cam[3], centre[3];
	const float scale2 = eye[0]*eye[0] + eye[1]*eye[1] + eye[2]*eye[2];
	for (int i = 0; i < 3; i++) {
		cam[i] = -(eye[i*4]*eye[12] + eye[i*4+1]*eye[13] + eye[i*4+2]*eye[14]) / scale2;
		centre[i] = cam[i] - back[i] * SHADOW_AHEAD;
	}
	const float texel = 2.0f * SHADOW_RADIUS / BLOCK_SIZE;		// (the coarser of the two maps from the sun)
	const float cx = std::floor(Dot(centre, x) / texel) * texel;
	const float cy = std::floor(Dot(centre, y) / texel) * texel;
	const float cz = Dot(centre, s);

	// view space -> world -> clip. World = R^T * view + cam, for a direction a in the world: a.world = (R a).view + a.cam
	float clip[16] = {};
	const float *axis[3] = { x, y, s };
	const float mul[3] = { 1.0f / SHADOW_RADIUS, 1.0f / SHADOW_RADIUS, -1.0f / SHADOW_DEPTH };
	const float off[3] = { cx, cy, cz };
	for (int r = 0; r < 3; r++) {
		clip[r]			= Dot(axis[r], right) * mul[r];
		clip[4 + r]		= Dot(axis[r], up) * mul[r];
		clip[8 + r]		= Dot(axis[r], back) * mul[r];
		clip[12 + r]	= (Dot(axis[r], cam) - off[r]) * mul[r];
	}
	clip[15] = 1.0f;

	static const float bias[16] = { 0.5f,0,0,0, 0,0.5f,0,0, 0,0,0.5f,0, 0.5f,0.5f,0.5f,1.0f };
	Mul(bias, clip, m_shadowMat);
	std::memcpy(m_sunView, sun, sizeof(sun));

	if (!m_shadowReady) {
		InitShadow();
	}

	DrawCasters(nodes, eye, quads, m_shadowFBO, 0, 0, SHADOW_SIZE, clip, sun, CAST_SUN);
	// A wall's shadow is at most BLOCK_REACH long, along the sun: what stands higher is cut off. At a height that stays: it went with the
	// camera, and the ends of the high buildings' shadows moved as the camera turned (12/30)
	if (std::fabs(cam[1] - m_cutGround) > 6.0f) {
		m_cutGround = std::round(cam[1] / 8.0f) * 8.0f;
	}
	const float cut[4] = { right[1], up[1], back[1], m_cutGround + BLOCK_REACH * s[1] - cam[1] };
	m_shadowShader.EnableShader();
	glUniform4fv(m_shadowShader.uniformLoc[5], 1, cut);
	DrawCasters(nodes, eye, quads, m_shadowFBO, 0, SHADOW_SIZE + ROOF_SIZE, BLOCK_SIZE, clip, sun, CAST_BLOCK, &more);
	return true;
}

bool R3DEffects::NeedsRoofMap()
{
	return (g_r3dEffects.shadows && g_r3dEffects.shadowStrength > 0.0f) || (g_r3dEffects.wet && g_r3dEffects.stage == 3);
}

float R3DEffects::RoofMargin()
{
	return ROOF_ABOVE / (2.0f * ROOF_HEIGHT);
}

// The stage from straight above, as heights: the floor below something doesn't get wet, and the shadows there fall straight
// down. The scene's vertex buffer must be bound
void R3DEffects::DrawRoofMap(const std::vector<Node>& nodes, const std::vector<Model>& more, const float *eye, bool quads, bool shadows)
{
	m_roofDrawn = m_roofShadows = false;
	float right[3] = { eye[0], eye[4], eye[8] }, up[3] = { eye[1], eye[5], eye[9] }, back[3] = { eye[2], eye[6], eye[10] };	// the view's axes in the world
	if (!Normalise(right) || !Normalise(up) || !Normalise(back)) {
		return;
	}
	float cam[3];
	const float scale2 = eye[0]*eye[0] + eye[1]*eye[1] + eye[2]*eye[2];
	for (int i = 0; i < 3; i++) {
		cam[i] = -(eye[i*4]*eye[12] + eye[i*4+1]*eye[13] + eye[i*4+2]*eye[14]) / scale2;
	}
	const float across = std::max(std::sqrt(back[0]*back[0] + back[2]*back[2]), 1e-3f);
	const float texel = 2.0f * ROOF_RADIUS / ROOF_SIZE;
	m_roofArea[0] = std::floor((cam[0] - back[0] / across * ROOF_AHEAD) / texel) * texel;
	m_roofArea[1] = std::floor((cam[2] - back[2] / across * ROOF_AHEAD) / texel) * texel;
	m_roofArea[2] = ROOF_RADIUS;
	m_roofArea[3] = cam[1];

	// view space -> clip: x and z of the world, and the height, from ROOF_HEIGHT above the camera (0) to as far below it (1)
	static const int axis[3] = { 0, 2, 1 };
	const float mul[3] = { 1.0f / ROOF_RADIUS, 1.0f / ROOF_RADIUS, -1.0f / ROOF_HEIGHT };
	const float off[3] = { m_roofArea[0], m_roofArea[1], cam[1] };
	float clip[16] = {};
	for (int r = 0; r < 3; r++) {
		clip[r]			= right[axis[r]] * mul[r];
		clip[4 + r]		= up[axis[r]] * mul[r];
		clip[8 + r]		= back[axis[r]] * mul[r];
		clip[12 + r]	= (cam[axis[r]] - off[r]) * mul[r];
	}
	clip[15] = 1.0f;

	if (!m_shadowReady) {
		InitShadow();
	}
	if (!m_roofFBO) {
		glActiveTexture(GL_TEXTURE0);
		glGenTextures(1, &m_roofTex);
		glBindTexture(GL_TEXTURE_2D, m_roofTex);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, ROOF_SIZE, ROOF_SIZE, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glBindTexture(GL_TEXTURE_2D, 0);
		glGenFramebuffers(1, &m_roofFBO);
		glBindFramebuffer(GL_FRAMEBUFFER, m_roofFBO);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_roofTex, 0);
		glDrawBuffer(GL_NONE);
		glReadBuffer(GL_NONE);
	}
	static const float bias[16] = { 0.5f,0,0,0, 0,0.5f,0,0, 0,0,0.5f,0, 0.5f,0.5f,0.5f,1.0f };
	Mul(bias, clip, m_roofMat);
	m_upView[0] = right[1];
	m_upView[1] = up[1];
	m_upView[2] = back[1];
	DrawCasters(nodes, eye, quads, m_roofFBO, 0, 0, ROOF_SIZE, clip, m_upView, CAST_STAGE, &more);
	m_roofDrawn = true;
	if (shadows) {
		DrawCasters(nodes, eye, quads, m_shadowFBO, 0, SHADOW_SIZE, ROOF_SIZE, clip, m_upView, CAST_PEOPLE);
		glDisable(GL_SCISSOR_TEST);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, m_roofFBO);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_shadowFBO);
		glBlitFramebuffer(0, 0, ROOF_SIZE, ROOF_SIZE, ROOF_SIZE, SHADOW_SIZE, ROOF_SIZE * 2, SHADOW_SIZE + ROOF_SIZE, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		if (m_scissor) {
			glEnable(GL_SCISSOR_TEST);
		}
		m_roofShadows = true;
	}
}

void R3DEffects::DrawCasters(const std::vector<Node>& nodes, const float *eye, bool quads, GLuint fbo, int left, int bottom, int size, const float *clip, const float *sun, int kind, const std::vector<Model> *more)
{
	const bool block = kind == CAST_BLOCK;
	const bool roof = kind == CAST_STAGE || block;		// every side of everything
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_LESS);
	glDepthMask(GL_TRUE);
	glClearDepth(1.0);
	glViewport(left, bottom, size, size);
	glEnable(GL_SCISSOR_TEST);					// its part of the texture
	glScissor(left, bottom, size, size);
	glClear(GL_DEPTH_BUFFER_BIT);
	glEnable(GL_POLYGON_OFFSET_FILL);
	glPolygonOffset(2.0f, 4.0f);

	m_shadowShader.EnableShader();
	glUniformMatrix4fv(m_shadowShader.uniformLoc[0], 1, GL_FALSE, clip);
	glUniform3fv(m_shadowShader.uniformLoc[2], 1, sun);
	glUniform1i(m_shadowShader.uniformLoc[3], roof);
	glUniform1i(m_shadowShader.uniformLoc[4], block);
	if (block) {
		glEnable(GL_CLIP_DISTANCE0);
	}
	glBindVertexArray(m_shadowVAO);

	auto cast = [&](const std::vector<Model>& models) {
		for (const auto& m : models) {
			if (!m.meshes || m.meshes->empty() || m.alpha < 0.99f) {
				continue;
			}
			if (kind == CAST_PEOPLE ? !IsPerson(m, eye) : roof ? IsPerson(m, eye) : IsScenery(m, eye)) {
				continue;
			}
			bool matrixLoaded = false;
			int first = 0, count = 0;				// pieces that lie one after the other in the buffer go together
			auto draw = [&]() {
				if (!count) {
					return;
				}
				if (!matrixLoaded) {
					glUniformMatrix4fv(m_shadowShader.uniformLoc[1], 1, GL_FALSE, m.modelMat);
					matrixLoaded = true;
				}
				if (!quads) {
					glDrawArrays(GL_TRIANGLES, first, count);
				}
				else {
					for (int done = 0; done < count; done += MAX_QUADS * 4) {
						const int verts = std::min(count - done, MAX_QUADS * 4);
						glDrawElementsBaseVertex(GL_TRIANGLES, verts / 4 * 6, GL_UNSIGNED_INT, nullptr, first + done);
					}
				}
				count = 0;
			};
			for (const auto& mesh : *m.meshes) {
				// not the translucent ones, the decals and those drawn over everything
				if (mesh.polyAlpha || mesh.layered || mesh.highPriority || (mesh.textureAlpha && !mesh.alphaTest)) {
					continue;
				}
				if ((block || (roof && IsNight())) && mesh.alphaTest) {		// light comes through a wire fence and leaves
					continue;
				}
				if (count && mesh.vboOffset != first + count) {
					draw();
				}
				if (!count) {
					first = mesh.vboOffset;
				}
				count += mesh.vertexCount;
			}
			draw();
		}
	};
	for (const auto& n : nodes) {
		if (IsWorldViewport(n.viewport)) {
			cast(n.models);
		}
	}
	if (more) {
		cast(*more);
	}

	glBindVertexArray(0);
	m_shadowShader.DisableShader();
	if (block) {
		glDisable(GL_CLIP_DISTANCE0);
	}
	glDisable(GL_POLYGON_OFFSET_FILL);
	glDisable(GL_DEPTH_TEST);
	glScissor(m_scissorBox[0], m_scissorBox[1], m_scissorBox[2], m_scissorBox[3]);
	if (!m_scissor) {
		glDisable(GL_SCISSOR_TEST);
	}
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

// ---------------------------------------------------------------------------
// Ambient occlusion
// ---------------------------------------------------------------------------

void R3DEffects::InitAO(int width, int height)
{
	static const char *vs = R"glsl(
	#version 410 core
	void main()
	{
		gl_Position = vec4((gl_VertexID & 1) * 4.0 - 1.0, (gl_VertexID & 2) * 2.0 - 1.0, 0.0, 1.0);
	}
	)glsl";

	static const char *aoFS = R"glsl(
	#version 410 core

	uniform sampler2D depthTex;		// reverse z: near / distance, 0 = nothing drawn
	uniform vec4 proj;				// the projection's x and y scale, x and y offset
	uniform float nearPlane;
	uniform vec4 vp;				// the viewport: x, y, width, height
	uniform float strength;

	out vec4 fragColor;

	const float RADIUS = 0.55;		// in the game's units (metres)
	const int SAMPLES = 16;

	vec3 ViewPos(ivec2 p)
	{
		float d = texelFetch(depthTex, p, 0).r;
		float dist = nearPlane / max(d, 1e-7);
		vec2 ndc = (vec2(p) + 0.5 - vp.xy) / vp.zw * 2.0 - 1.0;
		return vec3(dist * (ndc + proj.zw) / proj.xy, -dist);
	}

	void main()
	{
		ivec2 p = ivec2(gl_FragCoord.xy);
		ivec2 lo = ivec2(vp.xy), hi = ivec2(vp.xy + vp.zw) - 1;
		if (texelFetch(depthTex, p, 0).r <= 0.0) {
			fragColor = vec4(1.0);
			return;
		}
		vec3 c = ViewPos(p);
		float fade = 1.0 - smoothstep(18.0, 40.0, -c.z);
		if (fade <= 0.0) {
			fragColor = vec4(1.0);
			return;
		}

		// the surface's normal, from the nearer neighbour on each axis (not across an edge)
		vec3 l = c - ViewPos(max(p - ivec2(1, 0), lo)), r = ViewPos(min(p + ivec2(1, 0), hi)) - c;
		vec3 b = c - ViewPos(max(p - ivec2(0, 1), lo)), t = ViewPos(min(p + ivec2(0, 1), hi)) - c;
		vec3 n = cross(abs(l.z) < abs(r.z) ? l : r, abs(b.z) < abs(t.z) ? b : t);
		float len = length(n);
		if (len < 1e-12) {
			fragColor = vec4(1.0);
			return;
		}
		n /= len;

		// a spiral of samples, turned differently at each pixel of a 4x4 block (the blur averages it out)
		float turn = float((p.x & 3) * 4 + (p.y & 3)) * (6.2831853 / 16.0) + float((p.x ^ p.y) & 1) * 0.7;
		vec2 radius = RADIUS * proj.xy * vp.zw * 0.5 / -c.z;		// in pixels
		radius = min(radius, vec2(vp.w * 0.2));
		float occ = 0.0;
		for (int i = 0; i < SAMPLES; i++) {
			float f = (float(i) + 0.5) / float(SAMPLES);
			float a = float(i) * 2.3999632 + turn;
			ivec2 q = ivec2(vec2(p) + 0.5 + vec2(cos(a), sin(a)) * radius * f);
			if (any(lessThan(q, lo)) || any(greaterThan(q, hi))) {
				continue;
			}
			vec3 v = ViewPos(q) - c;
			float d2 = dot(v, v);
			float up = dot(v, n) - 0.004 * -c.z - 0.01;		// above the surface, less the depth's own unevenness
			float w = max(0.0, 1.0 - d2 / (RADIUS * RADIUS));
			occ += max(0.0, up) / (sqrt(d2) + 0.02) * w;
		}
		occ = clamp(occ * 2.6 / float(SAMPLES), 0.0, 1.0);
		fragColor = vec4(1.0 - occ * fade * strength);
	}
	)glsl";

	static const char *blurFS = R"glsl(
	#version 410 core

	uniform sampler2D aoTex;
	uniform sampler2D depthTex;
	uniform float nearPlane;

	out vec4 fragColor;

	void main()
	{
		ivec2 p = ivec2(gl_FragCoord.xy);
		ivec2 hi = textureSize(aoTex, 0) - 1;
		float d = nearPlane / max(texelFetch(depthTex, p, 0).r, 1e-7);
		float sum = 0.0, weight = 0.0;
		for (int y = -2; y < 2; y++) {
			for (int x = -2; x < 2; x++) {
				ivec2 q = clamp(p + ivec2(x, y), ivec2(0), hi);
				float dq = nearPlane / max(texelFetch(depthTex, q, 0).r, 1e-7);
				float w = max(0.0, 1.0 - abs(dq - d) / (0.05 * d + 0.05)) + 1e-4;
				sum += texelFetch(aoTex, q, 0).r * w;
				weight += w;
			}
		}
		fragColor = vec4(vec3(sum / weight), 1.0);
	}
	)glsl";

	if (!m_aoReady) {
		m_aoShader.LoadShaders(vs, aoFS);
		m_aoShader.uniformLoc[0] = m_aoShader.GetUniformLocation("depthTex");
		m_aoShader.uniformLoc[1] = m_aoShader.GetUniformLocation("proj");
		m_aoShader.uniformLoc[2] = m_aoShader.GetUniformLocation("nearPlane");
		m_aoShader.uniformLoc[3] = m_aoShader.GetUniformLocation("vp");
		m_aoShader.uniformLoc[4] = m_aoShader.GetUniformLocation("strength");
		m_aoBlurShader.LoadShaders(vs, blurFS);
		m_aoBlurShader.uniformLoc[0] = m_aoBlurShader.GetUniformLocation("aoTex");
		m_aoBlurShader.uniformLoc[1] = m_aoBlurShader.GetUniformLocation("depthTex");
		m_aoBlurShader.uniformLoc[2] = m_aoBlurShader.GetUniformLocation("nearPlane");
		glGenVertexArrays(1, &m_emptyVAO);
		glGenFramebuffers(1, &m_aoFBO);
		glGenFramebuffers(1, &m_colourFBO);
		glGenTextures(1, &m_aoTex);
		m_aoReady = true;
	}

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, m_aoTex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, width, height, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glBindFramebuffer(GL_FRAMEBUFFER, m_aoFBO);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_aoTex, 0);
	m_aoWidth = width;
	m_aoHeight = height;
}

void R3DEffects::DrawAO(GLuint colourTex, GLuint depthTex, int width, int height, const Viewport& vp)
{
	if (!m_aoReady || width != m_aoWidth || height != m_aoHeight) {
		InitAO(width, height);
	}

	const float *proj = vp.projectionMatrix;
	const float nearPlane = proj[14];

	glDisable(GL_DEPTH_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glBindVertexArray(m_emptyVAO);
	glViewport(vp.x, vp.y, vp.width, vp.height);

	// 1. how much each pixel is closed in
	glBindFramebuffer(GL_FRAMEBUFFER, m_aoFBO);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, depthTex);
	m_aoShader.EnableShader();
	glUniform1i(m_aoShader.uniformLoc[0], 1);
	glUniform4f(m_aoShader.uniformLoc[1], proj[0], proj[5], proj[8], proj[9]);
	glUniform1f(m_aoShader.uniformLoc[2], nearPlane);
	glUniform4f(m_aoShader.uniformLoc[3], (float)vp.x, (float)vp.y, (float)vp.width, (float)vp.height);
	glUniform1f(m_aoShader.uniformLoc[4], g_r3dEffects.aoStrength);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	// 2. smoothed, and the picture multiplied by it
	glBindFramebuffer(GL_FRAMEBUFFER, m_colourFBO);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colourTex, 0);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, m_aoTex);
	glEnable(GL_BLEND);
	glBlendFunc(GL_ZERO, GL_SRC_COLOR);
	m_aoBlurShader.EnableShader();
	glUniform1i(m_aoBlurShader.uniformLoc[0], 0);
	glUniform1i(m_aoBlurShader.uniformLoc[1], 1);
	glUniform1f(m_aoBlurShader.uniformLoc[2], nearPlane);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	m_aoBlurShader.DisableShader();

	glDisable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, 0);
	glBindVertexArray(0);
}

// ---------------------------------------------------------------------------
// Bloom
// ---------------------------------------------------------------------------

void R3DEffects::InitBloom(int width, int height)
{
	static const char *vs = R"glsl(
	#version 410 core
	out vec2 uv;
	void main()
	{
		vec2 p = vec2((gl_VertexID & 1) * 4.0 - 1.0, (gl_VertexID & 2) * 2.0 - 1.0);
		uv = p * 0.5 + 0.5;
		gl_Position = vec4(p, 0.0, 1.0);
	}
	)glsl";

	// The bright pixels, at half the size
	static const char *brightFS = R"glsl(
	#version 410 core
	uniform sampler2D colourTex;
	uniform sampler2D markTex;
	uniform sampler2D depthTex;		// reverse z: near / distance
	uniform float nearPlane;
	in vec2 uv;
	out vec4 fragColor;

	float Heat(vec3 c) { return smoothstep(0.35, 0.9, c.r) * mix(0.3, 1.0, smoothstep(0.1, 0.45, c.g)) * smoothstep(0.1, 0.4, c.r - c.b); }		// hell's cauldron

	void main()
	{
		ivec2 hi = textureSize(colourTex, 0) - 1;
		ivec2 base = ivec2(uv * vec2(hi + 1)) - 1;
		vec3 sum = vec3(0.0);
		float weight = 0.0;
		for (int y = 0; y < 4; y++) {					// an even number: translucent polygons are drawn at every other pixel
			for (int x = 0; x < 4; x++) {
				ivec2 p = clamp(base + ivec2(x, y), ivec2(0), hi);
				vec4 c = texelFetch(colourTex, p, 0);
				float top = max(c.r, max(c.g, c.b)), low = min(c.r, min(c.g, c.b));
				float luma = dot(c.rgb, vec3(0.299, 0.587, 0.114));
				float sat = top > 0.0 ? (top - low) / top : 0.0;
				float w;
				if (texelFetch(markTex, p, 0).r > 0.5) {
					// translucent: fire, sparks, special moves are strongly coloured or white; haze, smoke and glass are neither
					w = max(smoothstep(0.35, 0.9, top) * smoothstep(0.12, 0.35, sat), smoothstep(0.8, 1.0, luma)) * c.a * 1.6;
				}
				else {
					// solid: neon and lamps are strongly coloured or fully lit; a white shirt or a wall is neither
					w = max(smoothstep(0.8, 1.0, top) * smoothstep(0.6, 0.95, sat) * 0.45, smoothstep(0.86, 1.0, luma) * 0.9) * step(0.5, c.a);
				}
				float a = texelFetch(markTex, p, 0).a;
				if (a > 0.65 && a < 0.75) {			// a first aid box, a special stock
					w = 1.5 * step(0.5, c.a) * clamp(0.7 / max(luma, 0.05), 1.0, 2.8);		// red is a dark colour: as strong as the yellow one
				}
				if (a > 0.55 && a < 0.65) {			// hell's cauldron
					w = 3.2 * Heat(c.rgb); c.g *= 0.45;
				}
				w *= 1.0 - smoothstep(45.0, 80.0, nearPlane / max(texelFetch(depthTex, p, 0).r, 1e-7));		// not the sky
				float k = 1.0 / (1.0 + 0.3 * luma * w);		// one lonely bright pixel doesn't flicker
				sum += c.rgb * w * k;
				weight += k;
			}
		}
		fragColor = vec4(sum / weight, 1.0);
	}
	)glsl";

	static const char *downFS = R"glsl(
	#version 410 core
	uniform sampler2D tex;
	in vec2 uv;
	out vec4 fragColor;
	void main()
	{
		vec2 t = 1.0 / vec2(textureSize(tex, 0));
		vec3 c = texture(tex, uv).rgb * 4.0;
		c += texture(tex, uv + t * vec2(-1.0, -1.0)).rgb + texture(tex, uv + t * vec2(1.0, -1.0)).rgb;
		c += texture(tex, uv + t * vec2(-1.0, 1.0)).rgb + texture(tex, uv + t * vec2(1.0, 1.0)).rgb;
		fragColor = vec4(c / 8.0, 1.0);
	}
	)glsl";

	static const char *upFS = R"glsl(
	#version 410 core
	uniform sampler2D tex;
	uniform float gain;
	uniform bool last;				// onto the picture
	in vec2 uv;
	out vec4 fragColor;
	void main()
	{
		vec2 t = 1.0 / vec2(textureSize(tex, 0));
		vec3 c = vec3(0.0);
		for (int y = -1; y <= 1; y++) {
			for (int x = -1; x <= 1; x++) {
				c += texture(tex, uv + t * vec2(x, y)).rgb * float((2 - abs(x)) * (2 - abs(y)));
			}
		}
		c *= gain / 16.0;
		if (last) {
			c /= 1.0 + max(c.r, max(c.g, c.b));		// the middle of a fire keeps its colours
		}
		fragColor = vec4(c, 0.0);
	}
	)glsl";

	if (!m_bloomVAO) {
		m_brightShader.LoadShaders(vs, brightFS);
		m_brightShader.uniformLoc[0] = m_brightShader.GetUniformLocation("colourTex");
		m_brightShader.uniformLoc[1] = m_brightShader.GetUniformLocation("markTex");
		m_brightShader.uniformLoc[2] = m_brightShader.GetUniformLocation("depthTex");
		m_brightShader.uniformLoc[3] = m_brightShader.GetUniformLocation("nearPlane");
		m_downShader.LoadShaders(vs, downFS);
		m_downShader.uniformLoc[0] = m_downShader.GetUniformLocation("tex");
		m_upShader.LoadShaders(vs, upFS);
		m_upShader.uniformLoc[0] = m_upShader.GetUniformLocation("tex");
		m_upShader.uniformLoc[1] = m_upShader.GetUniformLocation("gain");
		m_upShader.uniformLoc[2] = m_upShader.GetUniformLocation("last");
		glGenVertexArrays(1, &m_bloomVAO);
		glGenFramebuffers(1, &m_bloomFBO);
		glGenFramebuffers(1, &m_bloomOutFBO);
		glGenTextures(BLOOM_LEVELS, m_bloomTex);
	}

	glActiveTexture(GL_TEXTURE0);
	for (int i = 0; i < BLOOM_LEVELS; i++) {
		glBindTexture(GL_TEXTURE_2D, m_bloomTex[i]);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, std::max(1, width >> (i + 1)), std::max(1, height >> (i + 1)), 0, GL_RGB, GL_FLOAT, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	}
	m_bloomWidth = width;
	m_bloomHeight = height;
}

void R3DEffects::DrawBloom(GLuint colourTex, GLuint markTex, GLuint depthTex, int width, int height, const Viewport& vp)
{
	if (!m_bloomVAO || width != m_bloomWidth || height != m_bloomHeight) {
		InitBloom(width, height);
	}

	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glBindVertexArray(m_bloomVAO);
	glBindFramebuffer(GL_FRAMEBUFFER, m_bloomFBO);

	auto target = [&](int level) {
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_bloomTex[level], 0);
		glViewport(0, 0, std::max(1, width >> (level + 1)), std::max(1, height >> (level + 1)));
	};

	// 1. the bright pixels
	target(0);
	glActiveTexture(GL_TEXTURE2);
	glBindTexture(GL_TEXTURE_2D, depthTex);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, markTex);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, colourTex);
	m_brightShader.EnableShader();
	glUniform1i(m_brightShader.uniformLoc[0], 0);
	glUniform1i(m_brightShader.uniformLoc[1], 1);
	glUniform1i(m_brightShader.uniformLoc[2], 2);
	glUniform1f(m_brightShader.uniformLoc[3], ((const float*)vp.projectionMatrix)[14]);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	// 2. smaller and smaller, each step wider
	m_downShader.EnableShader();
	glUniform1i(m_downShader.uniformLoc[0], 0);
	for (int i = 1; i < BLOOM_LEVELS; i++) {
		glBindTexture(GL_TEXTURE_2D, m_bloomTex[i - 1]);
		target(i);
		glDrawArrays(GL_TRIANGLES, 0, 3);
	}

	// 3. and back up, each added to the one above
	glEnable(GL_BLEND);
	glBlendFunc(GL_ONE, GL_ONE);
	m_upShader.EnableShader();
	glUniform1i(m_upShader.uniformLoc[0], 0);
	glUniform1f(m_upShader.uniformLoc[1], 1.1f);
	glUniform1i(m_upShader.uniformLoc[2], 0);
	for (int i = BLOOM_LEVELS - 1; i > 0; i--) {
		glBindTexture(GL_TEXTURE_2D, m_bloomTex[i]);
		target(i - 1);
		glDrawArrays(GL_TRIANGLES, 0, 3);
	}

	// 4. onto the picture, screened: what is bright already doesn't burn out
	glBindFramebuffer(GL_FRAMEBUFFER, m_bloomOutFBO);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colourTex, 0);
	glEnable(GL_SCISSOR_TEST);
	glScissor(vp.x, vp.y, vp.width, vp.height);
	glViewport(0, 0, width, height);
	glBlendFunc(GL_ONE_MINUS_DST_COLOR, GL_ONE);
	glUniform1f(m_upShader.uniformLoc[1], g_r3dEffects.bloomStrength);
	glUniform1i(m_upShader.uniformLoc[2], 1);
	glBindTexture(GL_TEXTURE_2D, m_bloomTex[0]);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	m_upShader.DisableShader();

	glScissor(m_scissorBox[0], m_scissorBox[1], m_scissorBox[2], m_scissorBox[3]);
	if (!m_scissor) {
		glDisable(GL_SCISSOR_TEST);
	}
	glDisable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glActiveTexture(GL_TEXTURE2);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, 0);
	glBindVertexArray(0);
}

// ---------------------------------------------------------------------------
// Lights
// ---------------------------------------------------------------------------

static const int LIGHTS_X = 16, LIGHTS_Y = 9;		// the screen in tiles, each can be a light (lightVS and lightFS count on it)

void R3DEffects::InitLights(int width, int height)
{
	static const char *vs = R"glsl(
	#version 410 core
	void main()
	{
		gl_Position = vec4((gl_VertexID & 1) * 4.0 - 1.0, (gl_VertexID & 2) * 2.0 - 1.0, 0.0, 1.0);
	}
	)glsl";

	// One tile: where the burning pixels are in the middle, their colour and how large they are together
	static const char *gatherFS = R"glsl(
	#version 410 core
	uniform sampler2D colourTex;
	uniform sampler2D markTex;		// r: translucent, a: 1 water, 0.5 scenery
	uniform sampler2D depthTex;		// reverse z: near / distance
	uniform vec4 proj;				// the projection's x and y scale, x and y offset
	uniform float nearPlane;
	uniform vec4 vp;				// the viewport: x, y, width, height
	uniform vec2 tiles;

	layout(location = 0) out vec4 lightPos;		// view space, w: 1 = there is one
	layout(location = 1) out vec4 lightCol;		// colour * square metres

	const int N = 24;

	float Heat(vec3 c) { return smoothstep(0.35, 0.9, c.r) * mix(0.3, 1.0, smoothstep(0.1, 0.45, c.g)) * smoothstep(0.1, 0.4, c.r - c.b); }		// hell's cauldron

	void main()
	{
		vec2 size = vp.zw / tiles;
		vec2 origin = vp.xy + floor(gl_FragCoord.xy) * size;
		vec4 pos = vec4(0.0);
		vec3 col = vec3(0.0);
		for (int y = 0; y < N; y++) {
			for (int x = 0; x < N; x++) {
				ivec2 p = ivec2(origin + (vec2(x, y) + 0.5) * size / float(N));
				p.x += (x ^ y) & 1;						// translucent polygons are drawn at every other pixel: both kinds
				vec4 mark = texelFetch(markTex, p, 0);
				bool shines = mark.a > 0.65 && mark.a < 0.75;	// a first aid box, a special stock
				bool lava = mark.a > 0.55 && mark.a < 0.65;		// hell's cauldron
				if (!shines && !lava && (mark.r < 0.5 || mark.a > 0.25)) {
					continue;
				}
				vec4 c = texelFetch(colourTex, p, 0);
				float top = max(c.r, max(c.g, c.b)), low = min(c.r, min(c.g, c.b));
				float luma = dot(c.rgb, vec3(0.299, 0.587, 0.114));
				float sat = top > 0.0 ? (top - low) / top : 0.0;
				float dist = nearPlane / max(texelFetch(depthTex, p, 0).r, 1e-7);
				// fire, sparks, special moves are strongly coloured or white; haze, smoke and glass are neither (as in the bloom)
				float w = max(smoothstep(0.35, 0.9, top) * smoothstep(0.12, 0.35, sat), smoothstep(0.8, 1.0, luma)) * c.a;
				if (shines) {
					w = 1.0;
				}
				if (lava) {
					w = 2.8 * Heat(c.rgb); c.g *= 0.8;
				}
				w *= 1.0 - smoothstep(30.0, 60.0, dist);
				if (w <= 0.0) {
					continue;
				}
				w *= dist * dist * 4.0 * vp.z / vp.w / (proj.y * proj.y) / (tiles.x * tiles.y * float(N * N)) * 2.0;	// the pixel's square metres
				vec2 ndc = (vec2(p) + 0.5 - vp.xy) / vp.zw * 2.0 - 1.0;
				pos += vec4(dist * (ndc + proj.zw) / proj.xy, -dist, 1.0) * w;
				col += c.rgb * w;
			}
		}
		lightPos = pos.w > 0.0 ? vec4(pos.xyz / pos.w, 1.0) : vec4(0.0);
		lightCol = vec4(col, pos.w);
	}
	)glsl";

	// Nothing burns on the screen: nothing to draw
	static const char *lightVS = R"glsl(
	#version 410 core
	uniform sampler2D posTex;
	flat out uint rows[9];			// which tiles burn, a bit each
	void main()
	{
		uint any = 0u;
		for (int y = 0; y < 9; y++) {
			rows[y] = 0u;
			for (int x = 0; x < 16; x++) {
				if (texelFetch(posTex, ivec2(x, y), 0).w > 0.0) {
					rows[y] |= 1u << x;
				}
			}
			any |= rows[y];
		}
		gl_Position = any != 0u ? vec4((gl_VertexID & 1) * 4.0 - 1.0, (gl_VertexID & 2) * 2.0 - 1.0, 0.0, 1.0) : vec4(2.0, 2.0, 2.0, 1.0);
	}
	)glsl";

	// What arrives at a solid pixel, at half the size
	static const char *lightFS = R"glsl(
	#version 410 core
	uniform sampler2D posTex;
	uniform sampler2D colTex;
	uniform sampler2D markTex;
	uniform sampler2D depthTex;
	uniform vec4 proj;
	uniform float nearPlane;
	uniform vec4 vp;
	uniform vec3 up;				// the world's, in view space

	flat in uint rows[9];
	out vec4 fragColor;

	vec3 ViewPos(ivec2 p)
	{
		float dist = nearPlane / max(texelFetch(depthTex, p, 0).r, 1e-7);
		vec2 ndc = (vec2(p) + 0.5 - vp.xy) / vp.zw * 2.0 - 1.0;
		return vec3(dist * (ndc + proj.zw) / proj.xy, -dist);
	}

	void main()
	{
		ivec2 hi = textureSize(depthTex, 0) - 1;
		ivec2 p = min(ivec2(gl_FragCoord.xy) * 2, hi);
		if (texelFetch(markTex, p, 0).r > 0.5) {				// a translucent one: the solid one beside it
			p.x = min(p.x + 1, hi.x);
		}
		fragColor = vec4(0.0);
		vec3 pos = ViewPos(p);
		if (-pos.z > 80.0) {
			return;
		}
		// the surface's direction, from the nearer neighbours
		vec3 l = pos - ViewPos(p - ivec2(2, 0)), r = ViewPos(min(p + ivec2(2, 0), hi)) - pos;
		vec3 d = pos - ViewPos(p - ivec2(0, 2)), u = ViewPos(min(p + ivec2(0, 2), hi)) - pos;
		vec3 n = normalize(cross(abs(l.z) < abs(r.z) ? l : r, abs(d.z) < abs(u.z) ? d : u));

		vec3 sum = vec3(0.0);
		for (int y = 0; y < 9; y++) {
			for (uint left = rows[y]; left != 0u; left &= left - 1u) {
				int x = findLSB(left);
				vec4 at = texelFetch(posTex, ivec2(x, y), 0);
				vec4 c = texelFetch(colTex, ivec2(x, y), 0);
				vec3 to = at.xyz + up * 0.4 - pos;				// (a ring on the floor lights it too)
				float d2 = dot(to, to);
				float facing = max((dot(n, to) / sqrt(d2 + 1e-4) + 0.3) / 1.3, 0.0);
				float fade = max(1.0 - d2 / 144.0, 0.0);		// none beyond 12 m
				sum += c.rgb * facing * fade * fade / (d2 + 0.6 + c.w * 0.3);
			}
		}
		fragColor = vec4(sum, 1.0);
	}
	)glsl";

	// Onto the picture: multiplied with what is there (the blending does it)
	static const char *outFS = R"glsl(
	#version 410 core
	uniform sampler2D lightTex;
	uniform sampler2D markTex;
	uniform sampler2D depthTex;
	uniform float nearPlane;
	uniform float strength;
	uniform float amount;

	out vec4 fragColor;

	void main()
	{
		ivec2 p = ivec2(gl_FragCoord.xy);
		if (texelFetch(markTex, p, 0).r > 0.5) {				// the fire itself
			discard;
		}
		float dist = nearPlane / max(texelFetch(depthTex, p, 0).r, 1e-7);
		if (dist > 80.0) {
			discard;
		}
		// the half size, only from pixels as far away as this one
		ivec2 hi = textureSize(lightTex, 0) - 1;
		vec2 at = (vec2(p) - 0.5) * 0.5;
		ivec2 base = ivec2(floor(at));
		vec3 sum = vec3(0.0);
		float weight = 1e-5;
		for (int y = -1; y <= 2; y++) {
			for (int x = -1; x <= 2; x++) {
				ivec2 q = clamp(base + ivec2(x, y), ivec2(0), hi);
				float there = nearPlane / max(texelFetch(depthTex, q * 2, 0).r, 1e-7);
				vec2 f = abs(vec2(q) - at) * 0.5;
				float w = max(1.0 - f.x, 0.0) * max(1.0 - f.y, 0.0) * exp(-abs(there - dist) / (0.05 + dist * 0.02)) + 1e-5;
				sum += texelFetch(lightTex, q, 0).rgb * w;
				weight += w;
			}
		}
		vec3 l = sum / weight * strength * 15.0;
		l *= 2.2 / (2.2 + max(l.r, max(l.g, l.b)));				// close to a fire it doesn't burn out
		float a = texelFetch(markTex, p, 0).a;
		if (a > 0.55 && a < 0.65) {							// hell's cauldron is not lit by itself
			l *= 1.0 - clamp((a - 0.56) / 0.06, 0.0, 1.0);
		}
		fragColor = vec4(l * amount, 0.0);
	}
	)glsl";

	if (!m_lightVAO) {
		m_gatherShader.LoadShaders(vs, gatherFS);
		static const char *gatherNames[] = { "colourTex", "markTex", "depthTex", "proj", "nearPlane", "vp", "tiles" };
		for (int i = 0; i < 7; i++) {
			m_gatherShader.uniformLoc[i] = m_gatherShader.GetUniformLocation(gatherNames[i]);
		}
		m_lightShader.LoadShaders(lightVS, lightFS);
		static const char *lightNames[] = { "posTex", "colTex", "markTex", "depthTex", "proj", "nearPlane", "vp", "up" };
		for (int i = 0; i < 8; i++) {
			m_lightShader.uniformLoc[i] = m_lightShader.GetUniformLocation(lightNames[i]);
		}
		m_lightOutShader.LoadShaders(lightVS, outFS);
		static const char *outNames[] = { "posTex", "lightTex", "markTex", "depthTex", "nearPlane", "strength", "amount" };
		for (int i = 0; i < 7; i++) {
			m_lightOutShader.uniformLoc[i] = m_lightOutShader.GetUniformLocation(outNames[i]);
		}
		glGenVertexArrays(1, &m_lightVAO);
		glGenFramebuffers(1, &m_lightFBO);
		glGenFramebuffers(1, &m_lightOutFBO);
		glGenTextures(1, &m_lightPosTex);
		glGenTextures(1, &m_lightColTex);
		glGenTextures(1, &m_lightTex);
	}

	glActiveTexture(GL_TEXTURE0);
	for (GLuint tex : { m_lightPosTex, m_lightColTex, m_lightTex }) {
		const bool tile = tex != m_lightTex;
		glBindTexture(GL_TEXTURE_2D, tex);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, tile ? LIGHTS_X : (width + 1) / 2, tile ? LIGHTS_Y : (height + 1) / 2, 0, GL_RGBA, GL_FLOAT, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	}
	glBindTexture(GL_TEXTURE_2D, 0);
	m_lightWidth = width;
	m_lightHeight = height;
}

void R3DEffects::FindScenery(std::vector<Node>& nodes, const float *eye, unsigned frame)
{
	const float scale2 = eye[0]*eye[0] + eye[1]*eye[1] + eye[2]*eye[2];
	for (auto& n : nodes) {
		if (!IsWorldViewport(n.viewport)) {
			continue;
		}
		for (auto& m : n.models) {
			m.scenery = false;
			if (m.dynamic || !m.meshes) {
				continue;
			}
			for (const auto& mesh : *m.meshes) {
				if (!mesh.polyAlpha && !mesh.textureAlpha) {
					m.scenery = true;
					break;
				}
			}
			if (m.scenery) {
				continue;
			}
			float d[3], pos[3];
			for (int i = 0; i < 3; i++) {
				d[i] = m.modelMat[12 + i] - eye[12 + i];
			}
			for (int i = 0; i < 3; i++) {
				pos[i] = (eye[i*4]*d[0] + eye[i*4+1]*d[1] + eye[i*4+2]*d[2]) / scale2;
			}
			auto& list = m_standing[m.meshes.get()];
			Standing *found = nullptr;
			for (auto& s : list) {
				if (std::fabs(s.pos[0] - pos[0]) + std::fabs(s.pos[1] - pos[1]) + std::fabs(s.pos[2] - pos[2]) < 0.03f) {
					found = &s;
					break;
				}
			}
			if (!found) {
				list.push_back({ { pos[0], pos[1], pos[2] }, 1, frame });
				continue;
			}
			if (found->last != frame) {
				found->seen++;						// also when it was out of the picture in between
				found->last = frame;
			}
			m.scenery = found->seen >= 60;
		}
	}
	if (frame % 64 == 0) {						// forget what is gone
		for (auto it = m_standing.begin(); it != m_standing.end();) {
			auto& list = it->second;
			list.erase(std::remove_if(list.begin(), list.end(), [&](const Standing& s) { return frame - s.last > (s.seen >= 60 ? 3600u : 120u); }), list.end());
			it = list.empty() ? m_standing.erase(it) : std::next(it);
		}
	}
}

void R3DEffects::DrawLights(GLuint colourTex, GLuint markTex, GLuint depthTex, int width, int height, const Viewport& vp, const float *eye)
{
	if (!m_lightVAO || width != m_lightWidth || height != m_lightHeight) {
		InitLights(width, height);
	}

	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glBindVertexArray(m_lightVAO);

	auto bind = [](std::initializer_list<GLuint> textures) {
		int unit = 0;
		for (GLuint tex : textures) {
			glActiveTexture(GL_TEXTURE0 + unit++);
			glBindTexture(GL_TEXTURE_2D, tex);
		}
	};
	const float *proj = vp.projectionMatrix;

	// 1. where it burns
	const GLenum buffers[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
	glBindFramebuffer(GL_FRAMEBUFFER, m_lightFBO);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_lightPosTex, 0);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, m_lightColTex, 0);
	glDrawBuffers(2, buffers);
	glViewport(0, 0, LIGHTS_X, LIGHTS_Y);
	bind({ colourTex, markTex, depthTex });
	const int *loc = m_gatherShader.uniformLoc;
	m_gatherShader.EnableShader();
	for (int i = 0; i < 3; i++) {
		glUniform1i(loc[i], i);
	}
	glUniform4f(loc[3], proj[0], proj[5], proj[8], proj[9]);
	glUniform1f(loc[4], proj[14]);
	glUniform4f(loc[5], (float)vp.x, (float)vp.y, (float)vp.width, (float)vp.height);
	glUniform2f(loc[6], (float)LIGHTS_X, (float)LIGHTS_Y);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	// 2. what of it arrives where
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_lightTex, 0);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, 0, 0);
	glDrawBuffers(1, buffers);
	glViewport(0, 0, (width + 1) / 2, (height + 1) / 2);
	bind({ m_lightPosTex, m_lightColTex, markTex, depthTex });
	float up[3] = { eye[4], eye[5], eye[6] };
	Normalise(up);
	loc = m_lightShader.uniformLoc;
	m_lightShader.EnableShader();
	for (int i = 0; i < 4; i++) {
		glUniform1i(loc[i], i);
	}
	glUniform4f(loc[4], proj[0], proj[5], proj[8], proj[9]);
	glUniform1f(loc[5], proj[14]);
	glUniform4f(loc[6], (float)vp.x, (float)vp.y, (float)vp.width, (float)vp.height);
	glUniform3fv(loc[7], 1, up);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	// 3. onto the picture
	glBindFramebuffer(GL_FRAMEBUFFER, m_lightOutFBO);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colourTex, 0);
	glEnable(GL_SCISSOR_TEST);
	glScissor(vp.x, vp.y, vp.width, vp.height);
	glViewport(0, 0, width, height);
	glEnable(GL_BLEND);
	glBlendFuncSeparate(GL_DST_COLOR, GL_ONE, GL_ZERO, GL_ONE);
	bind({ m_lightPosTex, m_lightTex, markTex, depthTex });
	loc = m_lightOutShader.uniformLoc;
	m_lightOutShader.EnableShader();
	for (int i = 0; i < 4; i++) {
		glUniform1i(loc[i], i);
	}
	glUniform1f(loc[4], proj[14]);
	glUniform1f(loc[5], g_r3dEffects.lightStrength);
	glUniform1f(loc[6], 1.0f);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glBlendFuncSeparate(GL_ONE_MINUS_DST_COLOR, GL_ONE, GL_ZERO, GL_ONE);		// a little on dark things too: blue light on a brown floor
	glUniform1f(loc[6], 0.08f);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	m_lightOutShader.DisableShader();

	glScissor(m_scissorBox[0], m_scissorBox[1], m_scissorBox[2], m_scissorBox[3]);
	if (!m_scissor) {
		glDisable(GL_SCISSOR_TEST);
	}
	glDisable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	for (int i = 3; i >= 0; i--) {
		glActiveTexture(GL_TEXTURE0 + i);
		glBindTexture(GL_TEXTURE_2D, 0);
	}
	glBindVertexArray(0);
}

// ---------------------------------------------------------------------------
// Water
// ---------------------------------------------------------------------------

// Spikeout's water, by what its polygons look like: the game has no other sign of it
bool R3DEffects::IsWater(const Mesh& mesh, const std::vector<FVertex>& verts)
{
	if (verts.empty() || (mesh.textured && mesh.page != 0)) {
		return false;
	}
	const UINT8 *c = verts[0].faceColour;
	// the opera's garden: a canal under one faint bluish sheet without a texture
	const bool canal = !mesh.textured && mesh.polyAlpha && !mesh.lighting && c[0] == 162 && c[1] == 223 && c[2] == 223 && c[3] < 64;
	if (!mesh.textured && !canal) {
		return false;
	}
	// the prologue's sea: eight 64x64 sheets, four colour channels each, in turn
	const bool sea = mesh.x >= 256 && mesh.x <= 448 && (mesh.y == 0 || mesh.y == 64) && mesh.width == 64 && mesh.height == 64 && c[0] == 198 && c[1] == 246 && c[2] == 255;
	// Diesel Town's sewer: a translucent sheet
	const bool sewer = mesh.x == 960 && mesh.y == 640 && mesh.width == 64 && mesh.height == 128 && mesh.polyAlpha && c[3] < 255;
	// the mall's pond: a translucent sheet over its floor
	const bool pond = mesh.x == 512 && mesh.y == 0 && mesh.width == 64 && mesh.height == 128 && mesh.polyAlpha && c[3] < 255;
	// the opera's fountain: a round sheet, translucent by its texture
	const bool fountain = mesh.x == 256 && mesh.y == 512 && mesh.width == 128 && mesh.height == 128 && mesh.format == 7 && mesh.textureAlpha && verts.size() == 60;
	// the opera's courtyard: the water around the round walks, three solid sheets
	const bool court = mesh.x >= 1408 && mesh.x <= 1536 && mesh.y == 256 && mesh.width == 64 && mesh.height == 256 && mesh.format == 0 && !mesh.lighting && !mesh.polyAlpha;
	if (!sea && !sewer && !pond && !canal && !fountain && !court) {
		return false;
	}
	for (const auto& v : verts) {				// lying, not a waterfall
		if (std::fabs(v.faceNormal[1]) < 0.9f) {
			return false;
		}
	}
	return true;
}

void R3DEffects::FindFlow(Mesh& mesh, const std::vector<FVertex>& verts)
{
	mesh.flowing = mesh.polyAlpha && mesh.x == 960;		// the sewer; the sea has sheets in turn, the pond stands
	if (!mesh.flowing || verts.size() < 3) {
		mesh.flowing = false;
		return;
	}
	const Vertex &a = verts[0].base, &b = verts[1].base, &c = verts[2].base;
	const float bu = b.texcoords[0] - a.texcoords[0], bv = b.texcoords[1] - a.texcoords[1];
	const float cu = c.texcoords[0] - a.texcoords[0], cv = c.texcoords[1] - a.texcoords[1];
	const float det = bu * cv - cu * bv;
	for (int i = 0; i < 3 && det != 0.0f; i++) {
		const float eb = b.pos[i] - a.pos[i], ec = c.pos[i] - a.pos[i];
		mesh.flowDir[0][i] = (eb * cv - ec * bv) / det;
		mesh.flowDir[1][i] = (ec * bu - eb * cu) / det;
	}
	for (int i = 0; i < 2; i++) {
		mesh.flowUV[i] = a.texcoords[i];
		mesh.flowPos[i] = a.pos[i * 2];
	}
}

// Once a frame. The game goes a step every other frame; half of it, spread over these frames
void R3DEffects::UpdateFlow(const std::vector<Node>& nodes, const float *eye, unsigned frame)
{
	const Model *model = nullptr;
	const Mesh *water = nullptr;
	bool stepped = false;
	for (const auto& n : nodes) {
		if (!IsWorldViewport(n.viewport)) {
			continue;
		}
		for (const auto& m : n.models) {
			if (m.dynamic || !m.meshes) {
				continue;
			}
			for (const auto& mesh : *m.meshes) {
				if (!mesh.flowing) {
					continue;
				}
				if (!water) {
					water = &mesh;
					model = &m;
				}
				auto it = std::find_if(m_streams.begin(), m_streams.end(), [&](const Stream& s) { return s.pos[0] == mesh.flowPos[0] && s.pos[1] == mesh.flowPos[1]; });
				if (it == m_streams.end()) {
					if (m_streams.size() >= 64) {
						m_streams.clear();
					}
					m_streams.push_back({ { mesh.flowPos[0], mesh.flowPos[1] }, { mesh.flowUV[0], mesh.flowUV[1] }, frame, frame });
					continue;
				}
				const bool known = frame - it->seen < 8;
				float by[2];
				for (int i = 0; i < 2; i++) {
					by[i] = mesh.flowUV[i] - it->uv[i];
					by[i] -= std::floor(by[i] + 0.5f);
					it->uv[i] = mesh.flowUV[i];
				}
				it->seen = frame;
				if (by[0] == 0.0f && by[1] == 0.0f) {
					continue;
				}
				if (known && !stepped) {				// (all of them go together)
					const float frames = (float)std::min(std::max(frame - it->changed, 1u), 8u);
					for (int i = 0; i < 2; i++) {
						m_flowUV[i] -= by[i];			// back to where it was, from there half of the way
						m_flowLeft[i] += by[i] * 0.5f;
						m_flowStep[i] = std::fabs(m_flowLeft[i]) / frames;
					}
					stepped = true;
				}
				it->changed = frame;
			}
		}
	}
	if (!water) {
		return;
	}

	float way[3] = {};
	for (int i = 0; i < 2; i++) {
		const float by = std::min(std::max(m_flowLeft[i], -m_flowStep[i]), m_flowStep[i]);
		m_flowLeft[i] -= by;
		m_flowUV[i] += by;
		m_flowUV[i] -= std::floor(m_flowUV[i]);
		for (int k = 0; k < 3; k++) {
			way[k] -= by * water->flowDir[i][k];		// the coordinates grow: the picture goes the other way
		}
	}
	const float *mat = model->modelMat;
	const float scale2 = eye[0]*eye[0] + eye[1]*eye[1] + eye[2]*eye[2];
	float view[3];
	for (int i = 0; i < 3; i++) {
		view[i] = mat[i]*way[0] + mat[4 + i]*way[1] + mat[8 + i]*way[2];
	}
	for (int i = 0; i < 2; i++) {
		m_flowWorld[i] = std::fmod(m_flowWorld[i] + (eye[i*8]*view[0] + eye[i*8 + 1]*view[1] + eye[i*8 + 2]*view[2]) / scale2, 65536.0f);
	}
}

// The game's own shadow of a person: flat dark ovals, one for each part of the body
bool R3DEffects::IsOvalShadow(const Mesh& mesh, const std::vector<FVertex>& verts)
{
	if (verts.empty() || verts.size() > 40 || mesh.textured || !mesh.polyAlpha || mesh.lighting || mesh.extent > 1.5f) {
		return false;
	}
	for (const auto& v : verts) {
		if (std::max(v.faceColour[0], std::max(v.faceColour[1], v.faceColour[2])) > 64 || v.faceColour[3] == 255 || Dot(v.faceNormal, verts[0].faceNormal) < 0.99f) {
			return false;
		}
	}
	return true;
}

// The surfaces with shadows painted on them, as polygons in a darker colour (12/30): what to do there, and the shadow's colours (R3DShaderCommon.h)
const float *R3DEffects::PaintedShadow(const Mesh& mesh, bool shadowed)
{
	static const float none[3] = { 0.0f, 0.0f, 0.0f };
	if (g_r3dEffects.stage != 3 || !g_r3dEffects.shadows || !mesh.textured || mesh.page != 0) {
		return none;
	}
	const auto is = [&mesh](int x, int y, int width, int height) {
		return mesh.x == x && mesh.y == y && mesh.width == width && mesh.height == height;
	};

	// Diesel Town's areas 5 and 12 (the same yard): the ground, 255 in the sun and 178 in the shadow. Gone where ours is drawn
	if (g_r3dEffects.area == 5 || g_r3dEffects.area == 12) {
		static const float yard[3] = { 1.0f, 0.0f, 0.8f };
		return shadowed && is(384, 640, 128, 128) ? yard : none;
	}

	// Its area 1 in the rain has no sun (IsNight()), and no shadows of one
	if (g_r3dEffects.area == 1 && IsNight()) {
		static const float ground[3] = { 2.0f, 0.68f, 0.81f };		// 178, 191, 204
		static const float pillar[3] = { 3.0f, 0.59f, 0.61f };		// 153; the darkness in its doorways goes through that too, in small steps
		static const float wall[3] = { 2.0f, 0.63f, 0.66f };		// 165
		static const float block[3] = { 2.0f, 0.69f, 0.71f };		// 178
		if (is(768, 0, 128, 128) || is(768, 128, 128, 128)) {
			return ground;
		}
		if (is(1152, 0, 64, 256)) {
			return pillar;
		}
		if (is(1280, 384, 256, 128)) {
			return wall;
		}
		if (is(1408, 256, 128, 128) || is(1024, 448, 128, 32) || is(1024, 480, 128, 32) || is(1856, 64, 64, 64)) {
			return block;
		}
	}
	return none;
}

// Is the place of this model on the shadow map
bool R3DEffects::HasShadow(const Model& m) const
{
	for (int r = 0; r < 2; r++) {
		const float p = m_shadowMat[r]*m.modelMat[12] + m_shadowMat[4 + r]*m.modelMat[13] + m_shadowMat[8 + r]*m.modelMat[14] + m_shadowMat[12 + r];
		if (p < 0.08f || p > 0.92f) {
			return false;
		}
	}
	return true;
}

void R3DEffects::InitWater(int width, int height)
{
	static const char *vs = R"glsl(
	#version 410 core
	void main()
	{
		gl_Position = vec4((gl_VertexID & 1) * 4.0 - 1.0, (gl_VertexID & 2) * 2.0 - 1.0, 0.0, 1.0);
	}
	)glsl";

	static const char *fs = R"glsl(
	uniform sampler2D colourTex;	// the 3D picture
	uniform sampler2D skyTex;		// what is behind it
	uniform sampler2D markTex;		// a: water
	uniform sampler2D depthTex;		// reverse z: near / distance, 0 = nothing drawn
	uniform vec4 proj;				// the projection's x and y scale, x and y offset
	uniform float nearPlane;
	uniform vec4 vp;				// the viewport: x, y, width, height
	uniform mat3 worldToView;
	uniform vec3 camera;			// in the world
	uniform float seconds;
	uniform float strength;
	uniform vec2 flow;				// how far the sewer's water has streamed
	uniform bool pond;				// the mall's and the opera's water stands, in the open: its own colour stays
	uniform sampler2D roofTex;		// the stage from above (DrawRoofMap())
	uniform vec4 roofArea;			// its centre's x and z, half its size, the height of its middle
	uniform float roofHeight;		// from there to its top
	uniform vec4 inside;			// only the floor in here gets wet (x0, z0, x1, z1): the arena

	out vec4 fragColor;

	const int STEPS = 40;

	vec3 ViewPos(ivec2 p)
	{
		float dist = nearPlane / max(texelFetch(depthTex, p, 0).r, 1e-7);
		vec2 ndc = (vec2(p) + 0.5 - vp.xy) / vp.zw * 2.0 - 1.0;
		return vec3(dist * (ndc + proj.zw) / proj.xy, -dist);
	}

	// a point in front of the camera -> pixels
	vec2 Pixel(vec3 v)
	{
		return ((v.xy * proj.xy / -v.z - proj.zw) * 0.5 + 0.5) * vp.zw + vp.xy;
	}

	// how far the solid things are; the translucent ones are only drawn on every other pixel, no ray ends there
	float Scene(vec2 p)
	{
		ivec2 q = ivec2(p);
		return texelFetch(markTex, q, 0).r > 0.5 ? 1e7 : nearPlane / max(texelFetch(depthTex, q, 0).r, 1e-7);
	}

	// four pixels: that evens out the translucent ones
	vec3 Picture(vec2 p)
	{
		ivec2 q = ivec2(clamp(p, vp.xy, vp.xy + vp.zw - 2.0));
		vec3 sum = vec3(0.0);
		for (int i = 0; i < 4; i++) {
			ivec2 o = q + ivec2(i & 1, i >> 1);
			vec4 c = texelFetch(colourTex, o, 0);
			sum += mix(texelFetch(skyTex, o, 0).rgb, c.rgb, c.a);
		}
		return sum * 0.25;
	}

	float Hash(vec2 p)
	{
		p = fract(p * vec2(0.1031, 0.1030));
		p += dot(p, p.yx + 33.33);
		return fract((p.x + p.y) * p.x);
	}

	// smooth noise with its slope in yz
	vec3 Noise(vec2 p)
	{
		vec2 i = floor(p), f = p - i;
		vec2 u = f*f*f*(f*(f*6.0 - 15.0) + 10.0), du = 30.0*f*f*(f*(f - 2.0) + 1.0);
		float a = Hash(i), b = Hash(i + vec2(1, 0)), c = Hash(i + vec2(0, 1)), d = Hash(i + vec2(1, 1));
		float k = a - b - c + d;
		return vec3(a + (b - a)*u.x + (c - a)*u.y + k*u.x*u.y, du * vec2(b - a + k*u.y, c - a + k*u.x));
	}

#ifdef FLOOR
	// 1: open sky above, 0: something is
	float Open(vec3 world, vec2 p)
	{
		vec2 uv = (world.xz - roofArea.xy) / roofArea.z * 0.5 + 0.5;
		vec2 in01 = step(vec2(0.02), uv) * step(uv, vec2(0.98));
		if (in01.x * in01.y == 0.0) {
			return 1.0;
		}
		float turn = fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))) * 6.2831853, open = 0.0;
		for (int i = 0; i < 16; i++) {
			float a = float(i) * 2.3999632 + turn;
			vec2 o = vec2(cos(a), sin(a)) * 0.5 * sqrt((float(i) + 0.5) / 16.0);
			float top = roofArea.w + roofHeight * (1.0 - 2.0 * textureLod(roofTex, uv + o / roofArea.z * 0.5, 0.0).r);
			open += 1.0 - smoothstep(1.6, 2.0, top - world.y);
		}
		return smoothstep(0.15, 0.85, open / 16.0);
	}
#endif

	void main()
	{
		ivec2 p = ivec2(gl_FragCoord.xy);
		vec3 pos = ViewPos(p);
		bool sewer = false;
#ifdef FLOOR
		// lying, solid, no person, below the camera
		vec4 mark = texelFetch(markTex, p, 0);
		if (mark.r > 0.5 || (mark.a > 0.1 && mark.a < 0.4) || mark.a > 0.75 || -pos.z > 45.0 || dot(pos, worldToView[1]) > -0.4) {
			discard;
		}
		ivec2 top = ivec2(vp.xy + vp.zw) - 1;
		vec3 pl = pos - ViewPos(max(p - ivec2(2, 0), ivec2(vp.xy))), pr = ViewPos(min(p + ivec2(2, 0), top)) - pos;
		vec3 pd = pos - ViewPos(max(p - ivec2(0, 2), ivec2(vp.xy))), pu = ViewPos(min(p + ivec2(0, 2), top)) - pos;
		vec3 flatN = normalize(cross(abs(pl.z) < abs(pr.z) ? pl : pr, abs(pd.z) < abs(pu.z) ? pd : pu));
		float lying = smoothstep(0.96, 0.985, dot(flatN, worldToView[1])) * smoothstep(45.0, 30.0, -pos.z);
		if (!(lying > 0.0)) {
			discard;
		}
#else
		if (texelFetch(markTex, p, 0).a < 0.75) {
			discard;
		}
		sewer = pond || texelFetch(markTex, p, 0).r > 0.5;		// its water is translucent, the sea isn't
#endif
		float dist = length(pos);
		vec3 eyeDir = pos / dist;
		vec3 world = transpose(worldToView) * pos + camera;

#ifdef FLOOR
		if (any(lessThan(world.xz, inside.xy)) || any(greaterThan(world.xz, inside.zw))) {
			discard;
		}
		lying *= Open(world, vec2(p));
		if (lying <= 0.0) {
			discard;
		}
		// puddles, and a film of water between them that is rough
		float puddle = smoothstep(0.5, 0.62, Noise(world.xz * 0.35).x * 0.65 + Noise(world.xz * 1.1 + 7.3).x * 0.35);
		float grain = 1.0 - smoothstep(0.004, 0.03, dist / (proj.y * vp.w));
		vec2 slope = Noise(world.xz * 9.0).yz * mix(0.012, 0.0015, puddle) * grain;
#else
		// the ripples: three layers of noise that drift, smaller ones only where a pixel can show them
		float pixel = dist * 2.0 / (proj.y * vp.w) * dist / max(abs(camera.y - world.y), 0.3);		// a pixel's length on the water
		vec2 slope = vec2(0.0);
		vec2 on = world.xz;
		float drift = seconds;
		if (pond) {
			drift *= 0.6;
		}
		else if (sewer) {						// they go with the stream, and change a little on the way
			on -= flow;
			drift *= 0.3;
		}
		slope += Noise(on * 0.45 + vec2(0.23, 0.17) * drift).yz * 0.05 * (1.0 - smoothstep(0.2, 0.6, pixel * 0.45));
		slope += Noise(on.yx * 1.3 + vec2(-0.41, 0.36) * drift).zy * 0.05 * (1.0 - smoothstep(0.2, 0.6, pixel * 1.3));
		slope += Noise(on * 3.7 + vec2(0.7, -0.85) * drift).yz * 0.03 * (1.0 - smoothstep(0.2, 0.6, pixel * 3.7));
		// far away: waves of a few pixels, whatever the distance (the open sea is never flat, it glitters)
		float level = max(log2(pixel * 5.0), 0.0), l0 = floor(level);
		vec2 f0 = on * exp2(-l0) + vec2(0.31, 0.22) * drift * (1.0 + 0.3 * l0), f1 = on * exp2(-l0 - 1.0) + vec2(0.31, 0.22) * drift * (1.3 + 0.3 * l0);
		slope += mix(Noise(f0).yz, Noise(f1).yz, level - l0) * 0.11 * smoothstep(12.0, 60.0, dist);
#endif
		vec3 n = worldToView * normalize(vec3(-slope.x, 1.0, -slope.y));
		vec3 r = reflect(eyeDir, n);
		vec3 up = worldToView[1];
		float rise = dot(r, up);
		if (rise < 0.02) {						// a ripple's far side: not into the water
			r = normalize(r + up * (0.02 - rise + abs(rise)));
		}

		// along the mirrored ray, until it is behind something on the screen
		vec2 at = vec2(-1.0);
		float before = 0.0, t = 0.15 + dist * 0.01;
		vec2 lo = vp.xy + 4.0, hi = vp.xy + vp.zw - 6.0;		// (the outermost rows aren't always drawn)
		vec2 last = vec2(p);
		float jitter = pond ? 0.5 : fract(52.9829189 * fract(dot(vec2(p), vec2(0.06711056, 0.00583715))));
		for (int i = 0; i < STEPS; i++) {
			vec3 q = pos + r * t;
			if (q.z > -nearPlane) {
				break;
			}
			vec2 s = Pixel(q);
			if (any(lessThan(s, lo)) || any(greaterThan(s, hi))) {
				break;
			}
			last = s;
			float scene = Scene(s);
			float behind = -q.z - scene;
			if (behind > 0.0) {
				if (behind < (t - before) * 1.5 + 0.4 && texelFetch(markTex, ivec2(s), 0).a < 0.75) {
					float a = before, b = t;
					for (int k = 0; k < 6; k++) {
						float m = (a + b) * 0.5;
						vec3 c = pos + r * m;
						if (-c.z > Scene(Pixel(c))) b = m; else a = m;
					}
					at = Pixel(pos + r * b);
					break;
				}
			}
			before = t;
			t += (0.12 + t * 0.16) * (i == 0 ? 0.5 + jitter : 1.0);
		}

		bool sky = Scene(vec2((lo.x + hi.x) * 0.5, hi.y)) >= 60.0;	// is there one on the screen
		vec3 mirrored;
#ifdef FLOOR
		bool still = true;
#else
		bool still = pond;
#endif
		if (still) {
			// still water shows every seam, and so does a wet floor (12/29): what isn't on the screen is one calm colour,
			// the top of the picture, and what is on it goes over into that softly
			vec3 calm = vec3(0.0);
			for (int i = 0; i < 8; i++) {
				calm += Picture(vec2(mix(lo.x, hi.x, (float(i) + 0.5) / 8.0), hi.y - float(i % 3) * vp.w * 0.05));
			}
			mirrored = calm / 8.0;
			vec2 s = at.x >= 0.0 ? at : (r.z < -0.02 ? Pixel(r) : vec2(-1.0));
			vec2 side = min(s - lo, hi - s) / vp.zw;
			float on = smoothstep(0.0, 0.12, min(side.x, side.y));
			if (on > 0.0 && (at.x >= 0.0 || Scene(s) >= 60.0)) {
				mirrored = mix(mirrored, Picture(s), on);
			}
		}
		else if (at.x >= 0.0) {
			mirrored = Picture(at);
		}
		else {
			// nothing in the way: the sky, where the ray goes; above the screen its top
			vec2 s = r.z < -0.02 ? Pixel(r) : vec2(last.x, hi.y);
			s = vec2(clamp(s.x, lo.x, hi.x), clamp(s.y, lo.y, hi.y));
			float scene = Scene(s);
			for (int i = 0; i < 6 && scene < 60.0; i++) {		// something near is there: the sky beside it
				s.y = mix(s.y, hi.y, 0.35);
				s.x = clamp(s.x + (i % 2 == 0 ? 1.0 : -1.0) * float(i + 1) * vp.z * 0.06, lo.x, hi.x);
				scene = Scene(s);
			}
			if (scene < 60.0) {
				if (!sewer) {
					discard;					// no sky on the screen: as it is
				}
				// the ceiling, which is above the screen: what is at its top, without its details
				mirrored = vec3(0.0);
				for (int i = 0; i < 8; i++) {
					mirrored += Picture(vec2(clamp(last.x + (float(i) - 3.5) * vp.z * 0.035, lo.x, hi.x), hi.y - float(i % 3) * vp.w * 0.05));
				}
				mirrored *= 0.9 / 8.0;
			}
			else {
				mirrored = Picture(s);
			}
		}

		float facing = clamp(dot(-eyeDir, normalize(mix(n, up, 0.5))), 0.0, 1.0);
		float fresnel = 0.12 + 0.88 * pow(1.0 - facing, 3.0);
		float k = fresnel * strength;
		if (sewer) {							// dark and still under a low ceiling: it mirrors more, and the lamps glitter on the ripples
			k = (pond ? 0.18 + 0.72 * pow(1.0 - facing, 2.5) : 0.42 + 0.58 * pow(1.0 - facing, 2.0)) * strength;
			vec2 off = slope - vec2(0.035, 0.02);
			float glint = exp(-dot(off, off) * 2200.0) * (1.0 - smoothstep(10.0, 35.0, dist));
			mirrored += vec3(1.0, 0.88, 0.62) * glint * 0.7;
		}
#ifdef FLOOR
		k = (0.10 + 0.90 * pow(1.0 - facing, 2.5)) * mix(0.45, 1.0, puddle) * strength * 1.4 * lying;
#endif
		if (at.x >= 0.0) {						// what is mirrored ends softly at the screen's sides
			vec2 edge = min(at - lo, hi - at) / vp.zw;
			if (!sky && !sewer && !still) {
				k *= smoothstep(0.0, 0.08, min(edge.x, edge.y));
			}
		}
		// over the water, which may be translucent itself
		vec4 c = texelFetch(colourTex, p, 0);
		float a = k + c.a * (1.0 - k);
#ifdef FLOOR
		c.rgb *= 1.0 - 0.3 * strength * lying * mix(0.5, 1.0, puddle);		// wet stone is darker
#endif
		fragColor = vec4((mirrored * k + c.rgb * c.a * (1.0 - k)) / max(a, 1e-4), a);
	}
	)glsl";

	if (!m_waterVAO) {
		m_waterShader.LoadShaders(vs, (std::string("#version 410 core\n") + fs).c_str());
		m_floorShader.LoadShaders(vs, (std::string("#version 410 core\n#define FLOOR\n") + fs).c_str());
		static const char *names[] = { "colourTex", "skyTex", "markTex", "depthTex", "proj", "nearPlane", "vp", "worldToView", "camera", "seconds", "strength", "flow", "roofTex", "roofArea", "roofHeight", "pond", "inside" };
		for (int i = 0; i < 17; i++) {
			m_waterShader.uniformLoc[i] = m_waterShader.GetUniformLocation(names[i]);
			m_floorShader.uniformLoc[i] = m_floorShader.GetUniformLocation(names[i]);
		}
		glGenVertexArrays(1, &m_waterVAO);
		glGenFramebuffers(1, &m_waterFBO);
		glGenTextures(1, &m_waterTex);
	}

	glActiveTexture(GL_TEXTURE0);
	for (GLuint tex : { m_waterTex }) {
		glBindTexture(GL_TEXTURE_2D, tex);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	}
	m_waterWidth = width;
	m_waterHeight = height;
}

void R3DEffects::DrawWater(GLuint colourTex, GLuint markTex, GLuint depthTex, GLuint target, int width, int height, const Viewport& vp, const float *eye, float seconds, bool floor)
{
	if (!m_waterVAO || width != m_waterWidth || height != m_waterHeight) {
		InitWater(width, height);
	}

	glDisable(GL_SCISSOR_TEST);
	glActiveTexture(GL_TEXTURE0);

	// what is behind the 3D so far, and a copy of the 3D: it can't be read while it is drawn to
	CopySky(target, width, height);
	glBindFramebuffer(GL_FRAMEBUFFER, m_waterFBO);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colourTex, 0);
	glBindTexture(GL_TEXTURE_2D, m_waterTex);
	glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);

	glDisable(GL_DEPTH_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glBindVertexArray(m_waterVAO);
	glViewport(vp.x, vp.y, vp.width, vp.height);

	const GLuint textures[5] = { m_waterTex, m_skyTex, markTex, depthTex, m_roofTex };
	for (int i = 4; i >= 0; i--) {
		glActiveTexture(GL_TEXTURE0 + i);
		glBindTexture(GL_TEXTURE_2D, textures[i]);
	}

	// the camera
	float axis[3][3], cam[3];
	const float scale2 = eye[0]*eye[0] + eye[1]*eye[1] + eye[2]*eye[2];
	for (int i = 0; i < 3; i++) {
		cam[i] = -(eye[i*4]*eye[12] + eye[i*4+1]*eye[13] + eye[i*4+2]*eye[14]) / scale2;
		std::memcpy(axis[i], &eye[i*4], sizeof(axis[i]));
		Normalise(axis[i]);
	}

	const float *proj = vp.projectionMatrix;
	GLSLShader& shader = floor ? m_floorShader : m_waterShader;
	const int *loc = shader.uniformLoc;
	shader.EnableShader();
	for (int i = 0; i < 4; i++) {
		glUniform1i(loc[i], i);
	}
	glUniform4f(loc[4], proj[0], proj[5], proj[8], proj[9]);
	glUniform1f(loc[5], proj[14]);
	glUniform4f(loc[6], (float)vp.x, (float)vp.y, (float)vp.width, (float)vp.height);
	glUniformMatrix3fv(loc[7], 1, GL_FALSE, &axis[0][0]);
	glUniform3fv(loc[8], 1, cam);
	glUniform1f(loc[9], seconds);
	glUniform1f(loc[10], floor ? g_r3dEffects.wetStrength : g_r3dEffects.waterStrength);
	glUniform2f(loc[11], m_flowWorld[0], m_flowWorld[1]);
	glUniform1i(loc[15], !floor && (g_r3dEffects.stage == 4 || g_r3dEffects.stage == 5));
	if (floor) {
		glUniform1i(loc[12], 4);
		glUniform4f(loc[13], m_roofArea[0], m_roofArea[1], m_roofDrawn && g_r3dEffects.stage == 3 ? m_roofArea[2] : 1e-6f, m_roofArea[3]);
		glUniform1f(loc[14], ROOF_HEIGHT);
		if (g_r3dEffects.stage == 3) {
			glUniform4f(loc[16], -1e9f, -1e9f, 1e9f, 1e9f);
		}
		else {
			glUniform4fv(loc[16], 1, g_arena.rect);
		}
	}
	glDrawArrays(GL_TRIANGLES, 0, 3);
	shader.DisableShader();

	glDisable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	for (int i = 4; i >= 0; i--) {
		glActiveTexture(GL_TEXTURE0 + i);
		glBindTexture(GL_TEXTURE_2D, 0);
	}
	if (m_scissor) {
		glEnable(GL_SCISSOR_TEST);
	}
	glBindVertexArray(0);
}

// ---------------------------------------------------------------------------
// The last ones: rim light, heat haze, distance blur, light shafts, the stage's colours
// ---------------------------------------------------------------------------

bool R3DEffects::IsNight()
{
	// the opera, and Diesel Town's area 1 while it rains (12/30, owner: the game's own sun is straight below there)
	return g_r3dEffects.stage == 5 || (g_r3dEffects.stage == 3 && g_r3dEffects.area == 1 && g_r3dEffects.rain);
}

bool R3DEffects::HasWetFloor()
{
	return g_r3dEffects.stage == 3 || (g_arenaNow && g_r3dEffects.area == 75);	// Diesel Town: stone and asphalt; the arena (12/28)
}

// A part of a person (or something they throw): small and turned otherwise than the world
bool R3DEffects::IsPerson(const Model& m, const float *eye)
{
	bool turned = false;
	for (int i = 0; i < 11; i++) {
		if ((i & 3) != 3 && std::fabs(m.modelMat[i] - eye[i]) > 1e-3f) {
			turned = true;
		}
	}
	if (!turned) {
		return false;
	}
	for (const auto& mesh : *m.meshes) {
		if (mesh.extent > SCENERY_SIZE) {
			return false;
		}
	}
	return true;
}

// What each stage looks like: multiplied into the dark and into the bright parts, saturation, contrast
struct StageColours { float dark[3], bright[3], saturation, contrast; };

static const StageColours& ColoursOf(int stage, int area)
{
	static const StageColours dawn		= { { 0.96f, 0.94f, 1.10f }, { 1.16f, 1.02f, 0.86f }, 1.08f, 1.06f };	// the prologue: a low sun
	static const StageColours town		= { { 0.94f, 0.98f, 1.08f }, { 1.11f, 1.03f, 0.91f }, 1.08f, 1.08f };	// Diesel Town: a clear day
	static const StageColours sewer		= { { 0.86f, 1.04f, 1.10f }, { 0.92f, 1.04f, 1.04f }, 0.86f, 1.10f };	// below it: cold
	static const StageColours mall		= { { 1.00f, 0.98f, 1.02f }, { 1.06f, 1.02f, 0.96f }, 1.08f, 1.05f };	// Roy's Mall: bright
	static const StageColours opera		= { { 0.34f, 0.43f, 0.80f }, { 0.72f, 0.73f, 0.88f }, 0.90f, 1.10f };	// night: dark and a little blue (12/29), the lamps stay warm
	static const StageColours shipyard	= { { 0.86f, 0.98f, 1.12f }, { 0.96f, 1.02f, 1.06f }, 0.92f, 1.12f };	// steel
	static const StageColours other		= { { 1.00f, 1.00f, 1.00f }, { 1.03f, 1.01f, 0.97f }, 1.06f, 1.05f };
	switch (stage) {
	case 7: return dawn;
	case 3: return area == 3 ? sewer : town;
	case 4: return mall;
	case 5: return opera;
	case 6: return shipyard;
	default: return other;
	}
}

void R3DEffects::InitFinish(int width, int height)
{
	static const char *vs = R"glsl(
	#version 410 core
	void main()
	{
		gl_Position = vec4((gl_VertexID & 1) * 4.0 - 1.0, (gl_VertexID & 2) * 2.0 - 1.0, 0.0, 1.0);
	}
	)glsl";

	// Where light and heat come from, at a quarter of the size. r: the sky, g: lamps, b: fire
	static const char *maskFS = R"glsl(
	#version 410 core
	uniform sampler2D colourTex;
	uniform sampler2D skyTex;
	uniform sampler2D markTex;
	uniform sampler2D depthTex;
	uniform vec4 proj;
	uniform float nearPlane;
	uniform vec4 vp;
	uniform vec3 up;				// the world's, in view space

	out vec4 fragColor;

	float Heat(vec3 c) { return smoothstep(0.35, 0.9, c.r) * mix(0.3, 1.0, smoothstep(0.1, 0.45, c.g)) * smoothstep(0.1, 0.4, c.r - c.b); }		// hell's cauldron

	void main()
	{
		ivec2 hi = textureSize(colourTex, 0) - 1;
		ivec2 base = ivec2(gl_FragCoord.xy) * 4;
		vec3 sum = vec3(0.0);
		for (int y = 0; y < 4; y++) {
			for (int x = 0; x < 4; x++) {
				ivec2 p = min(base + ivec2(x, y), hi);
				vec4 c = texelFetch(colourTex, p, 0), mark = texelFetch(markTex, p, 0);
				float dist = nearPlane / max(texelFetch(depthTex, p, 0).r, 1e-7);
				vec3 seen = mix(texelFetch(skyTex, p, 0).rgb, c.rgb, c.a);
				float luma = dot(seen, vec3(0.299, 0.587, 0.114));
				float top = max(c.r, max(c.g, c.b)), low = min(c.r, min(c.g, c.b));
				if (mark.a > 0.55 && mark.a < 0.65) {	// hell's cauldron (12/30, owner): the air above it trembles
					sum.b += 3.0 * Heat(c.rgb);
				}
				else if (mark.r > 0.5) {
					if (mark.a < 0.25) {				// warm and burning
						sum.b += 2.0 * smoothstep(0.35, 0.8, c.r) * smoothstep(0.1, 0.35, c.r - c.b) * c.a;
					}
				}
				else if (dist > 80.0) {
					sum.r += smoothstep(0.08, 0.5, luma);
				}
				else if (mark.a < 0.1 || (mark.a > 0.4 && mark.a < 0.6)) {	// a lamp: fully lit, and above the camera
					vec2 ndc = (vec2(p) + 0.5 - vp.xy) / vp.zw * 2.0 - 1.0;
					vec3 pos = vec3(dist * (ndc + proj.zw) / proj.xy, -dist);
					sum.g += smoothstep(0.88, 1.0, luma) * smoothstep(0.8, 1.6, dot(pos, up)) * smoothstep(60.0, 40.0, dist);
				}
			}
		}
		fragColor = vec4(sum / 16.0, 1.0);
	}
	)glsl";

	// r: the sun's shafts, g: the lamps', b: heat
	static const char *raysFS = R"glsl(
	#version 410 core
	uniform sampler2D maskTex;
	uniform sampler2D depthTex;
	uniform vec4 sun;				// towards it, in view space; w: how much it is seen
	uniform vec4 across[2];			// where the sunlight through a point meets the ground (x and z in the world, m), from view space
	uniform vec4 proj;
	uniform float nearPlane;
	uniform vec4 area;				// the viewport on the mask (0-1): x, y, width, height

	out vec4 fragColor;

	vec3 Mask(vec2 uv)
	{
		vec2 in01 = step(area.xy, uv) * step(uv, area.xy + area.zw);
		return textureLod(maskTex, uv, 0.0).rgb * in01.x * in01.y;
	}

	float Hash(vec2 i) { return fract(sin(dot(i, vec2(12.9898, 78.233))) * 43758.5453); }

	float Noise(vec2 x)
	{
		vec2 i = floor(x), f = x - i;
		f = f * f * (3.0 - 2.0 * f);
		return mix(mix(Hash(i), Hash(i + vec2(1.0, 0.0)), f.x), mix(Hash(i + vec2(0.0, 1.0)), Hash(i + vec2(1.0, 1.0)), f.x), f.y);
	}

	void main()
	{
		vec2 size = vec2(textureSize(maskTex, 0));
		vec2 uv = gl_FragCoord.xy / size;
		float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
		vec3 r = vec3(0.0);

		// towards the sun: how much of the way is open sky
		if (sun.w > 0.0) {
			// the way the sunlight comes from, on the screen: to the sun when it is in front, else away from the point opposite it
			vec2 at = (uv - area.xy) / area.zw * 2.0 - 1.0 + proj.zw;
			vec2 to = (sun.xy * proj.xy + at * sun.z) / max(-sun.z, 0.02) * 0.5 * area.zw;
			float len = length(to * vec2(size.x / size.y, 1.0));
			to *= min(1.0, 0.9 / max(len, 1e-4));
			float w = 1.0, all = 0.0;
			for (int i = 0; i < 32; i++) {
				r.r += Mask(uv + to * (float(i) + jitter) / 32.0).r * w;
				all += w;
				w *= 0.965;
			}
			r.r /= all;
			// in beams that stand in the stage, along the sunlight: what of them is between the camera and this pixel
			float dist = nearPlane / max(texelFetch(depthTex, min(ivec2(gl_FragCoord.xy) * 4 + 2, textureSize(depthTex, 0) - 1), 0).r, 1e-7);
			vec3 way = vec3(at / proj.xy, -1.0) * clamp(dist, 1.0, 24.0);
			float beams = 0.0;
			for (int i = 0; i < 10; i++) {
				vec3 pos = way * (float(i) + jitter) / 10.0;
				vec2 x = vec2(dot(pos, across[0].xyz) + across[0].w, dot(pos, across[1].xyz) + across[1].w);
				beams += Noise(x * 0.45) * 0.65 + Noise(x * 1.1 + 5.0) * 0.35;
			}
			r.r *= mix(0.25, 1.7, smoothstep(0.36, 0.64, beams / 10.0));
			r.r = r.r * (1.0 - 0.4 * min(r.r, 1.0)) * 2.4 * sun.w * exp(-min(len, 1.0) * 0.5);		// (a wide open sky is no shaft)
		}
		// a lamp's cone: what shines above this pixel
		for (int i = 0; i < 20; i++) {
			float h = (float(i) + jitter) / 20.0 * 0.45;
			for (int k = -1; k <= 1; k++) {
				r.g += Mask(uv + vec2(float(k) * h * 0.22 * size.y / size.x, h)).g * (1.0 - h / 0.45) * (k == 0 ? 0.5 : 0.25);
			}
		}
		r.g = min(r.g * 0.22, 0.6);
		// the fire below it
		for (int i = 0; i < 16; i++) {
			float h = (float(i) + jitter) / 16.0 * 0.22;
			r.b = max(r.b, Mask(uv - vec2(0.0, h)).b * (1.0 - h / 0.22));
		}
		fragColor = vec4(r, 1.0);
	}
	)glsl";

	static const char *finFS = R"glsl(
	#version 410 core
	uniform sampler2D colourTex;	// a copy
	uniform sampler2D markTex;
	uniform sampler2D depthTex;
	uniform sampler2D raysTex;
	uniform float nearPlane;
	uniform vec4 vp;
	uniform vec4 amounts;			// rim, haze, blur, colours
	uniform vec3 shaftColour;		// times their strength
	uniform vec3 dark, bright;
	uniform vec2 satCon;
	uniform vec3 light;				// towards the sun, in view space
	uniform float seconds;
	uniform bool sky;				// the 2D layers behind the 3D: only shafts and colours

	out vec4 fragColor;

	float Dist(ivec2 p) { return nearPlane / max(texelFetch(depthTex, p, 0).r, 1e-7); }

	void main()
	{
		ivec2 p = ivec2(gl_FragCoord.xy);
		ivec2 lo = ivec2(vp.xy), hi = ivec2(vp.xy + vp.zw) - 1;
		vec4 c = texelFetch(colourTex, p, 0);
		vec4 mark = texelFetch(markTex, p, 0);
		vec3 rays = texture(raysTex, (vec2(p) + 0.5) / vec2(textureSize(colourTex, 0))).rgb;
		float scale = vp.w / 900.0;

		if (!sky && mark.r < 0.5) {						// (translucent pixels stay where they are: Draw() blends them)
			float dist = Dist(p);
			bool person = mark.a > 0.1 && mark.a < 0.4;

			// the air over a fire trembles: what is behind it moves
			float heat = rays.b * amounts.y;
			if (heat > 0.01 && !person) {
				vec2 q = vec2(p) / scale;
				vec2 off = vec2(sin(q.y * 0.16 - seconds * 9.0 + sin(q.x * 0.05) * 2.0) + 0.5 * sin(q.y * 0.37 - seconds * 14.0 + q.x * 0.11),
								0.6 * sin(q.y * 0.21 - seconds * 11.0 + q.x * 0.07)) * min(heat, 1.0) * 11.0 * scale;
				vec2 at = clamp(vec2(p) + off, vec2(lo), vec2(hi) - 1.0);
				ivec2 b = ivec2(floor(at));
				vec2 f = at - vec2(b);
				vec4 sum = vec4(0.0);
				float all = 0.0;
				for (int i = 0; i < 4; i++) {
					ivec2 o = b + ivec2(i & 1, i >> 1);
					vec4 m = texelFetch(markTex, o, 0);
					if (m.r > 0.5 || (m.a > 0.1 && m.a < 0.4)) continue;
					float w = ((i & 1) == 1 ? f.x : 1.0 - f.x) * ((i >> 1) == 1 ? f.y : 1.0 - f.y);
					vec4 s = texelFetch(colourTex, o, 0);
					sum += vec4(s.rgb * s.a, s.a) * w;
					all += w;
				}
				if (all > 0.2 && sum.a > 0.0) {
					c = vec4(sum.rgb / sum.a, sum.a / all);
				}
			}

			// what is far away is out of focus
			float far = smoothstep(22.0, 75.0, dist) * amounts.z;
			if (far > 0.02 && c.a > 0.0) {
				float radius = far * 7.0 * scale;
				vec4 sum = vec4(c.rgb * c.a, c.a);
				float all = 1.0;
				float turn = fract(52.9829189 * fract(dot(vec2(p), vec2(0.06711056, 0.00583715)))) * 6.2831853;
				for (int i = 0; i < 20; i++) {
					float a = float(i) * 2.3999632 + turn;
					ivec2 o = clamp(ivec2(vec2(p) + 0.5 + vec2(cos(a), sin(a)) * radius * sqrt((float(i) + 0.5) / 20.0)), lo, hi);
					if (texelFetch(markTex, o, 0).r > 0.5) continue;
					float w = smoothstep(0.55, 0.8, Dist(o) / dist);		// nothing near bleeds into it
					vec4 s = texelFetch(colourTex, o, 0);
					sum += vec4(s.rgb * s.a, s.a) * w;
					all += w;
				}
				c = vec4(sum.rgb / max(sum.a, 1e-4), sum.a / all);
			}

			// people: a bright edge where the background is well behind them, most on top and towards the sun
			if (person && amounts.x > 0.0) {
				float r = clamp(vp.w / (dist * 160.0), 1.0, 3.5 * scale);
				vec2 toSun = normalize(light.xy + vec2(0.0, 1.0));
				float edge = 0.0;
				for (int i = 0; i < 8; i++) {
					float a = float(i) * 0.7853982;
					vec2 d = vec2(cos(a), sin(a));
					ivec2 o = clamp(ivec2(vec2(p) + 0.5 + d * r), lo, hi);
					edge += smoothstep(0.35, 0.9, Dist(o) - dist) * max(0.15 + dot(d, toSun), 0.0);
				}
				edge = min(edge * 0.4, 1.0) * smoothstep(40.0, 20.0, dist);
				vec3 l = mix(vec3(1.0), bright, 0.6);
				c.rgb += (c.rgb * 1.6 + 0.16) * l * edge * amounts.x;
			}
		}

		if (sky || c.a > 0.0) {
			vec3 s = shaftColour * rays.r + vec3(1.0, 0.95, 0.82) * rays.g * max(shaftColour.r, max(shaftColour.g, shaftColour.b));
			c.rgb = min(c.rgb, 1.0);
			c.rgb += s * (1.0 - c.rgb);
			// the stage's colours
			float luma = dot(c.rgb, vec3(0.299, 0.587, 0.114));
			vec3 g = mix(vec3(luma), c.rgb, satCon.x);
			g = max(g, 0.0) * mix(dark, bright, smoothstep(0.1, 0.75, luma));
			g = mix(g, g * g * (3.0 - 2.0 * min(g, 1.0)), (satCon.y - 1.0) * 3.0);
			c.rgb = mix(c.rgb, g, amounts.w);
		}
		fragColor = clamp(c, 0.0, 1.0);
	}
	)glsl";

	if (!m_finVAO) {
		auto load = [](GLSLShader& s, const char *v, const char *f, std::initializer_list<const char*> names) {
			s.LoadShaders(v, f);
			int i = 0;
			for (const char *n : names) {
				s.uniformLoc[i++] = s.GetUniformLocation(n);
			}
		};
		load(m_maskShader, vs, maskFS, { "colourTex", "skyTex", "markTex", "depthTex", "proj", "nearPlane", "vp", "up" });
		load(m_raysShader, vs, raysFS, { "maskTex", "sun", "area", "depthTex", "across", "proj", "nearPlane" });
		load(m_finShader, vs, finFS, { "colourTex", "markTex", "depthTex", "raysTex", "nearPlane", "vp", "amounts", "shaftColour", "dark", "bright", "satCon", "light", "seconds", "sky" });
		glGenVertexArrays(1, &m_finVAO);
		glGenFramebuffers(1, &m_finFBO);
		glGenFramebuffers(1, &m_finOutFBO);
		for (GLuint *tex : { &m_finTex, &m_maskTex, &m_raysTex }) {
			glGenTextures(1, tex);
		}
	}

	glActiveTexture(GL_TEXTURE0);
	for (GLuint tex : { m_finTex, m_maskTex, m_raysTex }) {
		const bool small = tex == m_maskTex || tex == m_raysTex;
		glBindTexture(GL_TEXTURE_2D, tex);
		glTexImage2D(GL_TEXTURE_2D, 0, small ? GL_RGBA16F : GL_RGBA8, small ? (width + 3) / 4 : width, small ? (height + 3) / 4 : height, 0, GL_RGBA, small ? GL_FLOAT : GL_UNSIGNED_BYTE, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, small ? GL_LINEAR : GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, small ? GL_LINEAR : GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	}
	glBindTexture(GL_TEXTURE_2D, 0);
	m_finWidth = width;
	m_finHeight = height;
}

void R3DEffects::DrawFinish(GLuint colourTex, GLuint markTex, GLuint depthTex, GLuint target, int width, int height, const Viewport& vp, const float *eye, float seconds)
{
	if (!m_finVAO || width != m_finWidth || height != m_finHeight) {
		InitFinish(width, height);
	}

	const R3DEffectSettings& fx = g_r3dEffects;
	const float *proj = vp.projectionMatrix;
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glActiveTexture(GL_TEXTURE0);

	// copies of the 2D layers behind and of the 3D
	CopySky(target, width, height);
	glBindFramebuffer(GL_FRAMEBUFFER, m_finOutFBO);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colourTex, 0);
	glBindTexture(GL_TEXTURE_2D, m_finTex);
	glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
	glBindVertexArray(m_finVAO);

	auto bind = [](std::initializer_list<GLuint> textures) {
		int unit = 0;
		for (GLuint tex : textures) {
			glActiveTexture(GL_TEXTURE0 + unit++);
			glBindTexture(GL_TEXTURE_2D, tex);
		}
	};

	float sun[3] = { vp.lightingParams[0], vp.lightingParams[1], vp.lightingParams[2] };
	float up[3] = { eye[4], eye[5], eye[6] };
	Normalise(up);
	if (!Normalise(sun)) {
		std::memcpy(sun, up, sizeof(sun));
	}
	const bool night = IsNight();
	if (night) {									// the edges of people: lit from above
		std::memcpy(sun, up, sizeof(sun));
	}
	const int smallWidth = (width + 3) / 4, smallHeight = (height + 3) / 4;
	glBindFramebuffer(GL_FRAMEBUFFER, m_finFBO);
	glViewport(0, 0, smallWidth, smallHeight);

	// 1. where light and heat come from, 2. where they go
	const int *loc;
	if (fx.shafts || fx.haze) {
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_maskTex, 0);
		bind({ m_finTex, m_skyTex, markTex, depthTex });
		loc = m_maskShader.uniformLoc;
		m_maskShader.EnableShader();
		for (int i = 0; i < 4; i++) {
			glUniform1i(loc[i], i);
		}
		glUniform4f(loc[4], proj[0], proj[5], proj[8], proj[9]);
		glUniform1f(loc[5], proj[14]);
		glUniform4f(loc[6], (float)vp.x, (float)vp.y, (float)vp.width, (float)vp.height);
		glUniform3fv(loc[7], 1, up);
		glDrawArrays(GL_TRIANGLES, 0, 3);

		// The sunlight, as for the shadows (DrawShadowMap()): the beams stand in the stage. They were drawn on the
		// screen, went along with the camera and jumped when the sun left the front (12/30)
		const float *axis[3] = { &eye[0], &eye[4], &eye[8] };	// the world's axes in view space
		float light[3];										// in the world
		for (int i = 0; i < 3; i++) {
			light[i] = sun[0] * axis[i][0] + sun[1] * axis[i][1] + sun[2] * axis[i][2];
		}
		light[1] = std::max(light[1], SUN_MIN_HEIGHT);
		if (!Normalise(light)) {
			light[0] = light[2] = 0.0f;
			light[1] = 1.0f;
		}
		// where the sunlight through a point meets the ground: there the beams stay when the sun rises (the prologue)
		const float one[3] = { 1.0f, -light[0] / light[1], 0.0f }, two[3] = { 0.0f, -light[2] / light[1], 1.0f };
		float towards[3] = {}, across[8] = {};
		for (int i = 0; i < 3; i++) {
			const float cam = -(axis[i][0] * eye[12] + axis[i][1] * eye[13] + axis[i][2] * eye[14]);
			for (int k = 0; k < 3; k++) {
				towards[k] += light[i] * axis[i][k];
				across[k] += one[i] * axis[i][k];
				across[4 + k] += two[i] * axis[i][k];
			}
			across[3] += one[i] * cam;
			across[7] += two[i] * cam;
		}
		float seen = night ? 0.0f : std::min(1.0f, 0.55f + std::max(-towards[2] - 0.3f, 0.0f));		// night: only the lamps shine
		seen *= 1.0f - 0.85f * Mist();					// the sun hardly comes through
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_raysTex, 0);
		bind({ m_maskTex, depthTex });
		loc = m_raysShader.uniformLoc;
		m_raysShader.EnableShader();
		glUniform1i(loc[0], 0);
		glUniform4f(loc[1], towards[0], towards[1], towards[2], seen);
		glUniform1i(loc[3], 1);
		glUniform4fv(loc[4], 2, across);
		glUniform4f(loc[5], proj[0], proj[5], proj[8], proj[9]);
		glUniform1f(loc[6], proj[14]);
		glUniform4f(loc[2], (float)vp.x / (smallWidth * 4), (float)vp.y / (smallHeight * 4), (float)vp.width / (smallWidth * 4), (float)vp.height / (smallHeight * 4));
		glDrawArrays(GL_TRIANGLES, 0, 3);
	}
	else {
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_raysTex, 0);
		const float none[4] = {};
		glClearBufferfv(GL_COLOR, 0, none);
	}

	// 3. onto the picture, and onto the 2D layers behind it
	const StageColours& tone = ColoursOf(fx.stage, fx.area);
	const float shaft = fx.shafts ? fx.shaftStrength : 0.0f;
	glViewport(vp.x, vp.y, vp.width, vp.height);
	loc = m_finShader.uniformLoc;
	m_finShader.EnableShader();
	for (int i = 0; i < 4; i++) {
		glUniform1i(loc[i], i);
	}
	glUniform1f(loc[4], proj[14]);
	glUniform4f(loc[5], (float)vp.x, (float)vp.y, (float)vp.width, (float)vp.height);
	glUniform4f(loc[6], fx.rim ? fx.rimStrength : 0.0f, fx.haze ? fx.hazeStrength * 2.0f : 0.0f, fx.blur ? fx.blurStrength : 0.0f, fx.colour ? fx.colourStrength : 0.0f);
	glUniform3f(loc[7], shaft * tone.bright[0], shaft * tone.bright[1] * 0.92f, shaft * tone.bright[2] * 0.8f);
	glUniform3fv(loc[8], 1, tone.dark);
	glUniform3fv(loc[9], 1, tone.bright);
	glUniform2f(loc[10], tone.saturation, tone.contrast);
	glUniform3fv(loc[11], 1, sun);
	glUniform1f(loc[12], seconds);
	for (int pass = 0; pass < 2; pass++) {
		if (pass == 1 && !fx.shafts && !fx.colour) {
			break;
		}
		glBindFramebuffer(GL_FRAMEBUFFER, pass ? target : m_finOutFBO);
		bind({ pass ? m_skyTex : m_finTex, markTex, depthTex, m_raysTex });
		glUniform1i(loc[13], pass);
		glDrawArrays(GL_TRIANGLES, 0, 3);
	}
	m_finShader.DisableShader();

	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	for (int i = 3; i >= 0; i--) {
		glActiveTexture(GL_TEXTURE0 + i);
		glBindTexture(GL_TEXTURE_2D, 0);
	}
	if (m_scissor) {
		glEnable(GL_SCISSOR_TEST);
	}
	glBindVertexArray(0);
}

}
