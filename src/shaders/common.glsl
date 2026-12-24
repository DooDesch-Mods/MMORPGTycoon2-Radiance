#version 330 core
// View space of the game: x right, y up, z forward. A view position is (ndc * lens.xy, 1) * depth.
layout(std140) uniform RadianceFrame {
	mat4 view;           // world to view
	mat4 viewInverse;
	mat4 previous;       // world to clip, last frame
	mat4 shadowMatrix[4];
	vec4 cascadeNear;
	vec4 cascadeFar;
	vec4 lens;           // xy: view size at depth 1, zw: near and far
	vec4 full;           // xy: size of the picture, zw: 1 / size
	vec4 small_;         // the same for the light buffers
	vec4 sun;            // direction to the sun in view space, w: shadow depth range
	vec4 sunColor;       // linear, w: 1 when a shadow map exists
	vec4 shadowInfo;     // x: number of shadow cascades, y: seconds, z: cloud shadows
	vec4 fog;            // x: distance fog, y: ground fog, z: ground fog height, w: frame number
	vec4 strength;       // x: bounced light, y: occlusion, z: sun shafts
	vec4 grade;          // x: contrast, y: saturation, z: bloom, w: split toning
	vec4 previousInfo;   // x: 1 when the history is usable, y: world position to sunMap, 0 without that map
	mat4 shadowInverse[4];
	vec4 volume;         // corner and cell size of the coarse scene, w: 0 without it
	vec4 volumeBefore;   // the same for the last picture
	vec4 terrain;        // x: world position to the maps of the terrain, y: offset before, w: 1 when they exist
	vec4 reflections;    // x: water, y: light from the coarse scene, z: rays through it
	vec4 world;          // lighting files of the game, x: soft shadows, y: light from sky and ground, z: sun haze, w: lamps
	vec4 skyTop;         // the mirrored sky, linear, w: cloud cover
	vec4 skyHorizon;     // w: daylight
};

const float PI = 3.14159265;

float saturate(float v) { return clamp(v, 0.0, 1.0); }
vec3 saturate(vec3 v) { return clamp(v, vec3(0.0), vec3(1.0)); }
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

vec3 toLinear(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), greaterThan(c, vec3(0.04045))); }
vec3 toDisplay(vec3 c) { return mix(c * 12.92, 1.055 * pow(max(c, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055, greaterThan(c, vec3(0.0031308))); }

float linearDepth(float d) { return lens.w * lens.z / (lens.w - d * (lens.w - lens.z)); }
vec3 viewPosition(vec2 uv, float z) { return vec3((uv * 2.0 - 1.0) * lens.xy, 1.0) * z; }

// The game stores normal * occlusion radius / 10. Grass and sky store nothing.
bool readNormal(vec3 stored, out vec3 n) {
	n = stored * 2.0 - 1.0;
	float l = length(n);
	n /= max(l, 1e-5);
	return l > 0.03 && dot(stored, stored) > 1e-6;
}

float hash(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float valueNoise(vec2 p) {
	vec2 i = floor(p), f = fract(p);
	f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
	return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}
// Clouds, 0 to 1 with a mean of 0.5. Every octave is turned, so the grid of the noise does not show.
float cloudNoise(vec2 p) {
	const mat2 turn = mat2(0.8, 0.6, -0.6, 0.8);
	p += vec2(valueNoise(p * 1.7 + 3.1), valueNoise(turn * p * 1.7 + 17.7)) * 0.9;
	float sum = 0.0, part = 0.5;
	for (int i = 0; i < 4; i++) { sum += valueNoise(p) * part; p = turn * p * 2.07 + 5.3; part *= 0.5; }
	return sum / 0.9375;
}

float gradientNoise(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
