// The light passes. Input is what the game has drawn, output is one finished color texture.
#pragma once
#include "gl.h"
#include "shaders.h"  // generated from src/shaders
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <utility>

namespace radiance {
using Matrix = std::array<float, 16>;  // column major
using Vec4 = std::array<float, 4>;

inline Matrix multiply(const Matrix& a, const Matrix& b) {
    Matrix r{};
    for (int c = 0; c < 4; ++c) for (int i = 0; i < 4; ++i) for (int k = 0; k < 4; ++k) r[c * 4 + i] += a[k * 4 + i] * b[c * 4 + k];
    return r;
}
// Inverse of a rotation with a translation.
inline Matrix rigid_inverse(const Matrix& m) {
    Matrix r{};
    for (int c = 0; c < 3; ++c) for (int i = 0; i < 3; ++i) r[c * 4 + i] = m[i * 4 + c];
    for (int i = 0; i < 3; ++i) r[12 + i] = -(r[i] * m[12] + r[4 + i] * m[13] + r[8 + i] * m[14]);
    r[15] = 1;
    return r;
}

// Inverse of a matrix without perspective.
inline Matrix affine_inverse(const Matrix& m) {
    const auto at = [&](int r, int c) { return double(m[c * 4 + r]); };
    double cofactor[3][3];
    for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) {
        const int a = (r + 1) % 3, b = (r + 2) % 3, d = (c + 1) % 3, e = (c + 2) % 3;
        cofactor[r][c] = at(a, d) * at(b, e) - at(a, e) * at(b, d);
    }
    const double whole = at(0, 0) * cofactor[0][0] + at(0, 1) * cofactor[0][1] + at(0, 2) * cofactor[0][2];
    Matrix r{};
    if (std::abs(whole) < 1e-30) return r;
    for (int i = 0; i < 3; ++i) for (int k = 0; k < 3; ++k) r[k * 4 + i] = float(cofactor[k][i] / whole);
    for (int i = 0; i < 3; ++i) r[12 + i] = -float((cofactor[0][i] * m[12] + cofactor[1][i] * m[13] + cofactor[2][i] * m[14]) / whole);
    r[15] = 1;
    return r;
}

// The std140 block of common.glsl.
struct Block {
    Matrix view, view_inverse, previous;
    std::array<Matrix, 4> shadow;
    Vec4 cascade_near, cascade_far, lens, full, small, sun, sun_color, shadow_info, fog, strength, grade, previous_info;
    std::array<Matrix, 4> shadow_inverse;
    Vec4 volume, volume_before, terrain, reflections, world, sky_top, sky_horizon;
};
static_assert(sizeof(Block) == 11 * 64 + 19 * 16);

struct Settings {
    float bounce = 1, occlusion = 1, shafts = 1, contrast = 1, saturation = 1, bloom = 1, toning = 1, clouds = 1;
    float rays = 2;                             // through the coarse scene, for each light pixel
    float scene = 1, mirror = 1;                // light from the coarse 3D scene, water reflections
    float soft_shadows = 1, sky_light = 1, haze = 1, lamps = 1;
    Vec4 sky_top{0.20f, 0.48f, 1.05f, 0.5f}, sky_horizon{1.05f, 1.15f, 1.25f, 1};  // the mirrored sky, w: cloud cover and daylight
};

// Maps of the whole world that the game uses to draw the ground.
struct Terrain {
    GLuint height = 0, paint = 0, normal = 0, tint = 0, ambient = 0;
    float scale = 0, offset = 0;                // texture coordinate = (world position + offset) * scale
};

struct Input {
    GLuint sun_paint = 0, sun_glow = 0;         // what the sun sees: paint and glow of objects
    Terrain terrain;
    GLuint color = 0, glow = 0, normal = 0, depth = 0, shadow = 0, sun_map = 0;
    int width = 0, height = 0;
    Matrix view{}, projection{};
    float near_plane = 1, far_plane = 1;
    std::array<Matrix, 4> shadow_matrix{};
    Vec4 cascade_near{}, cascade_far{};
    int cascades = 0;
    float world_scale = 0;                      // world position to sun_map, the sun color of every region
    std::array<float, 3> sun{}, sun_color{};    // direction in world space, linear color
    float shadow_range = 1, fog = 0, ground_fog = 0, ground_fog_height = 0;
};

