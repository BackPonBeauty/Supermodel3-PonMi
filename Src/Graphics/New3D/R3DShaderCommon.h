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

#pragma once

// I altered this code a bit to make sure it always compiles with gl 4.1. Version 4.5 allows you to specify arrays differently.
// Ripped out most of the common code, people have been pushing changes to the shaders but we are ending up with diverging implementations
// between triangle / quad version which is less than ideal.

static const char* fragmentShaderR3DCommon = R"glsl(

vec4 ExtractColour(int type, uint value)
{
	vec4 c = vec4(0.0);

	if(type==0) {			// T1RGB5
		c.r     = float((value >> 10) & 0x1Fu);
		c.g     = float((value >> 5 ) & 0x1Fu);
		c.b     = float((value      ) & 0x1Fu);
		c.rgb  *= (1.0/31.0);
		c.a     = 1.0 - float((value >> 15) & 0x1u);
	}
	else if(type==1) {		// Interleaved A4L4 (low byte)
		c.rgb   = vec3(float(value&0xFu));
		c.a     = float((value >> 4) & 0xFu);
		c      *= (1.0/15.0);
	}
	else if(type==2) {
		c.a     = float(value&0xFu);
		c.rgb   = vec3(float((value >> 4) & 0xFu));
		c      *= (1.0/15.0);
	}
	else if(type==3) {
		c.rgb   = vec3(float((value>>8)&0xFu));
		c.a     = float((value >> 12) & 0xFu);
		c      *= (1.0/15.0);
	}
	else if(type==4) {
		c.a     = float((value>>8)&0xFu);
		c.rgb   = vec3(float((value >> 12) & 0xFu));
		c      *= (1.0/15.0);
	}
	else if(type==5) {
		c = vec4(float(value&0xFFu) / 255.0);
		if(c.a==1.0)	{ c.a = 0.0; }
		else			{ c.a = 1.0; }
	}
	else if(type==6) {
		c = vec4(float((value>>8)&0xFFu) / 255.0);
		if(c.a==1.0)	{ c.a = 0.0; }
		else			{ c.a = 1.0; }
	}
	else if(type==7) {	// RGBA4
		c.r = float((value>>12)&0xFu);
		c.g = float((value>> 8)&0xFu);
		c.b = float((value>> 4)&0xFu);
		c.a = float((value>> 0)&0xFu);
		c *= (1.0/15.0);
	}
	else if(type==8) {	// low byte, low nibble
		c = vec4(float(value&0xFu) / 15.0);
		if(c.a==1.0)	{ c.a = 0.0; }
		else			{ c.a = 1.0; }
	}
	else if(type==9) {	// low byte, high nibble
		c = vec4(float((value>>4)&0xFu) / 15.0);
		if(c.a==1.0)	{ c.a = 0.0; }
		else			{ c.a = 1.0; }
	}
	else if(type==10) {	// high byte, low nibble
		c = vec4(float((value>>8)&0xFu) / 15.0);
		if(c.a==1.0)	{ c.a = 0.0; }
		else			{ c.a = 1.0; }
	}
	else if(type==11) {	// high byte, high nibble
		c = vec4(float((value>>12)&0xFu) / 15.0);
		if(c.a==1.0)	{ c.a = 0.0; }
		else			{ c.a = 1.0; }
	}

	return c;
}

// hardware testing would be useful because i don't know exactly what happens if you try to read outside the texture sheet
// wrap around is a good guess
ivec2 WrapTexCoords(ivec2 pos, ivec2 coordinate, int level)
{
	ivec2 newCoord;
	newCoord.x = coordinate.x & (2047 >> level);
	newCoord.y = coordinate.y & (1023 >> level);

	return newCoord;
}

ivec2 GetTextureSize(int level, ivec2 size)
{
	return size >> level;
}

ivec2 GetTexturePosition(int level, ivec2 pos)
{
	return pos >> level;
}

ivec2 GetMicroTexturePos(int id)
{
	const int xCoords[8] = int[](0, 0, 128, 128, 0, 0, 128, 128);
	const int yCoords[8] = int[](0, 128, 0, 128, 256, 384, 256, 384);

	return ivec2(xCoords[id],yCoords[id]);
}

