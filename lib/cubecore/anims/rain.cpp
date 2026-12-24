#include "builtin.h"
#include "color.h"
#include <stdlib.h>

namespace {
class Rain : public Animation {
    struct Drop { float x, y, z, v; };
    std::vector<Drop> drops_;
    uint32_t rng_ = 1;
    float frand() { rng_ = rng_ * 1103515245u + 12345u; return ((rng_ >> 8) & 0xFFFF) / 65535.0f; }

public:
    std::vector<ParamDef> params() const override {
        return {pFloat("vitesse", 0.2, 5, 1), pFloat("densite", 0, 1, 0.3), pColor("couleur", 0x3080FF), pFloat("trainee", 0, 1, 0.6)};
    }
    bool render(RenderCtx& c, std::string&) override {
        const float speed = (float)c.param("vitesse", 1);
        const Rgb col = rgbFromHex((uint32_t)c.param("couleur", 0x3080FF));
        c.frame.fade((uint8_t)(255 * (1.0f - (float)c.param("trainee", 0.6)) * fminf(1.0f, c.dt * 30)));
        const float spawn = (float)c.param("densite", 0.3) * 40.0f * c.dt;  // gouttes par frame
        for (float s = spawn; s > 0; s -= 1.0f)
            if (s >= 1.0f || frand() < s) drops_.push_back({frand() * 9.99f, frand() * 9.99f, 9.99f, 4 + frand() * 4});
        for (size_t i = 0; i < drops_.size();) {
            Drop& d = drops_[i];
            d.z -= d.v * speed * c.dt;
            if (d.z < 0) { drops_[i] = drops_.back(); drops_.pop_back(); continue; }
            c.frame.at((int)d.x, (int)d.y, (int)d.z) = col;
            i++;
        }
        return true;
    }
};
}  // namespace
std::unique_ptr<Animation> makeRain() { return std::unique_ptr<Animation>(new Rain()); }
