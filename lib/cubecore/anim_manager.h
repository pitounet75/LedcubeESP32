// Registre des animations, sélection, paramètres, repli, playlist et réaction aux secousses.
#pragma once
#include "animation.h"
#include "config.h"

class AnimManager {
public:
    // Remplace si l'id existe ; si c'est l'animation en cours, elle est relancée avec la nouvelle version.
    void add(const std::string& id, AnimKind kind, AnimFactory factory);
    void remove(const std::string& id);
    std::vector<AnimInfo> list() const;
    bool has(const std::string& id) const;

    bool select(const std::string& id, std::string& err);
    const std::string& current() const { return currentId_; }
    uint32_t generation() const { return generation_; }  // change à chaque (re)sélection réussie
    std::vector<ParamDef> currentParams() const;
    const ParamValues& paramValues() const { return values_; }
    void setParam(const std::string& name, double v);

    void setPlaylist(const PlaylistCfg& p);
    bool playlistActive() const { return playlist_.enabled && !playlist_.items.empty(); }
    void onShake(ShakeAction a);

    void renderFrame(Frame& f, float dt, const AudioState& audio, const ImuState& imu);
    const std::string& lastError() const { return lastError_; }
    void clearError() { lastError_.clear(); }

    static constexpr const char* kFallback = "plasma";

private:
    struct Entry { std::string id; AnimKind kind; AnimFactory factory; };
    int indexOf(const std::string& id) const;
    void startPlaylistItem(size_t i);
    void nextInList(bool random);
    uint32_t rnd();

    std::vector<Entry> entries_;
    std::unique_ptr<Animation> anim_;
    std::string currentId_;
    std::vector<ParamDef> defs_;
    ParamValues values_;
    std::string lastError_;
    float t_ = 0;
    bool needClear_ = true;
    PlaylistCfg playlist_;
    size_t plIndex_ = 0;
    float plElapsed_ = 0;
    float burstLeft_ = 0;
    int pendingShake_ = -1;
    uint32_t rng_ = 0x12345678;
    uint32_t generation_ = 0;
};
