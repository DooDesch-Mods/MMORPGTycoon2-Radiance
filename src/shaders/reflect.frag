// Half size: what water mirrors. First the picture itself, then the coarse scene, then the sky.
in vec2 uv;
layout(location = 0) out vec4 result;  // rgb: light, a: 1 on water
uniform sampler2D lightMap;
uniform sampler2D surfaceMap;
uniform sampler2D sceneNormal;

vec3 skyLight(vec3 dir, vec3 from) {
	float up = saturate(dir.y);
	vec3 sky = mix(skyHorizon.rgb, skyTop.rgb, pow(up, 0.55));
	vec2 at = (from.xz + dir.xz / max(up, 0.12) * 900.0) / 900.0 + shadowInfo.y * vec2(0.011, 0.006);
	float cloud = cloudNoise(at);
	float clear = 0.75 - 0.66 * skyTop.w;
	sky = mix(sky, vec3(dot(skyHorizon.rgb, vec3(0.39))), 0.7 * smoothstep(clear, clear + 0.43, cloud) * smoothstep(0.05, 0.3, up));
	return sky + vec3(9.0, 7.5, 5.0) * skyHorizon.w * pow(saturate(dot(dir, mat3(viewInverse) * sun.xyz)), 350.0);
}

void main() {
	result = vec4(0.0);
	ivec2 pixel = ivec2(gl_FragCoord.xy);
	// Normals longer than 3 mark water and wet ground, see combine.frag.
	vec3 stored = texelFetch(sceneNormal, min(pixel * 2, ivec2(full.xy) - 1), 0).rgb * 2.0 - 1.0;
	if (length(stored) < 3.0 || reflections.x <= 0.0) return;
	float z = texelFetch(lightMap, pixel, 0).a;
	vec3 p = viewPosition(uv, z), world = (viewInverse * vec4(p, 1.0)).xyz;
	vec3 worldDir = mat3(viewInverse) * reflect(normalize(p), normalize(stored));
	// Steep waves would send the ray into the water.
	worldDir.y = max(worldDir.y, 0.02);
	worldDir = normalize(worldDir);
	vec3 dir = mat3(view) * worldDir, up = view[1].xyz;

	float t = z * 0.006, before = 0.0, hit = 0.0, below = 0.0;
	vec2 at = uv;
	for (int i = 0; i < 26; i++) {
		vec3 q = p + dir * t;
		if (q.z <= lens.z) break;
		at = q.xy / (q.z * lens.xy) * 0.5 + 0.5;
		if (any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) break;
		float depth = texelFetch(lightMap, ivec2(at * small_.xy), 0).a, gap = q.z - depth;
		// What water mirrors stands above it. Far away one pixel spans many meters of water, which the ray would hit otherwise.
		if (gap > 0.0 && dot(viewPosition(at, depth) - p, up) > depth * 0.003) {
			if (gap > z * 0.0008 && gap < (t - before) * 1.6 + z * 0.006) { hit = 1.0; break; }
			below = 1.0;
		}
		before = t;
		t *= 1.17;
	}
	vec3 mirrored = vec3(0.0);
	if (hit > 0.0) {
		float low = before, high = t;
		for (int i = 0; i < 5; i++) {
			float middle = (low + high) * 0.5;
			vec3 q = p + dir * middle;
			at = q.xy / (q.z * lens.xy) * 0.5 + 0.5;
			if (q.z > texelFetch(lightMap, ivec2(at * small_.xy), 0).a) high = middle; else low = middle;
		}
		vec2 edge = min(at, 1.0 - at);
		hit = saturate(min(edge.x, edge.y) * 12.0);
		mirrored = textureLod(lightMap, at, 0.5).rgb;
		// From below, water sees the other side of what the picture shows. That side is not in the picture, it lies in the shade.
		vec3 there = texelFetch(surfaceMap, ivec2(at * small_.xy), 0).rgb * 2.0 - 1.0;
		float behind = smoothstep(-0.1, 0.25, dot(there, dir));
		mirrored = mix(mirrored, textureLod(lightMap, at, 5.0).rgb * 0.3, behind);
	}
	if (hit < 1.0) {
		vec4 far = vec4(0.0);
		if (volume.w > 0.0) far = cone(volumeCorner(volume), world + vec3(0.0, volume.w, 0.0), worldDir, 0.12, volume.w * 1.5, 26);
		// The coarse scene knows the light on the visible side only, and this ray passed behind it.
		far.rgb *= mix(1.0, 0.3, below);
		mirrored = mix(far.rgb + skyLight(worldDir, world) * (1.0 - far.a), mirrored, hit);
	}
	result = vec4(mirrored, 1.0);
}
