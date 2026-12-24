// Micro INMP441 sur I2S (le second périphérique, le premier étant pris par les LEDs).
#pragma once
#include "audio_analyzer.h"

bool audioStart(const PinCfg& pins, const AudioCfg& cfg);  // à appeler après LedDriver::begin
AudioState audioGetState();
void audioConfigure(const AudioCfg& cfg);
