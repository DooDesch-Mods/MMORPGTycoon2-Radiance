// Lab plugin: writes down every render step of a short moment. Never shipped.
#include "mt2fw/plugin.h"
#include "../src/gl.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <vector>

namespace {
std::filesystem::path out;
std::ofstream file;
bool active = false, ready = false;
ULONGLONG until = 0;
HANDLE trigger = nullptr;
std::set<GLuint> programs, framebuffers;
std::map<GLuint, std::string> names;
GLuint last_program = ~0u; long long run = 0, elements = 0;
typedef void(APIENTRY* GetTexLevel)(GLuint, GLint, GLenum, GLint*);
GetTexLevel texture_level;

std::map<GLuint, std::vector<GLuint>> attached; int shot = 0; bool dumped = false;
typedef void(APIENTRY* GetImage)(GLuint, GLint, GLenum, GLenum, GLsizei, void*);
GetImage texture_image;
// Raw half floats, or floats for a depth texture. The file name carries the size.
void dump(GLuint id) {
    GLint w = 0, h = 0, f = 0, s = 0;
    texture_level(id, 0, GL_TEXTURE_WIDTH, &w); texture_level(id, 0, GL_TEXTURE_HEIGHT, &h); texture_level(id, 0, GL_TEXTURE_INTERNAL_FORMAT, &f); texture_level(id, 0, GL_TEXTURE_SAMPLES, &s);
    if (!w || !h || s || size_t(w) * h > 5000 * 5000) return;
    const bool depth = f == GL_DEPTH_COMPONENT || f == GL_DEPTH_COMPONENT16 || f == GL_DEPTH_COMPONENT24 || f == GL_DEPTH_COMPONENT32 || f == GL_DEPTH_COMPONENT32F || f == GL_DEPTH24_STENCIL8 || f == GL_DEPTH32F_STENCIL8;
    std::vector<char> data(size_t(w) * h * (depth ? 4 : 8));
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    texture_image(id, 0, depth ? GL_DEPTH_COMPONENT : GL_RGBA, depth ? GL_FLOAT : GL_HALF_FLOAT, GLsizei(data.size()), data.data());
    if (GLenum e = glGetError()) { file << "  dump error " << id << " " << e << "\n"; return; }
    char name[96]; sprintf_s(name, "s%d_tex%u_%dx%d_%s.raw", shot, id, w, h, depth ? "depth" : "rgba"); std::ofstream(out / name, std::ios::binary).write(data.data(), data.size());
}

void flush() {
    if (run) file << "  draw x" << run << " elements " << elements << " program " << last_program << " " << names[last_program] << "\n";
    run = elements = 0;
}
std::string texture(GLuint id) {
    if (!id) return "0";
    GLint w = 0, h = 0, f = 0, s = 0;
    if (texture_level) { texture_level(id, 0, GL_TEXTURE_WIDTH, &w); texture_level(id, 0, GL_TEXTURE_HEIGHT, &h); texture_level(id, 0, GL_TEXTURE_INTERNAL_FORMAT, &f); texture_level(id, 0, GL_TEXTURE_SAMPLES, &s); }
    char b[96]; sprintf_s(b, "%u(%dx%d fmt %x ms %d)", id, w, h, f, s); return b;
}
void describe(GLuint fbo) {
    for (GLenum a : {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3, GL_DEPTH_ATTACHMENT, GL_STENCIL_ATTACHMENT}) {
        GLint type = 0, id = 0;
        gl::GetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, a, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
        if (type == GL_NONE) continue;
        gl::GetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, a, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &id);
        if (type == GL_TEXTURE) attached[fbo].push_back(id);
        file << "    attachment " << std::hex << a << std::dec << (type == GL_TEXTURE ? " tex " + texture(id) : " renderbuffer " + std::to_string(id)) << "\n";
    }
    while (glGetError()) {}
}
void uniforms(GLuint p) {
    GLint n = 0; gl::GetProgramiv(p, GL_ACTIVE_UNIFORMS, &n);
    for (GLint i = 0; i < n; ++i) {
        char name[128]; GLsizei len; GLint size; GLenum type; gl::GetActiveUniform(p, i, sizeof name, &len, &size, &type, name);
        std::string base = name; if (auto k = base.find("[0]"); k != std::string::npos && k + 3 == base.size()) base.resize(k);
        for (GLint e = 0; e < (std::min)(size, 4); ++e) {
            auto full = size > 1 ? base + "[" + std::to_string(e) + "]" : std::string(name);
            GLint at = gl::GetUniformLocation(p, full.c_str()); if (at < 0) continue;
            int count = type == GL_FLOAT_MAT4 ? 16 : type == GL_FLOAT_VEC4 ? 4 : type == GL_FLOAT_VEC3 ? 3 : type == GL_FLOAT_VEC2 ? 2 : 1;
            file << "    u " << full << " @" << at << " =";
            if (type == GL_FLOAT || count > 1) { float v[16]{}; gl::GetUniformfv(p, at, v); for (int k = 0; k < count; ++k) file << " " << v[k]; }
            else {
                GLint v = 0; gl::GetUniformiv(p, at, &v); file << " " << v;
                if (type == GL_SAMPLER_2D) { GLint unit = 0, id = 0; glGetIntegerv(GL_ACTIVE_TEXTURE, &unit); gl::ActiveTexture(GL_TEXTURE0 + v); glGetIntegerv(GL_TEXTURE_BINDING_2D, &id); gl::ActiveTexture(unit); file << " tex " << texture(id); }
            }
            file << "\n";
        }
    }
    while (glGetError()) {}
}
void sources(GLuint p) {
    GLuint shaders[8]; GLsizei n = 0; gl::GetAttachedShaders(p, 8, &n, shaders);
    for (GLsizei i = 0; i < n; ++i) {
        GLint type = 0, len = 0; gl::GetShaderiv(shaders[i], GL_SHADER_TYPE, &type); gl::GetShaderiv(shaders[i], GL_SHADER_SOURCE_LENGTH, &len);
        std::string text(size_t(len) + 1, 0); gl::GetShaderSource(shaders[i], len + 1, nullptr, text.data()); text.resize(strlen(text.c_str()));
        std::ofstream(out / ("prog" + std::to_string(p) + (type == GL_FRAGMENT_SHADER ? ".frag" : ".vert")), std::ios::binary) << text;
    }
}
bool on() {
    if (active && GetTickCount64() > until) { flush(); file << "END\n"; file.close(); active = false; programs.clear(); framebuffers.clear(); attached.clear(); dumped = false; }
    return active;
}

