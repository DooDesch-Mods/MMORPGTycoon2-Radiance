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
// live.txt next to the shaders: one "name value" in each line
inline void load_settings(Settings& s) {
    std::ifstream file(folder() + "/../../lab/live.txt");
    const std::map<std::string, float*> names{{"bounce", &s.bounce}, {"occlusion", &s.occlusion}, {"shafts", &s.shafts}, {"contact", &s.contact}, {"contrast", &s.contrast}, {"saturation", &s.saturation},
        {"bloom", &s.bloom}, {"clouds", &s.clouds}, {"scene", &s.scene}, {"rays", &s.rays}, {"mirror", &s.mirror}, {"toning", &s.toning}, {"soft_shadows", &s.soft_shadows}, {"sky_light", &s.sky_light}, {"haze", &s.haze}, {"lamps", &s.lamps}};
    std::string name; float value;
    while (file >> name >> value) { if (!names.contains(name)) throw std::runtime_error("Unknown strength " + name); *names.at(name) = value; }
}
}
