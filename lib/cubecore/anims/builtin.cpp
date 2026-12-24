#include "builtin.h"

const Rgb kLaneColors[NLANES] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 0},
                                 {0, 255, 255}, {255, 0, 255}, {255, 255, 255}, {255, 128, 0}};

void registerBuiltins(AnimManager& m, const VoxelAddr* map) {
    m.add("rainbow", AnimKind::Native, makeRainbow);
    m.add("plasma", AnimKind::Native, makePlasma);
    m.add("rain", AnimKind::Native, makeRain);
    m.add("beat_sphere", AnimKind::Native, makeBeatSphere);
    m.add("spectrum", AnimKind::Native, makeSpectrum);
    m.add("sand", AnimKind::Native, makeSand);
    m.add("fireworks", AnimKind::Native, makeFireworks);
    m.add("test", AnimKind::Native, [map] { return makeTestPattern(map); });
}