gl::Slot<PFNGLBINDFRAMEBUFFERPROC> bind_slot{0x1c52598, "glBindFramebuffer"};
gl::Slot<PFNGLUSEPROGRAMPROC> use_slot{0x1c4e518, "glUseProgram"};
gl::Slot<PFNGLDRAWELEMENTSINSTANCEDPROC> instanced_slot{0x1c51a00, "glDrawElementsInstanced"};
typedef void(APIENTRY* DrawElementsFn)(GLenum, GLsizei, GLenum, const void*);
gl::Slot<DrawElementsFn> elements_slot{0x1c51a18, "glDrawElements"};
gl::Slot<PFNGLBLITFRAMEBUFFERPROC> blit_slot{0x1c52388, "glBlitFramebuffer"};
typedef void(APIENTRY* ClearFn)(GLbitfield);
gl::Slot<ClearFn> clear_slot{0x1c522c8, "glClear"};
typedef void(APIENTRY* ViewportFn)(GLint, GLint, GLsizei, GLsizei);
gl::Slot<ViewportFn> viewport_slot{0x1c4da38, "glViewport"};
gl::Slot<PFNGLSHADERSOURCEPROC> source_slot{0x1c4f020, "glShaderSource"};
gl::Slot<PFNGLLINKPROGRAMPROC> link_slot{0x1c504f8, "glLinkProgram"};
int compiled = 0;

