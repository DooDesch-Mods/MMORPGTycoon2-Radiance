// Runs the light passes on buffers recorded from the game, without the game.
// bench check FILE.frag ...   compiles recorded shaders of the game with the changes of this mod
// bench INPUT.txt OUT.bmp [frames] [name=value ...]   shaders come from RADIANCE_SHADERS when it is set
#include "../src/pipeline.h"
#include "../src/world_shaders.h"
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <vector>

// Asks for the fast graphics card of a laptop.
extern "C" __declspec(dllexport) DWORD NvOptimusEnablement = 1;

namespace {
std::map<std::string, std::vector<float>> values;
std::map<std::string, std::string> files;

std::string slurp(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("Cannot read " + path);
    return {std::istreambuf_iterator<char>(f), {}};
}
GLuint load(const std::string& key, int& w, int& h) {
    if (!files.contains(key)) return 0;
    std::istringstream s(files[key]); std::string path; int depth = 0; s >> w >> h >> depth; std::getline(s >> std::ws, path);
    const auto data = slurp(path); GLuint id = 0; glGenTextures(1, &id); glBindTexture(GL_TEXTURE_2D, id);
    if (depth) glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, w, h, 0, GL_DEPTH_COMPONENT, GL_FLOAT, data.data());
    else glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, data.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return id;
}
radiance::Matrix matrix(const std::string& k) { radiance::Matrix m{}; auto& v = values[k]; for (size_t i = 0; i < 16 && i < v.size(); ++i) m[i] = v[i]; return m; }
template <size_t N> std::array<float, N> vec(const std::string& k) { std::array<float, N> r{}; auto& v = values[k]; for (size_t i = 0; i < N && i < v.size(); ++i) r[i] = v[i]; return r; }
float one(const std::string& k) { auto& v = values[k]; return v.empty() ? 0 : v[0]; }

void context() {
    WNDCLASSA c{}; c.lpfnWndProc = DefWindowProcA; c.hInstance = GetModuleHandleA(nullptr); c.lpszClassName = "radiance_bench"; c.style = CS_OWNDC; RegisterClassA(&c);
    HWND w = CreateWindowA("radiance_bench", "", WS_OVERLAPPED, 0, 0, 64, 64, nullptr, nullptr, c.hInstance, nullptr); HDC dc = GetDC(w);
    PIXELFORMATDESCRIPTOR p{}; p.nSize = sizeof p; p.nVersion = 1; p.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER; p.cColorBits = 32;
    SetPixelFormat(dc, ChoosePixelFormat(dc, &p), &p); HGLRC old = wglCreateContext(dc); wglMakeCurrent(dc, old);
    typedef HGLRC(WINAPI* Create)(HDC, HGLRC, const int*); auto create = reinterpret_cast<Create>(wglGetProcAddress("wglCreateContextAttribsARB"));
    const int want[] = {0x2091, 3, 0x2092, 3, 0x9126, 1, 0}; HGLRC core = create(dc, nullptr, want);
    if (!core || !wglMakeCurrent(dc, core)) throw std::runtime_error("No OpenGL 3.3 core context");
    wglDeleteContext(old); gl::load();
}
std::string compile(const std::string& text) {
    const GLuint id = gl::CreateShader(GL_FRAGMENT_SHADER); const char* p = text.c_str(); GLint good = 0; char log[4096]{};
    gl::ShaderSource(id, 1, &p, nullptr); gl::CompileShader(id); gl::GetShaderiv(id, GL_COMPILE_STATUS, &good); gl::GetShaderInfoLog(id, sizeof log, nullptr, log);
    return good ? "" : std::string(" ") + log;
}
int check(int argc, char** argv) {
    context(); std::cout << glGetString(GL_RENDERER) << "\n"; int bad = 0;
    for (int i = 2; i < argc; ++i) {
        std::string text = slurp(argv[i]);
        const std::string plain = text;
        if (text.find("return;", text.find("#ifdef DEPTHONLY")) != std::string::npos && text.find("#ifdef DEPTHONLY") != std::string::npos && std::string(argv[i]).find("terrain_f") == std::string::npos) try { text = radiance::world::sun_view(text); } catch (const std::exception& e) { std::cout << argv[i] << " sun view: " << e.what() << "\n"; ++bad; continue; }
        if (std::string(argv[i]).find("water_f") != std::string::npos && text.find("shade_detailed(vec3 color") != std::string::npos && std::string(argv[i]).find("lakewater") == std::string::npos) try { text = radiance::world::water(text); } catch (const std::exception& e) { std::cout << argv[i] << " water: " << e.what() << "\n"; ++bad; continue; }
        if (text.find("vec3 ambient_brdf(") != std::string::npos) try { text = radiance::world::shade(text); } catch (const std::exception& e) { std::cout << argv[i] << " shade: " << e.what() << "\n"; ++bad; continue; }
        if (text.find("float calculate_shadow_illumination(") != std::string::npos) try { text = radiance::world::shadow(text); } catch (const std::exception& e) { std::cout << argv[i] << " shadow: " << e.what() << "\n"; ++bad; continue; }
        const auto error = compile(text);
        // The test makes more variants than the game has, some of them never worked.
        if (!error.empty() && !compile(plain).empty()) { std::cout << argv[i] << " fails without the mod too\n"; continue; }
        std::cout << argv[i] << (error.empty() ? " ok" : " FAILED\n" + error) << "\n"; bad += !error.empty();
    }
    return bad ? 1 : 0;
}
}

