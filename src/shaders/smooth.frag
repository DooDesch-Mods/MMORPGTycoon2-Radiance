// Blurs the light along a surface, not across edges. Runs with a growing step.
in vec2 uv;
layout(location = 0) out vec4 result;
layout(location = 1) out vec4 extra;
uniform sampler2D lightMap;
uniform sampler2D extraMap;
uniform sampler2D surfaceMap;
uniform int stride;

void main() {
	ivec2 pixel = ivec2(gl_FragCoord.xy), last = ivec2(small_.xy) - 1;
	vec4 sum = texelFetch(lightMap, pixel, 0);
	vec4 info = texelFetch(extraMap, pixel, 0);
	extra = info;
	vec3 n = texelFetch(surfaceMap, pixel, 0).rgb * 2.0 - 1.0;
	float z = info.g;
	vec3 p = viewPosition(uv, z);
	float total = 1.0, airSum = info.r, airTotal = 1.0;
	// Few averaged pictures need a wider blur.
	float loose = mix(4.0, 1.0, saturate(info.b * 4.0));
	for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
		if (x == 0 && y == 0) continue;
		ivec2 q = pixel + ivec2(x, y) * stride;
		if (any(lessThan(q, ivec2(0))) || any(greaterThan(q, last))) continue;
		vec4 other = texelFetch(extraMap, q, 0);
		vec3 m = texelFetch(surfaceMap, q, 0).rgb * 2.0 - 1.0;
		vec3 r = viewPosition((vec2(q) + 0.5) * small_.zw, other.g) - p;
		float w = (x == 0 || y == 0) ? 0.6 : 0.36;
		airSum += other.r * w; airTotal += w;
		w *= exp(-abs(dot(n, r)) / (z * 0.004 * loose + 0.01)) * pow(saturate(dot(n, m)), 8.0);
		sum += texelFetch(lightMap, q, 0) * w;
		total += w;
	}
	result = sum / total;
	extra.r = airSum / airTotal;
}