float LinearTexLocations(int wrapMode, float size, float u, out float u0, out float u1)
{
	float texelSize		= 1.0 / size;
	float halfTexelSize	= 0.5 / size;

	if(wrapMode==0) {							// repeat
		u	= u * size - 0.5;
		u0	= (floor(u) + 0.5) / size;			// + 0.5 offset added to push us into the centre of a pixel, without we'll get rounding errors
		u0	= fract(u0);
		u1	= u0 + texelSize;
		u1	= fract(u1);

		return fract(u);						// return weight
	}
	else if(wrapMode==1) {						// repeat + clamp
		u	= fract(u);							// must force into 0-1 to start
		u	= u * size - 0.5;
		u0	= (floor(u) + 0.5) / size;			// + 0.5 offset added to push us into the centre of a pixel, without we'll get rounding errors
		u1	= u0 + texelSize;

		if(u0 <  0.0)	u0 = 0.0;
		if(u1 >= 1.0)	u1 = 1.0 - halfTexelSize;
		
		return fract(u);						// return weight
	}
	else {										// mirror + mirror clamp - both are the same since the edge pixels are repeated anyway
		float odd = floor(mod(u, 2.0));			// odd values are mirrored

		if(odd > 0.0) {
			u = 1.0 - fract(u);
		}
		else {
			u = fract(u);
		}

		u	= u * size - 0.5;
		u0	= (floor(u) + 0.5) / size;			// + 0.5 offset added to push us into the centre of a pixel, without we'll get rounding errors
		u1	= u0 + texelSize;

		if(u0 <  0.0)	u0 = 0.0;
		if(u1 >= 1.0)	u1 = 1.0 - halfTexelSize;

		return fract(u);						// return weight
	}
}

vec4 texBiLinear(usampler2D texSampler, ivec2 wrapMode, vec2 texSize, ivec2 texPos, vec2 texCoord, int level)
{
	float tx[2], ty[2];
	float a = LinearTexLocations(wrapMode.s, texSize.x, texCoord.x, tx[0], tx[1]);
	float b = LinearTexLocations(wrapMode.t, texSize.y, texCoord.y, ty[0], ty[1]);

	vec4 p0q0 = ExtractColour(baseTexType,texelFetch(texSampler, WrapTexCoords(texPos,ivec2(vec2(tx[0],ty[0]) * texSize + texPos),level), level).r);
	vec4 p1q0 = ExtractColour(baseTexType,texelFetch(texSampler, WrapTexCoords(texPos,ivec2(vec2(tx[1],ty[0]) * texSize + texPos),level), level).r);
	vec4 p0q1 = ExtractColour(baseTexType,texelFetch(texSampler, WrapTexCoords(texPos,ivec2(vec2(tx[0],ty[1]) * texSize + texPos),level), level).r);
	vec4 p1q1 = ExtractColour(baseTexType,texelFetch(texSampler, WrapTexCoords(texPos,ivec2(vec2(tx[1],ty[1]) * texSize + texPos),level), level).r);

	if(alphaTest) {
		if(p0q0.a > p1q0.a)		{ p1q0.rgb = p0q0.rgb; }
		if(p0q0.a > p0q1.a)		{ p0q1.rgb = p0q0.rgb; }

		if(p1q0.a > p0q0.a)		{ p0q0.rgb = p1q0.rgb; }
		if(p1q0.a > p1q1.a)		{ p1q1.rgb = p1q0.rgb; }

		if(p0q1.a > p0q0.a)		{ p0q0.rgb = p0q1.rgb; }
		if(p0q1.a > p1q1.a)		{ p1q1.rgb = p0q1.rgb; }

		if(p1q1.a > p0q1.a)		{ p0q1.rgb = p1q1.rgb; }
		if(p1q1.a > p1q0.a)		{ p1q0.rgb = p1q1.rgb; }
	}

	// Interpolation in X direction.
	vec4 pInterp_q0 = mix( p0q0, p1q0, a ); // Interpolates top row in X direction.
	vec4 pInterp_q1 = mix( p0q1, p1q1, a ); // Interpolates bottom row in X direction.

	return mix( pInterp_q0, pInterp_q1, b ); // Interpolate in Y direction.
}