int main(int argc, char** argv) {
    try {
        if (argc > 2 && std::string(argv[1]) == "check") return check(argc, argv);
        if (argc < 3) throw std::runtime_error("bench INPUT.txt OUT.bmp [frames] [name=value ...]");
        std::ifstream in(argv[1]); std::string line;
        while (std::getline(in, line)) {
            std::istringstream s(line); std::string kind, key; s >> kind >> key;
            if (kind == "file") std::getline(s >> std::ws, files[key]);
            else { float v; while (s >> v) values[key].push_back(v); }
        }
        const int frames = argc > 3 ? atoi(argv[3]) : 40;
        radiance::Settings settings; std::map<std::string, float*> names{{"bounce", &settings.bounce}, {"occlusion", &settings.occlusion}, {"shafts", &settings.shafts}, {"contact", &settings.contact}, {"contrast", &settings.contrast}, {"saturation", &settings.saturation}, {"bloom", &settings.bloom}, {"clouds", &settings.clouds}, {"scene", &settings.scene}, {"rays", &settings.rays}, {"mirror", &settings.mirror}, {"toning", &settings.toning}};
        for (int i = 4; i < argc; ++i) { std::string a = argv[i]; auto k = a.find('='); if (!names.contains(a.substr(0, k))) throw std::runtime_error("Unknown setting " + a); *names[a.substr(0, k)] = strtof(a.c_str() + k + 1, nullptr); }
        context(); std::cout << glGetString(GL_RENDERER) << "\n";
        if (char dir[MAX_PATH]; GetEnvironmentVariableA("RADIANCE_SHADERS", dir, MAX_PATH)) {
            const std::string d = std::string(dir) + "/";
            for (const auto& [name, target] : shaders::files) *target = slurp(d + name);
        }
        radiance::Input input; int w = 0, h = 0;
        input.color = load("color", input.width, input.height); input.glow = load("glow", w, h); input.normal = load("normal", w, h); input.depth = load("depth", w, h); input.shadow = load("shadow", w, h); input.sun_map = load("sunMap", w, h); input.world_scale = one("worldScale");
        input.sun_paint = load("sunPaint", w, h); input.sun_glow = load("sunGlow", w, h);
        auto& land = input.terrain; land.height = load("landHeight", w, h); land.paint = load("landPaint", w, h); land.normal = load("landNormal", w, h); land.tint = load("landTint", w, h); land.ambient = load("landAmbient", w, h);
        land.scale = one("landScale"); land.offset = one("landOffset");
        input.view = matrix("view"); input.projection = matrix("projection"); input.near_plane = one("near"); input.far_plane = one("far");
        for (int i = 0; i < 4; ++i) input.shadow_matrix[i] = matrix("shadow" + std::to_string(i));
        input.cascade_near = vec<4>("cascadeNear"); input.cascade_far = vec<4>("cascadeFar"); input.cascades = int(one("cascades"));
        input.sun = vec<3>("sun"); input.sun_color = vec<3>("sunColor");
        input.shadow_range = one("shadowRange"); input.fog = one("fog"); input.ground_fog = one("groundFog"); input.ground_fog_height = one("groundFogHeight");
        radiance::Pipeline pipeline; pipeline.create();
        for (int i = 0; i < frames; ++i) { pipeline.render(input, settings); glFlush(); if (i % 8 == 7) glFinish(); }
        glFinish();
        double sum = 0; for (int i = 0; i < radiance::Pipeline::Count; ++i) { sum += pipeline.times()[i]; std::printf("%-11s %.3f ms\n", radiance::Pipeline::pass_names[i], pipeline.times()[i]); }
        std::printf("total       %.3f ms at %dx%d, gl error %x\n", sum, input.width, input.height, glGetError());
        gl::BindFramebuffer(GL_FRAMEBUFFER, pipeline.output_framebuffer());
        std::vector<unsigned char> pixels(size_t(input.width) * input.height * 4); glReadPixels(0, 0, input.width, input.height, GL_BGRA, GL_UNSIGNED_BYTE, pixels.data());
        BITMAPFILEHEADER fh{0x4d42, DWORD(54 + pixels.size()), 0, 0, 54}; BITMAPINFOHEADER bh{40, input.width, input.height, 1, 32, 0, DWORD(pixels.size()), 0, 0, 0, 0};
        std::ofstream o(argv[2], std::ios::binary); o.write(reinterpret_cast<char*>(&fh), sizeof fh); o.write(reinterpret_cast<char*>(&bh), sizeof bh); o.write(reinterpret_cast<char*>(pixels.data()), std::streamsize(pixels.size()));
        return 0;
    } catch (const std::exception& error) { std::cerr << "error: " << error.what() << "\n"; return 1; }
}
