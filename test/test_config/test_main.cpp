#include <unity.h>
#include "config.h"

void setUp() {}
void tearDown() {}

static void test_roundtrip() {
    CubeConfig a = defaultConfig();
    a.led.brightness = 99;
    a.mapping.boards[2].rotation = 180;
    a.playlist.items.push_back({"rain", 20, {{"vitesse", 2.5}}});
    a.imu.shakeAction = ShakeAction::Burst;
    CubeConfig b = defaultConfig();
    std::string err;
    TEST_ASSERT_TRUE_MESSAGE(configFromJson(configToJson(a), b, err), err.c_str());
    TEST_ASSERT_EQUAL_UINT8(99, b.led.brightness);
    TEST_ASSERT_EQUAL_UINT16(180, b.mapping.boards[2].rotation);
    TEST_ASSERT_EQUAL_UINT32(30000, b.led.maxmA);
    TEST_ASSERT_EQUAL_INT(1, (int)b.playlist.items.size());
    TEST_ASSERT_EQUAL_STRING("rain", b.playlist.items[0].id.c_str());
    TEST_ASSERT_TRUE(b.playlist.items[0].params["vitesse"] == 2.5);
    TEST_ASSERT_EQUAL_INT((int)ShakeAction::Burst, (int)b.imu.shakeAction);
    TEST_ASSERT_EQUAL_INT(16, b.pins.led[0]);
    TEST_ASSERT_EQUAL_INT(13, b.pins.dc);
    TEST_ASSERT_EQUAL_STRING("plasma", b.startup.c_str());
}

static void test_clamp_current() {
    CubeConfig c = defaultConfig();
    std::string err;
    TEST_ASSERT_TRUE(configFromJson("{\"led\":{\"maxCurrentA\":500}}", c, err));
    TEST_ASSERT_EQUAL_UINT32(60000, c.led.maxmA);
    TEST_ASSERT_TRUE(configFromJson("{\"led\":{\"maxCurrentA\":0}}", c, err));
    TEST_ASSERT_EQUAL_UINT32(1000, c.led.maxmA);
}

static void test_clamp_fps() {
    CubeConfig c = defaultConfig();
    std::string err;
    TEST_ASSERT_TRUE(configFromJson("{\"led\":{\"fps\":1000}}", c, err));
    TEST_ASSERT_EQUAL_UINT16(120, c.fps);
}

static void test_corrupt_json_keeps_input() {
    CubeConfig c = defaultConfig();
    c.led.brightness = 42;
    std::string err;
    TEST_ASSERT_FALSE(configFromJson("{oops", c, err));
    TEST_ASSERT_FALSE(err.empty());
    TEST_ASSERT_EQUAL_UINT8(42, c.led.brightness);
}

static void test_bad_mapping_keeps_previous() {
    CubeConfig c = defaultConfig();
    c.led.brightness = 42;
    std::string err;
    const char* j = "{\"led\":{\"brightness\":7},\"mapping\":{\"boards\":["
                    "{\"quad\":\"RL\",\"rot\":0,\"outA\":0,\"outB\":1},{\"quad\":\"RR\",\"rot\":0,\"outA\":0,\"outB\":3},"
                    "{\"quad\":\"FL\",\"rot\":0,\"outA\":4,\"outB\":5},{\"quad\":\"FR\",\"rot\":0,\"outA\":6,\"outB\":7}]}}";
    TEST_ASSERT_FALSE(configFromJson(j, c, err));
    TEST_ASSERT_EQUAL_UINT8(defaultMapping().boards[1].outA, c.mapping.boards[1].outA);
    TEST_ASSERT_EQUAL_UINT8(42, c.led.brightness);
}

static void test_partial_json() {
    CubeConfig c = defaultConfig();
    c.audio.gain = 3.0f;
    std::string err;
    TEST_ASSERT_TRUE(configFromJson("{\"led\":{\"brightness\":10}}", c, err));
    TEST_ASSERT_EQUAL_UINT8(10, c.led.brightness);
    TEST_ASSERT_EQUAL_FLOAT(3.0f, c.audio.gain);
}

