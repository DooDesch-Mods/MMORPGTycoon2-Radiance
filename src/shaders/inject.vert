// One point for every fourth texel of the sun's view, then one for every fourth pixel of the picture.
uniform sampler2D sunPaint;   // paint of objects as the sun sees them, a: 0 for terrain and nothing
uniform sampler2D sunGlow;
uniform sampler2D lightMap;
uniform sampler2D surfaceMap;
uniform int source;           // 0: view of the sun, 1: the picture
out vec4 cargo;
flat out int slice;

vec3 sunView(ivec2 texel, ivec2 size, int cascades) {
	vec2 at = (vec2(texel) + 0.5) / vec2(size);
	int c = 0;
	if (cascades > 1) { ivec2 tile = ivec2(at * 2.0); c = tile.x + tile.y * 2; at = at * 2.0 - vec2(tile); }
	return (shadowInverse[c] * vec4(at, 1.0 - texelFetch(shadowMap, texel, 0).r, 1.0)).xyz;
}
void send(vec3 world, vec3 light, vec3 normal) {
	// Half a cell inwards, so a wall fills the cell behind its surface and not the air in front.
	vec3 cell = floor((world - normal * volume.w * 0.4 - volumeCorner(volume)) / volume.w);
	if (any(lessThan(cell, vec3(0.0))) || any(greaterThanEqual(cell, cells))) return;
	gl_Position = vec4((cell.xy + 0.5) / cells.xy * 2.0 - 1.0, 0.0, 1.0);
	slice = int(cell.z);
	cargo = vec4(light, 1.0);
}

void main() {
	gl_Position = vec4(4.0, 4.0, 4.0, 1.0);
	cargo = vec4(0.0);
	slice = 0;
	int turn = (int(fog.w) * 7) & 15;
	ivec2 shift = ivec2(turn & 3, turn >> 2);
	if (source == 1) {
		int wide = int(small_.x) / 2;
		ivec2 pixel = ivec2(gl_VertexID % wide, gl_VertexID / wide) * 2 + (shift & 1);
		vec4 light = texelFetch(lightMap, pixel, 0), surface = texelFetch(surfaceMap, pixel, 0);
		if (light.a >= lens.w * 0.999 || (surface.a < 0.5 && luma(light.rgb) < 1.5)) return;
		vec3 world = (viewInverse * vec4(viewPosition((vec2(pixel) + 0.5) * small_.zw, light.a), 1.0)).xyz;
		send(world, min(light.rgb, vec3(6.0)), mat3(viewInverse) * normalize(surface.rgb * 2.0 - 1.0));
		return;
	}
	ivec2 size = textureSize(shadowMap, 0);
	int wide = size.x / 4, cascades = int(shadowInfo.x);
	ivec2 texel = ivec2(gl_VertexID % wide, gl_VertexID / wide) * 4 + shift;
	vec4 paint = texelFetch(sunPaint, texel, 0);
	if (paint.a < 0.5 || texelFetch(shadowMap, texel, 0).r >= 0.99999) return;
	vec3 world = sunView(texel, size, cascades), sunWorld = mat3(viewInverse) * sun.xyz;
	ivec2 side = ivec2((texel.x & 1) == 0 ? 1 : -1, (texel.y & 1) == 0 ? 1 : -1);
	vec3 normal = cross(sunView(texel + ivec2(side.x, 0), size, cascades) - world, sunView(texel + ivec2(0, side.y), size, cascades) - world);
	normal = length(normal) > 1e-8 ? normalize(normal) : sunWorld;
	if (dot(normal, sunWorld) < 0.0) normal = -normal;
	vec3 light = lit(toLinear(paint.rgb), world, dot(normal, sunWorld), bounceBefore(world, normal));
	send(world, light + toLinear(texelFetch(sunGlow, texel, 0).rgb) * 4.0, normal);
}
