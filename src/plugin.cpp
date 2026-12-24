// Radiance: new light for MMORPG Tycoon 2.
// The game draws its picture as always. Its own ambient occlusion pass is skipped and shows where depth and normals are.
// Grass and effects follow after that pass, so the light is computed right before edge smoothing and the user interface.
#include "mt2fw/plugin.h"
#include "pipeline.h"
#include "world_shaders.h"
#include "mt2environment.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>
#ifdef RADIANCE_LIVE
#include "../lab/live.h"
#endif

namespace radiance {
namespace {
using Json = nlohmann::json;
constexpr const char* mod_id = "doodesch.radiance";
const MT2FW_Host* host = nullptr;
uint64_t config_token = 0, update_token = 0;

Json request(const char* operation, const Json& arguments) {
    static std::vector<char> output(4 * 1024 * 1024);
    const auto encoded = arguments.dump();
    const auto length = host->request(host->context, operation, encoded.c_str(), output.data(), output.size());
    if (!length || length > output.size()) throw std::runtime_error(std::string("No framework response for ") + operation);
    const auto response = Json::parse(output.data(), output.data() + length - 1);
    if (!response.value("ok", false)) throw std::runtime_error(std::string(operation) + ": " + response.value("error", std::string("failed")));
    return response.at("result");
}
void log(const char* level, const std::string& message) {
    try {
        request("log", {{"level", level}, {"message", message}});
    } catch (const std::exception& error) {
        OutputDebugStringA(("error: Radiance: " + message + "; log failed: " + error.what() + "\n").c_str());
    }
}

// Another mod may let the game draw on a second thread. The OpenGL hooks therefore never call the framework:
// settings and log lines cross over here, and the update event on the main thread writes the lines.
struct Crossing {
    std::mutex mutex;
    Settings settings;
    bool enabled = true;
    std::vector<std::pair<const char*, std::string>> lines;
    std::atomic<bool> changed = false, talks = false;
} crossing;
void say(const char* level, std::string message) {
    const std::lock_guard lock(crossing.mutex);
    crossing.lines.emplace_back(level, std::move(message));
    crossing.talks = true;
}

// What a program of the game is good for.
enum class Kind : uint8_t { Unknown, Other, World, Occlusion, Finish };
struct WorldUniforms {
    GLint view = -1, shadow[4] = {-1, -1, -1, -1}, cascade_near = -1, cascade_far = -1, cascades = -1, shadows = -1, shadow_map = -1, range = -1;
    GLint sun_direction = -1, sun_color = -1, projection = -1, sun_map = -1, scale = -1;
    GLint ground_height = -1, ground_paint = -1, ground_normal = -1, ground_tint = -1, ground_offset = -1, ambient_map = -1;
};
struct OcclusionUniforms { GLint camera = -1, near_plane = -1, far_plane = -1, fog = -1, ground_fog = -1, ground_fog_height = -1; };

std::vector<Kind> kinds;                 // by program id
std::vector<WorldUniforms> world_uniforms;  // by program id
OcclusionUniforms occlusion_uniforms;
GLuint current = 0, world_program = 0;   // world_program: the last lit program of this picture
std::vector<bool> complete;              // by program id: linked with all changes of this mod
bool muted = false;                      // the program in use may not write colors into the sun's view
bool failed = false;
int pictures = 0;                        // since the last change of a setting
Settings settings;
bool enabled = true;
Input picture;                           // this picture, collected in the occlusion pass
bool waiting = false;                    // picture is filled and the light is not computed yet
[[maybe_unused]] bool reload = false;    // lab only
std::unique_ptr<Pipeline> pipeline;
GLuint ground_framebuffer = 0;           // where the game drew the terrain of this picture
Terrain ground;                          // of this picture, height is 0 without terrain
GLuint ground_shadow = 0, ground_sun = 0; // the maps of shadows and sun colors while the game draws the terrain
GLuint shadow_map = 0;                   // the sun's view of the last picture
struct SunView { GLuint framebuffer = 0, depth = 0, paint = 0, glow = 0; } sun_view;  // color textures added to the shadow pass
GLuint wrapper = 0;                      // framebuffer around the color texture of the game

gl::Slot<PFNGLUSEPROGRAMPROC> use_slot{0x1c4e518, "glUseProgram"};
gl::Slot<PFNGLLINKPROGRAMPROC> link_slot{0x1c504f8, "glLinkProgram"};
typedef void(APIENTRY* DrawElements)(GLenum, GLsizei, GLenum, const void*);
gl::Slot<DrawElements> draw_slot{0x1c51a18, "glDrawElements"};
typedef void(APIENTRY* Clear)(GLbitfield);
gl::Slot<Clear> clear_slot{0x1c522c8, "glClear"};
gl::Slot<PFNGLDRAWELEMENTSINSTANCEDPROC> instanced_slot{0x1c51a00, "glDrawElementsInstanced"};

GLint at(GLuint program, const char* name) { return gl::GetUniformLocation(program, name); }

Kind classify(GLuint program) {
    if (at(program, "cameraMatrix") >= 0 && at(program, "groundFogHeight") >= 0 && at(program, "zNear") >= 0) {
        occlusion_uniforms = {at(program, "cameraMatrix"), at(program, "zNear"), at(program, "zFar"), at(program, "fogDensity"), at(program, "groundFogDensity"), at(program, "groundFogHeight")};
        return Kind::Occlusion;
    }
    // Edge smoothing, or the dark picture border when smoothing is off.
    if (at(program, "SMAA_RT_METRICS") >= 0 || (at(program, "resolution") >= 0 && at(program, "universal_color") < 0 && at(program, "fade") < 0)) return Kind::Finish;
    WorldUniforms u;
    u.shadow[0] = at(program, "worldToLight[0]");
    u.sun_direction = at(program, "lightSource[0].position");
    u.view = at(program, "worldToView"); u.projection = at(program, "viewToProjection");
    if (u.shadow[0] < 0 || u.sun_direction < 0 || u.view < 0 || u.projection < 0) return Kind::Other;
    for (int i = 1; i < 4; ++i) u.shadow[i] = at(program, ("worldToLight[" + std::to_string(i) + "]").c_str());
    u.cascade_near = at(program, "cascadeNear"); u.cascade_far = at(program, "cascadeFar"); u.cascades = at(program, "cascades");
    u.shadows = at(program, "shadows"); u.shadow_map = at(program, "shadowTexture"); u.range = at(program, "shadowDepthRange");
    u.sun_color = at(program, "lightSource[0].diffuse"); u.sun_map = at(program, "directionalLightTexture"); u.scale = at(program, "invWorldDims");
    u.ground_height = at(program, "terrainHeightTexture"); u.ground_paint = at(program, "terrainColorTexture"); u.ground_normal = at(program, "terrainNormalTexture");
    u.ground_tint = at(program, "terrainTintTexture"); u.ground_offset = at(program, "worldOffset"); u.ambient_map = at(program, "ambientLightTexture");
    if (world_uniforms.size() <= program) world_uniforms.resize(program + 64);
    world_uniforms[program] = u;
    return Kind::World;
}

void number(GLuint p, GLint l, float* to, float fallback = 0) { if (l >= 0) gl::GetUniformfv(p, l, to); else *to = fallback; }
int whole(GLuint p, GLint l) { GLint v = 0; if (l >= 0) gl::GetUniformiv(p, l, &v); return v; }

// Everything the passes change, put back at the end. The game keeps its own record of this state.
class Saved {
public:
    Saved() {
        glGetIntegerv(GL_CURRENT_PROGRAM, &program_); glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vertices_); glGetIntegerv(GL_ACTIVE_TEXTURE, &active_);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_); glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_); glGetIntegerv(GL_VIEWPORT, viewport_);
        glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &uniform_); glGetIntegerv(GL_POLYGON_MODE, polygon_);
        glGetIntegerv(GL_BLEND_SRC_RGB, &blend_[0]); glGetIntegerv(GL_BLEND_DST_RGB, &blend_[1]); glGetIntegerv(GL_BLEND_SRC_ALPHA, &blend_[2]); glGetIntegerv(GL_BLEND_DST_ALPHA, &blend_[3]);
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &blend_[4]); glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &blend_[5]); glGetFloatv(GL_POINT_SIZE, &point_);
        glGetBooleanv(GL_COLOR_WRITEMASK, color_); glGetBooleanv(GL_DEPTH_WRITEMASK, &depth_);
        for (size_t i = 0; i < std::size(switches); ++i) on_[i] = glIsEnabled(switches[i]);
        for (int i = 0; i < units; ++i) {
            gl::ActiveTexture(GL_TEXTURE0 + i);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture_[i]); glGetIntegerv(GL_SAMPLER_BINDING, &sampler_[i]);
        }
        gl::ActiveTexture(GLenum(active_));
    }
    ~Saved() {
        for (int i = 0; i < units; ++i) { gl::ActiveTexture(GL_TEXTURE0 + i); glBindTexture(GL_TEXTURE_2D, GLuint(texture_[i])); gl::BindSampler(i, GLuint(sampler_[i])); }
        gl::ActiveTexture(GLenum(active_));
        for (size_t i = 0; i < std::size(switches); ++i) if (on_[i]) glEnable(switches[i]); else glDisable(switches[i]);
        gl::BlendFuncSeparate(GLenum(blend_[0]), GLenum(blend_[1]), GLenum(blend_[2]), GLenum(blend_[3])); gl::BlendEquationSeparate(GLenum(blend_[4]), GLenum(blend_[5])); glPointSize(point_);
        glColorMask(color_[0], color_[1], color_[2], color_[3]); glDepthMask(depth_);
        glPolygonMode(GL_FRONT_AND_BACK, GLenum(polygon_[0]));
        gl::BindBuffer(GL_UNIFORM_BUFFER, GLuint(uniform_));
        gl::BindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(draw_)); gl::BindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(read_));
        glViewport(viewport_[0], viewport_[1], viewport_[2], viewport_[3]);
        gl::BindVertexArray(GLuint(vertices_)); gl::UseProgram(GLuint(program_));
    }
    Saved(const Saved&) = delete;
    Saved& operator=(const Saved&) = delete;
    int texture(int unit) const { return texture_[unit]; }
    static constexpr int units = 24;

