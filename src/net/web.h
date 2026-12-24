// Serveur HTTP : API REST JSON, websocket /ws (état + aperçu), fichiers statiques.
#pragma once
#include <functional>
#include <string>
#include "render_task.h"

struct WebDeps {
    SensorSources sensors;
    // Exécute un script Lua sans l'enregistrer ; renvoie "" si OK, sinon le message d'erreur.
    std::function<std::string(const std::string& source)> luaRun;
    // Appelé après l'ajout/remplacement (removed=false) ou la suppression d'un fichier.
    std::function<void(const std::string& dir, const std::string& name, bool removed)> filesChanged;
};

bool webStart(const WebDeps& deps);
// Nom de fichier accepté : [A-Za-z0-9_.-]{1,32}, sans « .. » ni point initial.
bool webValidFileName(const std::string& name);
