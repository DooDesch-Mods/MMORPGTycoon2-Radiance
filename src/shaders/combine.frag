// Full size: puts bounced light, occlusion, sun shafts, bloom and grading onto the picture of the game.
in vec2 uv;
layout(location = 0) out vec4 result;
uniform sampler2D sceneColor;
uniform sampler2D sceneNormal;
uniform sampler2D sceneDepth;
uniform sampler2D lightMap;
uniform sampler2D extraMap;
uniform sampler2D surfaceMap;
uniform sampler2D reflectMap; // what water mirrors
uniform sampler2D sunMap;     // sun color of every region
uniform sampler2D brightMap;  // the light of prepare.frag with its smaller levels

// A short walk towards the sun finds the small shadows that the shadow map misses.
float contact(vec3 p, vec3 n, float noise) {
	float facing = dot(n, sun.xyz);
	if (strength.w <= 0.0 || facing <= 0.02) return 1.0;
	float reach = clamp(p.z * 0.035, 0.25, 6.0), hit = 0.0;
	p += n * p.z * 0.002;
	for (int i = 0; i < 8; i++) {
		vec3 q = p + sun.xyz * reach * (float(i) + noise) / 8.0;
		vec2 at = q.xy / (q.z * lens.xy) * 0.5 + 0.5;
		if (any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) break;
		float gap = q.z - linearDepth(textureLod(sceneDepth, at, 0.0).r);
		if (gap > p.z * 0.001 && gap < reach * 0.35) { hit = 1.0 - float(i) / 8.0; break; }
	}
	return 1.0 - hit * strength.w * saturate(facing * 4.0);
}

