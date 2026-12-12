#pragma once
// Weather state shared by the road shader, tyre effects and lightweight rain renderer. Rain is enabled with the Rain-wet road setting.
#include <cmath>

namespace Weather {

static float rain = 0.f;                                   // 0..0.8 rain intensity for streaks and puddle ripples
static const float fog = 0.f;
static bool rainRoad = false;                              // Settings > Rain-wet road
static float wet = 0.075f;                                   // dry-road default; Rain-wet road raises this smoothly for real wet sheen / puddles
static float sun = 0.f;                                    // warm low-sun amount 0..1 (set every frame from the time of day, see native-lib.cpp)
static float clock = 0.f;                                  // seconds
static float sunDir[3] = {0.f, 0.f, 0.f};                  // unit vector towards the sun (filled from the sky each frame)

static void update(float dt){
    clock += dt; if (clock > 4000.f) clock -= 4000.f;
    // A dry road must not look permanently rain-soaked. Keep only a faint natural surface sheen
    // when rain is disabled; the explicit Rain-wet road setting drives full wetness and ripples.
    const float drySheen = 0.055f + 0.025f * (0.5f + 0.5f * std::sin(clock * 0.0015708f));
    const float wetTarget = rainRoad ? 1.0f : drySheen;
    const float rainTarget = rainRoad ? 0.8f : 0.0f;
    const float wetRate = rainRoad ? 0.75f : 0.18f;  // wetting / drying is gradual, not a visible toggle pop
    wet += (wetTarget - wet) * (1.0f - std::exp(-std::max(dt, 0.0f) * wetRate));
    rain += (rainTarget - rain) * (1.0f - std::exp(-std::max(dt, 0.0f) * 1.4f));
}

}   // namespace Weather
