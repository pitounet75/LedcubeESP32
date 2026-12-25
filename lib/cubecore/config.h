// Configuration complète du cube et conversion JSON.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "mapping.h"
#include "pipeline.h"

struct PinCfg {
    int led[NLANES] = {16, 17, 18, 19, 23, 25, 26, 27};
    int wr = 4, dc = 13;
    int micSck = 32, micWs = 33, micSd = 35;
    int sda = 21, scl = 22;
};

struct AudioCfg {
    float gain = 1.0f;
    bool agc = true;
    float beatSensitivity = 1.5f;
    float smoothing = 0.6f;
};

enum class ShakeAction : uint8_t { None, Next, Random, Burst };

struct ImuCfg {
    std::string axisMap = "+x+y+z";
    float shakeThreshold = 1.5f;
    ShakeAction shakeAction = ShakeAction::Next;
};

struct PlaylistItem {
    std::string id;
    uint32_t seconds;
    std::map<std::string, double> params;
    bool operator==(const PlaylistItem& o) const { return id == o.id && seconds == o.seconds && params == o.params; }
};

struct PlaylistCfg {
    bool enabled = false;
    bool shuffle = false;
    std::vector<PlaylistItem> items;
    bool operator==(const PlaylistCfg& o) const { return enabled == o.enabled && shuffle == o.shuffle && items == o.items; }
    bool operator!=(const PlaylistCfg& o) const { return !(*this == o); }
};

struct CubeConfig {
    MappingCfg mapping;
    PinCfg pins;
    PipelineCfg led;
    uint16_t fps = 60;
    bool swapPairs = false;
    AudioCfg audio;
    ImuCfg imu;
    std::string startup = "plasma";
    PlaylistCfg playlist;
    std::string hostname = "ledcube";
};

CubeConfig defaultConfig();
// JSON complet ou partiel ; inout reste inchangé si false.
bool configFromJson(const std::string& json, CubeConfig& inout, std::string& err);
std::string configToJson(const CubeConfig& c);
// config.json écrite avant le mode chaîné (pas de clé "chain") : le mapping 8 sorties d'origine
// devient le mapping chaîné par défaut ; un mapping personnalisé garde ses sections séparées.
void migrateLegacyConfig(const std::string& json, CubeConfig& c);
const char* shakeActionName(ShakeAction a);
bool shakeActionFromName(const char* s, ShakeAction& a);
