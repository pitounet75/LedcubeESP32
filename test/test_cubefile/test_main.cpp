#include <unity.h>
#include <string.h>
#include <vector>
#include "cube_file.h"

void setUp() {}
void tearDown() {}

static void header(uint8_t h[16], const char* magic, uint8_t ver, uint8_t flags, uint32_t count, uint16_t ms) {
    memset(h, 0, 16);
    memcpy(h, magic, 4);
    h[4] = ver; h[5] = flags;
    h[8] = count & 0xFF; h[9] = (count >> 8) & 0xFF; h[10] = (count >> 16) & 0xFF; h[11] = count >> 24;
    h[12] = ms & 0xFF; h[13] = ms >> 8;
}

class MemSource : public FrameSource {
public:
    explicit MemSource(int n) : n_(n) {}
    bool readFrame(uint32_t i, uint8_t out[CUBE_FRAME_BYTES]) override {
        if ((int)i >= n_) return false;
        memset(out, 0, CUBE_FRAME_BYTES);
        out[0] = (uint8_t)(i + 1);  // rouge du voxel 0 = numéro de frame + 1
        reads++;
        return true;
    }
    int n_, reads = 0;
};

static void test_header_ok() {
    uint8_t h[16]; header(h, "CUBE", 1, 1, 2, 50);
    CubeHeader ch; std::string err;
    TEST_ASSERT_TRUE_MESSAGE(parseCubeHeader(h, 16 + 2 * 3000, ch, err), err.c_str());
    TEST_ASSERT_EQUAL_UINT32(2, ch.frameCount);
    TEST_ASSERT_EQUAL_UINT16(50, ch.frameMs);
    TEST_ASSERT_TRUE(ch.loop());
}

static void test_bad_magic_rejected() {
    uint8_t h[16]; header(h, "CUBX", 1, 1, 2, 50);
    CubeHeader ch; std::string err;
    TEST_ASSERT_FALSE(parseCubeHeader(h, 16 + 2 * 3000, ch, err));
    TEST_ASSERT_FALSE(err.empty());
}

static void test_truncated_rejected() {
    uint8_t h[16]; header(h, "CUBE", 1, 1, 3, 50);
    CubeHeader ch; std::string err;
    TEST_ASSERT_FALSE(parseCubeHeader(h, 16 + 2 * 3000, ch, err));
}

static void test_bad_version_and_zero() {
    uint8_t h[16]; CubeHeader ch; std::string err;
    header(h, "CUBE", 2, 1, 1, 50);
    TEST_ASSERT_FALSE(parseCubeHeader(h, 16 + 3000, ch, err));
    header(h, "CUBE", 1, 1, 0, 50);
    TEST_ASSERT_FALSE(parseCubeHeader(h, 16, ch, err));
    header(h, "CUBE", 1, 1, 1, 0);
    TEST_ASSERT_FALSE(parseCubeHeader(h, 16 + 3000, ch, err));
}

static Frame F;
static AudioState A;
static ImuState I;

static void play(FramePlayer& p, ParamValues& pv, int frames) {
    for (int i = 0; i < frames; i++) {
        RenderCtx ctx{0, 1.0f / 60, F, A, I, pv};
        std::string err;
        TEST_ASSERT_TRUE(p.render(ctx, err));
    }
}

static void test_timing() {
    CubeHeader ch{1, 1, 5, 100};
    MemSource* src = new MemSource(5);
    FramePlayer p(ch, std::unique_ptr<FrameSource>(src));
    ParamValues pv{{"vitesse", 1.0}};
    play(p, pv, 15);  // 0,25 s
    TEST_ASSERT_EQUAL_UINT8(3, F.px[0].r);  // frame 2
    TEST_ASSERT_TRUE(src->reads <= 3);      // lu seulement quand l'index change
}

static void test_loop_wraps() {
    CubeHeader ch{1, 1, 3, 100};
    FramePlayer p(ch, std::unique_ptr<FrameSource>(new MemSource(3)));
    ParamValues pv{{"vitesse", 1.0}};
    play(p, pv, 21);  // 0,35 s → frame 3 % 3 = 0
    TEST_ASSERT_EQUAL_UINT8(1, F.px[0].r);
}

static void test_no_loop_holds_last() {
    CubeHeader ch{1, 0, 3, 100};
    FramePlayer p(ch, std::unique_ptr<FrameSource>(new MemSource(3)));
    ParamValues pv{{"vitesse", 1.0}};
    play(p, pv, 120);
    TEST_ASSERT_EQUAL_UINT8(3, F.px[0].r);
}

static void test_speed_param() {
    CubeHeader ch{1, 1, 10, 100};
    FramePlayer p(ch, std::unique_ptr<FrameSource>(new MemSource(10)));
    ParamValues pv{{"vitesse", 2.0}};
    play(p, pv, 15);  // 0,25 s × 2
    TEST_ASSERT_EQUAL_UINT8(6, F.px[0].r);
}

static void test_read_failure_reports_error() {
    CubeHeader ch{1, 1, 5, 100};
    FramePlayer p(ch, std::unique_ptr<FrameSource>(new MemSource(0)));
    ParamValues pv;
    RenderCtx ctx{0, 1.0f / 60, F, A, I, pv};
    std::string err;
    TEST_ASSERT_FALSE(p.render(ctx, err));
    TEST_ASSERT_FALSE(err.empty());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_header_ok);
    RUN_TEST(test_bad_magic_rejected);
    RUN_TEST(test_truncated_rejected);
    RUN_TEST(test_bad_version_and_zero);
    RUN_TEST(test_timing);
    RUN_TEST(test_loop_wraps);
    RUN_TEST(test_no_loop_holds_last);
    RUN_TEST(test_speed_param);
    RUN_TEST(test_read_failure_reports_error);
    return UNITY_END();
}