void APIENTRY bind(GLenum target, GLuint fbo) {
    if (!active && WaitForSingleObject(trigger, 0) == WAIT_OBJECT_0) {
        file.open(out / ("trace" + std::to_string(shot + 1) + ".txt"), std::ios::trunc); active = file.is_open(); until = GetTickCount64() + 120; last_program = ~0u;
    }
    bind_slot.original(target, fbo);
    if (!on()) return;
    flush(); file << "bind " << std::hex << target << std::dec << " fbo " << fbo << "\n";
    if (fbo && target != GL_READ_FRAMEBUFFER && framebuffers.insert(fbo).second) describe(fbo);
}
void APIENTRY use(GLuint p) { use_slot.original(p); }
void drawn(GLsizei count, GLsizei instances) {
    if (!on()) return;
    GLint p = 0; glGetIntegerv(GL_CURRENT_PROGRAM, &p);
    if (GLuint(p) != last_program) flush();
    last_program = p; ++run; elements += (long long)count * instances;
    if (programs.insert(p).second) {
        GLint fbo = 0, src = 0, dst = 0; glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fbo); glGetIntegerv(GL_BLEND_SRC_RGB, &src); glGetIntegerv(GL_BLEND_DST_RGB, &dst);
        file << "  first use of program " << p << " fbo " << fbo << " blend " << int(glIsEnabled(GL_BLEND)) << " " << std::hex << src << " " << dst << std::dec << " depth " << int(glIsEnabled(GL_DEPTH_TEST)) << "\n";
        sources(p); uniforms(p);
        GLuint shaders[8]; GLsizei n = 0; gl::GetAttachedShaders(p, 8, &n, shaders); bool ssao = false;
        for (GLsizei i = 0; i < n; ++i) { GLint len = 0; gl::GetShaderiv(shaders[i], GL_SHADER_SOURCE_LENGTH, &len); std::string text(size_t(len) + 1, 0); gl::GetShaderSource(shaders[i], len + 1, nullptr, text.data()); }
        ssao = gl::GetUniformLocation(p, "cameraMatrix") >= 0 && gl::GetUniformLocation(p, "zNear") >= 0;
        if (ssao && !dumped) {
            dumped = true; ++shot; file << "  DUMP " << shot << "\n"; std::set<GLuint> all;
            for (auto& [f, list] : attached) all.insert(list.begin(), list.end());
            GLint unit = 0; glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
            for (int i = 0; i < 8; ++i) { GLint id = 0; gl::ActiveTexture(GL_TEXTURE0 + i); glGetIntegerv(GL_TEXTURE_BINDING_2D, &id); if (id) { all.insert(id); file << "    unit " << i << " " << texture(id) << "\n"; } }
            gl::ActiveTexture(unit); for (GLuint id : all) dump(id);
            until = GetTickCount64() + 120;
        }
    }
}
void APIENTRY instanced(GLenum mode, GLsizei count, GLenum type, const void* at, GLsizei n) { drawn(count, n); instanced_slot.original(mode, count, type, at, n); }
void APIENTRY indexed(GLenum mode, GLsizei count, GLenum type, const void* at) { drawn(count, 1); elements_slot.original(mode, count, type, at); }
void APIENTRY blit(GLint a, GLint b, GLint c, GLint d, GLint e, GLint f, GLint g, GLint h, GLbitfield mask, GLenum filter) {
    blit_slot.original(a, b, c, d, e, f, g, h, mask, filter);
    if (on()) { flush(); GLint r = 0, w = 0; glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &r); glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &w); file << "blit " << r << " -> " << w << " " << c << "x" << d << " -> " << g << "x" << h << " mask " << std::hex << mask << std::dec << "\n"; }
}
void APIENTRY clear(GLbitfield mask) { clear_slot.original(mask); if (on()) { flush(); file << "clear " << std::hex << mask << std::dec << "\n"; } }
void APIENTRY viewport(GLint x, GLint y, GLsizei w, GLsizei h) { viewport_slot.original(x, y, w, h); if (on()) { flush(); file << "viewport " << x << " " << y << " " << w << "x" << h << "\n"; } }
void APIENTRY source(GLuint shader, GLsizei n, const GLchar* const* text, const GLint* len) {
    source_slot.original(shader, n, text, len);
    std::ofstream(out / "compiled.txt", std::ios::app) << ++compiled << " shader " << shader << " parts " << n << " tick " << GetTickCount64() << "\n";
}
void APIENTRY link(GLuint p) { link_slot.original(p); }
template <class S, class F> void take(S& slot, F detour) { slot.check(); slot.replace(detour); }
}

extern "C" MT2FW_EXPORT int MT2FW_CALL MT2FW_PluginQuery(MT2FW_PluginInfo* info) { info->id = "doodesch.radiance"; info->version = "0.0.1"; return 1; }
extern "C" MT2FW_EXPORT int MT2FW_CALL MT2FW_PluginLoad(const MT2FW_Host*) {
    char path[MAX_PATH]{}; if (!GetEnvironmentVariableA("RADIANCE_LAB", path, MAX_PATH)) return 0;
    out = path; std::ofstream log(out / "load.txt", std::ios::trunc);
    try {
        log << "thread " << GetCurrentThreadId() << " context " << wglGetCurrentContext() << "\n";
        gl::load(); texture_level = reinterpret_cast<GetTexLevel>(wglGetProcAddress("glGetTextureLevelParameteriv"));
        texture_image = reinterpret_cast<GetImage>(wglGetProcAddress("glGetTextureImage"));
        if (!texture_level || !texture_image) throw std::runtime_error("The lab needs glGetTextureImage");
        trigger = CreateEventA(nullptr, FALSE, FALSE, "Local\\radiance_trace");
        GLint n = 0; for (GLuint i = 1; i < 400; ++i) { typedef GLboolean(APIENTRY* Is)(GLuint); static auto is = reinterpret_cast<Is>(wglGetProcAddress("glIsProgram")); n += is(i); } log << "programs at load " << n << "\n";
        take(bind_slot, bind); take(use_slot, use); take(instanced_slot, instanced); take(elements_slot, indexed); take(blit_slot, blit); take(clear_slot, clear); take(viewport_slot, viewport); take(source_slot, source); take(link_slot, link);
        log << "ok\n"; return 1;
    } catch (const std::exception& error) { log << "error: " << error.what() << "\n"; return 0; }
}
extern "C" MT2FW_EXPORT void MT2FW_CALL MT2FW_PluginShutdown() {
    bind_slot.restore(bind); use_slot.restore(use); instanced_slot.restore(instanced); elements_slot.restore(indexed); blit_slot.restore(blit); clear_slot.restore(clear); viewport_slot.restore(viewport); source_slot.restore(source); link_slot.restore(link);
}
