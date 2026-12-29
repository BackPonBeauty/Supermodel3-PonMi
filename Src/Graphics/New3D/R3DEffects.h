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

/*
 * Optional effects the Real3D doesn't have (off by default): shadows cast by the
 * sun (a shadow map), ambient occlusion (the corners, from the depth buffer),
 * bloom (bright light spreads: fire, neon, special moves), lights (fire and special moves light what is around them) and water (the sea and the sewer mirror what is on the screen).
 * They only change the picture, never anything the game can read.
 */

#ifndef R3D_EFFECTS_H
#define R3D_EFFECTS_H

#include <unordered_map>
#include <vector>
#include <GL/glew.h>
#include "GLSLShader.h"
#include "Model.h"

// ini Shadows, AmbientOcclusion, Bloom, EffectLights, WaterReflection (0 / 1) and ShadowStrength, AmbientOcclusionStrength, BloomStrength, EffectLightStrength, WaterReflectionStrength (percent); F2 switches them
struct R3DEffectSettings
{
	bool	shadows = false;
	bool	ao = false;
	bool	bloom = false;
	bool	water = false;
	bool	lights = false;
	bool	colour = false;			// ColourGrading: a mood for each stage
	bool	wet = false;			// WetFloor: the streets mirror what stands on them
	bool	shafts = false;			// LightShafts: from the sun and the lamps
	bool	haze = false;			// HeatHaze: the air over a fire
	bool	rim = false;			// RimLight: the edges of people
	bool	blur = false;			// DistanceBlur
	bool	demo = false;			// F2: the left half of the picture with the effects, the right half without
	float	shadowStrength = 0.5f;
	float	aoStrength = 0.8f;
	float	bloomStrength = 0.6f;
	float	waterStrength = 0.7f;
	float	lightStrength = 0.6f;
	float	colourStrength = 0.6f;
	float	wetStrength = 0.5f;
	float	shaftStrength = 0.5f;
	float	hazeStrength = 0.5f;
	float	rimStrength = 0.5f;
	float	blurStrength = 0.5f;
	int		stage = 0;				// Spikeout's stage and area (Model3.cpp), 0 = not known
	int		area = 0;
	bool	rain = false;			// the game's own word for it, Diesel Town only
	bool	Finish() const { return colour || shafts || haze || rim || blur; }
};
extern R3DEffectSettings g_r3dEffects;

namespace New3D {

class R3DEffects {

public:
	static const int SHADOW_TEX_UNIT = 18;		// 0-17 are the texture sheets

	R3DEffects() = default;
	~R3DEffects();

	// Draws the shadow map of the world viewports' models. eye: the world -> view matrix. False: nothing drawn
	bool	DrawShadowMap(const std::vector<Node>& nodes, const std::vector<Model>& more, int worldNode, const float *eye, bool quads);

	// Before the others, once a frame
	void	BeginFrame();

	// Every frame: how misty or rainy it is, 0-1 (the sun is weaker then, and so are its shadows)
	void	UpdateMist(const std::vector<Node>& nodes, bool rain);
	float	Mist() const			{ return m_mist > 0.0f ? m_mist : 0.0f; }
	float	Sun() const				{ return m_rain < 0.02f ? 1.0f : m_rain > 0.98f ? 0.0f : 1.0f - m_rain; }	// no sun in the rain

	// The stage from above (what is under a roof stays dry), before DrawWater() with floor
	// more: pieces of the stage out of the picture. shadows: also people from above, for the shadows under a roof
	void	DrawRoofMap(const std::vector<Node>& nodes, const std::vector<Model>& more, const float *eye, bool quads, bool shadows);
	static bool		NeedsRoofMap();

	// Darkens the corners in colourTex, from depthTex, inside the viewport
	void	DrawAO(GLuint colourTex, GLuint depthTex, int width, int height, const Viewport& vp);

	// Adds the glow of the bright pixels to colourTex, inside the viewport. markTex: r = 1 at the translucent ones
	void	DrawBloom(GLuint colourTex, GLuint markTex, GLuint depthTex, int width, int height, const Viewport& vp);

	// Lets the fire and the special moves (the bright translucent pixels) light the solid things around them, in colourTex,
	// inside the viewport. eye: the world -> view matrix
	void	DrawLights(GLuint colourTex, GLuint markTex, GLuint depthTex, int width, int height, const Viewport& vp, const float *eye);

	// Marks the models with solid parts (furniture) and those that stand still: a lamp or a radio belongs to the stage, its light is painted on the walls already
	void	FindScenery(std::vector<Node>& nodes, const float *eye, unsigned frame);

	// Mirrors the picture in the water (markTex: a = 1), inside the viewport. target: the frame with the 2D layers
	// behind the 3D (the sky), eye: the world -> view matrix, seconds: moves the ripples
	void	DrawWater(GLuint colourTex, GLuint markTex, GLuint depthTex, GLuint target, int width, int height, const Viewport& vp, const float *eye, float seconds, bool floor = false);

	// The last ones, in one go: the edges of people, the air over a fire, what is far away blurred, light shafts, and the
	// colours of the stage. Also changes target, the frame with the 2D layers behind the 3D (the sky)
	void	DrawFinish(GLuint colourTex, GLuint markTex, GLuint depthTex, GLuint target, int width, int height, const Viewport& vp, const float *eye, float seconds);

