// Builds the scene of this picture: objects from the new points and the last picture, terrain from the maps of the world.
flat in int layer;
out vec4 result;
uniform sampler3D freshMap;     // sums of light, a: number of points
uniform sampler2D terrainPaint;
uniform sampler2D terrainNormal;
uniform sampler2D terrainTint;

void main() {
	ivec3 cell = ivec3(gl_FragCoord.xy, layer);
	vec3 world = volumeCorner(volume) + (vec3(cell) + 0.5) * volume.w;

	vec4 before = vec4(0.0);
	if (volumeBefore.w > 0.0) {
		vec3 at = (world - volumeCorner(volumeBefore)) / (volumeBefore.w * cells);
		if (all(greaterThan(at, vec3(0.0))) && all(lessThan(at, vec3(1.0)))) before = textureLod(volumeMap, at, 0.0);
	}
	vec4 fresh = texelFetch(freshMap, cell, 0);
	float solid = saturate(fresh.a / 2.0);
	vec4 now = vec4(fresh.rgb / max(fresh.a, 1.0), 1.0) * solid;
	// Cells without new points fade, so what moved away leaves the scene.
	result = volumeBefore.w > 0.0 ? mix(before, now, fresh.a > 0.0 ? 0.2 : 0.06) : now;

	if (terrain.w < 0.5) return;
	float land = ground(world.xz), top = max(land, 0.0);
	float cover = saturate((top - world.y) / volume.w + 0.5);
	if (cover <= 0.0) return;
	// Deep inside the ground nothing is visible, it only has to block.
	if (top - world.y > volume.w * 2.5) { result = vec4(0.0, 0.0, 0.0, 1.0); return; }
	vec3 surface = vec3(world.x, top, world.z), normal = vec3(0.0, 1.0, 0.0), paint = vec3(0.02, 0.19, 0.27);
	if (land > 0.0) {
		vec2 at = (world.xz + terrain.y) * terrain.x;
		vec4 tint = textureLod(terrainTint, at, 0.0);
		paint = toLinear(mix(textureLod(terrainPaint, at, 0.0).rgb, tint.rgb, tint.a));
		normal = normalize(textureLod(terrainNormal, at, 0.0).rgb * 2.0 - 1.0);
	}
	vec3 sunWorld = mat3(viewInverse) * sun.xyz;
	float facing = max(dot(normal, sunWorld), 0.0);
	if (facing > 0.0) facing *= sunlit(surface + normal * volume.w * 0.25);
	vec3 light = lit(paint, surface, facing, bounceBefore(surface, normal));
	// The picture knows roads and small shadows better than the maps.
	if (fresh.a >= 2.0) light = mix(light, fresh.rgb / fresh.a, 0.5);
	result = mix(result, vec4(light, 1.0), cover);
}
