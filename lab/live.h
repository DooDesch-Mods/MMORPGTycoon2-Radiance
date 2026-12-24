// Lab only: reads the shader files and all strengths again while the game runs.
#pragma once
#include "../src/pipeline.h"
#include <fstream>
#include <map>

namespace radiance::live {
inline std::string folder() { char path[MAX_PATH]{}; GetEnvironmentVariableA("RADIANCE_SHADERS", path, MAX_PATH); return path; }
inline std::string text(const std::string& name) {
    std::ifstream file(folder() + "/" + name, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot read " + name);
    return {std::istreambuf_iterator<char>(file), {}};
}
inline void load_shaders() {
    for (const auto& [name, target] : shaders::files) *target = text(name);
}
// record.txt holds "pictures milliseconds". The next pictures go to record.raw in half size, RGB, first row at the bottom.
inline void record(GLuint source, int width, int height) {
    static int left = 0; static unsigned long long pause = 0, last = 0; static GLuint small = 0, image = 0; static std::ofstream out;
    char folder_path[MAX_PATH]{}; GetEnvironmentVariableA("RADIANCE_LAB", folder_path, MAX_PATH); const std::string base = std::string(folder_path) + "/record";
    const auto now = GetTickCount64();
    if (!left) {
        if (now - last < 250) return;
        last = now;
        { std::ifstream wish(base + ".txt"); if (!(wish >> left >> pause)) { left = 0; return; } }
        DeleteFileA((base + ".txt").c_str()); out.open(base + ".raw", std::ios::binary | std::ios::trunc);
    }
    if (now - last < pause) return;
    last = now; const int w = width / 2, h = height / 2;
    if (!small) { gl::GenFramebuffers(1, &small); glGenTextures(1, &image); glBindTexture(GL_TEXTURE_2D, image); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); }
    gl::BindFramebuffer(GL_DRAW_FRAMEBUFFER, small); gl::FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, image, 0);
    gl::BindFramebuffer(GL_READ_FRAMEBUFFER, source); gl::BlitFramebuffer(0, 0, width, height, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    gl::BindFramebuffer(GL_READ_FRAMEBUFFER, small); static std::vector<char> bytes; bytes.resize(size_t(w) * h * 3);
    GLint align = 4, buffer = 0; glGetIntegerv(GL_PACK_ALIGNMENT, &align); glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &buffer);
    gl::BindBuffer(GL_PIXEL_PACK_BUFFER, 0); glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, bytes.data()); glPixelStorei(GL_PACK_ALIGNMENT, align); gl::BindBuffer(GL_PIXEL_PACK_BUFFER, GLuint(buffer));
    out.write(bytes.data(), std::streamsize(bytes.size()));
    if (!--left) out.close();
}
// state.txt holds a name. All inputs of the next picture go to NAME.txt and NAME_*.raw, which bench reads. NAME_draws.txt tells for the
// draws of the picture after it where each program gets its vertex data from.
inline std::string lab_folder() { char path[MAX_PATH]{}; GetEnvironmentVariableA("RADIANCE_LAB", path, MAX_PATH); return std::string(path) + "/"; }
// fault.txt lets this start of the game use its own shader for buildings: "raw" leaves it so, "repair" and "mask" test the two ways out.
inline const std::string& fault() {
    static const std::string kind = [] { std::string word; std::ifstream(lab_folder() + "fault.txt") >> word; return word; }();
    return kind;
}
inline std::ofstream draws;
inline std::map<std::pair<GLuint, GLint>, int> drawn;   // by program and framebuffer
inline void write_state(const Input& in) {
    static unsigned long long last = 0;
    if (draws.is_open()) {
        for (const auto& [key, count] : drawn) draws << "program " << key.first << " framebuffer " << key.second << " draws " << count << "\n";
        draws << "END\n"; draws.close();
    }
    const auto now = GetTickCount64();
    if (now - last < 250) return;
    last = now;
    const std::string base = lab_folder(); std::string name;
    { std::ifstream wish(base + "state.txt"); if (!(wish >> name)) return; }
    std::ofstream list(base + name + ".txt");
    GLint buffer = 0; glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &buffer); gl::BindBuffer(GL_PIXEL_PACK_BUFFER, 0); gl::ActiveTexture(GL_TEXTURE0);
    const auto file = [&](const char* key, GLuint id, bool depth = false) {
        if (!id) return;
        GLint w = 0, h = 0; glBindTexture(GL_TEXTURE_2D, id); glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w); glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
        std::vector<char> bytes(size_t(w) * h * (depth ? 4 : 8));
        glGetTexImage(GL_TEXTURE_2D, 0, depth ? GL_DEPTH_COMPONENT : GL_RGBA, depth ? GL_FLOAT : GL_HALF_FLOAT, bytes.data());
        const std::string path = base + name + "_" + key + ".raw"; std::ofstream(path, std::ios::binary).write(bytes.data(), std::streamsize(bytes.size()));
        list << "file " << key << " " << w << " " << h << " " << int(depth) << " " << path << "\n";
    };
    const auto value = [&](const std::string& key, const float* v, size_t count) { list << "value " << key; for (size_t i = 0; i < count; ++i) list << " " << v[i]; list << "\n"; };
    file("color", in.color); file("glow", in.glow); file("normal", in.normal); file("depth", in.depth, true); file("shadow", in.shadow, true); file("sunMap", in.sun_map);
    file("sunPaint", in.sun_paint); file("sunGlow", in.sun_glow);
    file("landHeight", in.terrain.height); file("landPaint", in.terrain.paint); file("landNormal", in.terrain.normal); file("landTint", in.terrain.tint); file("landAmbient", in.terrain.ambient);
    value("landScale", &in.terrain.scale, 1); value("landOffset", &in.terrain.offset, 1); value("worldScale", &in.world_scale, 1);
    value("view", in.view.data(), 16); value("projection", in.projection.data(), 16); value("near", &in.near_plane, 1); value("far", &in.far_plane, 1);
    for (int i = 0; i < 4; ++i) value("shadow" + std::to_string(i), in.shadow_matrix[size_t(i)].data(), 16);
    value("cascadeNear", in.cascade_near.data(), 4); value("cascadeFar", in.cascade_far.data(), 4); const float cascades = float(in.cascades); value("cascades", &cascades, 1);
    value("sun", in.sun.data(), 3); value("sunColor", in.sun_color.data(), 3); value("shadowRange", &in.shadow_range, 1);
    value("fog", &in.fog, 1); value("groundFog", &in.ground_fog, 1); value("groundFogHeight", &in.ground_fog_height, 1);
    gl::BindBuffer(GL_PIXEL_PACK_BUFFER, GLuint(buffer));
    drawn.clear(); draws.open(base + name + "_draws.txt");
    list.close(); DeleteFileA((base + "state.txt").c_str());
}
inline void watch_draw(GLuint program) {
    if (!draws.is_open()) return;
    GLint framebuffer = 0; glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
    // The first draws of a program can differ from later ones.
    if (drawn[{program, framebuffer}]++ >= 3) return;
    static const auto active = reinterpret_cast<PFNGLGETACTIVEATTRIBPROC>(wglGetProcAddress("glGetActiveAttrib"));
    static const auto place = reinterpret_cast<PFNGLGETATTRIBLOCATIONPROC>(wglGetProcAddress("glGetAttribLocation"));
    static const auto whole = reinterpret_cast<PFNGLGETVERTEXATTRIBIVPROC>(wglGetProcAddress("glGetVertexAttribiv"));
    static const auto number = reinterpret_cast<PFNGLGETVERTEXATTRIBFVPROC>(wglGetProcAddress("glGetVertexAttribfv"));
    GLint count = 0, color[4]{}; gl::GetProgramiv(program, GL_ACTIVE_ATTRIBUTES, &count); GLboolean mask[4]{}; glGetBooleanv(GL_COLOR_WRITEMASK, mask);
    draws << "draw program " << program << " framebuffer " << framebuffer << " blend " << int(glIsEnabled(GL_BLEND)) << " mask " << int(mask[0]) << int(mask[3]);
    for (const char* name : {"glow", "alphaRef", "diffuse"}) if (const GLint at = gl::GetUniformLocation(program, name); at >= 0) { gl::GetUniformiv(program, at, color); draws << " " << name << "=" << color[0]; }
    draws << "\n";
    for (GLint i = 0; i < count; ++i) {
        char name[128]{}; GLsizei length = 0; GLint size = 0; GLenum type = 0; active(program, GLuint(i), sizeof name, &length, &size, &type, name);
        const GLint at = place(program, name); if (at < 0) continue;
        GLint on = 0, data = 0, stride = 0, kind = 0, divisor = 0; GLfloat now[4]{};
        whole(GLuint(at), GL_VERTEX_ATTRIB_ARRAY_ENABLED, &on); whole(GLuint(at), GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &data); whole(GLuint(at), GL_VERTEX_ATTRIB_ARRAY_STRIDE, &stride);
        whole(GLuint(at), GL_VERTEX_ATTRIB_ARRAY_TYPE, &kind); whole(GLuint(at), GL_VERTEX_ATTRIB_ARRAY_DIVISOR, &divisor); number(GLuint(at), GL_CURRENT_VERTEX_ATTRIB, now);
        draws << "  " << name << " @" << at << (on ? " array" : " CONSTANT") << " buffer " << data << " stride " << stride << " type " << std::hex << kind << std::dec << " divisor " << divisor
              << " constant " << now[0] << " " << now[1] << " " << now[2] << " " << now[3] << "\n";
    }
}
// live.txt next to the shaders: one "name value" in each line
inline void load_settings(Settings& s) {
    std::ifstream file(folder() + "/../../lab/live.txt");
    const std::map<std::string, float*> names{{"bounce", &s.bounce}, {"occlusion", &s.occlusion}, {"shafts", &s.shafts}, {"contrast", &s.contrast}, {"saturation", &s.saturation},
        {"bloom", &s.bloom}, {"clouds", &s.clouds}, {"scene", &s.scene}, {"rays", &s.rays}, {"mirror", &s.mirror}, {"toning", &s.toning}, {"soft_shadows", &s.soft_shadows}, {"sky_light", &s.sky_light}, {"haze", &s.haze}, {"lamps", &s.lamps}};
    std::string name; float value;
    while (file >> name >> value) { if (!names.contains(name)) throw std::runtime_error("Unknown strength " + name); *names.at(name) = value; }
}
}
