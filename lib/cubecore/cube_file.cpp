#include "cube_file.h"
#include <math.h>
#include <string.h>

bool parseCubeHeader(const uint8_t h[CUBE_HEADER_BYTES], size_t fileSize, CubeHeader& out, std::string& err) {
    if (fileSize < CUBE_HEADER_BYTES || memcmp(h, "CUBE", 4) != 0) { err = "ce n'est pas un fichier .cube"; return false; }
    CubeHeader c;
    c.version = h[4];
    c.flags = h[5];
    c.frameCount = (uint32_t)h[8] | ((uint32_t)h[9] << 8) | ((uint32_t)h[10] << 16) | ((uint32_t)h[11] << 24);
    c.frameMs = (uint16_t)(h[12] | (h[13] << 8));
    if (c.version != 1) { err = "version de .cube non gérée : " + std::to_string(c.version); return false; }
    if (c.frameCount == 0) { err = "fichier .cube sans frame"; return false; }
    if (c.frameMs == 0) { err = "durée de frame nulle"; return false; }
    if ((fileSize - CUBE_HEADER_BYTES) != (size_t)c.frameCount * CUBE_FRAME_BYTES) {
        err = "taille incohérente (fichier tronqué ?)";
        return false;
    }
    out = c;
    return true;
}

FramePlayer::FramePlayer(CubeHeader h, std::unique_ptr<FrameSource> src) : h_(h), src_(std::move(src)) {}

bool FramePlayer::render(RenderCtx& ctx, std::string& err) {
    pos_ += ctx.dt * (float)ctx.param("vitesse", 1);
    if (h_.loop()) {
        const float total = h_.frameCount * (h_.frameMs / 1000.0f);
        pos_ = fmodf(pos_, total);  // reste précis même après des heures
    }
    int64_t idx = (int64_t)(pos_ * 1000.0f / h_.frameMs);
    if (h_.loop()) {
        idx %= h_.frameCount;
    } else if (idx >= (int64_t)h_.frameCount) {
        idx = h_.frameCount - 1;
    }
    if (idx != shown_) {
        if (!src_->readFrame((uint32_t)idx, buf_)) { err = "lecture de la frame " + std::to_string(idx) + " impossible"; return false; }
        shown_ = idx;
    }
    memcpy(ctx.frame.px, buf_, CUBE_FRAME_BYTES);
    return true;
}
