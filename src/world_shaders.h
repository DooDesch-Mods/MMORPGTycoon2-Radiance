// Changes to the lighting files of the game: soft shadows, light from sky and ground, sun haze, warmer lamps.
// Every change is scaled by RadianceFrame.world. With zeros the game looks as without the mod.
#pragma once
#include "shaders.h"
#include <stdexcept>
#include <string>

namespace radiance::world {
inline void insert(std::string& text, const std::string& anchor, const std::string& before, const std::string& after) {
    const auto at = text.find(anchor);
    if (at == std::string::npos || text.find(anchor, at + 1) != std::string::npos)
        throw std::runtime_error("The game's lighting file has another structure, missing: " + anchor);
    text.insert(at + anchor.size(), after);
    text.insert(at, before);
}

// The same block as in the light passes, with an instance name that cannot meet a name of the game.
inline std::string block() {
    const auto& common = shaders::common_glsl;
    const auto first = common.find("layout(std140)"), last = common.find("};", first);
    return "#ifndef RADIANCE_FRAME\n#define RADIANCE_FRAME\n" + common.substr(first, last - first) + "} radiance;\n#endif\n";
}

inline std::string shade(std::string text) {
    insert(text, "#define PI 3.1415926\n", "", block() + R"glsl(
// Surfaces that face up get the light of the sky, surfaces that face down the light of the sunny ground.
vec3 radiance_ambient(vec3 color, vec3 directionalColor, vec3 ambientColor, vec3 N)
{
	float up = smoothstep(-0.9, 0.9, dot(N, worldToView[1].xyz));
	vec3 sky = ambientColor * vec3(1.02, 1.10, 1.26);
	vec3 ground = ambientColor * vec3(0.62, 0.58, 0.52) + directionalColor * vec3(0.105, 0.090, 0.055);
	return color * mix(ground, sky, up);
}
)glsl");
    insert(text, "\tvec3 result = ambient_brdf(color, ambientColor);\n", "", R"glsl(#ifndef NONWORLD
	result = mix(result, radiance_ambient(color, directionalColor, ambientColor, N), radiance.world.y);
#endif
)glsl");
    insert(text, "\t\td = saturate(1.f - (d / radiusSq));\n", "",
        "\t\td = mix(d, d * d * 2.4, radiance.world.w);\n");
    insert(text, "\tsRGB2Linear(linFogColor);\n", "", R"glsl(#ifndef NONWORLD
	// Haze glows around the sun.
	linFogColor += (directionalColor / max(max(directionalColor.r, max(directionalColor.g, directionalColor.b)), 1.0))
		* pow(max(dot(-V, L), 0.0), 5.0) * 0.22 * radiance.world.z;
#endif
)glsl");
    return text;
}

// Puts a changed lighting file in place of its include line. The game keeps the include files it read before mods load.
inline bool place(std::string& text, const std::string& name, const std::string& content) {
    const std::string line = "\n#include \"" + name + "\"";
    const auto at = text.find(line);
    if (at == std::string::npos) return false;
    text.replace(at, line.size(), "\n" + content + "\n");
    return true;
}

// Marks water with long normals, so that the light passes find it. Those of grass reach a length of about 1.7.
inline std::string water(std::string text) {
    insert(text, "\tvec3 mungedN = 0.5 * ((10.0/10.0 * N) + vec3(1.0));\n", "", "#ifdef LIT\n\tif (radiance.reflections.x > 0.0) mungedN = 0.5 * (4.0 * N + vec3(1.0));\n#endif\n");
    return text;
}
// The shadow pass draws objects without colors. This adds paint and glow, so the light knows what the sun sees.
// Only materials that always glow count. The switch "glow" of the others belongs to the picture and can hold any value here.
inline std::string sun_view(std::string text) {
    const auto start = text.find("#ifdef DEPTHONLY"), end = text.find("return;", start);
    if (start == std::string::npos || end == std::string::npos || end - start > 400)
        throw std::runtime_error("The game's shader has another shadow variant");
    const auto body = text.find("void main(");
    const bool colored = body < start && text.find("vec4 color", body) < start;
    const std::string paint = colored ? "color.rgb" : "frontColor.rgb";
    const bool shines = text.find("float nowGlow = 0.2;") != std::string::npos;
    const std::string glow = shines ? paint + " * 0.2" : "vec3(0.0)";
    text.insert(end, "fragColor[0] = vec4(" + paint + ", 1.0);\n\t\tfragColor[1] = vec4(" + glow + ", 1.0);\n\t\t");
    return text;
}

inline std::string shadow(std::string text) {
    insert(text, "float calculate_shadow_illumination( vec4 worldPosition, float NdL )\n", block() + R"glsl(
// A shadow is sharp where the object touches the ground and gets softer with the distance to it.
// at: position and depth in the shadow map after the bias, tile: borders of its cascade, unit: map size of one world unit
// The unit is measured along both sides of the map. An axis of the world would look shortened when it points to the sun.
float radiance_shadow(vec3 at, vec4 tile, vec2 unit, float slope, float bias)
{
	float turn = InterleavedGradientNoise(gl_FragCoord.xy) * 6.2831853;
	vec2 texel = 1.0 / vec2(textureSize(shadowTexture, 0));
	// Below this radius the edge would show the single points of the map.
	vec2 least = 0.75 * texel;
	// Ground falls away on the way of the light. A sample beside the center needs that distance on top, or lit ground shadows itself.
	// The bias of the game already holds a part of it. In low sun, more than needed would swallow the shadows of characters.
	float perUnit = min(slope, 8.0) / max(shadowDepthRange, 1.0);
	float grain = 0.7 * max(texel.x / unit.x, texel.y / unit.y);
	float sum = 0.0, blockers = 0.0;
	for (int i = 0; i < 12; i++)
	{
		// Most samples lie near the center. Spread evenly they would miss a character or a fence post in some pixels.
		vec2 o = VogelDiskSample(i, 12, turn);
		o *= length(o) * max(1.8 * unit, least);
		float d = texture(shadowTexture, clamp(at.xy + o, tile.xy, tile.zw)).r;
		if (d < at.z - max((length(o / unit) + grain) * perUnit - bias, 0.0)) { sum += at.z - d; blockers += 1.0; }
	}
	if (blockers == 0.0) return 1.0;
	vec2 radius = max(clamp(sum / blockers * shadowDepthRange * 0.045, 0.14, 1.8) * unit, least);
	float hit = 0.0;
	for (int i = 0; i < 16; i++)
	{
		vec2 o = VogelDiskSample(i, 16, turn) * radius;
		float d = texture(shadowTexture, clamp(at.xy + o, tile.xy, tile.zw)).r;
		if (d < at.z - max((length(o / unit) + grain) * perUnit - bias, 0.0)) hit += 1.0 / 16.0;
	}
	return 1.0 - hit;
}

)glsl", "");
    insert(text, "\t\t\tvec3 c_offsets[9];\n", R"glsl(			if (radiance.world.x > 0.0)
			{
				if (NdL <= 0.0) return illuminated;
				vec2 corner = cascades ? floor(shadowCoord.xy * 2.0) * 0.5 : vec2(0.0);
				vec4 tile = vec4(corner + 0.0005, corner + (cascades ? 0.4995 : 0.9995));
				mat4 toMap = worldToLight[0];
				if (cascades)
				{
					vec4 which = getCascadeWeights(viewPosition.z, cascadeNear, cascadeFar);
					toMap = worldToLight[0] * which.x + worldToLight[1] * which.y + worldToLight[2] * which.z + worldToLight[3] * which.w;
				}
				vec2 unit = vec2(length(vec3(toMap[0].x, toMap[1].x, toMap[2].x)), length(vec3(toMap[0].y, toMap[1].y, toMap[2].y)));
				unit = max(unit * (cascades ? 0.5 : 1.0), vec2(1e-6));
				return illuminated * radiance_shadow(shadowCoordinateWdivide.xyz, tile, unit, biasSlopeAmt, bias);
			}
)glsl", "");
    return text;
}

// Makes the changes that a whole shader text of the game lacks and names them. The answer is empty when nothing is missing.
inline std::string complete(std::string& text) {
    constexpr auto none = std::string::npos;
    std::string added;
    const auto start = text.find("#ifdef DEPTHONLY"), end = start == none ? none : text.find("return;", start);
    // A shadow variant that writes its second output itself needs no change.
    if (end != none && text.substr(start, end - start).find("fragColor[1]") == none) { text = sun_view(text); added += " sun view"; }
    if (text.find("mungedN = 0.5 * ((10.0/10.0 * N)") != none && text.find("mungedN = 0.5 * (4.0 * N") == none) { text = water(text); added += " water"; }
    // The big letters of the title use the lighting without shadows and stay as they are.
    if (text.find("float calculate_shadow_illumination(") != none) {
        if (text.find("vec3 ambient_brdf(") != none && text.find("radiance_ambient(") == none) { text = shade(text); added += " light"; }
        if (text.find("radiance_shadow(") == none) { text = shadow(text); added += " shadows"; }
    }
    return added;
}
}