private:
    static constexpr GLenum switches[] = {GL_BLEND, GL_DEPTH_TEST, GL_CULL_FACE, GL_SCISSOR_TEST, GL_STENCIL_TEST};
    GLint program_ = 0, vertices_ = 0, active_ = 0, draw_ = 0, read_ = 0, viewport_[4]{}, uniform_ = 0, polygon_[2]{}, texture_[units]{}, sampler_[units]{}, blend_[6]{};
    GLfloat point_ = 1;
    GLboolean color_[4]{}, depth_ = GL_TRUE, on_[std::size(switches)]{};
};

GLuint bound(int unit) {
    GLint id = 0;
    gl::ActiveTexture(GL_TEXTURE0 + unit);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &id);
    return GLuint(id);
}

// The texture of one attachment of the framebuffer that is bound for reading.
GLuint attached(int index) {
    GLint type = GL_NONE, id = 0;
    gl::GetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + index, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
    if (type == GL_TEXTURE) gl::GetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + index, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &id);
    return GLuint(id);
}
// The game draws color, glow and normals into one framebuffer. The normals of the occlusion pass lead to it.
void find_scene(GLuint normal, GLuint& color, GLuint& glow) {
    static GLuint scene = 0;
    const auto fits = [&](GLuint id) { gl::BindFramebuffer(GL_READ_FRAMEBUFFER, id); return attached(2) == normal; };
    if (!scene || !gl::IsFramebuffer(scene) || !fits(scene)) {
        scene = 0;
        for (GLuint id = 1; id < 512 && !scene; ++id) if (gl::IsFramebuffer(id) && fits(id)) scene = id;
        if (!scene) throw std::runtime_error("The framebuffer of the scene was not found");
    }
    color = attached(0); glow = attached(1);
    if (!color || !glow) throw std::runtime_error("The framebuffer of the scene has no color texture");
}

