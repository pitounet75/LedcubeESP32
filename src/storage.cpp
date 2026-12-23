#include "storage.h"
#include <stdio.h>
#include <dirent.h>
#include <sys/stat.h>
#include "esp_littlefs.h"
#include "esp_log.h"

static const char* TAG = "fs";
static const char* kLabel = "littlefs";

bool storageMount() {
    esp_vfs_littlefs_conf_t conf = {};
    conf.base_path = "/fs";
    conf.partition_label = kLabel;
    conf.format_if_mount_failed = true;
    conf.dont_mount = false;
    esp_err_t e = esp_vfs_littlefs_register(&conf);
    if (e != ESP_OK) { ESP_LOGE(TAG, "montage : %s", esp_err_to_name(e)); return false; }
    mkdir("/fs/scripts", 0755);
    mkdir("/fs/frames", 0755);
    mkdir("/fs/www", 0755);
    ESP_LOGI(TAG, "LittleFS : %u/%u octets libres", (unsigned)fsFree(), (unsigned)fsTotal());
    return true;
}

bool readFile(const char* path, std::string& out) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    out.clear();
    char buf[512];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    fclose(f);
    return true;
}

bool writeFileAtomic(const char* path, const std::string& data) {
    std::string tmp = std::string(path) + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = (fclose(f) == 0) && ok;
    if (!ok) { remove(tmp.c_str()); return false; }
    remove(path);
    return rename(tmp.c_str(), path) == 0;
}

size_t fsTotal() {
    size_t total = 0, used = 0;
    esp_littlefs_info(kLabel, &total, &used);
    return total;
}

size_t fsFree() {
    size_t total = 0, used = 0;
    if (esp_littlefs_info(kLabel, &total, &used) != ESP_OK) return 0;
    return total > used ? total - used : 0;
}

std::vector<std::string> listDir(const char* dir) {
    std::vector<std::string> names;
    DIR* d = opendir(dir);
    if (!d) return names;
    while (struct dirent* e = readdir(d)) {
        if (e->d_type == DT_DIR) continue;
        names.push_back(e->d_name);
    }
    closedir(d);
    return names;
}
