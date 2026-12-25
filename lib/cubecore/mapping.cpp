#include "mapping.h"

MappingCfg defaultMapping() {
    MappingCfg c;
    c.boards[0] = {Quadrant::RL, 0, 0, 4, false, true};
    c.boards[1] = {Quadrant::RR, 0, 1, 5, false, true};
    c.boards[2] = {Quadrant::FL, 0, 2, 6, false, true};
    c.boards[3] = {Quadrant::FR, 0, 3, 7, false, true};
    return c;
}

MappingCfg splitMapping() {
    MappingCfg c;
    c.boards[0] = {Quadrant::RL, 0, 0, 1, false, false};
    c.boards[1] = {Quadrant::RR, 0, 2, 3, false, false};
    c.boards[2] = {Quadrant::FL, 0, 4, 5, false, false};
    c.boards[3] = {Quadrant::FR, 0, 6, 7, false, false};
    return c;
}

static const char* const kQuadNames[4] = {"RL", "RR", "FL", "FR"};
const char* quadrantName(Quadrant q) { return kQuadNames[(int)q & 3]; }
bool quadrantFromName(const std::string& s, Quadrant& q) {
    for (int i = 0; i < 4; i++)
        if (s == kQuadNames[i]) { q = (Quadrant)i; return true; }
    return false;
}

static bool validRotation(uint16_t r) { return r == 0 || r == 90 || r == 180 || r == 270; }

static void quadOrigin(Quadrant q, int& x0, int& y0) {
    switch (q) {
        case Quadrant::RL: x0 = 0; y0 = 5; break;
        case Quadrant::RR: x0 = 5; y0 = 5; break;
        case Quadrant::FL: x0 = 0; y0 = 0; break;
        default:           x0 = 5; y0 = 0; break;
    }
}

// Numéro de brin (1..25) à la colonne c, rangée r (r = 0 côté connecteur), vue de dessus.
static int strandAt(int c, int r) {
    switch (c) {
        case 0: return 1 + r;
        case 1: return 10 - r;
        case 2: return 11 + r;
        case 3: return 20 - r;
        default: return 21 + r;
    }
}

bool buildMap(const MappingCfg& cfg, VoxelAddr out[NVOX], std::string& err) {
    bool quadUsed[4] = {};
    bool outUsed[NLANES] = {};
    int boardOfQuad[4];
    for (int b = 0; b < 4; b++) {
        const BoardCfg& bc = cfg.boards[b];
        if ((int)bc.quadrant > 3) { err = "carte " + std::to_string(b) + " : quadrant invalide"; return false; }
        if (!validRotation(bc.rotation)) { err = "carte " + std::to_string(b) + " : rotation invalide (0/90/180/270)"; return false; }
        if (bc.outA >= NLANES || (!bc.chain && bc.outB >= NLANES)) { err = "carte " + std::to_string(b) + " : sortie hors 0..7"; return false; }
        if (quadUsed[(int)bc.quadrant]) { err = std::string("quadrant ") + quadrantName(bc.quadrant) + " utilisé deux fois"; return false; }
        quadUsed[(int)bc.quadrant] = true;
        boardOfQuad[(int)bc.quadrant] = b;
        for (int k = 0; k < (bc.chain ? 1 : 2); k++) {
            const uint8_t o = k == 0 ? bc.outA : bc.outB;
            if (outUsed[o]) { err = "sortie " + std::to_string(o) + " utilisée deux fois"; return false; }
            outUsed[o] = true;
        }
    }
    if (!validRotation(cfg.rotateZ)) { err = "rotateZ invalide (0/90/180/270)"; return false; }

    for (int z = 0; z < N; z++)
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                int px = cfg.flipX ? 9 - x : x;
                int py = cfg.flipY ? 9 - y : y;
                int pz = cfg.flipZ ? 9 - z : z;
                for (int k = 0; k < cfg.rotateZ / 90; k++) { int t = px; px = py; py = 9 - t; }

                const Quadrant q = (px < 5) ? (py >= 5 ? Quadrant::RL : Quadrant::FL)
                                            : (py >= 5 ? Quadrant::RR : Quadrant::FR);
                const BoardCfg& bc = cfg.boards[boardOfQuad[(int)q]];
                int x0, y0; quadOrigin(q, x0, y0);
                const int qx = px - x0, qy = py - y0;
                int lx, ly;
                switch (bc.rotation) {
                    case 90:  lx = 4 - qy; ly = qx;     break;
                    case 180: lx = 4 - qx; ly = 4 - qy; break;
                    case 270: lx = qy;     ly = 4 - qx; break;
                    default:  lx = qx;     ly = qy;     break;
                }
                if (bc.mirror) lx = 4 - lx;
                const int s = strandAt(lx, 4 - ly);
                const bool up = ((s & 1) == 1) == cfg.strandStartsBottom;
                const int k = up ? pz : 9 - pz;
                VoxelAddr a;
                if (s <= 12) { a.out = bc.outA; a.idx = (uint8_t)((s - 1) * 10 + k); }
                else if (bc.chain) { a.out = bc.outA; a.idx = (uint8_t)(120 + (s - 13) * 10 + k); }
                else         { a.out = bc.outB; a.idx = (uint8_t)((s - 13) * 10 + k); }
                out[vidx(x, y, z)] = a;
            }

    // Contrôle final : 1000 adresses uniques.
    static uint8_t seen[NLANES][LANE_MAX_LEDS];
    for (auto& l : seen) for (auto& v : l) v = 0;
    for (int i = 0; i < NVOX; i++) {
        if (seen[out[i].out][out[i].idx]) { err = "adresse LED en double"; return false; }
        seen[out[i].out][out[i].idx] = 1;
    }
    return true;
}

void laneLengths(const VoxelAddr map[NVOX], uint16_t lenLeds[NLANES]) {
    for (int l = 0; l < NLANES; l++) lenLeds[l] = 0;
    for (int i = 0; i < NVOX; i++) {
        uint16_t need = map[i].idx + 1;
        if (need > lenLeds[map[i].out]) lenLeds[map[i].out] = need;
    }
}