// One line for support: what the light costs on this graphics card.
void report(int width, int height) {
    double sum = 0;
    std::string text;
    char part[64];
    for (int i = 0; i < Pipeline::Count; ++i) {
        sum += pipeline->times()[i];
        sprintf_s(part, ", %s %.2f", Pipeline::pass_names[i], pipeline->times()[i]);
        text += part;
    }
    sprintf_s(part, "%.2f ms at %dx%d", sum, width, height);
    say("info", "Graphics card time for the light: " + std::string(part) + text);
}

// In the occlusion pass of the game its program is active and its input textures are bound.
// When that pass is switched off in the graphics options, the framebuffer of the terrain leads to the same textures.
void collect_scene(bool occlusion) {
    const Saved saved;
    Input in;
    if (occlusion) {
        in.depth = GLuint(saved.texture(0)); in.normal = GLuint(saved.texture(2));  // unit 1 is noise
        if (!in.depth || !in.normal) throw std::runtime_error("The game's occlusion pass has no input");
        find_scene(in.normal, in.color, in.glow);
    } else {
        gl::BindFramebuffer(GL_READ_FRAMEBUFFER, ground_framebuffer);
        in.color = attached(0); in.glow = attached(1); in.normal = attached(2);
        GLint type = GL_NONE, id = 0;
        gl::GetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
        if (type == GL_TEXTURE) gl::GetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &id);
        in.depth = GLuint(id);
        if (!in.color || !in.glow || !in.normal || !in.depth) { ground = {}; return; }  // a map or a preview, not the world
    }
    GLint width = 0, height = 0;
    gl::ActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, in.color);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width); glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
    if (width < 8 || height < 8) throw std::runtime_error("The game's color buffer has no size");
    in.width = width; in.height = height;

    if (occlusion) {
        const auto& o = occlusion_uniforms;
        number(current, o.near_plane, &in.near_plane, 1); number(current, o.far_plane, &in.far_plane, 1);
        number(current, o.fog, &in.fog); number(current, o.ground_fog, &in.ground_fog); number(current, o.ground_fog_height, &in.ground_fog_height);
    }
    {
        const auto p = world_program;
        const auto& u = world_uniforms[p];
        gl::GetUniformfv(p, u.view, in.view.data()); gl::GetUniformfv(p, u.projection, in.projection.data());
        if (!occlusion) {
            in.near_plane = -in.projection[14] / (in.projection[10] + 1); in.far_plane = -in.projection[14] / (in.projection[10] - 1);
            if (whole(p, at(p, "fog"))) number(p, at(p, "fogDensity"), &in.fog);
        }
        for (int i = 0; i < 4; ++i) if (u.shadow[i] >= 0) gl::GetUniformfv(p, u.shadow[i], in.shadow_matrix[i].data());
        if (u.cascade_near >= 0) gl::GetUniformfv(p, u.cascade_near, in.cascade_near.data());
        if (u.cascade_far >= 0) gl::GetUniformfv(p, u.cascade_far, in.cascade_far.data());
        number(p, u.range, &in.shadow_range, 1);
        if (whole(p, u.shadows)) {
            in.cascades = whole(p, u.cascades) ? 4 : 1;
            in.shadow = ground_shadow ? ground_shadow : bound(whole(p, u.shadow_map));
        }
        if (u.sun_map >= 0 && u.scale >= 0) { in.sun_map = ground_sun ? ground_sun : bound(whole(p, u.sun_map)); number(p, u.scale, &in.world_scale); }
        float color[4]{7, 7, 7}, direction[4]{};
        if (u.sun_color >= 0) gl::GetUniformfv(p, u.sun_color, color);
        gl::GetUniformfv(p, u.sun_direction, direction);
        for (int i = 0; i < 3; ++i) { in.sun_color[i] = color[i]; in.sun[i] = direction[i]; }
    }

    in.terrain = std::exchange(ground, {});
    shadow_map = in.shadow;
    if (static bool told = false; !std::exchange(told, true))
        say("info", "Shadows " + std::string(whole(world_program, world_uniforms[world_program].shadows) ? "on" : "off") + ", map " + std::to_string(in.shadow) + ", at the terrain " + std::to_string(ground_shadow));
    if (sun_view.framebuffer && sun_view.depth == in.shadow) { in.sun_paint = sun_view.paint; in.sun_glow = sun_view.glow; }
    picture = in;
    waiting = true;
}

