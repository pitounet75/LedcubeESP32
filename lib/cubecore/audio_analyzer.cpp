#include "audio_analyzer.h"
#include <math.h>
#include <string.h>

static constexpr float kPi = 3.14159265358979f;
// Bruit de fond : un signal ne compte que pour ce qui dépasse kGate × le plancher appris.
static constexpr float kGate = 1.7f, kFloorFall = 0.2f, kFloorRise = 1.0003f, kFloorMin = 1e-7f;
// Gain automatique : le pic glissant est ramené vers 0,8, sans amplifier plus que 0,8/plancher ; une bande
// n'atteint 0,8 que si elle dépasse kAgcNoise × son bruit de fond (le reste de bruit reste sombre).
static constexpr float kAgcBandFloor = 0.002f, kAgcNoise = 10.0f;
// Beat : l'énergie des basses doit aussi dépasser kBeatNoise × leur bruit de fond.
static constexpr float kBeatNoise = 1.0f;
// Gain fixe (gain automatique désactivé) : échelle pour qu'une musique normale à ~1 m remplisse le cube,
// limitée elle aussi par le bruit de fond de chaque bande.
static constexpr float kFixedBandScale = 100.0f;
// Plancher de départ : au-dessus de tout bruit réaliste (~0,01), il descend en moins d'une seconde.
static constexpr float kFloorStart = 0.05f;

float AudioAnalyzer::gateNoise(int i, float raw) {
    floorHist_[i][floorPos_] = raw;
    float env = 0;
    for (float v : floorHist_[i]) env = fmaxf(env, v);
    float& fl = floor_[i];
    if (env < fl) fl += (env - fl) * kFloorFall;
    else fl = fl * kFloorRise + kFloorMin;
    return fmaxf(0.0f, raw - kGate * fl);
}

float AudioAnalyzer::bandEdge(int i) { return 50.0f * powf(200.0f, i / 16.0f); }

int AudioAnalyzer::bandOf(float hz) {
    if (hz < bandEdge(0) || hz >= bandEdge(NBANDS)) return -1;
    for (int b = 0; b < NBANDS; b++)
        if (hz < bandEdge(b + 1)) return b;
    return -1;
}

AudioAnalyzer::AudioAnalyzer() {
    memset(ring_, 0, sizeof ring_);
    for (int i = 0; i < FFT_N; i++) window_[i] = 0.5f - 0.5f * cosf(2 * kPi * i / (FFT_N - 1));
    const float binHz = (float)AUDIO_RATE / FFT_N;
    int prevHi = 0;
    for (int b = 0; b < NBANDS; b++) {
        int lo = (int)ceilf(bandEdge(b) / binHz);
        int hi = (int)ceilf(bandEdge(b + 1) / binHz) - 1;
        if (lo <= prevHi) lo = prevHi + 1;  // pas de bin partagé
        if (hi < lo) hi = lo;               // au moins un bin par bande
        if (hi > FFT_N / 2 - 1) hi = FFT_N / 2 - 1;
        binLo_[b] = lo;
        binHi_[b] = hi;
        prevHi = hi;
    }
    for (float& f : floor_) f = kFloorStart;
}

void AudioAnalyzer::configure(const AudioCfg& cfg) { cfg_ = cfg; }

void AudioAnalyzer::push(const int16_t* s, int n) {
    for (int i = 0; i < n; i++) {
        ring_[pos_] = s[i];
        pos_ = (pos_ + 1) % FFT_N;
        silentSamples_ = s[i] == 0 ? (silentSamples_ < 0xFFFFFFF ? silentSamples_ + 1 : silentSamples_) : 0;
        if (++sinceHop_ >= HOP) { sinceHop_ = 0; analyze(); }
    }
    st_.present = silentSamples_ < (uint32_t)AUDIO_RATE * 2;
}

