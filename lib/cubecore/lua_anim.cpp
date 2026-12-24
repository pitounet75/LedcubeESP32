#include "lua_anim.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include "color.h"
#include "noise.h"

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

namespace {

LuaAnimation* self(lua_State* L) { return *(LuaAnimation**)lua_getextraspace(L); }

Frame& frameOf(lua_State* L) {
    LuaAnimation* a = self(L);
    if (!a->ctx_) luaL_error(L, "le cube n'est accessible que pendant frame() ou voxel()");
    return a->ctx_->frame;
}

int coord(lua_State* L, int i) { return (int)floorf((float)luaL_checknumber(L, i)); }
uint8_t chan(lua_State* L, int i) {
    float v = (float)luaL_optnumber(L, i, 0);
    return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
}
Rgb colorAt(lua_State* L, int i) { return {chan(L, i), chan(L, i + 1), chan(L, i + 2)}; }
void put(Frame& f, int x, int y, int z, Rgb c) { if (inCube(x, y, z)) f.at(x, y, z) = c; }

int l_set(lua_State* L) {
    Frame& f = frameOf(L);
    put(f, coord(L, 1), coord(L, 2), coord(L, 3), colorAt(L, 4));
    return 0;
}
int l_get(lua_State* L) {
    Frame& f = frameOf(L);
    const int x = coord(L, 1), y = coord(L, 2), z = coord(L, 3);
    Rgb c = inCube(x, y, z) ? f.at(x, y, z) : Rgb{0, 0, 0};
    lua_pushinteger(L, c.r); lua_pushinteger(L, c.g); lua_pushinteger(L, c.b);
    return 3;
}
int l_fill(lua_State* L) {
    Frame& f = frameOf(L);
    const Rgb c = colorAt(L, 1);
    for (auto& p : f.px) p = c;
    return 0;
}
int l_clear(lua_State* L) { frameOf(L).clear(); return 0; }
int l_fade(lua_State* L) { frameOf(L).fade(chan(L, 1)); return 0; }
int l_line(lua_State* L) {
    Frame& f = frameOf(L);
    const float x0 = (float)luaL_checknumber(L, 1), y0 = (float)luaL_checknumber(L, 2), z0 = (float)luaL_checknumber(L, 3);
    const float x1 = (float)luaL_checknumber(L, 4), y1 = (float)luaL_checknumber(L, 5), z1 = (float)luaL_checknumber(L, 6);
    const Rgb c = colorAt(L, 7);
    const int steps = (int)fmaxf(fmaxf(fabsf(x1 - x0), fabsf(y1 - y0)), fabsf(z1 - z0)) + 1;
    for (int i = 0; i < steps && i < 64; i++) {
        const float t = steps > 1 ? (float)i / (steps - 1) : 0;
        put(f, (int)lroundf(x0 + (x1 - x0) * t), (int)lroundf(y0 + (y1 - y0) * t), (int)lroundf(z0 + (z1 - z0) * t), c);
    }
    return 0;
}
int l_sphere(lua_State* L) {
    Frame& f = frameOf(L);
    const float cx = (float)luaL_checknumber(L, 1), cy = (float)luaL_checknumber(L, 2), cz = (float)luaL_checknumber(L, 3);
    const float r = (float)luaL_checknumber(L, 4);
    const Rgb c = colorAt(L, 5);
    const bool filled = lua_toboolean(L, 8);
    for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        const float d = sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy) + (z - cz) * (z - cz));
        if (filled ? d <= r + 0.25f : fabsf(d - r) < 0.5f) f.at(x, y, z) = c;
    }
    return 0;
}
int l_plane(lua_State* L) {
    Frame& f = frameOf(L);
    const char* axis = luaL_checkstring(L, 1);
    const int pos = coord(L, 2);
    const Rgb c = colorAt(L, 3);
    if (pos < 0 || pos >= N) return 0;
    for (int a = 0; a < N; a++) for (int b = 0; b < N; b++) {
        if (axis[0] == 'x') f.at(pos, a, b) = c;
        else if (axis[0] == 'y') f.at(a, pos, b) = c;
        else if (axis[0] == 'z') f.at(a, b, pos) = c;
        else return luaL_argerror(L, 1, "\"x\", \"y\" ou \"z\" attendu");
    }
    return 0;
}
int l_box(lua_State* L) {
    Frame& f = frameOf(L);
    int x0 = coord(L, 1), y0 = coord(L, 2), z0 = coord(L, 3), x1 = coord(L, 4), y1 = coord(L, 5), z1 = coord(L, 6);
    const Rgb c = colorAt(L, 7);
    if (x0 > x1) std::swap(x0, x1);
    if (y0 > y1) std::swap(y0, y1);
    if (z0 > z1) std::swap(z0, z1);
    for (int z = std::max(z0, 0); z <= std::min(z1, N - 1); z++)
        for (int y = std::max(y0, 0); y <= std::min(y1, N - 1); y++)
            for (int x = std::max(x0, 0); x <= std::min(x1, N - 1); x++) f.at(x, y, z) = c;
    return 0;
}
int l_hsv(lua_State* L) {
    const Rgb c = hsv2rgb((float)luaL_checknumber(L, 1), (float)luaL_optnumber(L, 2, 1), (float)luaL_optnumber(L, 3, 1));
    lua_pushinteger(L, c.r); lua_pushinteger(L, c.g); lua_pushinteger(L, c.b);
    return 3;
}
int l_rgb(lua_State* L) {
    lua_pushinteger(L, chan(L, 1)); lua_pushinteger(L, chan(L, 2)); lua_pushinteger(L, chan(L, 3));
    return 3;
}
int l_noise(lua_State* L) {
    lua_pushnumber(L, noise3((float)luaL_checknumber(L, 1), (float)luaL_optnumber(L, 2, 0), (float)luaL_optnumber(L, 3, 0)));
    return 1;
}
int l_print(lua_State*) { return 0; }

