#include <unity.h>
#include <math.h>
#include <vector>
#include "audio_analyzer.h"

void setUp() {}
void tearDown() {}

static void feed(AudioAnalyzer& a, const std::vector<int16_t>& s) {
    for (size_t i = 0; i < s.size(); i += 256) a.push(&s[i], (int)std::min<size_t>(256, s.size() - i));
}

static std::vector<int16_t> sine(float hz, float seconds, float amp) {
    std::vector<int16_t> v((size_t)(AUDIO_RATE * seconds));
    for (size_t i = 0; i < v.size(); i++) v[i] = (int16_t)(amp * sinf(2 * (float)M_PI * hz * i / AUDIO_RATE));
    return v;
}

static void test_band_edges() {
    TEST_ASSERT_EQUAL_INT(9, AudioAnalyzer::bandOf(1000.0f));
    TEST_ASSERT_EQUAL_INT(0, AudioAnalyzer::bandOf(60.0f));
    TEST_ASSERT_EQUAL_INT(15, AudioAnalyzer::bandOf(9000.0f));
}

static void test_sine_1k_band() {
    AudioAnalyzer a; a.configure(AudioCfg());
    feed(a, sine(1000, 1.0f, 8000));
    AudioState s = a.state();
    int best = 0;
    for (int b = 1; b < 16; b++) if (s.bands[b] > s.bands[best]) best = b;
    TEST_ASSERT_EQUAL_INT(9, best);
    TEST_ASSERT_TRUE(s.level > 0.1f);
    TEST_ASSERT_TRUE(s.present);
}

static void test_silence_is_neutral() {
    AudioAnalyzer a; a.configure(AudioCfg());
    feed(a, std::vector<int16_t>(AUDIO_RATE * 2, 0));
    AudioState s = a.state();
    TEST_ASSERT_TRUE(s.level < 0.01f);
    TEST_ASSERT_EQUAL_UINT32(0, s.beatCount);
    TEST_ASSERT_FALSE(s.present);
    for (float b : s.bands) TEST_ASSERT_TRUE(b < 0.01f);
}

static void test_beat_bursts() {
    AudioAnalyzer a; a.configure(AudioCfg());
    std::vector<int16_t> s(AUDIO_RATE * 4, 0);
    for (int k = 0; k < 8; k++) {
        const size_t start = (size_t)(k * 0.5f * AUDIO_RATE);
        for (size_t i = 0; i < (size_t)(0.05f * AUDIO_RATE); i++)
            s[start + i] = (int16_t)(20000 * sinf(2 * (float)M_PI * 60 * i / AUDIO_RATE));
    }
    feed(a, s);
    const uint32_t n = a.state().beatCount;
    TEST_ASSERT_TRUE_MESSAGE(n >= 7 && n <= 9, ("beats=" + std::to_string(n)).c_str());
}

static void test_steady_tone_no_beats() {
    AudioAnalyzer a; a.configure(AudioCfg());
    feed(a, sine(60, 3.0f, 12000));
    TEST_ASSERT_TRUE(a.state().beatCount <= 1);  // seule l'attaque peut compter
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_band_edges);
    RUN_TEST(test_sine_1k_band);
    RUN_TEST(test_silence_is_neutral);
    RUN_TEST(test_beat_bursts);
    RUN_TEST(test_steady_tone_no_beats);
    return UNITY_END();
}
