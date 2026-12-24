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
// sunview.txt holds a name. What the sun sees goes to NAME_paint.raw and NAME_glow.raw, RGBA with 8 bits.
inline void write_sun_view(GLuint paint, GLuint glow) {
    static unsigned long long last = 0; const auto now = GetTickCount64();
    if (now - last < 250) return;
    last = now;
    char folder_path[MAX_PATH]{}; GetEnvironmentVariableA("RADIANCE_LAB", folder_path, MAX_PATH); const std::string base = std::string(folder_path) + "/";
    std::string name; { std::ifstream wish(base + "sunview.txt"); if (!(wish >> name)) return; }
    DeleteFileA((base + "sunview.txt").c_str());
    GLint buffer = 0; glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &buffer); gl::BindBuffer(GL_PIXEL_PACK_BUFFER, 0); gl::ActiveTexture(GL_TEXTURE0);
    for (const auto& [id, kind] : {std::pair{paint, "_paint.raw"}, std::pair{glow, "_glow.raw"}}) {
        std::ofstream out(base + name + kind, std::ios::binary);
        if (!id) continue;
        GLint w = 0, h = 0; glBindTexture(GL_TEXTURE_2D, id); glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w); glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
        std::vector<char> bytes(size_t(w) * h * 4); glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data()); out.write(bytes.data(), std::streamsize(bytes.size()));
    }
    gl::BindBuffer(GL_PIXEL_PACK_BUFFER, GLuint(buffer));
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
