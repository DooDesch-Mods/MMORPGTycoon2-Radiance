// Half size: what water mirrors. First the picture itself, then the coarse scene, then the sky.
in vec2 uv;
layout(location = 0) out vec4 result;  // rgb: light, a: 1 on water
uniform sampler2D lightMap;
uniform sampler2D surfaceMap;
uniform sampler2D sceneNormal;

float hash(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float valueNoise(vec2 p) {
	vec2 i = floor(p), f = fract(p);
	f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
	return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}
vec3 skyLight(vec3 dir, vec3 from) {
	float up = saturate(dir.y);
	vec3 sky = mix(vec3(1.05, 1.15, 1.25), vec3(0.20, 0.48, 1.05), pow(up, 0.55));
	vec2 at = (from.xz + dir.xz / max(up, 0.12) * 900.0) / 900.0 + shadowInfo.y * vec2(0.011, 0.006);
	at += vec2(valueNoise(at * 1.3 + 3.1), valueNoise(at * 1.3 + 17.7)) * 0.7;
	float cloud = valueNoise(at) * 0.65 + valueNoise(at * 2.3 + 4.1) * 0.25 + valueNoise(at * 4.9 + 8.7) * 0.1;
	sky = mix(sky, vec3(1.35, 1.35, 1.38), 0.7 * smoothstep(0.42, 0.85, cloud) * smoothstep(0.05, 0.3, up));
	return sky + vec3(9.0, 7.5, 5.0) * pow(saturate(dot(dir, mat3(viewInverse) * sun.xyz)), 350.0);
}

void main() {
	result = vec4(0.0);
	ivec2 pixel = ivec2(gl_FragCoord.xy);
	// world_shaders.h marks water with a longer normal.
	vec3 stored = texelFetch(sceneNormal, min(pixel * 2, ivec2(full.xy) - 1), 0).rgb * 2.0 - 1.0;
	if (length(stored) < 1.2 || reflections.x <= 0.0) return;
	float z = texelFetch(lightMap, pixel, 0).a;
	vec3 p = viewPosition(uv, z), dir = reflect(normalize(p), normalize(stored));
	vec3 world = (viewInverse * vec4(p, 1.0)).xyz, worldDir = mat3(viewInverse) * dir;
	worldDir.y = max(worldDir.y, 0.02);

	float t = z * 0.006, before = 0.0, hit = 0.0;
	vec2 at = uv;
	for (int i = 0; i < 26; i++) {
		vec3 q = p + dir * t;
		if (q.z <= lens.z) break;
		at = q.xy / (q.z * lens.xy) * 0.5 + 0.5;
		if (any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) break;
		float gap = q.z - texelFetch(lightMap, ivec2(at * small_.xy), 0).a;
		if (gap > z * 0.0008 && gap < (t - before) * 1.6 + z * 0.006) { hit = 1.0; break; }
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
	}
	if (hit < 1.0) {
		vec4 far = vec4(0.0);
		if (volume.w > 0.0) far = cone(volumeCorner(volume), world + vec3(0.0, volume.w, 0.0), worldDir, 0.12, volume.w * 1.5, 26);
		mirrored = mix(far.rgb + skyLight(worldDir, world) * (1.0 - far.a), mirrored, hit);
	}
	result = vec4(mirrored, 1.0);
}
