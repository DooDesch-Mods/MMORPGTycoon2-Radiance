// One smaller level of the coarse scene: the average of eight cells.
flat in int layer;
out vec4 result;
uniform sampler3D finer;
void main() { result = textureLod(finer, vec3(gl_FragCoord.xy, float(layer) + 0.5) * 2.0 / vec3(textureSize(finer, 0)), 0.0); }
