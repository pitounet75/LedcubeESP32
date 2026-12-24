// Mire de calibration du mapping : couleurs par sortie, plans X/Y/Z, origine et axes.
#include "builtin.h"

namespace {
class TestPattern : public Animation {
    const VoxelAddr* map_;

public:
    explicit TestPattern(const VoxelAddr* map) : map_(map) {}
    std::vector<ParamDef> params() const override {
        return {pChoice("mode", {"lanes", "planes", "origin"}, 0), pFloat("vitesse", 0.2, 5, 1)};
    }
    bool render(RenderCtx& c, std::string&) override {
        const int mode = (int)c.param("mode", 0);
        c.frame.clear();
        if (mode == 0) {
            for (int i = 0; i < NVOX; i++) c.frame.px[i] = kLaneColors[map_[i].out & 7];
        } else if (mode == 1) {
            const int step = (int)(c.t * 4 * c.param("vitesse", 1)) % 30;
            const int axis = step / 10, pos = step % 10;
            const Rgb col = axis == 0 ? Rgb{255, 0, 0} : axis == 1 ? Rgb{0, 255, 0} : Rgb{0, 0, 255};
            for (int a = 0; a < N; a++) for (int b = 0; b < N; b++) {
                if (axis == 0) c.frame.at(pos, a, b) = col;
                else if (axis == 1) c.frame.at(a, pos, b) = col;
                else c.frame.at(a, b, pos) = col;
            }
        } else {
            for (int i = 1; i < N; i++) {
                c.frame.at(i, 0, 0) = {255, 0, 0};
                c.frame.at(0, i, 0) = {0, 255, 0};
                c.frame.at(0, 0, i) = {0, 0, 255};
            }
            c.frame.at(0, 0, 0) = {255, 255, 255};
        }
        return true;
    }
};
}  // namespace
std::unique_ptr<Animation> makeTestPattern(const VoxelAddr* map) { return std::unique_ptr<Animation>(new TestPattern(map)); }