class Pipeline {
public:
    enum Pass { Prepare, Inject, Settle, Shrink, Gather, Accumulate, Smooth, Reflect, Combine, Count };
    static constexpr const char* pass_names[Count] = {"prepare", "inject", "settle", "shrink", "gather", "accumulate", "smooth", "reflect", "combine"};
    static constexpr int cells_x = 128, cells_y = 64, cells_z = 128;  // as in volume.glsl

    void create() {
        programs_[Prepare] = program(shaders::prepare_frag, {"sceneColor", "sceneGlow", "sceneNormal", "sceneDepth"});
        programs_[Gather] = program(shaders::volume_glsl + shaders::gather_frag, {"lightMap", "surfaceMap", "shadowMap", "volumeMap", "heightMap"});
        programs_[Inject] = program(shaders::inject_frag, {"sunPaint", "sunGlow", "lightMap", "surfaceMap", "shadowMap", "sunMap", "ambientMap", "heightMap", "volumeMap"}, shaders::volume_glsl + shaders::paint_glsl + shaders::inject_vert, shaders::inject_geom);
        source_ = gl::GetUniformLocation(programs_[Inject], "source");
        programs_[Settle] = program(shaders::volume_glsl + shaders::paint_glsl + shaders::settle_frag, {"terrainPaint", "terrainNormal", "terrainTint", "shadowMap", "sunMap", "ambientMap", "heightMap", "volumeMap", "freshMap"}, shaders::slices_vert, shaders::slices_geom);
        programs_[Shrink] = program(shaders::shrink_frag, {"finer"}, shaders::slices_vert, shaders::slices_geom);
        programs_[Reflect] = program(shaders::volume_glsl + shaders::reflect_frag, {"lightMap", "surfaceMap", "sceneNormal", "volumeMap", "heightMap"});
        programs_[Accumulate] = program(shaders::accumulate_frag, {"nowLight", "nowExtra", "oldLight", "oldExtra"});
        programs_[Smooth] = program(shaders::smooth_frag, {"lightMap", "extraMap", "surfaceMap"});
        programs_[Combine] = program(shaders::combine_frag, {"sceneColor", "sceneNormal", "sceneDepth", "lightMap", "extraMap", "surfaceMap", "brightMap", "sunMap", "reflectMap"});
        stride_ = gl::GetUniformLocation(programs_[Smooth], "stride");
        gl::GenVertexArrays(1, &vertices_);
        gl::GenSamplers(1, &plain_);
        for (const GLenum filter : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) gl::SamplerParameteri(plain_, filter, GL_LINEAR);
        for (const GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) gl::SamplerParameteri(plain_, wrap, GL_CLAMP_TO_EDGE);
        gl::GenBuffers(1, &uniforms_);
        gl::BindBuffer(GL_UNIFORM_BUFFER, uniforms_);
        gl::BufferData(GL_UNIFORM_BUFFER, sizeof(Block), nullptr, GL_STREAM_DRAW);
        gl::GenQueries(GLsizei(queries_.size() * queries_[0].size()), queries_[0].data());
    }

    // Leaves the finished picture in output(). The caller owns the GL state around this call.
    void render(const Input& in, const Settings& settings) {
        resize(in.width, in.height);
        upload(in, settings);
        glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST);
        glDepthMask(GL_FALSE); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        gl::BindVertexArray(vertices_);
        collect_times();
        glViewport(0, 0, small_width_, small_height_);