	// The demo: the frame is drawn without the effects first, and its right half kept; then with them, and the right half put back
	void	SaveHalf(GLuint colourTex, GLuint markTex, GLuint target, int width, int height);
	void	RestoreHalf(GLuint colourTex, GLuint markTex, GLuint target, int width, int height);
	void	DrawDivider(int width, int height);		// on the bound frame buffer

	static bool		IsNight();				// no sun: no shadows and shafts of it
	static bool		HasWetFloor();			// is the stage a street
	static bool		IsPerson(const Model& m, const float *eye);

	GLuint			ShadowTexture() const	{ return m_shadowTex; }
	const float*	ShadowMatrix() const	{ return m_shadowMat; }		// view space -> shadow map (0-1)
	const float*	SunView() const			{ return m_sunView; }		// towards the sun, view space
	const float*	RoofMatrix() const		{ return m_roofMat; }		// view space -> the maps from above (0-1)
	const float*	UpView() const			{ return m_upView; }
	bool			RoofShadows() const		{ return m_roofShadows; }	// this frame
	static float	RoofMargin();										// what is less high above a point is no roof, on the map

	static bool		IsWorldViewport(const Viewport& vp);
	// Streaming water: at half the game's speed, and the ripples of its mirror (DrawWater()) go with it
	static void		FindFlow(Mesh& mesh, const std::vector<FVertex>& verts);
	void			UpdateFlow(const std::vector<Node>& nodes, const float *eye, unsigned frame);
	const float*	FlowUV() const			{ return m_flowUV; }
	static bool		IsWater(const Mesh& mesh, const std::vector<FVertex>& verts);
	static bool		IsOvalShadow(const Mesh& mesh, const std::vector<FVertex>& verts);
	bool			HasShadow(const Model& m) const;

private:
	void	InitShadow();
	void	CopyHalf(GLuint fromTex, GLuint fromFBO, GLuint toTex, GLuint toFBO, int width, int height);
	void	CopySky(GLuint target, int width, int height);
	void	DrawCasters(const std::vector<Node>& nodes, const float *eye, bool quads, GLuint fbo, int left, int bottom, int size, const float *clip, const float *sun, int kind, const std::vector<Model> *more = nullptr);
	void	InitAO(int width, int height);
	void	InitBloom(int width, int height);
	void	InitWater(int width, int height);
	void	InitLights(int width, int height);
	void	InitFinish(int width, int height);

	static const int BLOOM_LEVELS = 6;		// each half the size of the one before

	GLuint	m_shadowFBO = 0, m_shadowTex = 0, m_shadowVAO = 0, m_quadEBO = 0;
	GLuint	m_aoFBO = 0, m_aoTex = 0, m_colourFBO = 0, m_emptyVAO = 0;
	GLboolean m_scissor = GL_FALSE;				// as it was before the effects
	GLint	m_scissorBox[4] = {};
	int		m_skyWidth = 0, m_skyHeight = 0;
	bool	m_skyCopied = false;

	GLuint	m_halfTex[3] = {}, m_halfFBO[2] = {};	// colour, mark, the 2D layers behind
	int		m_halfWidth = 0, m_halfHeight = 0;

	GLuint	m_roofFBO = 0, m_roofTex = 0;
	float	m_roofArea[4] = {};					// the map's centre (x, z), half its size, the height of its middle
	bool	m_roofDrawn = false, m_roofShadows = false;
	float	m_roofMat[16] = {}, m_upView[3] = {};
	int		m_aoWidth = 0, m_aoHeight = 0;
	GLuint	m_bloomFBO = 0, m_bloomOutFBO = 0, m_bloomVAO = 0, m_bloomTex[BLOOM_LEVELS] = {};
	int		m_bloomWidth = 0, m_bloomHeight = 0;
	GLuint	m_waterFBO = 0, m_waterVAO = 0, m_waterTex = 0, m_skyTex = 0;
	int		m_waterWidth = 0, m_waterHeight = 0;
	struct Stream { float pos[2], uv[2]; unsigned seen, changed; };
	std::vector<Stream> m_streams;
	float	m_flowUV[2] = {};					// the texture, against the game's
	float	m_flowLeft[2] = {}, m_flowStep[2] = {};	// the way it still has to go to its next place, and the step a frame
	float	m_flowWorld[2] = {};				// how far the water has gone, x and z in the world
	GLuint	m_lightFBO = 0, m_lightOutFBO = 0, m_lightVAO = 0, m_lightPosTex = 0, m_lightColTex = 0, m_lightTex = 0;
	int		m_lightWidth = 0, m_lightHeight = 0;
	struct Standing { float pos[3]; unsigned seen, last; };
	std::unordered_map<const void*, std::vector<Standing>> m_standing;
	GLSLShader m_gatherShader, m_lightShader, m_lightOutShader;
	GLSLShader m_waterShader, m_floorShader;
	GLuint	m_finFBO = 0, m_finOutFBO = 0, m_finVAO = 0, m_finTex = 0, m_maskTex = 0, m_raysTex = 0;
	int		m_finWidth = 0, m_finHeight = 0;
	GLSLShader m_maskShader, m_raysShader, m_finShader;
	GLSLShader m_brightShader, m_downShader, m_upShader;
	GLSLShader m_shadowShader, m_aoShader, m_aoBlurShader;
	float	m_shadowMat[16] = {};
	float	m_sunView[3] = {};
	float	m_rain = -1.0f;						// 0-1, -1: not known yet
	int		m_rainHold = 0;
	float	m_mist = -1.0f;						// -1: not known yet
	bool	m_shadowReady = false, m_aoReady = false;
};

}

#endif