// FFT radix-2 en place (Cooley-Tukey itératif).
static void fft(float* re, float* im, int n) {
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int len = 2; len <= n; len <<= 1) {
        const float ang = -2 * kPi / len;
        const float wr = cosf(ang), wi = sinf(ang);
        for (int i = 0; i < n; i += len) {
            float cr = 1, ci = 0;
            for (int k = 0; k < len / 2; k++) {
                const int a = i + k, b = a + len / 2;
                const float xr = re[b] * cr - im[b] * ci, xi = re[b] * ci + im[b] * cr;
                re[b] = re[a] - xr; im[b] = im[a] - xi;
                re[a] += xr; im[a] += xi;
                const float t = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = t;
            }
        }
    }
}

void AudioAnalyzer::analyze() {
    for (int i = 0; i < FFT_N; i++) {
        re_[i] = ring_[(pos_ + i) % FFT_N] / 32768.0f * window_[i];
        im_[i] = 0;
    }
    fft(re_, im_, FFT_N);
    float raw[NBANDS];
    for (int b = 0; b < NBANDS; b++) {
        float sum = 0;
        for (int k = binLo_[b]; k <= binHi_[b]; k++) sum += sqrtf(re_[k] * re_[k] + im_[k] * im_[k]);
        // une sinusoïde pleine échelle donne ≈ FFT_N/4 au bin central
        raw[b] = sum / (binHi_[b] - binLo_[b] + 1) / (FFT_N / 4.0f) * cfg_.gain;
    }

    // Retrait du bruit de fond appris.
    float clean[NBANDS], maxBand = 0;
    for (int b = 0; b < NBANDS; b++) {
        clean[b] = gateNoise(b, raw[b]);
        if (clean[b] > maxBand) maxBand = clean[b];
    }
    floorPos_ = (floorPos_ + 1) % FLOOR_SPAN;

    // AGC : le pic glissant (décroissance ~ 5 s) est ramené vers 0,8.
    const float decay = 0.995f;
    bandPeak_ = fmaxf(bandPeak_ * decay, maxBand);
    st_.bandPeakRaw = bandPeak_;
    const float sm = cfg_.smoothing;
    float energy = 0;
    for (int b = 0; b < NBANDS; b++) {
        const float noiseLimit = 0.8f / fmaxf(kAgcBandFloor, kAgcNoise * floor_[b]);
        const float bandScale = cfg_.agc ? fminf(noiseLimit, 0.8f / fmaxf(bandPeak_, 1e-9f)) : fminf(noiseLimit, kFixedBandScale);
        float v = fminf(1.0f, clean[b] * bandScale);
        if (v < 0.005f) v = 0;
        st_.bands[b] = v > st_.bands[b] ? v : st_.bands[b] * sm + v * (1 - sm);
        energy += v * v;
    }
    // Niveau : énergie des bandes nettoyées (le bruit grave, qui domine le signal brut, n'y compte pas) ;
    // 1 quand quatre bandes sont au maximum.
    const float lv = fminf(1.0f, sqrtf(energy / 4.0f));
    st_.level = lv > st_.level ? lv : st_.level * sm + lv * (1 - sm);
    if (st_.level < 0.005f) st_.level = 0;

    // Beat : énergie des basses (bandes 0-2, bruit de fond retiré) nettement au-dessus de sa moyenne sur ~1 s,
    // et d'au moins 35 % du pic récent : un petit sursaut dans le calme qui suit de vrais coups ne compte pas.
    const float e = clean[0] + clean[1] + clean[2];
    bassPeak_ = fmaxf(bassPeak_ * 0.998f, e);
    st_.beat = false;
    if (refractory_ > 0) refractory_--;
    const bool rising = e > prevBeatEnergy_ * 1.1f;
    if (refractory_ == 0 && rising && e > 0.002f && e > kBeatNoise * (floor_[0] + floor_[1] + floor_[2]) && e > cfg_.beatSensitivity * beatAvg_ && e > 0.35f * bassPeak_) {
        st_.beat = true;
        st_.beatCount++;
        refractory_ = (int)(0.15f * AUDIO_RATE / HOP) + 1;
    }
    prevBeatEnergy_ = e;
    beatAvg_ += (e - beatAvg_) / (1.0f * AUDIO_RATE / HOP);
}
