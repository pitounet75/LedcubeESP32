#include "pipeline.h"
#include <math.h>
#include <string.h>

uint32_t estimateCurrentmA(const Rgb* px, int n) {
    uint32_t sum = 0;
    for (int i = 0; i < n; i++) sum += px[i].r + px[i].g + px[i].b;
    return (uint32_t)n + (uint32_t)((uint64_t)sum * 20 / 255);
}

float applyPowerLimit(Rgb* px, int n, uint32_t maxmA) {
    const uint32_t est = estimateCurrentmA(px, n);
    if (est <= maxmA) return 1.0f;
    float scale = 0.0f;
    if (maxmA > (uint32_t)n) scale = (float)(maxmA - n) / (float)(est - n);
    const uint16_t k = (uint16_t)(scale * 256.0f);  // échelle en 1/256, arrondie vers le bas
    for (int i = 0; i < n; i++) {
        px[i].r = (uint8_t)((px[i].r * k) >> 8);
        px[i].g = (uint8_t)((px[i].g * k) >> 8);
        px[i].b = (uint8_t)((px[i].b * k) >> 8);
    }
    return scale;
}

static const char* const kOrderNames[] = {"GRB", "RGB", "BRG", "RBG", "GBR", "BGR"};
// Pour chaque ordre : indices (0=r,1=g,2=b) émis dans l'ordre du fil.
static const uint8_t kOrderIdx[6][3] = {{1, 0, 2}, {0, 1, 2}, {2, 0, 1}, {0, 2, 1}, {1, 2, 0}, {2, 1, 0}};

const char* colorOrderName(ColorOrder o) { return kOrderNames[(int)o % 6]; }
bool colorOrderFromName(const char* s, ColorOrder& o) {
    for (int i = 0; i < 6; i++)
        if (strcmp(s, kOrderNames[i]) == 0) { o = (ColorOrder)i; return true; }
    return false;
}

void pipelineProcess(const Frame& in, const PipelineCfg& cfg, const VoxelAddr map[NVOX], Lanes& out, PipelineStats& st) {
    static float tableGamma = -1.0f;
    static uint8_t table[256];
    if (cfg.gamma != tableGamma) {
        for (int v = 0; v < 256; v++) table[v] = (uint8_t)lroundf(255.0f * powf(v / 255.0f, cfg.gamma));
        tableGamma = cfg.gamma;
    }
    static Rgb tmp[NVOX];
    const uint16_t b = cfg.brightness;
    for (int i = 0; i < NVOX; i++) {
        tmp[i].r = table[(in.px[i].r * b) / 255];
        tmp[i].g = table[(in.px[i].g * b) / 255];
        tmp[i].b = table[(in.px[i].b * b) / 255];
    }
    st.limitScale = applyPowerLimit(tmp, NVOX, cfg.maxmA);
    st.estimatedmA = estimateCurrentmA(tmp, NVOX);

    memset(out.data, 0, sizeof(out.data));
    uint16_t lenLeds[NLANES];
    laneLengths(map, lenLeds);
    for (int l = 0; l < NLANES; l++) out.lenBytes[l] = lenLeds[l] * 3;
    const uint8_t* ord = kOrderIdx[(int)cfg.order % 6];
    for (int i = 0; i < NVOX; i++) {
        const uint8_t c[3] = {tmp[i].r, tmp[i].g, tmp[i].b};
        uint8_t* d = &out.data[map[i].out][map[i].idx * 3];
        d[0] = c[ord[0]]; d[1] = c[ord[1]]; d[2] = c[ord[2]];
    }
}
