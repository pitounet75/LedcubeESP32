// Format .cube (animations pré-enregistrées) et lecteur.
// En-tête 16 octets little-endian : "CUBE" | u8 version=1 | u8 flags (bit0 boucle) | u16 réservé
//                                   | u32 frameCount | u16 frameMs | u16 réservé
// puis frameCount × 3000 octets RGB, voxel par voxel dans l'ordre vidx (x + 10y + 100z).
#pragma once
#include <memory>
#include <string>
#include "animation.h"

constexpr size_t CUBE_HEADER_BYTES = 16;
constexpr size_t CUBE_FRAME_BYTES = NVOX * 3;

struct CubeHeader {
    uint8_t version, flags;
    uint32_t frameCount;
    uint16_t frameMs;
    bool loop() const { return flags & 1; }
};

bool parseCubeHeader(const uint8_t hdr[CUBE_HEADER_BYTES], size_t fileSize, CubeHeader& out, std::string& err);

class FrameSource {
public:
    virtual ~FrameSource() = default;
    virtual bool readFrame(uint32_t i, uint8_t out[CUBE_FRAME_BYTES]) = 0;
};

class FramePlayer : public Animation {
public:
    FramePlayer(CubeHeader h, std::unique_ptr<FrameSource> src);
    std::vector<ParamDef> params() const override { return {pFloat("vitesse", 0.25, 4, 1)}; }
    bool render(RenderCtx& ctx, std::string& err) override;

private:
    CubeHeader h_;
    std::unique_ptr<FrameSource> src_;
    float pos_ = 0;  // secondes « de film »
    int64_t shown_ = -1;
    uint8_t buf_[CUBE_FRAME_BYTES];
};
