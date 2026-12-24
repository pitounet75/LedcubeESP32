// Animation écrite en Lua, exécutée dans un bac à sable (mémoire et instructions plafonnées).
#pragma once
#include <string>
#include "animation.h"

struct lua_State;

class LuaAnimation : public Animation {
public:
    explicit LuaAnimation(std::string source, size_t heapLimit = 64 * 1024, uint32_t instrPerFrame = 1000000);
    ~LuaAnimation() override;
    std::vector<ParamDef> params() const override { return defs_; }
    bool begin(std::string& err) override;  // charge le script, lit `params`, appelle setup()
    bool render(RenderCtx& ctx, std::string& err) override;
    size_t memoryUsed() const { return used_; }

    // Accès internes pour l'API C (fonctions statiques du .cpp).
    RenderCtx* ctx_ = nullptr;
    uint32_t instr_ = 0;
    uint32_t instrLimit_;
    size_t used_ = 0, limit_;

private:
    bool call(int nargs, std::string& err);
    void pushSensors();
    std::string source_;
    lua_State* L_ = nullptr;
    std::vector<ParamDef> defs_;
    bool hasFrame_ = false, hasVoxel_ = false;
};
