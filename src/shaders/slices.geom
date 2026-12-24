layout(triangles) in;
layout(triangle_strip, max_vertices = 3) out;
flat in int slice[];
flat out int layer;

void main() {
	for (int i = 0; i < 3; i++) {
		gl_Position = gl_in[i].gl_Position;
		gl_Layer = slice[0];
		layer = slice[0];
		EmitVertex();
	}
}
