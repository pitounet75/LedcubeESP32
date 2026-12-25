// Mapping logique (x,y,z) → (sortie, index LED) pour les 4 cartes colonne 5x5x10.
#pragma once
#include <string>
#include "cube_types.h"

enum class Quadrant : uint8_t { RL, RR, FL, FR };  // arrière-gauche, arrière-droite, avant-gauche, avant-droite

struct BoardCfg {
    Quadrant quadrant;
    uint16_t rotation;  // 0/90/180/270, horaire vu de dessus ; 0 = connecteur à l'arrière
    uint8_t outA, outB; // sortie de la section A (120 LEDs) et B (130 LEDs)
    bool mirror;
    // R2 soudée (et R1 retirée) : la section B suit la section A sur outA (250 LEDs), outB ignorée.
    bool chain = false;
};

struct MappingCfg {
    BoardCfg boards[4];
    bool strandStartsBottom = true;
    bool flipX = false, flipY = false, flipZ = false;
    uint16_t rotateZ = 0;
};

struct VoxelAddr {
    uint8_t out;
    uint8_t idx;
};

MappingCfg defaultMapping();  // 4 cartes chaînées A+B sur les sorties 0..3
MappingCfg splitMapping();    // 8 sections séparées sur les sorties 0..7
bool buildMap(const MappingCfg& cfg, VoxelAddr out[NVOX], std::string& err);
void laneLengths(const VoxelAddr map[NVOX], uint16_t lenLeds[NLANES]);
const char* quadrantName(Quadrant q);
bool quadrantFromName(const std::string& s, Quadrant& q);
