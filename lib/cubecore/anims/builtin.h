// Animations C++ intégrées.
#pragma once
#include "anim_manager.h"
#include "mapping.h"

std::unique_ptr<Animation> makeRainbow();
std::unique_ptr<Animation> makePlasma();
std::unique_ptr<Animation> makeRain();
std::unique_ptr<Animation> makeBeatSphere();
std::unique_ptr<Animation> makeSpectrum();
std::unique_ptr<Animation> makeSand();
std::unique_ptr<Animation> makeFireworks();
std::unique_ptr<Animation> makeTestPattern(const VoxelAddr* map);

// Couleurs de la mire « lanes » (sortie 0..7).
extern const Rgb kLaneColors[NLANES];

// ids : rainbow plasma rain beat_sphere spectrum sand fireworks test
void registerBuiltins(AnimManager& m, const VoxelAddr* map);