// Boucle voxel en C : appelle voxel(x, y, z, t) pour les 1000 voxels (dans un seul pcall).
int l_voxelLoop(lua_State* L) {
    LuaAnimation* a = self(L);
    Frame& f = a->ctx_->frame;
    const lua_Number t = a->ctx_->t;
    lua_getglobal(L, "voxel");
    const int fn = lua_gettop(L);
    for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        lua_pushvalue(L, fn);
        lua_pushinteger(L, x); lua_pushinteger(L, y); lua_pushinteger(L, z); lua_pushnumber(L, t);
        lua_call(L, 4, 3);
        f.at(x, y, z) = colorAt(L, -3);
        lua_pop(L, 3);
    }
    return 0;
}

void* alloc(void* ud, void* ptr, size_t osize, size_t nsize) {
    LuaAnimation* a = (LuaAnimation*)ud;
    if (ptr == nullptr) osize = 0;
    if (nsize == 0) {
        free(ptr);
        a->used_ -= osize;
        return nullptr;
    }
    if (nsize > osize && a->used_ + (nsize - osize) > a->limit_) return nullptr;
    void* p = realloc(ptr, nsize);
    if (p) a->used_ = a->used_ - osize + nsize;
    return p;
}

void hook(lua_State* L, lua_Debug*) {
    LuaAnimation* a = self(L);
    a->instr_ += 1000;
    if (a->instr_ > a->instrLimit_) luaL_error(L, "script trop lent (boucle infinie ?)");
}

ParamType typeFrom(const char* s) {
    if (!strcmp(s, "int")) return ParamType::Int;
    if (!strcmp(s, "bool")) return ParamType::Bool;
    if (!strcmp(s, "color")) return ParamType::Color;
    if (!strcmp(s, "choice")) return ParamType::Choice;
    return ParamType::Float;
}

double numField(lua_State* L, int t, const char* k, double def) {
    lua_getfield(L, t, k);
    double v = lua_isnumber(L, -1) ? lua_tonumber(L, -1) : (lua_isboolean(L, -1) ? (lua_toboolean(L, -1) ? 1 : 0) : def);
    lua_pop(L, 1);
    return v;
}

}  // namespace

