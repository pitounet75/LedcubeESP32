#include "builtin.h"
#include "color.h"

namespace {
class Rainbow : public Animation {
public:
    std::vector<ParamDef> params() const override {
        return {pFloat("vitesse", 0, 5, 1), pChoice("axe", {"x", "y", "z", "diagonale"}, 3), pFloat("largeur", 0.2, 3, 1)};
    }
    bool render(RenderCtx& c, std::string&) override {
        const int axe = (int)c.param("axe", 3);
        const float speed = (float)c.param("vitesse", 1), width = (float)c.param("largeur", 1);
        for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            float pos = axe == 0 ? x : axe == 1 ? y : axe == 2 ? z : (x + y + z) / 3.0f;
            c.frame.at(x, y, z) = hsv2rgb(pos / (10.0f * width) - c.t * speed * 0.2f, 1, 1);
        }
        return true;
    }
};
}  // namespace
std::unique_ptr<Animation> makeRainbow() { return std::unique_ptr<Animation>(new Rainbow()); }
