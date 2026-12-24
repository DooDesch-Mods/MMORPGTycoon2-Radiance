// Averages the noisy light over the last pictures. A point that was hidden or changed starts again.
in vec2 uv;
layout(location = 0) out vec4 result;
layout(location = 1) out vec4 extra;    // r: sunlit air, g: distance, b: number of averaged pictures / 32
uniform sampler2D nowLight;
uniform sampler2D nowExtra;
uniform sampler2D oldLight;
uniform sampler2D oldExtra;

void main() {
	ivec2 pixel = ivec2(gl_FragCoord.xy), last = ivec2(small_.xy) - 1;
	vec4 light = texelFetch(nowLight, pixel, 0);
	vec4 info = texelFetch(nowExtra, pixel, 0);
	result = light;
	extra = vec4(info.rg, 1.0 / 32.0, 1.0);
	if (previousInfo.x < 0.5) return;

	vec4 clip = previous * (viewInverse * vec4(viewPosition(uv, info.g), 1.0));
	vec2 at = clip.xy / clip.w * 0.5 + 0.5;
	if (clip.w <= 0.0 || any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) return;
	vec4 before = texture(oldExtra, at);
	float z = clip.w;
	if (abs(before.g - z) > z * 0.04 + 0.2) return;

	vec4 low = light, high = light, sum = light, square = light * light;
	vec2 airSum = vec2(info.r, info.r * info.r);
	for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
		if (x == 0 && y == 0) continue;
		ivec2 q = clamp(pixel + ivec2(x, y) * 2, ivec2(0), last);
		vec4 c = texelFetch(nowLight, q, 0);
		sum += c; square += c * c;
		float a = texelFetch(nowExtra, q, 0).r;
		airSum += vec2(a, a * a);
	}
	vec4 mean = sum / 9.0, deviation = sqrt(max(square / 9.0 - mean * mean, vec4(0.0)));
	vec4 old = clamp(texture(oldLight, at), mean - deviation * 1.6 - 0.02, mean + deviation * 1.6 + 0.02);
	float airMean = airSum.x / 9.0, airDeviation = sqrt(max(airSum.y / 9.0 - airMean * airMean, 0.0));
	float oldAir = clamp(before.r, airMean - airDeviation * 1.6 - 0.005, airMean + airDeviation * 1.6 + 0.005);

	float n = min(before.b * 32.0 + 1.0, 20.0);
	result = mix(old, light, 1.0 / n);
	extra = vec4(mix(oldAir, info.r, 1.0 / n), info.g, n / 32.0, 1.0);
}
