// Règles de noms de fichiers téléversés et petits utilitaires.
#pragma once
#include <string>

// [A-Za-z0-9_.-]{1,32}, sans point initial ni « .. ».
inline bool validFileName(const std::string& name) {
    if (name.empty() || name.size() > 32 || name[0] == '.' || name.find("..") != std::string::npos) return false;
    for (char c : name)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-')) return false;
    return true;
}
inline bool hasExt(const std::string& n, const char* ext) {
    const std::string e(ext);
    return n.size() > e.size() && n.compare(n.size() - e.size(), e.size(), e) == 0;
}
inline std::string fileBase(const std::string& n) {
    const size_t dot = n.rfind('.');
    return dot == std::string::npos ? n : n.substr(0, dot);
}