// The maps of the terrain are bound while the game draws it. Later draws replace them.
void collect_ground() {
    const auto& u = world_uniforms[current];
    GLint active = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    const auto map = [&](GLint location) { return location >= 0 ? bound(whole(current, location)) : 0; };
    ground_shadow = whole(current, u.shadows) ? map(u.shadow_map) : 0; ground_sun = map(u.sun_map);
    ground.height = map(u.ground_height); ground.paint = map(u.ground_paint); ground.normal = map(u.ground_normal); ground.tint = map(u.ground_tint); ground.ambient = map(u.ambient_map);
    gl::ActiveTexture(GLenum(active));
    float offset[4]{};
    if (u.ground_offset >= 0) gl::GetUniformfv(current, u.ground_offset, offset);
    ground.offset = offset[0];
    number(current, u.scale, &ground.scale);
    GLint framebuffer = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
    ground_framebuffer = GLuint(framebuffer);
}

// Reports each reason once, so a missing sun view can be told from a call that never came.
void no_sun_view(const std::string& cause) {
    static std::vector<std::string> told;
    if (sun_view.framebuffer || told.size() > 12 || std::find(told.begin(), told.end(), cause) != told.end()) return;
    told.push_back(cause);
    say("info", "No colors from the sun's view: " + cause);
}
// The game draws everything the sun sees into a depth map. Two color textures beside it keep paint and glow of the objects.
void extend_sun_view() {
    GLint framebuffer = 0, type = GL_NONE, depth = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
    if (!framebuffer) return;
    if (!shadow_map) { no_sun_view("no picture with shadows yet"); return; }
    if (GLuint(framebuffer) != sun_view.framebuffer || sun_view.depth != shadow_map) {
        gl::GetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
        if (type != GL_TEXTURE) { no_sun_view("framebuffer " + std::to_string(framebuffer) + " keeps depth of kind " + std::to_string(type)); return; }
        gl::GetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &depth);
        if (GLuint(depth) != shadow_map) { no_sun_view("framebuffer " + std::to_string(framebuffer) + " draws depth " + std::to_string(depth) + ", shadows are in " + std::to_string(shadow_map)); return; }
        GLint before = 0, width = 0, height = 0, color = GL_NONE;
        gl::GetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &color);
        if (color != GL_NONE && GLuint(framebuffer) != sun_view.framebuffer) { no_sun_view("the shadow framebuffer already has colors of kind " + std::to_string(color)); return; }
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &before);
        glBindTexture(GL_TEXTURE_2D, shadow_map);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width); glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
        int i = 0;
        for (GLuint* id : {&sun_view.paint, &sun_view.glow}) {
            if (!*id) glGenTextures(1, id);
            glBindTexture(GL_TEXTURE_2D, *id);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            gl::FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + i++, GL_TEXTURE_2D, *id, 0);
        }
        glBindTexture(GL_TEXTURE_2D, GLuint(before));
        const GLenum buffers[]{GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT0 + 1};
        gl::DrawBuffers(2, buffers);
        if (gl::CheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) throw std::runtime_error("The sun's view cannot keep colors");
        sun_view.framebuffer = GLuint(framebuffer); sun_view.depth = shadow_map;
        say("info", "The sun's view keeps colors, " + std::to_string(width) + "x" + std::to_string(height));
    }
    // The game turns color writes off here. It turns them on again itself before it draws colors.
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    muted = false;
    const float none[4]{};
    gl::ClearBufferfv(GL_COLOR, 0, none); gl::ClearBufferfv(GL_COLOR, 1, none);
}

