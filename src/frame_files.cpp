#include "frame_files.h"
#include <stdio.h>
#include <sys/stat.h>
#include "cube_file.h"
#include "esp_log.h"
#include "names.h"
#include "render_task.h"
#include "storage.h"

static const char* TAG = "frames";

namespace {
class FileFrameSource : public FrameSource {
public:
    explicit FileFrameSource(FILE* f) : f_(f) {}
    ~FileFrameSource() override { if (f_) fclose(f_); }
    bool readFrame(uint32_t i, uint8_t out[CUBE_FRAME_BYTES]) override {
        if (fseek(f_, CUBE_HEADER_BYTES + (long)i * CUBE_FRAME_BYTES, SEEK_SET) != 0) return false;
        return fread(out, 1, CUBE_FRAME_BYTES, f_) == CUBE_FRAME_BYTES;
    }

private:
    FILE* f_;
};

bool readHeader(const std::string& path, CubeHeader& h, std::string& err) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) { err = "fichier absent"; return false; }
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) { err = "ouverture impossible"; return false; }
    uint8_t hdr[CUBE_HEADER_BYTES];
    const bool ok = fread(hdr, 1, sizeof hdr, f) == sizeof hdr;
    fclose(f);
    if (!ok) { err = "fichier trop court"; return false; }
    return parseCubeHeader(hdr, st.st_size, h, err);
}

AnimFactory factoryFor(const std::string& path) {
    return [path]() -> std::unique_ptr<Animation> {
        CubeHeader h;
        std::string err;
        if (!readHeader(path, h, err)) { ESP_LOGW(TAG, "%s : %s", path.c_str(), err.c_str()); return nullptr; }
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) return nullptr;
        return std::unique_ptr<Animation>(new FramePlayer(h, std::unique_ptr<FrameSource>(new FileFrameSource(f))));
    };
}

bool registerOne(AnimManager& m, const std::string& name) {
    const std::string path = "/fs/frames/" + name;
    CubeHeader h;
    std::string err;
    if (!readHeader(path, h, err)) { ESP_LOGW(TAG, "%s ignoré : %s", name.c_str(), err.c_str()); return false; }
    m.add("frames/" + fileBase(name), AnimKind::Frames, factoryFor(path));
    return true;
}
}  // namespace

void frameFilesRegisterAll(AnimManager& m) {
    for (const std::string& n : listDir("/fs/frames"))
        if (hasExt(n, ".cube")) registerOne(m, n);
}

void frameFilesOnChanged(const std::string& dir, const std::string& name, bool removed) {
    if (dir != "frames" || !hasExt(name, ".cube")) return;
    renderPost([name, removed](AnimManager& m) {
        if (removed) m.remove("frames/" + fileBase(name));
        else registerOne(m, name);
    });
}