float hash(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float valueNoise(vec2 p) {
	vec2 i = floor(p), f = fract(p);
	f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
	return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}
// Shadow of slow clouds, 0 to 1. The clouds hang high, so a tall roof meets the same cloud as the ground below its shadow.
float clouds(vec3 world, vec3 sunWorld) {
	vec2 at = (world.xz - sunWorld.xz / max(sunWorld.y, 0.2) * world.y) / 620.0 + shadowInfo.y * vec2(0.011, 0.006);
	at += vec2(valueNoise(at * 0.7 + 3.1), valueNoise(at * 0.7 + 17.7)) * 0.8;
	float n = valueNoise(at) * 0.56 + valueNoise(at * 2.1 + 5.3) * 0.28 + valueNoise(at * 4.3 + 9.7) * 0.16;
	return smoothstep(0.50, 0.68, n);
}

// Tent filter over one level, so the coarse levels show no blocks.
vec3 level(vec2 at, float lod) {
	vec2 s = small_.zw * exp2(lod) * 0.75;
	return (textureLod(brightMap, at + s * vec2(-1.0, -0.33), lod).rgb + textureLod(brightMap, at + s * vec2(0.33, -1.0), lod).rgb
		+ textureLod(brightMap, at + s * vec2(1.0, 0.33), lod).rgb + textureLod(brightMap, at + s * vec2(-0.33, 1.0), lod).rgb) * 0.25;
}

void main() {
	ivec2 pixel = ivec2(gl_FragCoord.xy);
	vec4 scene = texelFetch(sceneColor, pixel, 0);
	float raw = texelFetch(sceneDepth, pixel, 0).r, z = linearDepth(raw);
	bool sky = raw >= 0.99999;
	vec3 color = toLinear(scene.rgb);
	vec3 n;
	bool given = readNormal(texelFetch(sceneNormal, pixel, 0).rgb, n);
	vec3 p = viewPosition(uv, z);

	// The four nearest light pixels, weighted by how well they fit this surface.
	vec2 grid = uv * small_.xy - 0.5;
	ivec2 corner = ivec2(floor(grid)), last = ivec2(small_.xy) - 1;
	vec2 f = fract(grid);
	vec4 light = vec4(0.0);
	float total = 0.0, air = 0.0;
	for (int i = 0; i < 4; i++) {
		ivec2 o = ivec2(i & 1, i >> 1), q = clamp(corner + o, ivec2(0), last);
		float w = (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y);
		vec4 info = texelFetch(extraMap, q, 0);
		air += info.r * w;
		w = (w + 0.02) * (0.0005 + exp(-abs(info.g - z) / (z * 0.01 + 0.02)));
		if (given) w *= 0.05 + saturate(dot(n, texelFetch(surfaceMap, q, 0).rgb * 2.0 - 1.0));
		light += texelFetch(lightMap, q, 0) * w;
		total += w;
	}
	light /= max(total, 1e-6);

	if (!sky) {
		float distance2 = dot(p, p);
		float clear = exp2(-fog.x * fog.x * distance2 * 1.442695);
		float bright = luma(color);
		// The color of a surface without its brightness, as a stand-in for its paint.
		vec3 paint = mix(vec3(0.45), color / (max(color.r, max(color.g, color.b)) + 0.02), 0.75) * 0.75;
		float open = pow(saturate(light.a * 1.06), 0.6 + 1.6 * strength.y);
		// Occlusion acts on the light of the sky. Direct sun keeps most of its strength.
		open = mix(open, 1.0, 0.25 * smoothstep(0.15, 0.7, bright));
		// Light that bounces inside a corner takes the color of the surface.
		vec3 tinted = max(vec3(open), ((open * (2.0404 * paint - 0.3324) - (4.7951 * paint - 0.6417)) * open + 2.7552 * paint + 0.6903) * open);
		vec3 occlusion = mix(vec3(1.0), min(tinted, vec3(1.0)), clear * min(strength.y, 1.0));
		float shade = given ? mix(1.0, contact(p, n, gradientNoise(gl_FragCoord.xy)), clear * smoothstep(0.02, 0.12, bright)) : 1.0;
		vec3 bounced = light.rgb * paint * strength.x * clear;
		color = color * occlusion * shade;
		if (shadowInfo.z > 0.0 && sunColor.w > 0.5) {
			float cloud = clouds((viewInverse * vec4(p, 1.0)).xyz, mat3(viewInverse) * sun.xyz);
			color *= mix(vec3(1.0), vec3(0.50, 0.57, 0.72), cloud * shadowInfo.z * clear * smoothstep(0.01, 0.25, bright));
		}
		color += bounced * (vec3(1.0) - 0.7 * saturate(color));
		if (reflections.x > 0.0 && length(texelFetch(sceneNormal, pixel, 0).rgb * 2.0 - 1.0) > 1.2) {
			vec4 mirrored = vec4(0.0);
			for (int i = 0; i < 4; i++) {
				ivec2 o = ivec2(i & 1, i >> 1);
				vec4 m = texelFetch(reflectMap, clamp(corner + o, ivec2(0), last), 0);
				mirrored += m * m.a * (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y);
			}
			mirrored.rgb /= max(mirrored.a, 1e-4);
			float grazing = 1.0 - saturate(dot(n, normalize(-p)));
			color = mix(color, mirrored.rgb / (1.0 + 0.75 * mirrored.rgb), saturate(mirrored.a) * clear * reflections.x * (0.08 + 0.75 * grazing * grazing * grazing));
		}
	}

	// Sunlit air, strongest when looking towards the sun.
	float cosine = dot(normalize(p), sun.xyz);
	float phase = 0.35 + 1.65 * pow(saturate(cosine * 0.5 + 0.5), 6.0);
	vec3 middle = (viewInverse * vec4(p * min(1.0, 300.0 / max(z, 1.0)), 1.0)).xyz;
	vec3 sunlight = previousInfo.y > 0.0 ? textureLod(sunMap, saturate(vec3(middle.xz * previousInfo.y, 0.0)).xy, 0.0).rgb : sunColor.rgb;
	// The game gives the sun a strength of about 7.
	vec3 shaft = min(sunlight / 7.0, vec3(1.5)) * vec3(1.10, 0.96, 0.78) * air * phase * strength.z * 0.07;
	color += shaft * (vec3(1.0) - saturate(color));

	// Bloom: only what is brighter than its surroundings spreads.
	if (grade.z > 0.0) {
		vec3 wide = level(uv, 1.5) * 0.35 + level(uv, 3.0) * 0.3 + level(uv, 4.5) * 0.2 + level(uv, 6.0) * 0.15;
		wide *= smoothstep(0.35, 1.6, luma(wide));
		color += wide * grade.z * 0.12 * (vec3(1.0) - saturate(color));
	}

	// Local contrast: every pixel moves away from the brightness around it, which brings out small shapes.
	if (!sky && grade.x > 0.0) {
		float own = luma(color), around = luma(level(uv, 3.0) * 0.6 + level(uv, 4.5) * 0.4);
		own /= max(1.0 - 0.75 * own, 0.1);
		color *= pow(clamp((own + 0.03) / (around + 0.03), 0.4, 1.8), 0.22 * grade.x);
	}

	// Grading: contrast around mid grey, warm lights and cool shadows, richer colors.
	float l = max(luma(color), 1e-4);
	float curve = pow(l / 0.34, 1.0 + 0.30 * grade.x) * 0.34;
	color *= mix(curve / l, 1.0, smoothstep(0.5, 1.0, l)) * mix(1.0, 0.93, saturate(grade.x));
	float t = smoothstep(0.02, 0.5, l);
	color *= mix(vec3(1.0), mix(vec3(0.88, 0.97, 1.22), vec3(1.10, 0.985, 0.84), t), grade.w);
	float mono = luma(color), spread = max(color.r, max(color.g, color.b)) - min(color.r, min(color.g, color.b));
	color = max(mix(vec3(mono), color, 1.0 + 0.18 * grade.y * (1.0 - saturate(spread * 1.4))), vec3(0.0));
	// Roll off towards white instead of clipping.
	vec3 over = max(color - 0.8, vec3(0.0));
	color = min(color, vec3(0.8)) + 0.2 * (1.0 - exp(-over / 0.2));
	result = vec4(toDisplay(color) + (gradientNoise(gl_FragCoord.xy) - 0.5) / 255.0, scene.a);
}
