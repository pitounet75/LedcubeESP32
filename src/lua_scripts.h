// Scripts Lua de /fs/scripts, enregistrés comme animations « lua/<nom> ».
#pragma once
#include <string>
#include "anim_manager.h"

void luaRegisterAll(AnimManager& m);
// Vérifie le script (chargement + setup) dans la tâche appelante puis le lance sous « lua/_essai ».
std::string luaTryRun(const std::string& source);
void luaOnFilesChanged(const std::string& dir, const std::string& name, bool removed);
