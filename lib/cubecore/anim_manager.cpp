#include "anim_manager.h"

void AnimManager::add(const std::string& id, AnimKind kind, AnimFactory factory) {
    int i = indexOf(id);
    if (i >= 0) entries_[i] = {id, kind, std::move(factory)};
    else entries_.push_back({id, kind, std::move(factory)});
    if (i >= 0 && id == currentId_) { std::string e; select(id, e); }
}

void AnimManager::remove(const std::string& id) {
    int i = indexOf(id);
    if (i < 0) return;
    entries_.erase(entries_.begin() + i);
    if (currentId_ == id) { std::string e; select(kFallback, e); }
}

std::vector<AnimInfo> AnimManager::list() const {
    std::vector<AnimInfo> v;
    for (const Entry& e : entries_) v.push_back({e.id, e.kind});
    return v;
}

bool AnimManager::has(const std::string& id) const { return indexOf(id) >= 0; }

int AnimManager::indexOf(const std::string& id) const {
    for (size_t i = 0; i < entries_.size(); i++)
        if (entries_[i].id == id) return (int)i;
    return -1;
}

bool AnimManager::select(const std::string& id, std::string& err) {
    const int i = indexOf(id);
    if (i < 0) { err = "animation inconnue : " + id; return false; }
    std::unique_ptr<Animation> a = entries_[i].factory();
    if (!a) { err = "création impossible : " + id; return false; }
    std::string berr;
    if (!a->begin(berr)) {
        lastError_ = id + " : " + berr;
        err = lastError_;
        if (id != kFallback) { std::string e2; select(kFallback, e2); }
        return false;
    }
    anim_ = std::move(a);
    currentId_ = id;
    defs_ = anim_->params();
    values_.clear();
    for (const ParamDef& d : defs_) values_[d.name] = d.def;
    t_ = 0;
    needClear_ = true;
    generation_++;
    return true;
}

std::vector<ParamDef> AnimManager::currentParams() const { return defs_; }

void AnimManager::setParam(const std::string& name, double v) {
    for (const ParamDef& d : defs_) {
        if (d.name != name) continue;
        if (v < d.min) v = d.min;
        if (v > d.max) v = d.max;
        values_[name] = v;
        return;
    }
}

void AnimManager::setPlaylist(const PlaylistCfg& p) {
    playlist_ = p;
    plElapsed_ = 0;
    if (playlistActive()) startPlaylistItem(p.shuffle ? rnd() % p.items.size() : 0);
}

void AnimManager::startPlaylistItem(size_t i) {
    plIndex_ = i;
    plElapsed_ = 0;
    const PlaylistItem& it = playlist_.items[i];
    std::string err;
    if (!select(it.id, err)) { lastError_ = err; return; }
    for (const auto& kv : it.params) setParam(kv.first, kv.second);
}

uint32_t AnimManager::rnd() {
    rng_ = rng_ * 1664525u + 1013904223u;
    return rng_ >> 8;
}

void AnimManager::nextInList(bool random) {
    if (playlistActive()) {
        const size_t n = playlist_.items.size();
        size_t next = random && n > 1 ? (plIndex_ + 1 + rnd() % (n - 1)) % n : (plIndex_ + 1) % n;
        startPlaylistItem(next);
        return;
    }
    // Hors playlist : on parcourt le registre, sans la mire de test.
    std::vector<int> pool;
    for (size_t i = 0; i < entries_.size(); i++)
        if (entries_[i].id != "test") pool.push_back((int)i);
    if (pool.empty()) return;
    int cur = -1;
    for (size_t k = 0; k < pool.size(); k++)
        if (entries_[pool[k]].id == currentId_) cur = (int)k;
    size_t k;
    if (random && pool.size() > 1) {
        do { k = rnd() % pool.size(); } while ((int)k == cur);
    } else {
        k = (cur + 1) % pool.size();
    }
    std::string err;
    select(entries_[pool[k]].id, err);
}

void AnimManager::onShake(ShakeAction a) {
    if (a == ShakeAction::None) return;
    pendingShake_ = (int)a;
}

void AnimManager::renderFrame(Frame& f, float dt, const AudioState& audio, const ImuState& imu) {
    if (pendingShake_ >= 0) {
        const ShakeAction a = (ShakeAction)pendingShake_;
        pendingShake_ = -1;
        if (a == ShakeAction::Next) nextInList(false);
        else if (a == ShakeAction::Random) nextInList(true);
        else if (a == ShakeAction::Burst) burstLeft_ = 0.3f;
    }
    if (playlistActive()) {
        plElapsed_ += dt;
        if (plElapsed_ >= (float)playlist_.items[plIndex_].seconds) nextInList(playlist_.shuffle);
    }
    if (!anim_) { std::string e; if (!select(kFallback, e)) { f.clear(); return; } }
    if (needClear_) { f.clear(); needClear_ = false; }

    t_ += dt;
    RenderCtx ctx{t_, dt, f, audio, imu, values_};
    std::string err;
    if (!anim_->render(ctx, err)) {
        lastError_ = currentId_ + " : " + err;
        if (lastError_.size() > 300) lastError_.resize(300);
        if (currentId_ == kFallback) { anim_.reset(); f.clear(); }
        else { std::string e; select(kFallback, e); }
    }
    if (burstLeft_ > 0) {
        burstLeft_ -= dt;
        for (auto& p : f.px) p = {255, 255, 255};
        if (burstLeft_ <= 0) needClear_ = true;
    }
}
