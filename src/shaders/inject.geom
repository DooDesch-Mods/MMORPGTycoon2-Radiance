layout(points) in;
layout(points, max_vertices = 1) out;
in vec4 cargo[];
flat in int slice[];
out vec4 load;

void main() {
	if (gl_in[0].gl_Position.x > 2.0) return;
	gl_Position = gl_in[0].gl_Position;
	gl_Layer = slice[0];
	load = cargo[0];
	EmitVertex();
}