// The Environment mod draws day, night and weather. It says which sky water mirrors, and its cloud shadows replace those of this mod.
Settings with_environment(Settings s) {
    static MT2Environment_GetFn get = nullptr;
    static unsigned calls = 0;
    if (!get && calls++ % 300 == 0)
        if (const auto module = GetModuleHandleW(L"MT2Environment.dll")) {
            get = reinterpret_cast<MT2Environment_GetFn>(reinterpret_cast<void*>(GetProcAddress(module, "MT2Environment_Get")));
            if (static bool told = false; !std::exchange(told, true)) say(get ? "info" : "warn", get ? "Sky and clouds come from the Environment mod" : "The Environment mod has no MT2Environment_Get, so the own sky stays");
        }
    MT2EnvironmentState state{};
    state.size = sizeof state;
    if (!get || !get(&state)) return s;
    if (state.flags & MT2ENVIRONMENT_CLOUD_SHADOWS) s.clouds = 0;
    if (state.flags & MT2ENVIRONMENT_WEATHER) s.sky_top[3] = state.cloud_cover;
    if (state.flags & MT2ENVIRONMENT_DAY_NIGHT) {
        for (int i = 0; i < 3; ++i) { s.sky_top[i] = state.sky_top[i]; s.sky_horizon[i] = state.sky_horizon[i]; }
        s.sky_horizon[3] = state.daylight;
    }
    return s;
}

void light_picture() {
    const Saved saved;
#ifdef RADIANCE_LIVE
    if (std::exchange(reload, false)) try { live::load_shaders(); auto fresh = std::make_unique<Pipeline>(); fresh->create(); pipeline = std::move(fresh); say("info", "Shaders are read again"); } catch (const std::exception& error) { say("error", error.what()); }
#endif
    const auto& in = picture;
    const int width = in.width, height = in.height;
#ifdef RADIANCE_LIVE
    live::write_state(in);
#endif
    pipeline->render(in, with_environment(settings));
    if (++pictures == 600) report(width, height);
    if (!wrapper) gl::GenFramebuffers(1, &wrapper);
    gl::BindFramebuffer(GL_DRAW_FRAMEBUFFER, wrapper);
    gl::FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, in.color, 0);
    gl::BindFramebuffer(GL_READ_FRAMEBUFFER, pipeline->output_framebuffer());
    gl::BlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
