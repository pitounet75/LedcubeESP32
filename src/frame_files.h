// Fichiers /fs/frames/*.cube enregistrés comme animations « frames/<nom> ».
#pragma once
#include <string>
#include "anim_manager.h"

void frameFilesRegisterAll(AnimManager& m);
void frameFilesOnChanged(const std::string& dir, const std::string& name, bool removed);
