#include "builtin.h"
#include "color.h"

namespace {
class Spectrum : public Animation {
    float level_[N] = {};
    float peak_[N] = {};

public:
    std::vector<ParamDef> params() const override {
        return {pFloat("gain", 0.2, 5, 1.5), pFloat("chute", 0.5, 20, 6), pBool("pics", true)};
    }
    bool render(RenderCtx& c, std::string&) override {
        c.frame.clear();
        const float gain = (float)c.param("gain", 1.5), fall = (float)c.param("chute", 6);
        for (int x = 0; x < N; x++) {
            // 16 bandes → 10 colonnes (moyenne des bandes couvertes)
            const float b0 = x * 1.6f, b1 = b0 + 1.6f;
            float sum = 0, w = 0;
            for (int b = (int)b0; b < 16 && b < b1; b++) { sum += c.audio.bands[b]; w += 1; }
            const float v = w > 0 ? fminf(1.0f, sum / w * gain) * 10.0f : 0;
            level_[x] = v > level_[x] ? v : fmaxf(v, level_[x] - fall * c.dt);
            peak_[x] = level_[x] > peak_[x] ? level_[x] : fmaxf(0.0f, peak_[x] - fall * 0.3f * c.dt);
            const int h = (int)level_[x];
            for (int z = 0; z < h && z < N; z++)
                for (int y = 0; y < N; y++) {
                    const float depth = 1.0f - fabsf(y - 4.5f) / 6.0f;
                    c.frame.at(x, y, z) = hsv2rgb(0.33f - z * 0.033f, 1, depth);
                }
            if (c.param("pics", 1) > 0.5 && peak_[x] >= 1) {
                const int pz = (int)fminf(9.0f, peak_[x]);
                for (int y = 0; y < N; y++) c.frame.at(x, y, pz) = {255, 255, 255};
            }
        }
        return true;
    }
};
}  // namespace
std::unique_ptr<Animation> makeSpectrum() { return std::unique_ptr<Animation>(new Spectrum()); }
