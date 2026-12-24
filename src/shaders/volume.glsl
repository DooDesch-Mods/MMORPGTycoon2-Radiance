// The coarse 3D scene around the view: every cell holds the light that leaves it (rgb, times a) and how solid it is (a).
uniform sampler3D volumeMap;
uniform sampler2D heightMap;

const vec3 cells = vec3(128.0, 64.0, 128.0);

float ground(vec2 xz) { return textureLod(heightMap, (xz + terrain.y) * terrain.x, 0.0).r; }
// box: xz corner and cell size. The height follows the ground in the middle of the box.
vec3 volumeCorner(vec4 box) {
	if (terrain.w < 0.5) return box.xyz;
	float snap = box.w * 4.0, middle = max(ground(box.xz + cells.xz * 0.5 * box.w), 0.0);
	return vec3(box.x, floor((middle - 20.0 * box.w) / snap) * snap, box.z);
}
// 1 well inside of the box, 0 at its border and outside.
float volumeFade(vec3 at) {
	vec3 edge = min(at, 1.0 - at) * cells;
	return saturate(min(edge.x, min(edge.y, edge.z)) / 6.0 - 0.15);
}

// Follows a widening ray through the scene. rgb: light it meets, a: how much of it is blocked.
vec4 cone(vec3 corner, vec3 from, vec3 dir, float width, float start, int steps) {
	vec4 sum = vec4(0.0);
	float t = start;
	for (int i = 0; i < steps && sum.a < 0.97; i++) {
		float wide = max(volume.w, t * width);
		vec3 at = (from + dir * t - corner) / (volume.w * cells);
		float inside = volumeFade(at);
		if (inside <= 0.0) break;
		sum += textureLod(volumeMap, at, log2(wide / volume.w)) * inside * (1.0 - sum.a);
		t += wide * 0.85;
	}
	return sum;
}
