// State of the Environment mod for other native mods.
//
// MT2Environment.dll exports MT2Environment_Get. Look it up at run time, so that a mod also works without
// Environment:
//
//     auto module = GetModuleHandleW(L"MT2Environment.dll");
//     auto get = module ? (MT2Environment_GetFn)GetProcAddress(module, "MT2Environment_Get") : nullptr;
//     MT2EnvironmentState state{sizeof(MT2EnvironmentState)};
//     if (get && get(&state)) { ... }
//
// The function can be called from every thread, does not block and can be called once per frame.
#ifndef MT2ENVIRONMENT_H
#define MT2ENVIRONMENT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Bits of MT2EnvironmentState::flags. A cleared bit means that the part is off in the settings or that no
// world is open, and that the game or another mod may draw it.
#define MT2ENVIRONMENT_DAY_NIGHT 1u // hour moves the sun, sky_top and sky_horizon hold the drawn sky
#define MT2ENVIRONMENT_WEATHER 2u   // clouds, wind, rain and snow
#define MT2ENVIRONMENT_CLOUD_SHADOWS 4u // Environment draws cloud shadows into the light of the world
#define MT2ENVIRONMENT_WETNESS 8u   // Environment draws wet ground and puddles

typedef struct MT2EnvironmentState {
    uint32_t size;  // The caller sets sizeof(MT2EnvironmentState). New fields are only added at the end.
    uint32_t flags; // MT2ENVIRONMENT_*
    float hour;     // 0 to 24, 12 is noon
    float daylight; // 0 at night, 1 by day
    float cloud_cover;   // 0 clear, 1 overcast
    float cloud_density; // 0 thin, 1 thunderstorm
    float wind_x; // World units per second. y points up.
    float wind_z;
    float rain;    // 0 to 1
    float snow;    // 0 to 1
    float fog;     // 0 to 1
    float wetness; // 0 dry, 1 soaked. Rises in rain and falls while the ground dries.
    float puddles; // 0 to 1, follows wetness more slowly
    float flash;   // 0 to 1, lightning in this moment
    float sky_top[3];     // Linear colour. By day in the scale 0.20, 0.48, 1.05.
    float sky_horizon[3]; // Linear colour. By day in the scale 1.05, 1.15, 1.25.
} MT2EnvironmentState;

// Fills state and returns 1. Returns 0 and leaves state alone when state is null, when its size is smaller
// than the first two fields or when no world is open. A smaller size than the current one is filled up to
// that size.
typedef int32_t (*MT2Environment_GetFn)(MT2EnvironmentState* state);

#ifdef __cplusplus
}
#endif

#endif
