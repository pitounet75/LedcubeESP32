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
    // un son déjà présent à la mise sous tension est pris pour du bruit de fond : on démarre dans le silence
    feed(a, std::vector<int16_t>(AUDIO_RATE / 2, 0));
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

// Coups de basse (60 Hz, 50 ms) toutes les 0,5 s, d'amplitude amps[k], à partir de t0 secondes.
static void addKicks(std::vector<int16_t>& s, float t0, const std::vector<float>& amps) {
    for (size_t k = 0; k < amps.size(); k++) {
        const size_t start = (size_t)((t0 + k * 0.5f) * AUDIO_RATE);
        for (size_t i = 0; i < (size_t)(0.05f * AUDIO_RATE) && start + i < s.size(); i++)
            s[start + i] = (int16_t)(amps[k] * sinf(2 * (float)M_PI * 60 * i / AUDIO_RATE));
    }
}

static void test_small_bumps_after_loud_kicks_ignored() {
    AudioAnalyzer a; a.configure(AudioCfg());
    std::vector<int16_t> s(AUDIO_RATE * 9, 0);
    addKicks(s, 0.0f, std::vector<float>(6, 20000));  // 0 – 3 s : vrais coups
    addKicks(s, 4.0f, std::vector<float>(10, 1500));  // 4 – 9 s : petits sursauts dans le calme
    feed(a, std::vector<int16_t>(s.begin(), s.begin() + AUDIO_RATE * 4));
    const uint32_t loud = a.state().beatCount;
    feed(a, std::vector<int16_t>(s.begin() + AUDIO_RATE * 4, s.end()));
    const uint32_t quiet = a.state().beatCount - loud;
    TEST_ASSERT_TRUE_MESSAGE(loud >= 5, ("loud=" + std::to_string(loud)).c_str());
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, quiet, ("quiet=" + std::to_string(quiet)).c_str());
}

static void test_softer_kicks_still_count() {
    AudioAnalyzer a; a.configure(AudioCfg());
    std::vector<int16_t> s(AUDIO_RATE * 4, 0);
    addKicks(s, 0.0f, {20000, 10000, 20000, 10000, 20000, 10000, 20000, 10000});
    feed(a, s);
    const uint32_t n = a.state().beatCount;
    TEST_ASSERT_TRUE_MESSAGE(n >= 7 && n <= 9, ("beats=" + std::to_string(n)).c_str());
}

// Bruit mesuré sur le cube (micro alimenté par l'ESP32, WiFi en point d'accès) : dent de scie toutes les 102,4 ms
// (balises WiFi, chute brutale puis remontée lente) plus un grondement grave, et un souffle faible.
static std::vector<int16_t> wifiNoise(float seconds, uint32_t seed = 12345, float periodS = 0.1024f) {
    std::vector<int16_t> v((size_t)(AUDIO_RATE * seconds));
    const float period = periodS * AUDIO_RATE;
    float rumble = 0, ph = 0;
    for (size_t i = 0; i < v.size(); i++) {
        seed = seed * 1664525u + 1013904223u;
        const float w = ((seed >> 8) / 16777216.0f - 0.5f) * 2.0f;  // -1..1
        rumble += (w * 0.09f - rumble) * 0.017f;                      // passe-bas ~60 Hz
        const float saw = -0.04f + 0.055f * (ph / period);
        if (++ph >= period) ph -= period;
        v[i] = (int16_t)((saw + rumble + w * 0.0005f) * 32768.0f);
    }
    return v;
}

static std::vector<int16_t> withTones(std::vector<int16_t> v, const std::vector<float>& hz, float amp) {
    for (size_t i = 0; i < v.size(); i++) {
        float t = 0;
        for (float f : hz) t += amp * sinf(2 * (float)M_PI * f * i / AUDIO_RATE);
        v[i] = (int16_t)fmaxf(-32768.0f, fminf(32767.0f, v[i] + t * 32768.0f));
    }
    return v;
}

static void checkNoiseStaysDark(float periodS) {
    AudioAnalyzer a; a.configure(AudioCfg());
    const std::vector<int16_t> s = wifiNoise(8.0f, 12345, periodS);
    feed(a, std::vector<int16_t>(s.begin(), s.begin() + AUDIO_RATE * 4));
    const uint32_t beats0 = a.state().beatCount;
    int hops = 0, lit = 0;
    float levelSum = 0;
    for (size_t i = AUDIO_RATE * 4; i + 256 <= s.size(); i += 256) {
        a.push(&s[i], 256);
        const AudioState st = a.state();
        bool any = false;
        for (float b : st.bands) any |= b * 1.5f * 10 >= 1;  // une LED allumée dans Spectrum (gain 1,5)
        lit += any; hops++; levelSum += st.level;
    }
    TEST_ASSERT_TRUE_MESSAGE(lit * 20 <= hops, ("pas avec une bande allumée : " + std::to_string(lit) + "/" + std::to_string(hops)).c_str());
    TEST_ASSERT_TRUE_MESSAGE(levelSum / hops < 0.1f, ("niveau moyen " + std::to_string(levelSum / hops)).c_str());
    TEST_ASSERT_EQUAL_UINT32(0, a.state().beatCount - beats0);
}

static void test_wifi_noise_stays_dark() { checkNoiseStaysDark(0.1024f); }
// Point d'accès réglé sur une balise toutes les 300 TU.
static void test_wifi_noise_307ms_stays_dark() { checkNoiseStaysDark(0.3072f); }

static void checkTonesOverNoise(const AudioCfg& cfg, float minBand) {
    AudioAnalyzer a; a.configure(cfg);
    feed(a, wifiNoise(4.0f));
    feed(a, withTones(wifiNoise(2.0f, 777), {1500, 3000}, 0.03f));
    const AudioState st = a.state();
    const int b1 = AudioAnalyzer::bandOf(1500), b2 = AudioAnalyzer::bandOf(3000);
    TEST_ASSERT_TRUE_MESSAGE(st.bands[b1] > minBand, ("bande 1,5 kHz " + std::to_string(st.bands[b1])).c_str());
    TEST_ASSERT_TRUE_MESSAGE(st.bands[b2] > minBand, ("bande 3 kHz " + std::to_string(st.bands[b2])).c_str());
    for (int b = 0; b < 4; b++)
        TEST_ASSERT_TRUE_MESSAGE(st.bands[b] < 0.067f, ("basse " + std::to_string(b) + " = " + std::to_string(st.bands[b])).c_str());
}

// 0,2 ≈ 3 rangées allumées dans Spectrum (gain 1,5) ; la bande la plus forte est ramenée vers 0,8.
static void test_music_over_wifi_noise_visible() { checkTonesOverNoise(AudioCfg(), 0.2f); }

static void test_music_visible_without_agc() {
    AudioCfg cfg; cfg.agc = false;
    checkTonesOverNoise(cfg, 0.1f);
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
    RUN_TEST(test_small_bumps_after_loud_kicks_ignored);
    RUN_TEST(test_softer_kicks_still_count);
    RUN_TEST(test_wifi_noise_stays_dark);
    RUN_TEST(test_wifi_noise_307ms_stays_dark);
    RUN_TEST(test_music_over_wifi_noise_visible);
    RUN_TEST(test_music_visible_without_agc);
    return UNITY_END();
}