        mark(0);
        draw(Prepare, prepared_, {in.color, in.glow, in.normal, in.depth});
        gl::ActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, prepared_.texture[0]);
        gl::GenerateMipmap(GL_TEXTURE_2D);
        mark(Inject);
        if (block_.volume[3] > 0) build_scene(in); else { mark(Settle); mark(Shrink); }
        glViewport(0, 0, small_width_, small_height_);
        mark(Gather);
        const GLuint scene = volume_[volume_turn_].texture;
        draw(Gather, raw_, {prepared_.texture[0], prepared_.texture[1], in.shadow, {scene, GL_TEXTURE_3D}, {in.terrain.height, plain_}});
        mark(Accumulate);
        Target &now = history_[turn_], &old = history_[turn_ ^ 1];
        draw(Accumulate, now, {raw_.texture[0], raw_.texture[1], old.texture[0], old.texture[1]});
        mark(Smooth);
        const Target* from = &now;
        gl::UseProgram(programs_[Smooth]);
        for (int i = 0; i < 3; ++i) {
            gl::Uniform1i(stride_, 1 << i);
            draw(Smooth, smooth_[i & 1], {from->texture[0], from->texture[1], prepared_.texture[1]});
            from = &smooth_[i & 1];
        }
        mark(Reflect);
        if (settings.mirror > 0) draw(Reflect, mirror_, {prepared_.texture[0], prepared_.texture[1], in.normal, {scene, GL_TEXTURE_3D}, {in.terrain.height, plain_}});
        mark(Combine);
        glViewport(0, 0, width_, height_);
        draw(Combine, final_, {in.color, in.normal, in.depth, from->texture[0], from->texture[1], prepared_.texture[1], prepared_.texture[0], {in.sun_map, plain_}, mirror_.texture[0]});
        mark(Count);
        for (int i = 0; i < 9; ++i) { gl::ActiveTexture(GL_TEXTURE0 + i); glBindTexture(GL_TEXTURE_3D, 0); }
        turn_ ^= 1;
        frame_ = (frame_ + 1) % 4096;
        history_ready_ = true;
        query_turn_ = (query_turn_ + 1) % int(queries_.size());
    }

    // The lighting files of the game read their strengths from the same block, also while render() does not run.
    void set_world(const Settings& s) {
        GLint before = 0;
        glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &before);
        block_.world = {s.soft_shadows, s.sky_light, s.haze, s.lamps};
        block_.reflections = {s.mirror, s.scene, s.rays, 0};
        send();
        gl::BindBuffer(GL_UNIFORM_BUFFER, GLuint(before));
    }

    GLuint output_framebuffer() const { return final_.framebuffer; }
    GLuint output() const { return final_.texture[0]; }
    void forget_history() { history_ready_ = false; block_.volume[3] = 0; }
    // Smoothed GPU time of each pass in milliseconds.
    const std::array<double, Count>& times() const { return times_; }

