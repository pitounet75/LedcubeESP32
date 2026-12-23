#include <unity.h>
#include "cube_types.h"

void setUp() {}
void tearDown() {}

static void test_vidx() {
    TEST_ASSERT_EQUAL_INT(999, vidx(9, 9, 9));
    TEST_ASSERT_EQUAL_INT(321, vidx(1, 2, 3));
}

static void test_fade_full_is_black() {
    Frame f;
    for (auto& p : f.px) p = {200, 100, 50};
    f.fade(255);
    for (auto& p : f.px) { TEST_ASSERT_EQUAL_UINT8(0, p.r); TEST_ASSERT_EQUAL_UINT8(0, p.g); TEST_ASSERT_EQUAL_UINT8(0, p.b); }
}

static void test_at_writes_index() {
    Frame f; f.clear();
    f.at(1, 2, 3) = {7, 8, 9};
    TEST_ASSERT_EQUAL_UINT8(7, f.px[321].r);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_vidx);
    RUN_TEST(test_fade_full_is_black);
    RUN_TEST(test_at_writes_index);
    return UNITY_END();
}
