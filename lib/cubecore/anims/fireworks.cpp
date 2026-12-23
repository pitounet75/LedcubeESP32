#include "builtin.h"
#include "color.h"

namespace {
class Fireworks : public Animation {
    struct P { float x, y, z, vx, vy, vz, life; Rgb c; bool rocket; };
    std::vector<P> ps_;
    float next_ = 0;
    uint32_t rng_ = 3;
    float frand() { rng_ = rng_ * 1103515245u + 12345u; return ((rng_ >> 8) & 0xFFFF) / 65535.0f; }

public:
    std::vector<ParamDef> params() const override {
        return {pFloat("frequence", 0.2, 5, 1), pInt("eclats", 10, 80, 40), pFloat("gravite", 0, 20, 6)};
    }
    bool render(RenderCtx& c, std::string&) override {
        c.frame.fade((uint8_t)fminf(255.0f, 600.0f * c.dt));
        next_ -= c.dt;
        if (next_ <= 0) {
            next_ = 1.0f / (float)c.param("frequence", 1) * (0.5f + frand());
            ps_.push_back({2 + frand() * 5, 2 + frand() * 5, 0, 0, 0, 9 + frand() * 3, 0, {255, 200, 120}, true});
        }
        const float g = (float)c.param("gravite", 6);
        const int shards = (int)c.param("eclats", 40);
        std::vector<P> born;
        for (size_t i = 0; i < ps_.size();) {
            P& p = ps_[i];
            p.vz -= g * c.dt;
            p.x += p.vx * c.dt; p.y += p.vy * c.dt; p.z += p.vz * c.dt;
            if (p.rocket && (p.vz <= 1.0f || p.z >= 8.5f)) {
                const Rgb col = hsv2rgb(frand(), 0.9f, 1);
                for (int k = 0; k < shards; k++) {
                    const float th = frand() * 6.2832f, ph = acosf(2 * frand() - 1), s = 3 + frand() * 2;
                    born.push_back({p.x, p.y, p.z, s * sinf(ph) * cosf(th), s * sinf(ph) * sinf(th), s * cosf(ph), 1.2f, col, false});
                }
                ps_[i] = ps_.back(); ps_.pop_back();
                continue;
            }
            if (!p.rocket) p.life -= c.dt;
            if ((!p.rocket && p.life <= 0) || !inCube((int)p.x, (int)p.y, (int)p.z) || p.z < 0) {
                ps_[i] = ps_.back(); ps_.pop_back();
                continue;
            }
            c.frame.at((int)p.x, (int)p.y, (int)p.z) = p.rocket ? p.c : scaleRgb(p.c, p.life / 1.2f + 0.1f);
            i++;
        }
        ps_.insert(ps_.end(), born.begin(), born.end());
        return true;
    }
};
}  // namespace
std::unique_ptr<Animation> makeFireworks() { return std::unique_ptr<Animation>(new Fireworks()); }