uniform vec2 waterFlow;			// moves the texture of streaming water (R3DEffects::UpdateFlow()), else 0

vec4 GetTextureValue()
{
	vec2 texCoord = fsTexCoord + waterFlow;
	float lod = -log2(gl_FragCoord.w * gl_FragCoord.w * fsLODBase);
	float numLevels = floor(log2(min(float(baseTexInfo.z), float(baseTexInfo.w)))) - 1.0;	// r3d only generates down to 2:2 for square textures, otherwise its the min dimension
	float fLevel = clamp(lod, 0.0, numLevels);

	int iLevel = int(fLevel);

	ivec2 tex1Pos = GetTexturePosition(iLevel, baseTexInfo.xy);
	ivec2 tex1Size = GetTextureSize(iLevel, baseTexInfo.zw);
	vec4 tex1Data = texBiLinear(textureBank[texturePage], textureWrapMode, vec2(tex1Size), tex1Pos, texCoord, iLevel);

	// init second texel with blank data to avoid any potentially undefined behavior
	vec4 tex2Data = vec4(0.0);

	float blendFactor = 0.0;

	// if LOD < 0, no need to blend with next mipmap level; slight performance boost
	//  while at it, just generalize to all cases where only one mip level needs to be touched
	float ffL = fract(fLevel);
	if (ffL > 0.0)
	{
		ivec2 tex2Pos = GetTexturePosition(iLevel+1, baseTexInfo.xy);
		ivec2 tex2Size = GetTextureSize(iLevel+1, baseTexInfo.zw);
		tex2Data = texBiLinear(textureBank[texturePage], textureWrapMode, vec2(tex2Size), tex2Pos, texCoord, iLevel+1);

		blendFactor = ffL;
	}
	else if (microTexture && lod < 0.0)
	{
		vec4 scaleIndex = vec4(2.0, 4.0, 16.0, 256.0);		// unsure if minLOD=4 has 256x scale? No games appear to use it
		vec2 scale = (vec2(baseTexInfo.zw) / 128.0) * scaleIndex[int(microTextureMinLOD)];

		// microtextures are always 128x128 and only use LOD 0 mipmap
		ivec2 tex2Pos = GetMicroTexturePos(microTextureID);
		tex2Data = texBiLinear(textureBank[(texturePage+1)&1], ivec2(0), ivec2(128), tex2Pos, texCoord * scale, 0);

		blendFactor = -lod * exp2(-microTextureMinLOD) * 0.5;
		blendFactor = min(blendFactor, 0.5);
	}

	tex1Data = mix(tex1Data, tex2Data, blendFactor);

	if(textureInverted) {
		tex1Data.rgb = vec3(1.0) - tex1Data.rgb;
	}

	// contour: a 1 bit test, what passes is opaque. With edge on translucency the
	// filtered edge keeps its alpha instead
	if (alphaTest && !transEdge) {
		if (tex1Data.a < (32.0/255.0)) {
			discard;
		}
		tex1Data.a = 1.0;
	}

	if (textureAlpha == false && alphaTest == false) {
		tex1Data.a = 1.0;
	}

	return tex1Data;
}

void Step15Luminous(inout vec4 colour)
{
	// luminous polys seem to behave very differently on step 1.5 hardware
	// when fixed shading is enabled the colour is modulated by the vp ambient + fixed shade value
	// when disabled it appears to be multiplied by 1.5, presumably to allow a higher range
	if(step15Luminous) {
		if(!lightEnabled) {
			if(fixedShading) {
				colour.rgb *= 1.0 + fsFixedShade + lighting[1].y;
			}
			else {
				colour.rgb *= 1.5;
			}
		}
	}
}

float CalcFog()
{
	float z		= -fsViewVertex.z;
	float fog	= fogIntensity * clamp(fogStart + z * fogDensity, 0.0, 1.0);

	return fog;
}

float Sqr(float a)
{
	return a*a;
}

float SqrLength(vec2 a)
{
	return a.x*a.x + a.y*a.y;
}

