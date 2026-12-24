// Système de fichiers LittleFS monté sur /fs.
#pragma once
#include <string>
#include <vector>
#include <stddef.h>

bool storageMount();
bool readFile(const char* path, std::string& out);
bool writeFileAtomic(const char* path, const std::string& data);  // écrit .tmp puis renomme
size_t fsFree();
size_t fsTotal();
std::vector<std::string> listDir(const char* dir);  // noms de fichiers (sans chemin)
