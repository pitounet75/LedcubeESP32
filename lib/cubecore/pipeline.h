// Pipeline couleur : luminosité → gamma → limiteur de courant → rangement par sortie.
#pragma once
#include "cube_types.h"
#include "mapping.h"

enum class ColorOrder : uint8_t { GRB, RGB, BRG, RBG, GBR, BGR };

struct PipelineCfg {
    uint8_t brightness = 64;
    float gamma = 2.2f;
    uint32_t maxmA = 30000;
    ColorOrder order = ColorOrder::GRB;
};

struct Lanes {
    uint8_t data[NLANES][LANE_MAX_LEDS * 3];
    uint16_t lenBytes[NLANES];
};

struct PipelineStats {
    uint32_t estimatedmA;
    float limitScale;
};

// n*1 mA au repos + 20 mA par canal à 255.
uint32_t estimateCurrentmA(const Rgb* px, int n);
// Réduit la partie dynamique pour rester sous maxmA ; renvoie l'échelle appliquée (0..1).
float applyPowerLimit(Rgb* px, int n, uint32_t maxmA);
void pipelineProcess(const Frame& in, const PipelineCfg& cfg, const VoxelAddr map[NVOX], Lanes& out, PipelineStats& st);
const char* colorOrderName(ColorOrder o);
bool colorOrderFromName(const char* s, ColorOrder& o);