#ifdef RADIANCE_LIVE
    live::record(pipeline->output_framebuffer(), width, height);
#endif
}

// A failure turns the mod off for this session and leaves the picture of the game.
void fail(const std::string& cause) {
    failed = true;
    settings.soft_shadows = settings.sky_light = settings.haze = settings.lamps = settings.mirror = 0;
    pipeline->set_world(settings);
    say("error", "Lighting is off: " + cause);
}

// A program without the changes of this mod would write white, glowing objects into the sun's view. It draws only its shadow there.
void keep_unknown_out(GLuint program) {
    const bool known = program < complete.size() && complete[program];
    if (known && !muted) return;
    GLint framebuffer = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
    if (GLuint(framebuffer) != sun_view.framebuffer) { muted = false; return; }
    const GLboolean color = known ? GL_TRUE : GL_FALSE;
    glColorMask(color, color, color, color);
    muted = !known;
    if (static std::vector<GLuint> told; muted && told.size() < 8 && std::find(told.begin(), told.end(), program) == told.end()) {
        told.push_back(program);
        say("warn", "Program " + std::to_string(program) + " has no colors for the sun's view");
    }
}
void APIENTRY use_program(GLuint program) {
    use_slot.original(program);
    current = program;
    if (program >= kinds.size()) kinds.resize(program + 64);
    auto& kind = kinds[program];
    if (kind == Kind::Unknown && program) kind = classify(program);
    // Programs of the terrain know the light color of every region, those of single objects do not.
    if (kind == Kind::World && (!world_program || world_uniforms[program].sun_map >= 0)) world_program = program;
    if (sun_view.framebuffer && program) keep_unknown_out(program);
}
// At some starts the game compiles its own file instead of the changed one. The basic shader of the engine is not among the changed files at all.
// Both get what they lack here, right before the game links them.
void complete_shaders(GLuint program) {
    GLuint shaders[8]{};
    GLsizei count = 0;
    gl::GetAttachedShaders(program, GLsizei(std::size(shaders)), &count, shaders);
    for (GLsizei i = 0; i < count; ++i) {
        GLint kind = 0, length = 0, good = 0;
        gl::GetShaderiv(shaders[i], GL_SHADER_TYPE, &kind); gl::GetShaderiv(shaders[i], GL_SHADER_SOURCE_LENGTH, &length);
        if (kind != GL_FRAGMENT_SHADER || length < 2) continue;
        std::string before(size_t(length), '\0');
        gl::GetShaderSource(shaders[i], length, nullptr, before.data());
        before.pop_back();
        auto text = before;
        const auto added = world::complete(text);
        if (added.empty()) continue;
#ifdef RADIANCE_LIVE
        if (live::fault() == "raw") continue;
        if (live::fault() == "mask") throw std::runtime_error("left out for a test");
#endif
        const auto compile = [&](const std::string& source) { const char* p = source.c_str(); gl::ShaderSource(shaders[i], 1, &p, nullptr); gl::CompileShader(shaders[i]); };
        compile(text);
        gl::GetShaderiv(shaders[i], GL_COMPILE_STATUS, &good);
        if (!good) {
            char cause[512]{};
            gl::GetShaderInfoLog(shaders[i], sizeof cause, nullptr, cause);
            compile(before);
            throw std::runtime_error(cause);
        }
        if (added != " sun view") say("warn", "The game used its own file for the shader of program " + std::to_string(program) + ". Added:" + added);
        else if (static bool told = false; !std::exchange(told, true)) say("info", "Shaders without light get their colors for the sun's view while the game loads");
    }
}
// The driver gives numbers of deleted programs to new ones.
void APIENTRY link_program(GLuint program) {
    if (program >= complete.size()) complete.resize(program + 64);
    complete[program] = false;
    try { complete_shaders(program); complete[program] = true; }
    catch (const std::exception& error) { say("warn", "The shader of program " + std::to_string(program) + " stays as the game has it: " + error.what()); }
    link_slot.original(program);
    if (program < kinds.size()) kinds[program] = Kind::Unknown;
}
// New settings arrive here, on the thread that draws.
void take_settings() {
    if (!crossing.changed.exchange(false) || failed) return;
    {
        const std::lock_guard lock(crossing.mutex);
        settings = crossing.settings;
        enabled = crossing.enabled;
    }
    pipeline->set_world(settings);
    pipeline->forget_history();
    pictures = 0;
#ifdef RADIANCE_LIVE
    reload = true;
#endif
}
void light_now() {
    if (!enabled || failed) return;
    try {
        if (!waiting && ground.height && world_program) { collect_scene(false); world_program = 0; }
        if (std::exchange(waiting, false)) light_picture();
    }
    catch (const std::exception& error) { fail(error.what()); }
}
// True when the draw call of the game is not needed.
bool take_over() {
    if (!enabled || failed || current >= kinds.size()) return false;
    if (kinds[current] == Kind::Finish) light_now();
    if (kinds[current] == Kind::World && !ground.height && world_uniforms[current].ground_height >= 0 && world_uniforms[current].ground_paint >= 0) collect_ground();
    if (kinds[current] != Kind::Occlusion || !world_program) return false;
    try { collect_scene(true); }
    catch (const std::exception& error) { fail(error.what()); return false; }
    world_program = 0;
    return true;
}
// The game clears only the depth before it draws the user interface. By then the light must be done.
void APIENTRY clear(GLbitfield mask) {
    if (mask == GL_DEPTH_BUFFER_BIT) { light_now(); take_settings(); }
    clear_slot.original(mask);
    if ((mask & GL_DEPTH_BUFFER_BIT) && enabled && !failed && settings.scene > 0) {
        try { extend_sun_view(); }
        catch (const std::exception& error) { fail(error.what()); }
    }
}
// The lab build writes down where the draws get their colors from.
void watch() {
#ifdef RADIANCE_LIVE
    live::watch_draw(current);
#endif
}
void APIENTRY draw_elements(GLenum mode, GLsizei count, GLenum type, const void* offset) { if (!take_over()) { watch(); draw_slot.original(mode, count, type, offset); } }
void APIENTRY draw_instanced(GLenum mode, GLsizei count, GLenum type, const void* offset, GLsizei instances) { if (!take_over()) { watch(); instanced_slot.original(mode, count, type, offset, instances); } }

