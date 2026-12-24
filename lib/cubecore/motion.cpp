#include "motion.h"
#include <math.h>

bool Motion::configure(const ImuCfg& cfg, std::string& err) {
    const std::string& m = cfg.axisMap;
    if (m.size() != 6) { err = "axisMap : format attendu « +x+y+z »"; return false; }
    int axis[3];
    float sign[3];
    bool used[3] = {};
    for (int i = 0; i < 3; i++) {
        const char s = m[2 * i], a = m[2 * i + 1];
        if ((s != '+' && s != '-') || a < 'x' || a > 'z') { err = "axisMap : format attendu « +x+y+z »"; return false; }
        axis[i] = a - 'x';
        sign[i] = s == '-' ? -1.0f : 1.0f;
        if (used[axis[i]]) { err = "axisMap : axe utilisé deux fois"; return false; }
        used[axis[i]] = true;
    }
    for (int i = 0; i < 3; i++) { axis_[i] = axis[i]; sign_[i] = sign[i]; }
    threshold_ = cfg.shakeThreshold;
    return true;
}

void Motion::push(const ImuSample& s, float dt) {
    const float raw[3] = {s.ax, s.ay, s.az};
    const float a[3] = {sign_[0] * raw[axis_[0]], sign_[1] * raw[axis_[1]], sign_[2] * raw[axis_[2]]};
    time_ += dt;

    // Passe-bas, constante de temps 0,2 s.
    const float k = first_ ? 1.0f : fminf(1.0f, dt / 0.2f);
    first_ = false;
    ax_ += (a[0] - ax_) * k;
    ay_ += (a[1] - ay_) * k;
    az_ += (a[2] - az_) * k;
    const float n = sqrtf(ax_ * ax_ + ay_ * ay_ + az_ * az_);
    if (n > 0.2f) { st_.gx = -ax_ / n; st_.gy = -ay_ / n; st_.gz = -az_ / n; }
    st_.tempC = s.tempC;
    st_.present = true;

    // Secousse : écart à 1 g au-delà du seuil sur ≥ 2 échantillons en 300 ms, puis 1 s de pause.
    const float mag = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    st_.shake = false;
    if (fabsf(mag - 1.0f) > threshold_) {
        if (time_ - windowStart_ > 0.3f) { windowStart_ = time_; overCount_ = 0; }
        overCount_++;
        if (overCount_ >= 2 && time_ >= cooldownUntil_) {
            pending_ = true;
            st_.shake = true;
            st_.shakeCount++;
            cooldownUntil_ = time_ + 1.0f;
            overCount_ = 0;
            windowStart_ = -10;
        }
    }
}

bool Motion::takeShake() {
    const bool p = pending_;
    pending_ = false;
    return p;
}
