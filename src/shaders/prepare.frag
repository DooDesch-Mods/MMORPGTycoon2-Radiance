// Half size: light that leaves each surface, its distance and its normal.
in vec2 uv;
layout(location = 0) out vec4 light;    // rgb: linear light, a: distance
layout(location = 1) out vec4 surface;  // rgb: normal, a: 1 when the game gave one
uniform sampler2D sceneColor;
uniform sampler2D sceneGlow;
uniform sampler2D sceneNormal;
uniform sampler2D sceneDepth;

void main() {
	ivec2 base = ivec2(gl_FragCoord.xy) * 2, last = ivec2(full.xy) - 1;
	// One of the four pixels, alternating near and far, keeps thin objects without mixing two surfaces.
	bool nearest = ((int(gl_FragCoord.x) + int(gl_FragCoord.y)) & 1) == 0;
	ivec2 pick = min(base, last);
	float best = texelFetch(sceneDepth, pick, 0).r;
	vec3 color = vec3(0.0);
	for (int i = 0; i < 4; i++) {
		ivec2 p = min(base + ivec2(i & 1, i >> 1), last);
		float d = texelFetch(sceneDepth, p, 0).r;
		if (nearest ? d < best : d > best) { best = d; pick = p; }
	}
	color = toLinear(texelFetch(sceneColor, pick, 0).rgb);
	vec4 glow = texelFetch(sceneGlow, pick, 0);
	// The game stores tone mapped colors. This brings the bright end back.
	color = color / max(vec3(1.0) - 0.75 * color, vec3(0.1));
	float z = linearDepth(best);
	bool sky = best >= 0.99999;
	vec3 n;
	bool given = readNormal(texelFetch(sceneNormal, pick, 0).rgb, n);
	// Grass and effects store no normal, not even where they are transparent. They count as ground: lit from above.
	if (!given) n = normalize(view[1].xyz);
	light = vec4(sky ? vec3(0.0) : color + glow.rgb * 2.0, sky ? lens.w : z);
	surface = vec4(n * 0.5 + 0.5, given ? 1.0 : 0.0);
}
