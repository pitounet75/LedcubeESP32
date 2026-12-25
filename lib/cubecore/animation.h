// Interface commune des animations (C++, Lua, frames) et état des capteurs.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "cube_types.h"

enum class ParamType : uint8_t { Float, Int, Bool, Color, Choice };

struct ParamDef {
    std::string name;
    ParamType type;
    double min, max, def;
    std::vector<std::string> choices;
};

using ParamValues = std::map<std::string, double>;  // Color = 0xRRGGBB, Choice = index

inline ParamDef pFloat(const char* n, double mn, double mx, double d) { return {n, ParamType::Float, mn, mx, d, {}}; }
inline ParamDef pInt(const char* n, double mn, double mx, double d) { return {n, ParamType::Int, mn, mx, d, {}}; }
inline ParamDef pBool(const char* n, bool d) { return {n, ParamType::Bool, 0, 1, d ? 1.0 : 0.0, {}}; }
inline ParamDef pColor(const char* n, uint32_t d) { return {n, ParamType::Color, 0, 16777215, (double)d, {}}; }
inline ParamDef pChoice(const char* n, std::vector<std::string> c, int d) {
    return {n, ParamType::Choice, 0, (double)(c.size() - 1), (double)d, std::move(c)};
}

struct AudioState {
    float level = 0;
    float bands[16] = {};
    bool beat = false;
    uint32_t beatCount = 0;
    bool present = false;
    float bandPeakRaw = 0;  // pic glissant des bandes nettoyées, avant gain automatique (diagnostic)
};

// Gravité unitaire dans le repère du cube (x droite, y arrière, z haut) ; au repos (0,0,-1).
struct ImuState {
    float gx = 0, gy = 0, gz = -1;
    bool shake = false;
    uint32_t shakeCount = 0;
    float tempC = 0;
    bool present = false;
};

struct RenderCtx {
    float t, dt;
    Frame& frame;
    const AudioState& audio;
    const ImuState& imu;
    const ParamValues& params;
    double param(const char* name, double fallback = 0) const {
        auto it = params.find(name);
        return it == params.end() ? fallback : it->second;
    }
};

class Animation {
public:
    virtual ~Animation() = default;
    virtual std::vector<ParamDef> params() const { return {}; }
    virtual bool begin(std::string& err) { (void)err; return true; }
    virtual bool render(RenderCtx& ctx, std::string& err) = 0;  // false = erreur → repli
};

enum class AnimKind : uint8_t { Native, Lua, Frames };

struct AnimInfo {
    std::string id;
    AnimKind kind;
};

using AnimFactory = std::function<std::unique_ptr<Animation>()>;
