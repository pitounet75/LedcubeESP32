// Configuration courante partagée entre tâches, sauvegardée dans /fs/config.json.
#pragma once
#include <string>
#include "config.h"

void appConfigLoad();                       // au boot (après storageMount)
CubeConfig appConfigGet();
// Applique un JSON (complet ou partiel), sauvegarde et propage au rendu. false = refus, rien ne change.
bool appConfigUpdate(const std::string& json, std::string& err);