// Computes spotlight lobe + fog lobe effects
// ------------------------------------------------------------
// Inputs:
//   spotEllipse   - vec4(center.xy, radius.xy)
//   spotRange     - vec2(startZ, extent)
//   viewZ         - fsViewVertex.z
//
// Outputs:
//   lobeEffect    - spotlight intensity
//   lobeFogEffect - spotlight on fog intensity
// ------------------------------------------------------------
void ComputeSpotlight(vec4 spotEllipse, vec2 spotRange, float viewZ,
    out float lobeEffect, 
	out float lobeFogEffect)
{
    // Ellipse falloff
    float ellipse = SqrLength((gl_FragCoord.xy - spotEllipse.xy) / spotEllipse.zw);
    ellipse = 1.0 - ellipse;
    ellipse = max(0.0, ellipse);

    // Spotlight enable
    float enable = step(spotRange.x, -viewZ);

    // Spotlight range falloff
    float range = 0.0;

    if (spotRange.y != 0.0) {
        float absExtent = abs(spotRange.y);

        float d = spotRange.x + absExtent + viewZ;
        d = min(d, 0.0);

        float inv_r = 1.0 / (1.0 + absExtent);

        // inverse-linear falloff
        range = 1.0 / Sqr(d * inv_r - 1.0);
        range *= enable;
    }

    // Final outputs
    lobeEffect    = range * ellipse;
    lobeFogEffect = enable * ellipse;
}

// As the Real3D: everything is drawn in one pass, a translucent pixel only on its
// transparency layer's half of a checkerboard (layer 0 where x+y is even, layer 1
// where it is odd), keeping its alpha. R3DFrameBuffers::Draw() blends it with its
// neighbour, which has what is behind it. Out1 marks the translucent pixels: the
// alpha alone can't tell them from the fog layer behind everything.
uniform sampler2DShadow	shadowMap;			// below: from the sun; above: from straight above, people (left) and the stage (right)
uniform mat4			shadowMat;			// view space -> the map (0-1)
uniform vec3			shadowSun;			// towards the sun, view space
uniform float			shadowStrength;		// 0 = no shadows
uniform mat4			roofMat;			// view space -> the maps from above (0-1)
uniform vec3			roofUp;				// up, view space
uniform vec3			roofShade;			// under a roof the shadows fall straight down: how strong (0 = no such maps), and the metres above a point where a roof begins, on the map; z: 1 = no sun (the opera), straight down in the open too
uniform vec3			paintedShadow;		// surfaces on which the game has painted shadows (R3DEffects::PaintedShadow()): 0 no, 1 gone where ours is drawn, 2 always, 3 not on small steps; the shadow's colours from-to
uniform bool			ovalShadow;			// the game's own shadow of a person: under a roof ours takes its place
uniform float			waterMark;			// 1.0 for a water surface

// 0: open sky, 1: under a roof. Looks a little away from a wall, whose own top is no roof
float Roofed(vec3 pos)
{
	vec3 p = (roofMat * vec4(pos, 1.0)).xyz;
	vec2 edge = abs(p.xy * 2.0 - 1.0);
	if (max(edge.x, edge.y) > 0.97 || p.z <= roofShade.y || p.z >= 1.0) {
		return 0.0;
	}
	float open = 0.0;
	for (int i = 0; i < 4; i++) {
		vec2 uv = p.xy + (vec2(i & 1, i >> 1) - 0.5) * 0.008;		// 0.3 m to each side
		open += textureLod(shadowMap, vec3(uv.x * 0.5 + 0.5, (4.0 + 2.0 * uv.y) / 8.0, p.z - roofShade.y), 0.0);
	}
	return 1.0 - open * 0.25;
}

// Without a sun (the opera, 12/30): 1 on the maps from above, 0 beyond them
float OnRoofMap(vec3 pos)
{
	vec3 p = (roofMat * vec4(pos, 1.0)).xyz;
	vec2 edge = abs(p.xy * 2.0 - 1.0);
	return p.z <= 0.0 || p.z >= 1.0 ? 0.0 : 1.0 - smoothstep(0.92, 0.97, max(edge.x, edge.y));
}

// Is the way to the sun blocked by the stage: 1.0 where it is
float SunBlocked(vec3 p)
{
	float open = 0.0;
	for (int i = 0; i < 4; i++) {
		vec2 uv = clamp(p.xy + (vec2(i & 1, i >> 1) - 0.5) * 0.008, 0.002, 0.998);
		open += textureLod(shadowMap, vec3(uv.x * 0.5, (6.0 + 2.0 * uv.y) / 8.0, p.z - 0.004), 0.0);	// 0.7 m
	}
	return 1.0 - open * 0.25;
}