static void test_bad_enum_rejected() {
    CubeConfig c = defaultConfig();
    std::string err;
    TEST_ASSERT_FALSE(configFromJson("{\"led\":{\"colorOrder\":\"XYZ\"}}", c, err));
    TEST_ASSERT_FALSE(configFromJson("{\"imu\":{\"shakeAction\":\"dance\"}}", c, err));
}

static void test_chain_roundtrip() {
    CubeConfig a = defaultConfig();
    TEST_ASSERT_TRUE(a.mapping.boards[0].chain);
    a.mapping.boards[2].chain = false;
    CubeConfig b = defaultConfig();
    std::string err;
    TEST_ASSERT_TRUE_MESSAGE(configFromJson(configToJson(a), b, err), err.c_str());
    TEST_ASSERT_FALSE(b.mapping.boards[2].chain);
    TEST_ASSERT_TRUE(b.mapping.boards[1].chain);
}

static std::string legacyJson(const MappingCfg& m) {
    CubeConfig c = defaultConfig();
    c.mapping = m;
    std::string j = configToJson(c);
    for (size_t p; (p = j.find(",\"chain\":false")) != std::string::npos;) j.erase(p, 14);
    return j;
}

static void test_legacy_default_mapping_migrates_to_chained() {
    const std::string j = legacyJson(splitMapping());
    TEST_ASSERT_TRUE(j.find("chain") == std::string::npos);
    CubeConfig c = defaultConfig();
    std::string err;
    TEST_ASSERT_TRUE(configFromJson(j, c, err));
    migrateLegacyConfig(j, c);
    for (int b = 0; b < 4; b++) {
        TEST_ASSERT_TRUE(c.mapping.boards[b].chain);
        TEST_ASSERT_EQUAL_UINT8(defaultMapping().boards[b].outA, c.mapping.boards[b].outA);
    }
}

static void test_legacy_custom_mapping_stays_split() {
    MappingCfg m = splitMapping();
    m.boards[0].rotation = 90;
    const std::string j = legacyJson(m);
    CubeConfig c = defaultConfig();
    std::string err;
    TEST_ASSERT_TRUE(configFromJson(j, c, err));
    migrateLegacyConfig(j, c);
    for (int b = 0; b < 4; b++) TEST_ASSERT_FALSE(c.mapping.boards[b].chain);
    TEST_ASSERT_EQUAL_UINT8(2, c.mapping.boards[1].outA);
    TEST_ASSERT_EQUAL_UINT16(90, c.mapping.boards[0].rotation);
}

static void test_current_json_not_migrated() {
    CubeConfig a = defaultConfig();
    a.mapping = splitMapping();  // choisi explicitement, avec les clés "chain"
    const std::string j = configToJson(a);
    CubeConfig c = defaultConfig();
    std::string err;
    TEST_ASSERT_TRUE(configFromJson(j, c, err));
    migrateLegacyConfig(j, c);
    for (int b = 0; b < 4; b++) TEST_ASSERT_FALSE(c.mapping.boards[b].chain);
}

static void test_playlist_equality() {
    PlaylistCfg a;
    a.enabled = true;
    a.items.push_back({"plasma", 30, {}});
    a.items.push_back({"rain", 20, {{"vitesse", 2.0}}});
    PlaylistCfg b = a;
    TEST_ASSERT_TRUE(a == b);
    b.items[0].id = "sand";
    TEST_ASSERT_FALSE(a == b);
    b = a; b.items[1].seconds = 21;
    TEST_ASSERT_FALSE(a == b);
    b = a; b.items[1].params["vitesse"] = 3.0;
    TEST_ASSERT_FALSE(a == b);
    b = a; b.shuffle = true;
    TEST_ASSERT_TRUE(a != b);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_roundtrip);
    RUN_TEST(test_clamp_current);
    RUN_TEST(test_clamp_fps);
    RUN_TEST(test_corrupt_json_keeps_input);
    RUN_TEST(test_bad_mapping_keeps_previous);
    RUN_TEST(test_partial_json);
    RUN_TEST(test_bad_enum_rejected);
    RUN_TEST(test_playlist_equality);
    RUN_TEST(test_chain_roundtrip);
    RUN_TEST(test_legacy_default_mapping_migrates_to_chained);
    RUN_TEST(test_legacy_custom_mapping_stays_split);
    RUN_TEST(test_current_json_not_migrated);
    return UNITY_END();
}