void define(const char* key, Json schema) { request("config.define", {{"key", key}, {"schema", std::move(schema)}}); }
void read_settings() {
    const auto get = [](const char* key) { return request("config.get", {{"key", key}}); };
    const bool on = get("enabled").get<bool>();
    Settings s;
    s.bounce = s.occlusion = get("light").get<float>();
    s.shafts = s.haze = get("rays").get<float>();
    s.bloom = get("bloom").get<float>();
    const float colors = get("colors").get<float>();
    s.contrast = s.saturation = s.toning = colors;
    s.soft_shadows = get("soft_shadows").get<bool>() ? 1.f : 0.f;
    const auto quality = get("quality").get<std::string>();
    s.scene = quality == "Fast" ? 0.f : 1.f;
    s.rays = quality == "Ultra" ? 5.f : 2.f;
    s.mirror = get("reflections").get<bool>() ? 1.f : 0.f;
    s.clouds = get("clouds").get<bool>() ? 1.f : 0.f;
#ifdef RADIANCE_LIVE
    live::load_settings(s);
#endif
    if (!on) s.soft_shadows = s.sky_light = s.haze = s.lamps = s.mirror = 0;
    const std::lock_guard lock(crossing.mutex);
    crossing.settings = s;
    crossing.enabled = on;
    crossing.changed = true;
}
void MT2FW_CALL on_config(void*, const char*, size_t) {
    try { read_settings(); }
    catch (const std::exception& error) { log("error", std::string("Settings: ") + error.what()); }
}

void MT2FW_CALL on_update(void*, const char*, size_t) {
    if (!crossing.talks.exchange(false)) return;
    std::vector<std::pair<const char*, std::string>> lines;
    {
        const std::lock_guard lock(crossing.mutex);
        lines.swap(crossing.lines);
    }
    for (const auto& [level, message] : lines) log(level, message);
}

std::string game_file(const std::string& name) { return request("data.read", {{"path", "shaders/" + name}}).get<std::string>(); }