private:
    struct Target { GLuint framebuffer = 0; std::array<GLuint, 2> texture{}; };
    static constexpr int levels = 6;            // of the coarse scene
    struct Volume { std::array<GLuint, levels> framebuffer{}; GLuint texture = 0; };
    // A texture for a pass. Without a sampler object its own filter settings count.
    struct Bound {
        GLuint id, sampler = 0;
        GLenum kind = GL_TEXTURE_2D;
        Bound(GLuint i) : id(i) {}
        Bound(GLuint i, GLuint s) : id(i), sampler(s) {}
        Bound(GLuint i, int k) : id(i), kind(GLenum(k)) {}
    };

    static GLuint shader(GLenum type, const std::string& text) {
        const GLuint id = gl::CreateShader(type);
        const char* source = text.c_str();
        gl::ShaderSource(id, 1, &source, nullptr);
        gl::CompileShader(id);
        GLint good = 0;
        gl::GetShaderiv(id, GL_COMPILE_STATUS, &good);
        if (!good) {
            char log[2048]{};
            gl::GetShaderInfoLog(id, sizeof log, nullptr, log);
            throw std::runtime_error(std::string("Shader does not compile: ") + log);
        }
        return id;
    }
    static GLuint program(const std::string& fragment, std::initializer_list<const char*> samplers, const std::string& vertex = {}, const std::string& geometry = {}) {
        const GLuint v = shader(GL_VERTEX_SHADER, vertex.empty() ? shaders::screen_vert : shaders::common_glsl + vertex), f = shader(GL_FRAGMENT_SHADER, shaders::common_glsl + fragment);
        const GLuint g = geometry.empty() ? 0 : shader(GL_GEOMETRY_SHADER, shaders::common_glsl + geometry);
        const GLuint id = gl::CreateProgram();
        gl::AttachShader(id, v); gl::AttachShader(id, f);
        if (g) gl::AttachShader(id, g);
        gl::LinkProgram(id);
        gl::DeleteShader(v); gl::DeleteShader(f);
        if (g) gl::DeleteShader(g);
        GLint good = 0;
        gl::GetProgramiv(id, GL_LINK_STATUS, &good);
        if (!good) {
            char log[2048]{};
            gl::GetProgramInfoLog(id, sizeof log, nullptr, log);
            throw std::runtime_error(std::string("Shader does not link: ") + log);
        }
        if (const GLuint block = gl::GetUniformBlockIndex(id, "RadianceFrame"); block != GL_INVALID_INDEX) gl::UniformBlockBinding(id, block, 0);
        gl::UseProgram(id);
        int unit = 0;
        for (const char* name : samplers) gl::Uniform1i(gl::GetUniformLocation(id, name), unit++);
        return id;
    }

    void target(Target& t, int width, int height, std::initializer_list<GLenum> formats, bool mips = false) {
        if (!t.framebuffer) gl::GenFramebuffers(1, &t.framebuffer);
        gl::BindFramebuffer(GL_FRAMEBUFFER, t.framebuffer);
        GLenum buffers[2]{};
        int i = 0;
        for (const GLenum format : formats) {
            if (!t.texture[i]) glGenTextures(1, &t.texture[i]);
            glBindTexture(GL_TEXTURE_2D, t.texture[i]);
            glTexImage2D(GL_TEXTURE_2D, 0, GLint(format), width, height, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
            const bool chain = mips && i == 0;
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, chain ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, chain ? 7 : 0);
            if (chain) gl::GenerateMipmap(GL_TEXTURE_2D);
            buffers[i] = GL_COLOR_ATTACHMENT0 + i;
            gl::FramebufferTexture2D(GL_FRAMEBUFFER, buffers[i], GL_TEXTURE_2D, t.texture[i], 0);
            ++i;
        }
        gl::DrawBuffers(i, buffers);
        if (const GLenum status = gl::CheckFramebufferStatus(GL_FRAMEBUFFER); status != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Light buffer is incomplete: " + std::to_string(status));
    }
    void grid(Volume& v, int count) {
        if (v.texture) return;
        glGenTextures(1, &v.texture);
        glBindTexture(GL_TEXTURE_3D, v.texture);
        for (int i = 0; i < count; ++i) gl::TexImage3D(GL_TEXTURE_3D, i, GL_RGBA16F, cells_x >> i, cells_y >> i, cells_z >> i, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, count > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, count > 1 ? GL_LINEAR : GL_NEAREST);
        for (const GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_3D, wrap, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAX_LEVEL, count - 1);
        gl::GenFramebuffers(count, v.framebuffer.data());
        for (int i = 0; i < count; ++i) {
            gl::BindFramebuffer(GL_FRAMEBUFFER, v.framebuffer[i]);
            gl::FramebufferTexture(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, v.texture, i);
        }
        if (const GLenum status = gl::CheckFramebufferStatus(GL_FRAMEBUFFER); status != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Scene buffer is incomplete: " + std::to_string(status));
    }
    // The coarse 3D scene of this picture. Points add up in fresh_, the second pass turns them into cells.
    void build_scene(const Input& in) {
        gl::ActiveTexture(GL_TEXTURE0);
        grid(fresh_, 1);
        for (auto& v : volume_) grid(v, levels);
        const Bound old{volume_[volume_turn_].texture, GL_TEXTURE_3D}, height{in.terrain.height, plain_}, sun{in.sun_map, plain_}, ambient{in.terrain.ambient, plain_};
        glViewport(0, 0, cells_x, cells_y);
        gl::BindFramebuffer(GL_FRAMEBUFFER, fresh_.framebuffer[0]);
        const float none[4]{};
        gl::ClearBufferfv(GL_COLOR, 0, none);
        use(Inject, {in.sun_paint, in.sun_glow, prepared_.texture[0], prepared_.texture[1], in.shadow, sun, ambient, height, old});
        glEnable(GL_BLEND);
        gl::BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
        gl::BlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
        glPointSize(1);
        if (in.shadow && in.sun_paint) {
            GLint w = 0, h = 0;
            gl::ActiveTexture(GL_TEXTURE4);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w); glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
            gl::Uniform1i(source_, 0);
            glDrawArrays(GL_POINTS, 0, (w / 4) * (h / 4));
        }
        gl::Uniform1i(source_, 1);
        glDrawArrays(GL_POINTS, 0, (small_width_ / 2) * (small_height_ / 2));
        glDisable(GL_BLEND);
        mark(Settle);
        volume_turn_ ^= 1;
        gl::BindFramebuffer(GL_FRAMEBUFFER, volume_[volume_turn_].framebuffer[0]);
        const auto& land = in.terrain;
        use(Settle, {{land.paint, plain_}, {land.normal, plain_}, {land.tint, plain_}, in.shadow, sun, ambient, height, old, {fresh_.texture, GL_TEXTURE_3D}});
        gl::DrawArraysInstanced(GL_TRIANGLES, 0, 3, cells_z);
        mark(Shrink);
        // Each level reads only the one before it, so reading and writing never meet.
        use(Shrink, {{volume_[volume_turn_].texture, GL_TEXTURE_3D}});
        gl::ActiveTexture(GL_TEXTURE0);
        for (int i = 1; i < levels; ++i) {
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_BASE_LEVEL, i - 1); glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAX_LEVEL, i - 1);
            gl::BindFramebuffer(GL_FRAMEBUFFER, volume_[volume_turn_].framebuffer[i]);
            glViewport(0, 0, cells_x >> i, cells_y >> i);
            gl::DrawArraysInstanced(GL_TRIANGLES, 0, 3, cells_z >> i);
        }
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_BASE_LEVEL, 0); glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAX_LEVEL, levels - 1);
    }
    // Where the coarse scene lies: around the point the camera looks at, larger for a far camera.
    Vec4 place_scene(const Matrix& eye) {
        const float down = (std::max)(-eye[9], 0.15f), t = std::clamp((std::max)(eye[13] - 15.f, 10.f) / down, 20.f, 6000.f);
        const float level = std::log2(t * 0.018f);
        if (std::abs(level - scene_level_) > 0.7f) scene_level_ = std::clamp(std::round(level), 0.f, 6.f);
        const float cell = std::exp2(scene_level_), snap = cell * 4;
        const auto corner = [&](int axis, float half) { return std::floor((eye[12 + axis] + eye[8 + axis] * t - half * cell) / snap) * snap; };
        return {corner(0, cells_x * 0.5f), corner(1, 20), corner(2, cells_z * 0.5f), cell};
    }
    void resize(int width, int height) {
        if (width == width_ && height == height_) return;
        width_ = width; height_ = height;
        small_width_ = (std::max)(1, (width + 1) / 2); small_height_ = (std::max)(1, (height + 1) / 2);
        gl::ActiveTexture(GL_TEXTURE0);
        target(prepared_, small_width_, small_height_, {GL_RGBA16F, GL_RGBA8}, true);
        target(raw_, small_width_, small_height_, {GL_RGBA16F, GL_RGBA16F});
        for (auto& t : history_) target(t, small_width_, small_height_, {GL_RGBA16F, GL_RGBA16F});
        for (auto& t : smooth_) target(t, small_width_, small_height_, {GL_RGBA16F, GL_RGBA16F});
        target(mirror_, small_width_, small_height_, {GL_RGBA16F});
        target(final_, width, height, {GL_RGBA8});
        history_ready_ = false;
    }

    // Starts again every nine hours, so a float keeps it exact enough for slow clouds.
    static float seconds() { return float(double(GetTickCount64() % 32400000) / 1000); }
    void send() {
        gl::BindBuffer(GL_UNIFORM_BUFFER, uniforms_);
        gl::BufferData(GL_UNIFORM_BUFFER, sizeof block_, &block_, GL_STREAM_DRAW);
        gl::BindBufferBase(GL_UNIFORM_BUFFER, 0, uniforms_);
    }
    void upload(const Input& in, const Settings& s) {
        Block& b = block_;
        b.view = in.view;
        b.view_inverse = rigid_inverse(in.view);
        b.previous = previous_;
        b.shadow = in.shadow_matrix;
        for (int i = 0; i < 4; ++i) b.shadow_inverse[i] = affine_inverse(in.shadow_matrix[i]);
        b.volume_before = b.volume;
        b.volume = place_scene(b.view_inverse);
        if (s.scene <= 0) b.volume[3] = 0;
        const auto& land = in.terrain;
        b.terrain = {land.scale, land.offset, 0, land.height && land.paint && land.normal && land.tint && land.ambient ? 1.f : 0.f};
        b.reflections = {s.mirror, s.scene, s.rays, 0};
        b.cascade_near = in.cascade_near; b.cascade_far = in.cascade_far;
        b.lens = {1 / in.projection[0], 1 / in.projection[5], in.near_plane, in.far_plane};
        b.full = {float(width_), float(height_), 1.f / width_, 1.f / height_};
        b.small = {float(small_width_), float(small_height_), 1.f / small_width_, 1.f / small_height_};
        const auto& d = in.sun;
        const float length = (std::max)(1e-6f, std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
        for (int i = 0; i < 3; ++i) b.sun[i] = (in.view[i] * d[0] + in.view[4 + i] * d[1] + in.view[8 + i] * d[2]) / length;
        b.sun[3] = in.shadow_range;
        b.sun_color = {in.sun_color[0], in.sun_color[1], in.sun_color[2], in.shadow && in.cascades ? 1.f : 0.f};
        b.shadow_info = {float(in.cascades), seconds(), s.clouds, 0};
        b.fog = {in.fog, in.ground_fog, in.ground_fog_height, float(frame_)};
        b.strength = {s.bounce, s.occlusion, s.shafts, 0};
        b.grade = {s.contrast, s.saturation, s.bloom, s.toning};
        b.previous_info = {history_ready_ ? 1.f : 0.f, in.sun_map ? in.world_scale : 0.f, 0, 0};
        b.world = {s.soft_shadows, s.sky_light, s.haze, s.lamps};
        b.sky_top = s.sky_top; b.sky_horizon = s.sky_horizon;
        send();
        previous_ = multiply(in.projection, in.view);
    }

    void use(Pass pass, std::initializer_list<Bound> textures) {
        gl::UseProgram(programs_[pass]);
        int unit = 0;
        for (const Bound& t : textures) {
            gl::ActiveTexture(GL_TEXTURE0 + unit);
            gl::BindSampler(unit++, t.sampler);
            glBindTexture(t.kind, t.id);
        }
    }
    void draw(Pass pass, const Target& to, std::initializer_list<Bound> textures) {
        gl::BindFramebuffer(GL_FRAMEBUFFER, to.framebuffer);
        use(pass, textures);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    // GPU clock marks around the passes, read a few pictures later so that nothing waits.
    void mark(int i) { gl::QueryCounter(queries_[query_turn_][i], GL_TIMESTAMP); asked_[query_turn_] = true; }
    void collect_times() {
        if (!asked_[query_turn_]) return;
        GLint ready = 0;
        gl::GetQueryObjectiv(queries_[query_turn_][Count], GL_QUERY_RESULT_AVAILABLE, &ready);
        if (!ready) return;
        GLuint64 t[Count + 1];
        for (int i = 0; i <= Count; ++i) gl::GetQueryObjectui64v(queries_[query_turn_][i], GL_QUERY_RESULT, &t[i]);
        for (int i = 0; i < Count; ++i) {
            const double ms = double(t[i + 1] - t[i]) / 1e6;
            times_[i] = times_[i] ? times_[i] * 0.95 + ms * 0.05 : ms;
        }
    }

    std::array<GLuint, Count> programs_{};
    GLuint vertices_ = 0, uniforms_ = 0;
    GLint stride_ = -1;
    GLint source_ = -1;
    GLuint plain_ = 0;                          // sampler object: linear, no smaller levels
    Volume fresh_;
    std::array<Volume, 2> volume_;
    int volume_turn_ = 0;
    float scene_level_ = 100;
    int width_ = 0, height_ = 0, small_width_ = 0, small_height_ = 0, turn_ = 0, frame_ = 0, query_turn_ = 0;
    bool history_ready_ = false;
    Matrix previous_{};
    Block block_{};
    Target prepared_, raw_, mirror_, final_;
    std::array<Target, 2> history_, smooth_;
    std::array<std::array<GLuint, Count + 1>, 4> queries_{};
    std::array<bool, 4> asked_{};
    std::array<double, Count> times_{};
};
}