// 1: the sun doesn't get here - by its angle: a wall keeps it out as a ceiling does, and below a roof's edge it still shines in from
// the side. Without a sun (the opera): below a ceiling
float Indoors(vec3 pos)
{
	if (shadowStrength > 0.0) {
		vec3 p = (shadowMat * vec4(pos, 1.0)).xyz;
		vec2 edge = abs(p.xy * 2.0 - 1.0);
		if (max(edge.x, edge.y) < 0.98 && p.z < 1.0) {
			return SunBlocked(p);
		}
	}
	return Roofed(pos);
}

// The sun doesn't shine through a ceiling: people below one are lit from above, and a little from the viewer's side
vec3 RoofLight(vec3 sun)
{
	if (roofShade.x <= 0.0 || waterMark < 0.1 || waterMark > 0.4) {		// people: 0.2, 0.35
		return sun;
	}
	return normalize(mix(sun, normalize(roofUp + vec3(0.0, 0.0, 0.6)), Indoors(fsViewVertex + roofUp * 0.2)) + vec3(1e-6));
}

// what a person above this point leaves of the light
float DownShadow(vec3 pos)
{
	vec3 p = (roofMat * vec4(pos, 1.0)).xyz;
	vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0));
	float lit = 0.0;
	for (int y = 0; y < 4; y++) {
		for (int x = 0; x < 4; x++) {
			vec2 uv = vec2(p.x * 0.5, (4.0 + 2.0 * p.y) / 8.0) + (vec2(x, y) - 1.5) * 1.2 * texel;
			lit += textureLod(shadowMap, vec3(uv, p.z - 0.0006), 0.0);
		}
	}
	return lit / 16.0;
}

// The shadow of the stage's walls and buildings (0-1). A room is lit by its lamps, so it fades out in the first metres below a roof
float WallShadow(vec3 pos, vec3 normal)
{
	vec3 p = (shadowMat * vec4(pos + normal * 0.12, 1.0)).xyz;
	vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0));
	float lit = 0.0;
	for (int i = 0; i < 16; i++) {
		vec2 uv = clamp(p.xy, 0.01, 0.99);
		lit += textureLod(shadowMap, vec3(vec2(uv.x * 0.5, (6.0 + 2.0 * uv.y) / 8.0) + (vec2(i & 3, i >> 2) - 1.5) * 1.5 * texel, p.z - 0.0008), 0.0);
	}
	if (lit > 15.99) {
		return 0.0;
	}
	float roofed = 0.0;
	if (roofShade.x > 0.0) {
		vec3 side = normalize(cross(roofUp, abs(roofUp.x) < 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 0.0, 1.0)));
		vec3 other = cross(roofUp, side);
		for (int i = 0; i < 8; i++) {
			float a = float(i) * 0.7854;
			roofed += Roofed(pos + roofUp * 0.2 + (side * cos(a) + other * sin(a)) * (i % 2 == 0 ? 4.0 : 2.0));
		}
	}
	return (1.0 - lit / 16.0) * clamp(2.0 - roofed * 0.25, 0.0, 1.0);
}

// Without a sun: what the stage (eaves, a bridge, an arch) keeps out from straight above (0-1). Fades out in a room as WallShadow()
float StageDownShadow(vec3 pos)
{
	vec3 p = (roofMat * vec4(pos, 1.0)).xyz;
	if (p.z <= roofShade.y || p.z >= 1.0) {
		return 0.0;
	}
	float lit = 0.0;
	for (int i = 0; i < 16; i++) {
		vec2 uv = clamp(p.xy + (vec2(i & 3, i >> 2) - 1.5) * 0.0015, 0.001, 0.999);		// 0.1 m apart
		lit += textureLod(shadowMap, vec3(uv.x * 0.5 + 0.5, (4.0 + 2.0 * uv.y) / 8.0, p.z - roofShade.y), 0.0);
	}
	if (lit > 15.99) {
		return 0.0;
	}
	float roofed = 0.0;
	vec3 side = normalize(cross(roofUp, abs(roofUp.x) < 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 0.0, 1.0)));
	vec3 other = cross(roofUp, side);
	for (int i = 0; i < 8; i++) {
		float a = float(i) * 0.7854;
		roofed += Roofed(pos + roofUp * 0.2 + (side * cos(a) + other * sin(a)) * (i % 2 == 0 ? 4.0 : 2.0));
	}
	return (1.0 - lit / 16.0) * clamp(2.0 - roofed * 0.25, 0.0, 1.0);
}