// Changes the shaders of the game's materials. A shader is read and written once with all its changes.
void change_shaders() {
    const std::string shade = world::shade(game_file("shade_h.glsl")), shadow = world::shadow(game_file("shadow_h.glsl"));
    struct Material { const char* name; bool lit, seen_by_sun; };
    for (const Material& m : std::initializer_list<Material>{
             {"checkerboard", true, true}, {"clutter", true, false}, {"colorise", false, true}, {"costume", true, true}, {"darkfresnel", false, true},
             {"dungeon", true, true}, {"dungeonborder", true, true}, {"dungeonceiling", true, true}, {"dungeonfloor", true, true}, {"dungeonportal", false, true},
             {"dungeonsky", false, true}, {"emissive", true, true}, {"flexwall", true, true}, {"floater", false, true}, {"fresnel", false, true},
             {"glass", true, false}, {"lakewater", true, false}, {"portal", false, true}, {"potion3D", true, true}, {"terrain", true, false}, {"tint", true, true}, {"water", true, false}}) {
        const std::string name = std::string(m.name) + "_f.glsl";
#ifdef RADIANCE_LIVE
        if (!live::fault().empty() && std::string_view(m.name) == "tint") continue;
#endif
        auto text = game_file(name);
        if (m.seen_by_sun) text = world::sun_view(text);
        if (std::string_view(m.name) == "water") text = world::water(text);
        if (m.lit && !(world::place(text, "shade_h.glsl", shade) && world::place(text, "shadow_h.glsl", shadow)))
            throw std::runtime_error("The game's shader has another structure: " + name);
        request("data.write", {{"path", "shaders/" + name}, {"text", text}});
    }
}
void release() {
    use_slot.restore(use_program); link_slot.restore(link_program); clear_slot.restore(clear); draw_slot.restore(draw_elements); instanced_slot.restore(draw_instanced);
    for (auto* token : {&config_token, &update_token}) if (*token) host->unsubscribe(host->context, std::exchange(*token, 0));
}
}
}

extern "C" MT2FW_EXPORT int MT2FW_CALL MT2FW_PluginQuery(MT2FW_PluginInfo* info) {
    if (!info || info->size < sizeof *info || info->abi_version != MT2FW_ABI_VERSION) return 0;
    info->id = radiance::mod_id;
    info->version = RADIANCE_VERSION;
    return 1;
}
extern "C" MT2FW_EXPORT int MT2FW_CALL MT2FW_PluginLoad(const MT2FW_Host* api) {
    using namespace radiance;
    if (!api || api->size < sizeof *api || api->abi_version != MT2FW_ABI_VERSION) return 0;
    host = api;
    try {
        define("enabled", {{"type", "boolean"}, {"default", true}, {"label", "New lighting"}});
        define("light", {{"type", "number"}, {"default", 1.0}, {"min", 0.0}, {"max", 2.0}, {"label", "Bounced light"}});
        define("quality", {{"type", "string"}, {"default", "High"}, {"options", {"Fast", "High", "Ultra"}}, {"label", "Quality"},
            {"description", "Fast uses only what the camera sees. High and Ultra add light from everything around it."}});
        define("reflections", {{"type", "boolean"}, {"default", true}, {"label", "Water reflections"}});
        define("soft_shadows", {{"type", "boolean"}, {"default", true}, {"label", "Soft shadows"}});
        define("rays", {{"type", "number"}, {"default", 1.0}, {"min", 0.0}, {"max", 2.0}, {"label", "Sun rays"}});
        define("clouds", {{"type", "boolean"}, {"default", true}, {"label", "Cloud shadows"}});
        define("bloom", {{"type", "number"}, {"default", 1.0}, {"min", 0.0}, {"max", 2.0}, {"label", "Glow of bright places"}});
        define("colors", {{"type", "number"}, {"default", 1.0}, {"min", 0.0}, {"max", 2.0}, {"label", "Rich colors"}});
        gl::load();
        use_slot.check(); link_slot.check(); clear_slot.check(); draw_slot.check(); instanced_slot.check();
        pipeline = std::make_unique<Pipeline>();
        {
            const Saved saved;
            pipeline->create();
        }
        read_settings();
        take_settings();
        change_shaders();
        config_token = host->subscribe(host->context, "config_changed", on_config, nullptr);
        update_token = host->subscribe(host->context, "update", on_update, nullptr);
        if (!config_token || !update_token) throw std::runtime_error("Event subscription failed");
        use_slot.replace(use_program); link_slot.replace(link_program); clear_slot.replace(clear); draw_slot.replace(draw_elements); instanced_slot.replace(draw_instanced);
        log("info", std::string("Lighting is ready on ") + reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
        return 1;
    } catch (const std::exception& error) {
        log("error", std::string("Load: ") + error.what());
        release();
        host = nullptr;
        return 0;
    }
}
extern "C" MT2FW_EXPORT void MT2FW_CALL MT2FW_PluginShutdown() {
    using namespace radiance;
    if (!host) return;
    release();
    host = nullptr;
}
