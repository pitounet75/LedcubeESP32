#include <unity.h>
#include <math.h>
#include "pipeline.h"

void setUp() {}
void tearDown() {}

static Rgb buf[NVOX];
static void fillAll(Rgb c) { for (auto& p : buf) p = c; }

static void test_estimate_black() {
    fillAll({0, 0, 0});
    TEST_ASSERT_EQUAL_UINT32(1000, estimateCurrentmA(buf, NVOX));
}

static void test_estimate_white() {
    fillAll({255, 255, 255});
    TEST_ASSERT_EQUAL_UINT32(61000, estimateCurrentmA(buf, NVOX));
}

static void test_limit_white_30A() {
    fillAll({255, 255, 255});
    float s = applyPowerLimit(buf, NVOX, 30000);
    uint32_t after = estimateCurrentmA(buf, NVOX);
    TEST_ASSERT_TRUE(after <= 30000);
    TEST_ASSERT_TRUE(after >= 29000);
    TEST_ASSERT_TRUE(s > 0.4f && s < 0.5f);
}

static void test_limit_not_applied_under_cap() {
    fillAll({10, 10, 10});
    float s = applyPowerLimit(buf, NVOX, 30000);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, s);
    TEST_ASSERT_EQUAL_UINT8(10, buf[0].r);
}

static void test_limit_below_idle_gives_black() {
    fillAll({255, 128, 3});
    float s = applyPowerLimit(buf, NVOX, 500);
    TEST_ASSERT_FALSE(isnan(s));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, s);
    for (auto& p : buf) { TEST_ASSERT_EQUAL_UINT8(0, p.r); TEST_ASSERT_EQUAL_UINT8(0, p.g); TEST_ASSERT_EQUAL_UINT8(0, p.b); }
}

static VoxelAddr M[NVOX];
static Lanes L;

static void test_grb_order() {
    std::string err; buildMap(defaultMapping(), M, err);
    Frame f; f.clear();
    f.at(0, 9, 0) = {10, 20, 30};
    PipelineCfg c; c.brightness = 255; c.gamma = 1.0f; c.order = ColorOrder::GRB;
    PipelineStats st;
    pipelineProcess(f, c, M, L, st);
    TEST_ASSERT_EQUAL_UINT8(20, L.data[0][0]);
    TEST_ASSERT_EQUAL_UINT8(10, L.data[0][1]);
    TEST_ASSERT_EQUAL_UINT8(30, L.data[0][2]);
}

static void test_brightness_halves() {
    std::string err; buildMap(defaultMapping(), M, err);
    Frame f; f.clear();
    f.at(0, 9, 0) = {200, 0, 0};
    PipelineCfg c; c.brightness = 128; c.gamma = 1.0f; c.order = ColorOrder::RGB;
    PipelineStats st;
    pipelineProcess(f, c, M, L, st);
    TEST_ASSERT_UINT8_WITHIN(1, 100, L.data[0][0]);
}

static void test_lane_len() {
    std::string err; buildMap(splitMapping(), M, err);
    Frame f; f.clear();
    PipelineCfg c; PipelineStats st;
    pipelineProcess(f, c, M, L, st);
    const uint16_t expected[NLANES] = {360, 390, 360, 390, 360, 390, 360, 390};
    TEST_ASSERT_EQUAL_UINT16_ARRAY(expected, L.lenBytes, NLANES);
    buildMap(defaultMapping(), M, err);
    pipelineProcess(f, c, M, L, st);
    const uint16_t chained[NLANES] = {750, 750, 750, 750, 0, 0, 0, 0};
    TEST_ASSERT_EQUAL_UINT16_ARRAY(chained, L.lenBytes, NLANES);
}

static void test_stats_report_current() {
    std::string err; buildMap(defaultMapping(), M, err);
    Frame f; for (auto& p : f.px) p = {255, 255, 255};
    PipelineCfg c; c.brightness = 255; c.gamma = 1.0f; c.maxmA = 10000;
    PipelineStats st;
    pipelineProcess(f, c, M, L, st);
    TEST_ASSERT_TRUE(st.estimatedmA <= 10000);
    TEST_ASSERT_TRUE(st.limitScale < 1.0f);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_estimate_black);
    RUN_TEST(test_estimate_white);
    RUN_TEST(test_limit_white_30A);
    RUN_TEST(test_limit_not_applied_under_cap);
    RUN_TEST(test_limit_below_idle_gives_black);
    RUN_TEST(test_grb_order);
    RUN_TEST(test_brightness_halves);
    RUN_TEST(test_lane_len);
    RUN_TEST(test_stats_report_current);
    return UNITY_END();
}
