// Encodage de 8 lignes WS2812 en parallèle : un octet par tranche de 417 ns (2,4 MHz),
// 3 tranches par bit. Le bit n de chaque octet pilote la sortie n.
#pragma once
#include <stddef.h>
#include "pipeline.h"

constexpr uint32_t WS_PCLK_HZ = 2400000;
constexpr size_t WS_RESET_BYTES = 720;  // 300 µs à 2,4 MHz
constexpr size_t WS_BUF_BYTES = LANE_MAX_LEDS * 3 * 8 * 3 + WS_RESET_BYTES;  // 18720

// Renvoie la longueur écrite, 0 si cap est trop petit.
size_t wsEncodeParallel(const Lanes& lanes, uint8_t* out, size_t cap, bool swapPairs);