LuaAnimation::LuaAnimation(std::string source, size_t heapLimit, uint32_t instrPerFrame)
    : instrLimit_(instrPerFrame), limit_(heapLimit), source_(std::move(source)) {}

LuaAnimation::~LuaAnimation() {
    if (L_) lua_close(L_);
}

bool LuaAnimation::call(int nargs, std::string& err) {
    instr_ = 0;
    if (lua_pcall(L_, nargs, 0, 0) != LUA_OK) {
        err = lua_isstring(L_, -1) ? lua_tostring(L_, -1) : "erreur Lua";
        if (err.find("not enough memory") != std::string::npos) err = "mémoire du script épuisée (64 Ko)";
        lua_pop(L_, 1);
        return false;
    }
    return true;
}

bool LuaAnimation::begin(std::string& err) {
    L_ = lua_newstate(alloc, this);
    if (!L_) { err = "mémoire insuffisante pour Lua"; return false; }
    *(LuaAnimation**)lua_getextraspace(L_) = this;
    lua_sethook(L_, hook, LUA_MASKCOUNT, 1000);

    const luaL_Reg libs[] = {{LUA_GNAME, luaopen_base}, {LUA_MATHLIBNAME, luaopen_math},
                             {LUA_STRLIBNAME, luaopen_string}, {LUA_TABLIBNAME, luaopen_table}};
    for (const luaL_Reg& l : libs) { luaL_requiref(L_, l.name, l.func, 1); lua_pop(L_, 1); }
    for (const char* k : {"dofile", "loadfile", "load", "require", "collectgarbage"}) { lua_pushnil(L_); lua_setglobal(L_, k); }
    lua_pushcfunction(L_, l_print); lua_setglobal(L_, "print");

    const luaL_Reg cube[] = {{"set", l_set}, {"get", l_get}, {"fill", l_fill}, {"clear", l_clear}, {"fade", l_fade},
                             {"line", l_line}, {"sphere", l_sphere}, {"plane", l_plane}, {"box", l_box}, {nullptr, nullptr}};
    luaL_newlib(L_, cube);
    lua_setglobal(L_, "cube");
    lua_register(L_, "hsv", l_hsv);
    lua_register(L_, "rgb", l_rgb);
    lua_register(L_, "noise", l_noise);
    lua_newtable(L_);
    lua_createtable(L_, 16, 0);
    lua_setfield(L_, -2, "bands");
    lua_setglobal(L_, "audio");
    lua_newtable(L_); lua_setglobal(L_, "imu");
    lua_newtable(L_); lua_setglobal(L_, "P");
    pushSensors();

    instr_ = 0;
    if (luaL_loadbufferx(L_, source_.data(), source_.size(), "=script", "t") != LUA_OK) {
        err = lua_tostring(L_, -1);
        return false;
    }
    if (!call(0, err)) return false;

    // Paramètres déclarés (triés par nom).
    defs_.clear();
    lua_getglobal(L_, "params");
    if (lua_istable(L_, -1)) {
        const int t = lua_gettop(L_);
        lua_pushnil(L_);
        while (lua_next(L_, t)) {
            if (lua_type(L_, -2) == LUA_TSTRING && lua_istable(L_, -1)) {
                const int d = lua_gettop(L_);
                ParamDef p;
                p.name = lua_tostring(L_, -2);
                lua_getfield(L_, d, "type");
                p.type = typeFrom(lua_isstring(L_, -1) ? lua_tostring(L_, -1) : "float");
                lua_pop(L_, 1);
                if (p.type == ParamType::Choice) {
                    lua_getfield(L_, d, "choices");
                    if (lua_istable(L_, -1))
                        for (lua_Integer i = 1; lua_geti(L_, -1, i) == LUA_TSTRING; i++) { p.choices.push_back(lua_tostring(L_, -1)); lua_pop(L_, 1); }
                    lua_pop(L_, 2);
                    p.min = 0;
                    p.max = p.choices.empty() ? 0 : (double)p.choices.size() - 1;
                    p.def = numField(L_, d, "default", 1) - 1;  // index Lua (1..n) → 0..n-1
                } else if (p.type == ParamType::Bool) {
                    p.min = 0; p.max = 1; p.def = numField(L_, d, "default", 0);
                } else if (p.type == ParamType::Color) {
                    p.min = 0; p.max = 16777215; p.def = numField(L_, d, "default", 0xFFFFFF);
                } else {
                    p.min = numField(L_, d, "min", 0);
                    p.max = numField(L_, d, "max", 1);
                    p.def = numField(L_, d, "default", p.min);
                }
                if (p.def < p.min) p.def = p.min;
                if (p.def > p.max) p.def = p.max;
                defs_.push_back(p);
            }
            lua_pop(L_, 1);
        }
    }
    lua_pop(L_, 1);
    std::sort(defs_.begin(), defs_.end(), [](const ParamDef& a, const ParamDef& b) { return a.name < b.name; });
    ParamValues defaults;
    for (const ParamDef& p : defs_) defaults[p.name] = p.def;

    lua_getglobal(L_, "frame");
    hasFrame_ = lua_isfunction(L_, -1);
    lua_pop(L_, 1);
    lua_getglobal(L_, "voxel");
    hasVoxel_ = lua_isfunction(L_, -1);
    lua_pop(L_, 1);
    if (!hasFrame_ && !hasVoxel_) { err = "le script doit définir frame(t, dt) ou voxel(x, y, z, t)"; return false; }

    lua_getglobal(L_, "setup");
    if (lua_isfunction(L_, -1)) return call(0, err);
    lua_pop(L_, 1);
    return true;
}

