#include "audio_analyzer.h"
#include <math.h>
#include <string.h>

static constexpr float kPi = 3.14159265358979f;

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
    // Niveau RMS sur le dernier HOP.
    double sq = 0;
    for (int i = 0; i < HOP; i++) {
        const float v = ring_[(pos_ - HOP + i + FFT_N) % FFT_N] / 32768.0f;
        sq += v * v;
    }
    const float rms = sqrtf((float)(sq / HOP)) * cfg_.gain;

    for (int i = 0; i < FFT_N; i++) {
        re_[i] = ring_[(pos_ + i) % FFT_N] / 32768.0f * window_[i];
        im_[i] = 0;
    }
    fft(re_, im_, FFT_N);
    float raw[NBANDS];
    float maxBand = 0;
    for (int b = 0; b < NBANDS; b++) {
        float sum = 0;
        for (int k = binLo_[b]; k <= binHi_[b]; k++) sum += sqrtf(re_[k] * re_[k] + im_[k] * im_[k]);
        // une sinusoïde pleine échelle donne ≈ FFT_N/4 au bin central
        raw[b] = sum / (binHi_[b] - binLo_[b] + 1) / (FFT_N / 4.0f) * cfg_.gain;
        if (raw[b] > maxBand) maxBand = raw[b];
    }

    // AGC : le pic glissant (décroissance ~ 5 s) est ramené vers 0,8 ; plancher contre le bruit.
    const float decay = 0.995f;
    bandPeak_ = fmaxf(bandPeak_ * decay, maxBand);
    levelPeak_ = fmaxf(levelPeak_ * decay, rms);
    const float bandScale = cfg_.agc ? 0.8f / fmaxf(bandPeak_, 0.02f) : 1.0f;
    const float levelScale = cfg_.agc ? 0.8f / fmaxf(levelPeak_, 0.02f) : 1.0f;
    const float sm = cfg_.smoothing;
    for (int b = 0; b < NBANDS; b++) {
        float v = fminf(1.0f, raw[b] * bandScale);
        if (v < 0.005f) v = 0;
        st_.bands[b] = v > st_.bands[b] ? v : st_.bands[b] * sm + v * (1 - sm);
    }
    const float lv = fminf(1.0f, rms * levelScale);
    st_.level = lv > st_.level ? lv : st_.level * sm + lv * (1 - sm);
    if (st_.level < 0.005f) st_.level = 0;

    // Beat : énergie des basses (bandes 0-2) nettement au-dessus de sa moyenne sur ~1 s.
    const float e = raw[0] + raw[1] + raw[2];
    st_.beat = false;
    if (refractory_ > 0) refractory_--;
    const bool rising = e > prevBeatEnergy_ * 1.1f;
    if (refractory_ == 0 && rising && e > 0.01f && e > cfg_.beatSensitivity * beatAvg_) {
        st_.beat = true;
        st_.beatCount++;
        refractory_ = (int)(0.15f * AUDIO_RATE / HOP) + 1;
    }
    prevBeatEnergy_ = e;
    beatAvg_ += (e - beatAvg_) / (1.0f * AUDIO_RATE / HOP);
}
