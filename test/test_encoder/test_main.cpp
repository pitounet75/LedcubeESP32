#include <unity.h>
#include <string.h>
#include "ws_encoder.h"

void setUp() {}
void tearDown() {}

static Lanes L;
static uint8_t out[WS_BUF_BYTES];

static void reset() { memset(&L, 0, sizeof(L)); memset(out, 0xAA, sizeof(out)); }

static void test_buf_size_constant() { TEST_ASSERT_EQUAL_UINT32(18720, WS_BUF_BYTES); }  // 250 LEDs × 24 bits × 3 + reset

static void test_single_bit() {
    reset();
    L.data[0][0] = 0x80; L.lenBytes[0] = 3;
    size_t n = wsEncodeParallel(L, out, sizeof(out), false);
    TEST_ASSERT_EQUAL_UINT32(3 * 24 + WS_RESET_BYTES, n);
    const uint8_t expected[6] = {0x01, 0x01, 0x00, 0x01, 0x00, 0x00};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, out, 6);
    TEST_ASSERT_EQUAL_UINT8(0, out[n - 1]);  // reset à zéro
}

static void test_lane_bits_positions() {
    reset();
    L.data[7][0] = 0xFF; L.lenBytes[7] = 3;
    L.data[2][0] = 0x01; L.lenBytes[2] = 3;
    wsEncodeParallel(L, out, sizeof(out), false);
    // bit 7 (premier) : lane7 à 1, lane2 à 0
    TEST_ASSERT_EQUAL_UINT8(0x84, out[0]);
    TEST_ASSERT_EQUAL_UINT8(0x80, out[1]);
    // bit 0 (8e triplet) : lane7 et lane2 à 1
    TEST_ASSERT_EQUAL_UINT8(0x84, out[7 * 3 + 1]);
}

static void test_mask_short_lane() {
    reset();
    L.lenBytes[0] = 3; L.lenBytes[1] = 6;
    wsEncodeParallel(L, out, sizeof(out), false);
    TEST_ASSERT_EQUAL_UINT8(0x02, out[4 * 24]);      // octet 4 : seule la lane 1 est active
    TEST_ASSERT_EQUAL_UINT8(0x03, out[2 * 24]);      // octet 2 : les deux actives
}

static void test_total_len() {
    reset();
    for (int l = 0; l < NLANES; l++) L.lenBytes[l] = (l & 1) ? 390 : 360;
    TEST_ASSERT_EQUAL_UINT32(390 * 24 + 720, wsEncodeParallel(L, out, sizeof(out), false));
    for (int l = 0; l < NLANES; l++) L.lenBytes[l] = l < 4 ? 750 : 0;  // 4 chaînes de 250 LEDs
    TEST_ASSERT_EQUAL_UINT32(750 * 24 + 720, wsEncodeParallel(L, out, sizeof(out), false));
}

static void test_swap_pairs() {
    reset();
    L.data[0][0] = 0x80; L.lenBytes[0] = 3;
    uint8_t ref[16];
    wsEncodeParallel(L, out, sizeof(out), false);
    memcpy(ref, out, 16);
    wsEncodeParallel(L, out, sizeof(out), true);
    TEST_ASSERT_EQUAL_UINT8(ref[1], out[0]);
    TEST_ASSERT_EQUAL_UINT8(ref[0], out[1]);
    TEST_ASSERT_EQUAL_UINT8(ref[3], out[2]);
}

static void test_cap_too_small() {
    reset();
    L.lenBytes[0] = 3;
    TEST_ASSERT_EQUAL_UINT32(0, wsEncodeParallel(L, out, 100, false));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_buf_size_constant);
    RUN_TEST(test_single_bit);
    RUN_TEST(test_lane_bits_positions);
    RUN_TEST(test_mask_short_lane);
    RUN_TEST(test_total_len);
    RUN_TEST(test_swap_pairs);
    RUN_TEST(test_cap_too_small);
    return UNITY_END();
}
