#include <unity.h>
#include "motion.h"

void setUp() {}
void tearDown() {}

// Un accéléromètre au repos mesure +1 g vers le haut ; la gravité est l'opposé.
static void pushN(Motion& m, ImuSample s, int n, float dt = 0.01f) { for (int i = 0; i < n; i++) m.push(s, dt); }

static void test_no_samples_is_neutral() {
    Motion m;
    ImuState s = m.state();
    TEST_ASSERT_EQUAL_FLOAT(0, s.gx);
    TEST_ASSERT_EQUAL_FLOAT(0, s.gy);
    TEST_ASSERT_EQUAL_FLOAT(-1, s.gz);
    TEST_ASSERT_FALSE(s.present);
    TEST_ASSERT_FALSE(m.takeShake());
}

static void test_upright_rest() {
    Motion m;
    pushN(m, {0, 0, 1, 25}, 200);
    ImuState s = m.state();
    TEST_ASSERT_TRUE(s.gz < -0.95f);
    TEST_ASSERT_TRUE(s.present);
    TEST_ASSERT_EQUAL_FLOAT(25, s.tempC);
}

static void test_tilt() {
    Motion m;
    pushN(m, {1, 0, 0, 0}, 200);
    TEST_ASSERT_TRUE(m.state().gx < -0.95f);
}

static void test_axis_map() {
    Motion m;
    std::string err;
    ImuCfg c; c.axisMap = "-y+x+z";
    TEST_ASSERT_TRUE(m.configure(c, err));
    pushN(m, {0, 1, 0, 0}, 200);   // capteur +y → cube -x (accélération) → gravité +x
    TEST_ASSERT_TRUE(m.state().gx > 0.95f);
}

static void test_shake() {
    Motion m;
    pushN(m, {0, 0, 1, 0}, 50);
    pushN(m, {0, 0, 3, 0}, 3);
    TEST_ASSERT_TRUE(m.takeShake());
    TEST_ASSERT_FALSE(m.takeShake());
    TEST_ASSERT_EQUAL_UINT32(1, m.state().shakeCount);
}

static void test_shake_cooldown() {
    Motion m;
    pushN(m, {0, 0, 3, 0}, 3);
    m.takeShake();
    pushN(m, {0, 0, 1, 0}, 20);        // 0,2 s plus tard
    pushN(m, {0, 0, 3, 0}, 3);
    TEST_ASSERT_FALSE(m.takeShake());  // encore en pause
    pushN(m, {0, 0, 1, 0}, 100);       // > 1 s
    pushN(m, {0, 0, 3, 0}, 3);
    TEST_ASSERT_TRUE(m.takeShake());
}

static void test_single_spike_not_shake() {
    Motion m;
    pushN(m, {0, 0, 1, 0}, 10);
    pushN(m, {0, 0, 3, 0}, 1);
    pushN(m, {0, 0, 1, 0}, 40);
    TEST_ASSERT_FALSE(m.takeShake());
}

static void test_bad_axis_map() {
    Motion m;
    std::string err;
    ImuCfg c; c.axisMap = "+x+x+z";
    TEST_ASSERT_FALSE(m.configure(c, err));
    c.axisMap = "xyz";
    TEST_ASSERT_FALSE(m.configure(c, err));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_no_samples_is_neutral);
    RUN_TEST(test_upright_rest);
    RUN_TEST(test_tilt);
    RUN_TEST(test_axis_map);
    RUN_TEST(test_shake);
    RUN_TEST(test_shake_cooldown);
    RUN_TEST(test_single_spike_not_shake);
    RUN_TEST(test_bad_axis_map);
    return UNITY_END();
}
