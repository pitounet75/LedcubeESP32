#include "builtin.h"
#include "color.h"

namespace {
class Plasma : public Animation {
public:
    std::vector<ParamDef> params() const override {
        return {pFloat("vitesse", 0, 5, 1), pFloat("echelle", 0.2, 3, 1), pFloat("saturation", 0, 1, 1)};
    }
    bool render(RenderCtx& c, std::string&) override {
        const float t = c.t * (float)c.param("vitesse", 1);
        const float k = 0.5f * (float)c.param("echelle", 1);
        const float sat = (float)c.param("saturation", 1);
        for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            const float dx = x - 4.5f, dy = y - 4.5f, dz = z - 4.5f;
            float v = sinf(x * k + t) + sinf(y * k * 0.8f - t * 1.3f) + sinf((x + y + z) * k * 0.6f + t * 0.7f) +
                      sinf(sqrtf(dx * dx + dy * dy + dz * dz) * k * 1.2f - t);
            c.frame.at(x, y, z) = hsv2rgb(v / 8.0f + t * 0.05f, sat, 0.6f + 0.4f * sinf(v + t));
        }
        return true;
    }
};
}  // namespace
std::unique_ptr<Animation> makePlasma() { return std::unique_ptr<Animation>(new Plasma()); }
