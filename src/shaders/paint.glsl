// Light on surfaces that the camera may not see. Needs volume.glsl.
uniform sampler2D shadowMap;
uniform sampler2D sunMap;
uniform sampler2D ambientMap;

// 1 where the sun reaches a point.
float sunlit(vec3 world) {
	if (sunColor.w < 0.5) return 1.0;
	int cascades = int(shadowInfo.x);
	for (int c = 0; c < cascades; c++) {
		vec4 s = shadowMatrix[c] * vec4(world, 1.0);
		if (any(greaterThan(abs(s.xy - 0.5), vec2(0.499)))) continue;
		vec2 at = cascades > 1 ? s.xy * 0.5 + 0.5 * vec2(c & 1, c >> 1) : s.xy;
		return textureLod(shadowMap, at, 0.0).r < 1.0 - s.z - volume.w * 0.6 / max(sun.w, 1.0) ? 0.0 : 1.0;
	}
	return 1.0;
}
// The same light, tone curve and way back as for the picture in prepare.frag. paint is linear.
vec3 lit(vec3 paint, vec3 world, float facing, vec3 bounce) {
	vec3 sunlight = sunColor.rgb, sky = vec3(1.0, 1.0, 1.6);
	if (previousInfo.y > 0.0) {
		sunlight = textureLod(sunMap, world.xz * previousInfo.y, 0.0).rgb;
		if (terrain.w > 0.5) sky = textureLod(ambientMap, world.xz * previousInfo.y, 0.0).rgb;
	}
	vec3 light = paint * (sunlight * facing + sky * 0.8);
	float l = max(luma(light), 1e-4), x = l * 0.25;
	light *= x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14) / l;
	light = min(light, vec3(0.95));
	return light / (1.0 - 0.75 * light) + paint * bounce;
}
// Light that met this point in the last picture, for the second and every further bounce.
vec3 bounceBefore(vec3 world, vec3 normal) {
	if (volumeBefore.w <= 0.0) return vec3(0.0);
	vec3 at = (world + normal * volumeBefore.w * 3.0 - volumeCorner(volumeBefore)) / (volumeBefore.w * cells);
	return textureLod(volumeMap, at, 2.0).rgb * volumeFade(at) * 0.6;
}