// A building's shadow against a person's: the sky still lights it (12/29, was as dark)
const float WALL_SHADE = 0.65;

// How much of the light is left at this pixel (R3DEffects.h): 1.0, or less where something is between it and the sun
// A building's shadow that the game has painted on the ground, as polygons in a darker colour (12/30): back to the sunlit colour (the
// factor for it) where WallShadow() draws ours. Beyond the map and under a roof it stays
float PaintedShadow(float colour, bool small)
{
	if (paintedShadow.x < 0.5 || colour < paintedShadow.y || colour > paintedShadow.z) {
		return 1.0;
	}
	if (paintedShadow.x > 1.5) {
		return paintedShadow.x > 2.5 && small ? 1.0 : 1.0 / colour;
	}
	if (shadowStrength <= 0.0) {
		return 1.0;
	}
	vec3 p = (shadowMat * vec4(fsViewVertex, 1.0)).xyz;
	vec2 edge = abs(p.xy * 2.0 - 1.0);
	float ours = 1.0 - smoothstep(0.85, 0.98, max(edge.x, edge.y));
	if (ours <= 0.0 || p.z >= 1.0) {
		return 1.0;
	}
	if (roofShade.x > 0.0) {
		vec3 side = normalize(cross(roofUp, abs(roofUp.x) < 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 0.0, 1.0)));
		vec3 other = cross(roofUp, side);
		float roofed = 0.0;
		for (int i = 0; i < 8; i++) {
			float a = float(i) * 0.7854;
			roofed += Roofed(fsViewVertex + roofUp * 0.2 + (side * cos(a) + other * sin(a)) * (i % 2 == 0 ? 4.0 : 2.0));
		}
		ours *= clamp(2.0 - roofed * 0.25, 0.0, 1.0);
	}
	return mix(1.0, 1.0 / max(colour, 0.5), ours);
}

