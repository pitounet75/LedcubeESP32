#include "ws_encoder.h"
#include <string.h>

size_t wsEncodeParallel(const Lanes& lanes, uint8_t* out, size_t cap, bool swapPairs) {
    uint16_t maxBytes = 0;
    for (int l = 0; l < NLANES; l++)
        if (lanes.lenBytes[l] > maxBytes) maxBytes = lanes.lenBytes[l];
    if (maxBytes > LANE_MAX_LEDS * 3) maxBytes = LANE_MAX_LEDS * 3;
    const size_t total = (size_t)maxBytes * 24 + WS_RESET_BYTES;
    if (total > cap) return 0;

    uint8_t* p = out;
    for (uint16_t i = 0; i < maxBytes; i++) {
        uint8_t mask = 0;
        uint8_t v[NLANES];
        for (int l = 0; l < NLANES; l++) {
            const bool active = lanes.lenBytes[l] > i;
            if (active) mask |= (uint8_t)(1u << l);
            v[l] = active ? lanes.data[l][i] : 0;
        }
        for (int b = 7; b >= 0; b--) {
            uint8_t bits = 0;
            for (int l = 0; l < NLANES; l++) bits |= (uint8_t)(((v[l] >> b) & 1u) << l);
            *p++ = mask;
            *p++ = bits;
            *p++ = 0;
        }
    }
    memset(p, 0, WS_RESET_BYTES);
    if (swapPairs) {
        for (size_t k = 0; k + 1 < total; k += 2) {
            uint8_t t = out[k]; out[k] = out[k + 1]; out[k + 1] = t;
        }
    }
    return total;
}
