// Traitement de l'accéléromètre : gravité filtrée (repère du cube) et détection de secousse.
#pragma once
#include <string>
#include "animation.h"
#include "config.h"

struct ImuSample { float ax, ay, az; float tempC; };  // en g, repère du capteur (force mesurée)

class ImuSensor {
public:
    virtual ~ImuSensor() = default;
    virtual bool begin() = 0;
    virtual bool read(ImuSample& s) = 0;
};

class Motion {
public:
    // axisMap : 3 axes signés ; « -y+x+z » = x cube ← -y capteur, y cube ← +x capteur, z cube ← +z capteur.
    bool configure(const ImuCfg& cfg, std::string& err);
    void push(const ImuSample& s, float dt);
    ImuState state() const { return st_; }
    bool takeShake();  // vrai une fois par secousse

private:
    int axis_[3] = {0, 1, 2};
    float sign_[3] = {1, 1, 1};
    float threshold_ = 1.5f;
    float ax_ = 0, ay_ = 0, az_ = 1;  // accélération filtrée (repère cube)
    bool first_ = true;
    float time_ = 0, windowStart_ = -10, cooldownUntil_ = -10;
    int overCount_ = 0;
    bool pending_ = false;
    ImuState st_;
};
