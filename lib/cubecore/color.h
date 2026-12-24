// Outils couleur partagés (animations C++ et API Lua).
#pragma once
#include <math.h>
#include "cube_types.h"

// h, s, v dans 0..1 (h replié) → RGB 0..255.
inline Rgb hsv2rgb(float h, float s, float v) {
    h = h - floorf(h);
    s = s < 0 ? 0 : (s > 1 ? 1 : s);
    v = v < 0 ? 0 : (v > 1 ? 1 : v);
    const float hh = h * 6.0f;
    const int i = (int)hh % 6;
    const float f = hh - floorf(hh);
    const float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    float r, g, b;
    switch (i) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
    return {(uint8_t)(r * 255 + 0.5f), (uint8_t)(g * 255 + 0.5f), (uint8_t)(b * 255 + 0.5f)};
}

inline Rgb rgbFromHex(uint32_t c) { return {(uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c}; }
inline Rgb scaleRgb(Rgb c, float k) {
    k = k < 0 ? 0 : (k > 1 ? 1 : k);
    return {(uint8_t)(c.r * k), (uint8_t)(c.g * k), (uint8_t)(c.b * k)};
}
inline bool inCube(int x, int y, int z) { return x >= 0 && x < N && y >= 0 && y < N && z >= 0 && z < N; }
