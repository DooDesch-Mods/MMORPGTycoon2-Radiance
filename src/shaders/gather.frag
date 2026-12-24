// Bounced light and occlusion in screen space with a visibility bitmask (Therrien, Levesque, Gilet 2023).
// Every slice through the hemisphere has 32 sectors. A sample blocks the sectors between its front and its
// back, and brings its light in through the sectors that were still open.
in vec2 uv;
layout(location = 0) out vec4 result;  // rgb: light, a: open part of the hemisphere
layout(location = 1) out vec4 extra;   // r: sunlit air, g: distance
uniform sampler2D lightMap;
uniform sampler2D surfaceMap;
uniform sampler2D shadowMap;

// Light from the coarse scene: a few rays in new directions for every picture.
vec4 around(vec3 p, vec3 n, vec3 corner, float n1, float n2) {
	vec3 from = (viewInverse * vec4(p, 1.0)).xyz, up = mat3(viewInverse) * n;
	vec3 side = normalize(abs(up.y) < 0.9 ? cross(up, vec3(0.0, 1.0, 0.0)) : cross(up, vec3(1.0, 0.0, 0.0))), other = cross(up, side);
	vec4 sum = vec4(0.0);
	int rays = max(int(reflections.z), 2);
	for (int i = 0; i < rays; i++) {
		float u = fract(n1 + float(i) / float(rays)), phi = 2.0 * PI * fract(n2 + float(i) * 0.61803);
		vec3 dir = up * sqrt(1.0 - u * 0.9) + (side * cos(phi) + other * sin(phi)) * sqrt(u * 0.9);
		vec4 s = cone(corner, from + up * volume.w * 1.1, dir, 0.28, volume.w * 0.9, 14);
		sum += vec4(s.rgb, s.a * smoothstep(-0.1, 0.4, dir.y));
	}
	return sum / float(rays);
}

#ifndef SLICES
#define SLICES 2
#define STEPS 6
#define AIR_STEPS 10
#endif

int count(uint v) {
	v = v - ((v >> 1u) & 0x55555555u);
	v = (v & 0x33333333u) + ((v >> 2u) & 0x33333333u);
	return int((((v + (v >> 4u)) & 0x0F0F0F0Fu) * 0x01010101u) >> 24u);
}

uint sectors(vec2 span) {
	uint first = min(uint(span.x * 32.0), 31u);
	uint n = uint(ceil((span.y - span.x) * 32.0));
	return (n >= 32u ? 0xFFFFFFFFu : (1u << n) - 1u) << first;
}

float angle(float c) { // fast acos
	float x = abs(c), r = (-0.156583 * x + PI * 0.5) * sqrt(max(1.0 - x, 0.0));
	return c >= 0.0 ? r : PI - r;
}

// Light that the air scatters towards the camera. The shadow map cuts the shafts.
float air(vec3 p, float noise) {
	if (sunColor.w < 0.5 || strength.z <= 0.0) return 0.0;
	float reach = min(length(p), 900.0), sum = 0.0;
	vec3 dir = normalize(p), eye = viewInverse[3].xyz;
	for (int i = 0; i < AIR_STEPS; i++) {
		float a = float(i) / float(AIR_STEPS), b = float(i + 1) / float(AIR_STEPS);
		a *= a; b *= b;
		float t = mix(a, b, noise) * reach;
		vec3 q = dir * t;
		vec4 w = viewInverse * vec4(q, 1.0);
		float lit = 1.0;
		int cascades = int(shadowInfo.x);
		for (int c = 0; c < cascades; c++) {
			if (q.z < cascadeNear[c] || q.z > cascadeFar[c]) continue;
			vec4 s = shadowMatrix[c] * w;
			if (cascades > 1 && any(greaterThan(abs(s.xy - 0.5), vec2(0.5)))) break;
			vec2 at = cascades > 1 ? s.xy * 0.5 + 0.5 * vec2(c & 1, c >> 1) : s.xy;
			lit = textureLod(shadowMap, at, 0.0).r < 1.0 - s.z - 0.0005 ? 0.0 : 1.0;
			break;
		}
		sum += lit * (b - a);
	}
	return sum * reach / 900.0;
}

