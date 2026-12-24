// Sable / eau qui suit la gravité mesurée par l'IMU (automate cellulaire sur la grille 10³).
#include "builtin.h"
#include "color.h"
#include <algorithm>

namespace {
class Sand : public Animation {
    struct G { int8_t x, y, z; };
    std::vector<G> grains_;
    uint8_t occ_[NVOX] = {};
    float acc_ = 0;
    uint32_t rng_ = 7;
    int count_ = 0;
    uint32_t rnd() { rng_ = rng_ * 1664525u + 1013904223u; return rng_ >> 8; }

    void reset(int n) {
        grains_.clear();
        for (auto& o : occ_) o = 0;
        count_ = n;
        while ((int)grains_.size() < n) {
            G g{(int8_t)(rnd() % N), (int8_t)(rnd() % N), (int8_t)(rnd() % N)};
            if (occ_[vidx(g.x, g.y, g.z)]) continue;
            occ_[vidx(g.x, g.y, g.z)] = 1;
            grains_.push_back(g);
        }
    }

    bool tryMove(G& g, int dx, int dy, int dz) {
        const int nx = g.x + dx, ny = g.y + dy, nz = g.z + dz;
        if (!inCube(nx, ny, nz) || occ_[vidx(nx, ny, nz)]) return false;
        occ_[vidx(g.x, g.y, g.z)] = 0;
        occ_[vidx(nx, ny, nz)] = 1;
        g.x = nx; g.y = ny; g.z = nz;
        return true;
    }

    void step(float gx, float gy, float gz, float fluid) {
        // Les grains les plus « bas » bougent en premier.
        std::sort(grains_.begin(), grains_.end(), [&](const G& a, const G& b) {
            return a.x * gx + a.y * gy + a.z * gz > b.x * gx + b.y * gy + b.z * gz;
        });
        struct O { int dx, dy, dz; float d; };
        O down[26]; int nd = 0;
        O side[26]; int ns = 0;
        for (int dz = -1; dz <= 1; dz++) for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
            if (!dx && !dy && !dz) continue;
            const float len = sqrtf((float)(dx * dx + dy * dy + dz * dz));
            const float d = (dx * gx + dy * gy + dz * gz) / len;
            if (d > 0.5f) down[nd++] = {dx, dy, dz, d};
            else if (fabsf(d) < 0.2f) side[ns++] = {dx, dy, dz, d};
        }
        std::sort(down, down + nd, [](const O& a, const O& b) { return a.d > b.d; });
        for (G& g : grains_) {
            bool moved = false;
            for (int i = 0; i < nd && !moved; i++) {
                // à égalité de pente, on choisit au hasard pour éviter les tas biaisés
                int j = i;
                while (j + 1 < nd && fabsf(down[j + 1].d - down[i].d) < 1e-3f) j++;
                const int span = j - i + 1, start = rnd() % span;
                for (int k = 0; k < span && !moved; k++) {
                    const O& o = down[i + (start + k) % span];
                    moved = tryMove(g, o.dx, o.dy, o.dz);
                }
                i = j;
            }
            if (!moved && ns > 0 && (rnd() % 1000) < fluid * 1000) {
                const O& o = side[rnd() % ns];
                tryMove(g, o.dx, o.dy, o.dz);
            }
        }
    }

public:
    std::vector<ParamDef> params() const override {
        return {pInt("grains", 20, 600, 150), pFloat("fluidite", 0, 1, 0.5), pColor("couleur", 0xE0A030), pFloat("vitesse", 5, 60, 30)};
    }
    bool render(RenderCtx& c, std::string&) override {
        const int n = (int)c.param("grains", 150);
        if (n != count_) reset(n);
        float gx = c.imu.gx, gy = c.imu.gy, gz = c.imu.gz;
        const float gl = sqrtf(gx * gx + gy * gy + gz * gz);
        if (gl < 0.1f) { gx = 0; gy = 0; gz = -1; } else { gx /= gl; gy /= gl; gz /= gl; }
        acc_ += c.dt;
        const float period = 1.0f / (float)c.param("vitesse", 30);
        for (int s = 0; acc_ >= period && s < 4; s++) { acc_ -= period; step(gx, gy, gz, (float)c.param("fluidite", 0.5)); }
        if (acc_ > period) acc_ = 0;
        c.frame.clear();
        const Rgb col = rgbFromHex((uint32_t)c.param("couleur", 0xE0A030));
        for (const G& g : grains_) {
            const float shade = 0.55f + 0.45f * ((g.x * 7 + g.y * 13 + g.z * 3) % 5) / 4.0f;
            Rgb p = scaleRgb(col, shade);
            if (!p.r && !p.g && !p.b) p = {1, 1, 1};
            c.frame.at(g.x, g.y, g.z) = p;
        }
        return true;
    }
};
}  // namespace
std::unique_ptr<Animation> makeSand() { return std::unique_ptr<Animation>(new Sand()); }
