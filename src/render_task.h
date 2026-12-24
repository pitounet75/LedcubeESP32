// Tâche de rendu (cœur 1) : animation → pipeline → DMA. Toute interaction passe par des
// commandes exécutées en début de frame, jamais directement depuis les autres tâches.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "anim_manager.h"
#include "config.h"
#include "led_driver.h"

struct RenderSnapshot {
    std::string anim;
    float fps = 0;
    uint32_t mA = 0;
    std::string lastError;
    bool playlist = false;
    std::vector<ParamDef> params;
    ParamValues values;
    std::vector<AnimInfo> list;
};

struct SensorSources {
    std::function<AudioState()> audio;
    std::function<ImuState()> imu;
    std::function<bool()> takeShake;
};

using RenderCmd = std::function<void(AnimManager&)>;

bool renderStart(const CubeConfig& cfg, LedDriver* led, SensorSources sensors, std::function<void(AnimManager&)> registerAll);
void renderPost(RenderCmd cmd);                         // exécutée par la tâche de rendu
void renderApplyConfig(const CubeConfig& cfg);          // mapping, LEDs, fps, playlist, IMU
void renderRawTest(int lane, int index);                // lane -1 = arrêt
RenderSnapshot renderSnapshot();
void renderCopyPreview(uint8_t out[NVOX * 3]);          // frame logique, ordre vidx
bool renderHealthy();                                   // au moins 1 s de frames envoyées