void main() {
	ivec2 pixel = ivec2(gl_FragCoord.xy);
	vec4 here = texelFetch(lightMap, pixel, 0);
	float z = here.a;
	bool sky = z >= lens.w * 0.999;
	float frame = mod(fog.w, 64.0);
	float n1 = gradientNoise(gl_FragCoord.xy + 5.588238 * frame);
	float n2 = fract(gradientNoise(gl_FragCoord.yx + 2.0 * 5.588238 * frame) + 0.61803 * frame);

	vec3 p = viewPosition(uv, z);
	extra = vec4(air(p, n2), z, 0.0, 1.0);
	result = vec4(0.0, 0.0, 0.0, 1.0);
	if (sky) return;

	vec3 v = normalize(-p);
	vec3 n = normalize(texelFetch(surfaceMap, pixel, 0).rgb * 2.0 - 1.0);
	p += n * z * 0.0015;

	// The reach grows with distance, so a close-up and an overview both show contact and bounce.
	float reach = clamp(z * 0.32, 4.0, 220.0);
	float radius = reach / (2.0 * lens.y * z) * small_.y;  // in pixels
	float thickness = clamp(z * 0.02, 0.6, 12.0);

	// Close by the picture knows more, farther away the coarse scene does.
	vec3 corner = volumeCorner(volume);
	float inside = volume.w > 0.0 ? volumeFade(((viewInverse * vec4(p, 1.0)).xyz - corner) / (volume.w * cells)) * reflections.y : 0.0;

	vec3 light = vec3(0.0);
	float open = 0.0;
	for (int s = 0; s < SLICES; s++) {
		float phi = (float(s) + n1) * PI / float(SLICES);
		vec2 dir = vec2(cos(phi), sin(phi));
		vec3 along = vec3(dir, 0.0);
		vec3 ortho = along - dot(along, v) * v;
		vec3 axis = normalize(cross(along, v));
		vec3 projected = n - axis * dot(n, axis);
		float len = max(length(projected), 1e-4);
		float tilt = sign(dot(ortho, projected)) * angle(clamp(dot(projected, v) / len, -1.0, 1.0));

		uint blocked = 0u;
		vec3 slice = vec3(0.0);
		for (int side = 0; side < 2; side++) {
			float sgn = side == 0 ? -1.0 : 1.0;
			for (int i = 0; i < STEPS; i++) {
				float t = (float(i) + n2) / float(STEPS);
				float dist = max(t * t * radius, float(i) + 1.0);
				vec2 at = uv + dir * sgn * dist * small_.zw;
				if (any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) break;
				float lod = clamp(log2(dist) - 3.0, 0.0, 4.0);
				vec4 there = textureLod(lightMap, at, lod);
				float depth = texelFetch(lightMap, ivec2(at * small_.xy), 0).a;
				if (depth >= lens.w * 0.999) continue;
				vec3 q = viewPosition(at, depth);
				vec3 front = q - p, back = front - v * thickness;
				float d = length(front);
				vec3 l = front / max(d, 1e-4);
				vec2 h = vec2(angle(dot(l, v)), angle(dot(normalize(back), v)));
				h = clamp((sgn * h - tilt + PI * 0.5) / PI, 0.0, 1.0);
				h = h.x > h.y ? h.yx : h;
				uint bits = sectors(h);
				uint fresh = bits & ~blocked;
				vec4 other = texelFetch(surfaceMap, ivec2(at * small_.xy), 0);
				if (fresh != 0u) {
					vec3 m = other.rgb * 2.0 - 1.0;
					float facing = saturate(dot(n, l)) * saturate(dot(m, -l) * 0.8 + 0.2);
					// Grass and effects light others only where they glow.
					if (other.a < 0.5) facing = saturate(dot(n, l)) * smoothstep(1.5, 2.5, luma(there.rgb));
					facing *= 1.0 - inside * smoothstep(volume.w * 1.5, volume.w * 4.0, d);
					slice += there.rgb * facing * float(count(fresh)) / 32.0;
				}
				// Far blockers fade, otherwise the edge of the reach is visible.
				if (other.a > 0.5 && d < reach * mix(0.6, 1.0, n1)) blocked |= bits;
			}
		}
		light += slice * len;
		open += 1.0 - float(count(blocked)) / 32.0;
	}
	light *= 3.0 / float(SLICES);
	open /= float(SLICES);
	if (inside > 0.0) {
		vec4 far = around(p, n, corner, n1, n2);
		light += far.rgb * inside;
		open *= 1.0 - 0.45 * far.a * inside;
	}
	// A single very bright sample would sparkle.
	light *= 1.0 / (1.0 + luma(light) * 0.35);
	result = vec4(light, open);
}
