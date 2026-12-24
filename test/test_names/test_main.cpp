#include <unity.h>
#include "names.h"

void setUp() {}
void tearDown() {}

static void test_valid_names() {
    TEST_ASSERT_TRUE(validFileName("vagues.lua"));
    TEST_ASSERT_TRUE(validFileName("anim_01-b.cube"));
}
static void test_rejects_traversal_and_hidden() {
    TEST_ASSERT_FALSE(validFileName(""));
    TEST_ASSERT_FALSE(validFileName(".config"));
    TEST_ASSERT_FALSE(validFileName("a..b"));
    TEST_ASSERT_FALSE(validFileName("../x"));
    TEST_ASSERT_FALSE(validFileName("a/b"));
    TEST_ASSERT_FALSE(validFileName("é.lua"));
    TEST_ASSERT_FALSE(validFileName("a%2e.lua"));
}
static void test_rejects_long() {
    TEST_ASSERT_TRUE(validFileName(std::string(32, 'a')));
    TEST_ASSERT_FALSE(validFileName(std::string(33, 'a')));
}
static void test_base_and_ext() {
    TEST_ASSERT_EQUAL_STRING("vagues", fileBase("vagues.lua").c_str());
    TEST_ASSERT_TRUE(hasExt("vagues.lua", ".lua"));
    TEST_ASSERT_FALSE(hasExt("vagues.lua.tmp", ".lua"));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_valid_names);
    RUN_TEST(test_rejects_traversal_and_hidden);
    RUN_TEST(test_rejects_long);
    RUN_TEST(test_base_and_ext);
    return UNITY_END();
}
