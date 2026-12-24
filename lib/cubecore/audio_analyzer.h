// Analyse audio : FFT 1024 points, 16 bandes log (50 Hz – 10 kHz), niveau RMS, beat, AGC.
#pragma once
#include <stdint.h>
#include "animation.h"
#include "config.h"

constexpr int AUDIO_RATE = 22050, FFT_N = 1024, HOP = 512, NBANDS = 16;

class AudioAnalyzer {
public:
    AudioAnalyzer();
    void configure(const AudioCfg& cfg);
    void push(const int16_t* samples, int n);  // analyse tous les HOP échantillons
    AudioState state() const { return st_; }
    static float bandEdge(int i);              // 50 · 200^(i/16)
    static int bandOf(float hz);               // -1 hors plage

private:
    void analyze();
    AudioCfg cfg_;
    AudioState st_;
    int16_t ring_[FFT_N];
    int pos_ = 0, sinceHop_ = 0;
    uint32_t silentSamples_ = 0xFFFFFFF;
    float window_[FFT_N];
    float re_[FFT_N], im_[FFT_N];
    int binLo_[NBANDS], binHi_[NBANDS];
    float bandPeak_ = 0, levelPeak_ = 0;
    float beatAvg_ = 0;
    int refractory_ = 0;
    float prevBeatEnergy_ = 0;
};
