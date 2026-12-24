#include "lua_scripts.h"
#include "esp_log.h"
#include "lua_anim.h"
#include "names.h"
#include "render_task.h"
#include "storage.h"

static const char* TAG = "lua";

static AnimFactory factoryFor(const std::string& path) {
    return [path]() -> std::unique_ptr<Animation> {
        std::string src;
        if (!readFile(path.c_str(), src)) src = "error('fichier illisible : " + path + "')";
        return std::unique_ptr<Animation>(new LuaAnimation(std::move(src)));
    };
}

void luaRegisterAll(AnimManager& m) {
    for (const std::string& n : listDir("/fs/scripts")) {
        if (!hasExt(n, ".lua")) continue;
        m.add("lua/" + fileBase(n), AnimKind::Lua, factoryFor("/fs/scripts/" + n));
    }
}

std::string luaTryRun(const std::string& source) {
    std::string err;
    {
        LuaAnimation check(source);
        if (!check.begin(err)) return err;
    }
    renderPost([source](AnimManager& m) {
        m.clearError();
        const bool running = m.current() == "lua/_essai";
        // add() relance déjà l'essai s'il tourne ; sinon on le sélectionne
        m.add("lua/_essai", AnimKind::Lua, [source] { return std::unique_ptr<Animation>(new LuaAnimation(source)); });
        std::string e;
        if (!running) m.select("lua/_essai", e);
    });
    return "";
}

void luaOnFilesChanged(const std::string& dir, const std::string& name, bool removed) {
    if (dir != "scripts" || !hasExt(name, ".lua")) return;
    const std::string id = "lua/" + fileBase(name);
    const std::string path = "/fs/scripts/" + name;
    ESP_LOGI(TAG, "%s %s", removed ? "suppression" : "ajout", id.c_str());
    renderPost([id, path, removed](AnimManager& m) {
        if (removed) m.remove(id);
        else m.add(id, AnimKind::Lua, factoryFor(path));
    });
}
