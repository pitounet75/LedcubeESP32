// Types de base partagés : repère logique du cube et frame RGB.
#pragma once
#include <stdint.h>
#include <string.h>

struct Rgb {
    uint8_t r, g, b;
    bool operator==(const Rgb& o) const { return r == o.r && g == o.g && b == o.b; }
};

constexpr int N = 10;              // voxels par arête
constexpr int NVOX = 1000;         // N*N*N
constexpr int NLANES = 8;          // sorties de données
constexpr int LANE_MAX_LEDS = 250; // une carte entière quand A et B sont chaînées par R2

// x 0→9 gauche→droite, y 0→9 avant→arrière, z 0→9 bas→haut.
inline int vidx(int x, int y, int z) { return x + 10 * y + 100 * z; }

struct Frame {
    Rgb px[NVOX];
    Rgb& at(int x, int y, int z) { return px[vidx(x, y, z)]; }
    const Rgb& at(int x, int y, int z) const { return px[vidx(x, y, z)]; }
    void clear() { memset(px, 0, sizeof(px)); }
    // Multiplie chaque canal par (255-amount)/255.
    void fade(uint8_t amount) {
        const uint16_t k = 255 - amount;
        for (auto& p : px) {
            p.r = (uint8_t)((p.r * k) / 255);
            p.g = (uint8_t)((p.g * k) / 255);
            p.b = (uint8_t)((p.b * k) / 255);
        }
    }
};
