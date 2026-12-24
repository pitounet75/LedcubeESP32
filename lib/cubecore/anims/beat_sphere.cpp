#include "builtin.h"
#include "color.h"

namespace {
class BeatSphere : public Animation {
    float radius_ = 1;
    float hue_ = 0;
    uint32_t lastBeat_ = 0;

public:
    std::vector<ParamDef> params() const override {
        return {pFloat("amortissement", 0.5, 10, 3), pFloat("rayon_max", 2, 8, 6.5), pFloat("pas_teinte", 0, 0.5, 0.08)};
    }
    bool render(RenderCtx& c, std::string&) override {
        const float rmax = (float)c.param("rayon_max", 6.5);
        if (c.audio.beatCount != lastBeat_) {
            lastBeat_ = c.audio.beatCount;
            radius_ = rmax;
            hue_ += (float)c.param("pas_teinte", 0.08);
        }
        radius_ -= (radius_ - 1.0f) * fminf(1.0f, (float)c.param("amortissement", 3) * c.dt);
        const float r = radius_ + c.audio.level * 1.5f;
        for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            const float dx = x - 4.5f, dy = y - 4.5f, dz = z - 4.5f;
            const float d = sqrtf(dx * dx + dy * dy + dz * dz);
            const float shell = 1.0f - fabsf(d - r) / 1.2f;
            const float core = d < r ? 0.15f : 0.0f;
            c.frame.at(x, y, z) = hsv2rgb(hue_ + d * 0.03f, 1, fmaxf(shell, core));
        }
        return true;
    }
};
}  // namespace
std::unique_ptr<Animation> makeBeatSphere() { return std::unique_ptr<Animation>(new BeatSphere()); }