float SunShadow(vec3 normal, float alpha)
{
	if (ovalShadow) {
		if (roofShade.x > 0.0 && (roofShade.z > 0.5 ? OnRoofMap(fsViewVertex) : Roofed(fsViewVertex + roofUp * 0.2)) > 0.5) {
			discard;
		}
		return 1.0;
	}
	if ((shadowStrength <= 0.0 && roofShade.x <= 0.0) || alpha < 0.999) {
		return 1.0;
	}
	float len = length(normal);
	if (len < 1e-12) {
		return 1.0;
	}
	normal /= len;
	if (dot(normal, fsViewVertex) > 0.0) {
		normal = -normal;							// towards the viewer
	}
	vec3 smoothNormal = normal;
	bool rounded = false;
	if (lightEnabled && !fixedShading) {			// a round body: by its smooth normals, or its polygons would show
		smoothNormal = normalize(fsViewNormal + vec3(1e-6));
		rounded = abs(dot(normal, smoothNormal)) < 0.995;	// (a flat floor stays as it is: the low sun of dawn throws a full shadow on it)
	}

	bool person = waterMark > 0.1 && waterMark < 0.4;				// 0.2, 0.35

	// no sun: people and the stage, all from straight above, under a roof and in the open
	if (roofShade.x > 0.0 && roofShade.z > 0.5) {
		float inside = OnRoofMap(fsViewVertex);
		float down = smoothstep(0.1, 0.5, dot(normal, roofUp));
		if (rounded) {
			down = smoothstep(-0.05, 0.1, dot(normal, roofUp)) * smoothstep(0.1, 0.6, dot(smoothNormal, roofUp));
		}
		float wallDown = person ? 1.0 : down;
		if (inside <= 0.0 || wallDown <= 0.0) {
			return 1.0;
		}
		float wall = StageDownShadow(fsViewVertex + normal * 0.12);
		float people = down > 0.0 ? down * (1.0 - DownShadow(fsViewVertex + normal * 0.03)) : 0.0;
		return 1.0 - roofShade.x * inside * max(WALL_SHADE * wallDown * wall, mix(1.0, WALL_SHADE, wall) * people);
	}

	// under a roof: from straight above
	float open = 1.0, left = 1.0;
	if (roofShade.x > 0.0) {
		float roofed = Indoors(fsViewVertex + normal * 0.5);
		if (roofed > 0.0) {
			open = 1.0 - roofed;
			float down = smoothstep(0.1, 0.5, dot(normal, roofUp));
			if (rounded) {
				down = smoothstep(-0.05, 0.1, dot(normal, roofUp)) * smoothstep(0.1, 0.6, dot(smoothNormal, roofUp));
			}
			if (down > 0.0) {
				left = 1.0 - roofShade.x * roofed * down * (1.0 - DownShadow(fsViewVertex + normal * 0.03));
			}
		}
	}
	if (shadowStrength <= 0.0) {
		return left;
	}

	float facing = smoothstep(0.04, 0.25, dot(normal, shadowSun));	// a side turned away from the sun is already shaded
	if (rounded) {
		facing = smoothstep(-0.05, 0.1, dot(normal, shadowSun)) * smoothstep(0.1, 0.5, dot(smoothNormal, shadowSun));
	}
	float wallFacing = person ? 1.0 : facing;						// in a wall's shadow a body is darker all round, whichever side is seen
	if (wallFacing <= 0.0) {
		return left;
	}
	vec3 p = (shadowMat * vec4(fsViewVertex + normal * 0.03, 1.0)).xyz;
	vec2 edge = abs(p.xy * 2.0 - 1.0);
	float inside = 1.0 - smoothstep(0.85, 0.98, max(edge.x, edge.y));
	if (inside <= 0.0 || p.z >= 1.0) {
		return left;
	}
	float wall = WallShadow(fsViewVertex, normal);
	if (open <= 0.0) {
		return left * (1.0 - shadowStrength * WALL_SHADE * wallFacing * inside * wall);
	}
	vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0));
	float lit = 0.0;
	for (int y = 0; y < 4; y++) {
		for (int x = 0; x < 4; x++) {
			lit += textureLod(shadowMap, vec3(vec2(p.x, p.y * 0.5) + (vec2(x, y) - 1.5) * 1.5 * texel, p.z - 0.0002), 0.0);
		}
	}
	return left * (1.0 - shadowStrength * inside * max(WALL_SHADE * wallFacing * wall, mix(1.0, WALL_SHADE, wall) * facing * open * (1.0 - lit / 16.0)));
}

float Heat(vec3 c) { return smoothstep(0.35, 0.9, c.r) * mix(0.3, 1.0, smoothstep(0.1, 0.45, c.g)) * smoothstep(0.1, 0.4, c.r - c.b); }		// hell's cauldron

void WriteOutputs(vec4 colour)
{
	float mark = waterMark;
	if (waterMark > 0.65 && waterMark < 0.75) {		// a first aid box, a special stock: they shine
		colour.rgb = min(colour.rgb * 1.35 + 0.06, vec3(1.0));
	}
	else if (waterMark > 0.55 && waterMark < 0.65) {	// hell's cauldron: what is hot glows
		float heat = Heat(colour.rgb);
		mark = 0.56 + 0.08 * heat;					// the hotter, the less of its own light falls back on it (R3DEffects)
		colour.rgb = min(colour.rgb * (vec3(1.0) + vec3(0.75, 0.3, 0.15) * heat) + vec3(0.10, 0.02, 0.02) * heat, vec3(1.0));
	}
	bool translucent = colour.a < 0.999;
	if(translucent) {
		int slot = (int(gl_FragCoord.x) + int(gl_FragCoord.y)) & 1;
		if(slot != (transLayer ? 1 : 0)) {
			discard;
		}
	}
	else {
		colour.a = 1.0;
	}
	out0 = colour;
	out1 = vec4(translucent ? 1.0 : 0.0, 0.0, 0.0, mark);	// gb: the edge (quads, EdgeInfo()), a: water (R3DEffects.h)
}

)glsl";
