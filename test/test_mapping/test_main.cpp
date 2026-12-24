#include <unity.h>
#include <set>
#include "mapping.h"

void setUp() {}
void tearDown() {}

static VoxelAddr M[NVOX];

static void build(const MappingCfg& c) {
    std::string err;
    TEST_ASSERT_TRUE_MESSAGE(buildMap(c, M, err), err.c_str());
}
static void expectAddr(int x, int y, int z, int out, int idx) {
    const VoxelAddr a = M[vidx(x, y, z)];
    char msg[64]; snprintf(msg, sizeof msg, "voxel (%d,%d,%d)", x, y, z);
    TEST_ASSERT_EQUAL_INT_MESSAGE(out, a.out, msg);
    TEST_ASSERT_EQUAL_INT_MESSAGE(idx, a.idx, msg);
}

static void test_default_corners() {
    build(defaultMapping());
    expectAddr(0, 9, 0, 0, 0);
    expectAddr(0, 9, 9, 0, 9);
    expectAddr(0, 8, 0, 0, 19);
    expectAddr(2, 7, 0, 1, 0);
    expectAddr(2, 8, 5, 0, 114);
    expectAddr(4, 5, 9, 1, 129);
    expectAddr(5, 4, 0, 6, 0);
}

static void test_all_unique() {
    build(defaultMapping());
    std::set<int> seen;
    for (int i = 0; i < NVOX; i++) seen.insert(M[i].out * 256 + M[i].idx);
    TEST_ASSERT_EQUAL_INT(NVOX, (int)seen.size());
    uint16_t len[NLANES];
    laneLengths(M, len);
    const uint16_t expected[NLANES] = {120, 130, 120, 130, 120, 130, 120, 130};
    TEST_ASSERT_EQUAL_UINT16_ARRAY(expected, len, NLANES);
}

static void test_rotation_90() {
    MappingCfg c = defaultMapping();
    c.boards[0].rotation = 90;
    build(c);
    expectAddr(4, 9, 0, 0, 0);
}

static void test_rotation_180_and_270() {
    MappingCfg c = defaultMapping();
    c.boards[0].rotation = 180;   // connecteur vers l'avant : brin 1 en avant-droite du quadrant
    build(c);
    expectAddr(4, 5, 0, 0, 0);
    c.boards[0].rotation = 270;   // connecteur à gauche : brin 1 en avant-gauche
    build(c);
    expectAddr(0, 5, 0, 0, 0);
}

static void test_mirror() {
    MappingCfg c = defaultMapping();
    c.boards[0].mirror = true;
    build(c);
    expectAddr(4, 9, 0, 0, 0);
}

static void test_strand_top_start() {
    MappingCfg c = defaultMapping();
    c.strandStartsBottom = false;
    build(c);
    expectAddr(0, 9, 0, 0, 9);
}

static void test_global_flip_x() {
    MappingCfg c = defaultMapping();
    c.flipX = true;
    build(c);
    expectAddr(9, 9, 0, 0, 0);
}

static void test_rejects_output_collision() {
    MappingCfg c = defaultMapping();
    c.boards[1].outA = 0;
    std::string err;
    TEST_ASSERT_FALSE(buildMap(c, M, err));
    TEST_ASSERT_FALSE(err.empty());
}

static void test_rejects_bad_rotation() {
    MappingCfg c = defaultMapping();
    c.boards[2].rotation = 45;
    std::string err;
    TEST_ASSERT_FALSE(buildMap(c, M, err));
}

static void test_rejects_duplicate_quadrant() {
    MappingCfg c = defaultMapping();
    c.boards[3].quadrant = Quadrant::RL;
    std::string err;
    TEST_ASSERT_FALSE(buildMap(c, M, err));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_default_corners);
    RUN_TEST(test_all_unique);
    RUN_TEST(test_rotation_90);
    RUN_TEST(test_rotation_180_and_270);
    RUN_TEST(test_mirror);
    RUN_TEST(test_strand_top_start);
    RUN_TEST(test_global_flip_x);
    RUN_TEST(test_rejects_output_collision);
    RUN_TEST(test_rejects_bad_rotation);
    RUN_TEST(test_rejects_duplicate_quadrant);
    return UNITY_END();
}