void LuaAnimation::pushSensors() {
    static const AudioState noAudio;
    static const ImuState noImu;
    const AudioState& a = ctx_ ? ctx_->audio : noAudio;
    const ImuState& im = ctx_ ? ctx_->imu : noImu;
    lua_getglobal(L_, "audio");
    lua_pushnumber(L_, a.level); lua_setfield(L_, -2, "level");
    lua_pushboolean(L_, a.beat); lua_setfield(L_, -2, "beat");
    lua_getfield(L_, -1, "bands");
    for (int i = 0; i < 16; i++) { lua_pushnumber(L_, a.bands[i]); lua_rawseti(L_, -2, i + 1); }
    lua_pop(L_, 2);
    lua_getglobal(L_, "imu");
    lua_pushnumber(L_, im.gx); lua_setfield(L_, -2, "gx");
    lua_pushnumber(L_, im.gy); lua_setfield(L_, -2, "gy");
    lua_pushnumber(L_, im.gz); lua_setfield(L_, -2, "gz");
    lua_pushboolean(L_, im.shake); lua_setfield(L_, -2, "shake");
    lua_pushnumber(L_, im.tempC); lua_setfield(L_, -2, "temp");
    lua_pop(L_, 1);
    lua_getglobal(L_, "P");
    for (const ParamDef& p : defs_) {
        double v = p.def;
        if (ctx_) { auto it = ctx_->params.find(p.name); if (it != ctx_->params.end()) v = it->second; }
        if (p.type == ParamType::Bool) lua_pushboolean(L_, v > 0.5);
        else if (p.type == ParamType::Choice) lua_pushinteger(L_, (lua_Integer)v + 1);
        else if (p.type == ParamType::Float) lua_pushnumber(L_, v);
        else lua_pushinteger(L_, (lua_Integer)v);
        lua_setfield(L_, -2, p.name.c_str());
    }
    lua_pop(L_, 1);
}

bool LuaAnimation::render(RenderCtx& ctx, std::string& err) {
    if (!L_) { err = "script non chargé"; return false; }
    ctx_ = &ctx;
    pushSensors();
    bool ok = true;
    if (hasFrame_) {
        lua_getglobal(L_, "frame");
        lua_pushnumber(L_, ctx.t);
        lua_pushnumber(L_, ctx.dt);
        ok = call(2, err);
    }
    if (ok && hasVoxel_) {
        lua_pushcfunction(L_, l_voxelLoop);
        ok = call(0, err);
    }
    ctx_ = nullptr;
    return ok;
}
