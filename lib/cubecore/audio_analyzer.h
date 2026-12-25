// Analyse audio : FFT 1024 points, 16 bandes log (50 Hz – 10 kHz), niveau RMS, beat, AGC.
// Un bruit de fond est appris par bande puis retiré : le silence reste noir. Le niveau vient des bandes nettoyées.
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
    float bandPeak_ = 0;
    float beatAvg_ = 0;
    int refractory_ = 0;
    float prevBeatEnergy_ = 0;
    float bassPeak_ = 0;  // pic glissant de l'énergie des basses (demi-vie ~8 s)
    // Bruit de fond, par bande : enveloppe = maximum des FLOOR_SPAN dernières analyses (325 ms : couvre une
    // période de balise WiFi, 102 ou 307 ms), puis plancher qui suit vite les baisses de cette enveloppe et
    // remonte lentement (×2 en ~1 min, pour ne pas apprendre la musique) ; il part haut pour apprendre vite.
    static constexpr int FLOOR_SPAN = 14;
    float floorHist_[NBANDS][FLOOR_SPAN] = {};
    float floor_[NBANDS];
    int floorPos_ = 0;
    float gateNoise(int i, float raw);
};
