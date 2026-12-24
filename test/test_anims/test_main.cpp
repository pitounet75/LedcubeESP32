#include <unity.h>
#include <string.h>
#include "anim_manager.h"
#include "anims/builtin.h"

void setUp() {}
void tearDown() {}

static VoxelAddr M[NVOX];
static Frame F;
static AudioState A;
static ImuState I;

static void initMap() { std::string e; buildMap(defaultMapping(), M, e); }
static bool nonBlack(const Frame& f) {
    for (auto& p : f.px) if (p.r || p.g || p.b) return true;
    return false;
}

class FailingAnim : public Animation {
public:
    bool render(RenderCtx&, std::string& err) override { err = "boum"; return false; }
};
class SolidAnim : public Animation {
public:
    explicit SolidAnim(Rgb c) : c_(c) {}
    bool render(RenderCtx& ctx, std::string&) override { for (auto& p : ctx.frame.px) p = c_; return true; }
    Rgb c_;
};

static void test_all_builtins_render() {
    initMap();
    AnimManager m; registerBuiltins(m, M);
    TEST_ASSERT_EQUAL_INT(8, (int)m.list().size());
    for (const AnimInfo& info : m.list()) {
        std::string err;
        TEST_ASSERT_TRUE_MESSAGE(m.select(info.id, err), info.id.c_str());
        bool any = false;
        for (int i = 0; i < 300; i++) {
            A.level = 0.5f; A.beat = (i % 30) == 0; if (A.beat) A.beatCount++;
            for (int b = 0; b < 16; b++) A.bands[b] = 0.3f + 0.04f * b;
            m.renderFrame(F, 1.0f / 60, A, I);
            if (nonBlack(F)) any = true;
        }
        TEST_ASSERT_TRUE_MESSAGE(m.lastError().empty(), info.id.c_str());
        TEST_ASSERT_EQUAL_STRING(info.id.c_str(), m.current().c_str());
        TEST_ASSERT_TRUE_MESSAGE(any, info.id.c_str());
    }
}

static void test_render_error_falls_back() {
    initMap();
    AnimManager m; registerBuiltins(m, M);
    m.add("bad", AnimKind::Lua, [] { return std::unique_ptr<Animation>(new FailingAnim()); });
    std::string err;
    TEST_ASSERT_TRUE(m.select("bad", err));
    m.renderFrame(F, 1.0f / 60, A, I);
    TEST_ASSERT_EQUAL_STRING("plasma", m.current().c_str());
    TEST_ASSERT_NOT_NULL(strstr(m.lastError().c_str(), "boum"));
}

static void test_select_unknown_fails() {
    initMap();
    AnimManager m; registerBuiltins(m, M);
    std::string err;
    m.select("plasma", err);
    TEST_ASSERT_FALSE(m.select("nope", err));
    TEST_ASSERT_EQUAL_STRING("plasma", m.current().c_str());
}

static void test_playlist_advances() {
    AnimManager m;
    m.add("plasma", AnimKind::Native, [] { return std::unique_ptr<Animation>(new SolidAnim({1, 1, 1})); });
    m.add("a", AnimKind::Native, [] { return std::unique_ptr<Animation>(new SolidAnim({10, 0, 0})); });
    m.add("b", AnimKind::Native, [] { return std::unique_ptr<Animation>(new SolidAnim({0, 10, 0})); });
    PlaylistCfg p; p.enabled = true; p.items = {{"a", 1, {}}, {"b", 1, {}}};
    m.setPlaylist(p);
    for (int i = 0; i < 70; i++) m.renderFrame(F, 1.0f / 60, A, I);
    TEST_ASSERT_EQUAL_STRING("b", m.current().c_str());
    TEST_ASSERT_EQUAL_UINT8(10, F.px[0].g);
}

static void test_playlist_applies_params() {
    initMap();
    AnimManager m; registerBuiltins(m, M);
    PlaylistCfg p; p.enabled = true; p.items = {{"rain", 5, {{"vitesse", 3.0}}}};
    m.setPlaylist(p);
    m.renderFrame(F, 1.0f / 60, A, I);
    TEST_ASSERT_TRUE(m.paramValues().at("vitesse") == 3.0);
}

static void test_shake_next() {
    initMap();
    AnimManager m; registerBuiltins(m, M);
    std::string err;
    m.select("plasma", err);
    m.onShake(ShakeAction::Next);
    m.renderFrame(F, 1.0f / 60, A, I);
    TEST_ASSERT_EQUAL_STRING("rain", m.current().c_str());
}

static void test_shake_burst() {
    initMap();
    AnimManager m; registerBuiltins(m, M);
    std::string err;
    m.select("rain", err);
    m.onShake(ShakeAction::Burst);
    m.renderFrame(F, 1.0f / 60, A, I);
    TEST_ASSERT_TRUE(F.at(5, 5, 5) == (Rgb{255, 255, 255}));
    for (int i = 0; i < 30; i++) m.renderFrame(F, 1.0f / 60, A, I);
    TEST_ASSERT_EQUAL_STRING("rain", m.current().c_str());
    TEST_ASSERT_FALSE(F.at(5, 5, 5) == (Rgb{255, 255, 255}) && F.at(0, 0, 0) == (Rgb{255, 255, 255}));
}

static void test_sand_settles() {
    initMap();
    AnimManager m; registerBuiltins(m, M);
    std::string err;
    m.select("sand", err);
    I = ImuState();  // gravité (0,0,-1)
    for (int i = 0; i < 600; i++) m.renderFrame(F, 1.0f / 60, A, I);
    int lit = 0, high = 0;
    for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        const Rgb& p = F.at(x, y, z);
        if (p.r || p.g || p.b) { lit++; if (z > 1) high++; }
    }
    TEST_ASSERT_EQUAL_INT(150, lit);
    TEST_ASSERT_EQUAL_INT(0, high);
}

static void test_origin_mode() {
    initMap();
    AnimManager m; registerBuiltins(m, M);
    std::string err;
    m.select("test", err);
    m.setParam("mode", 2);
    m.renderFrame(F, 1.0f / 60, A, I);
    TEST_ASSERT_TRUE(F.at(0, 0, 0) == (Rgb{255, 255, 255}));
    TEST_ASSERT_TRUE(F.at(9, 0, 0) == (Rgb{255, 0, 0}));
    TEST_ASSERT_TRUE(F.at(0, 9, 0) == (Rgb{0, 255, 0}));
    TEST_ASSERT_TRUE(F.at(0, 0, 9) == (Rgb{0, 0, 255}));
}

static void test_lanes_mode_colors_by_output() {
    initMap();
    AnimManager m; registerBuiltins(m, M);
    std::string err;
    m.select("test", err);
    m.setParam("mode", 0);
    m.renderFrame(F, 1.0f / 60, A, I);
    TEST_ASSERT_TRUE(F.at(0, 9, 0) == (Rgb{255, 0, 0}));   // sortie 0
    TEST_ASSERT_TRUE(F.at(5, 4, 0) == (Rgb{255, 255, 255})); // sortie 6
}

static void test_replacing_current_reselects() {
    AnimManager m;
    m.add("x", AnimKind::Lua, [] { return std::unique_ptr<Animation>(new SolidAnim({10, 0, 0})); });
    std::string err;
    TEST_ASSERT_TRUE(m.select("x", err));
    const uint32_t g = m.generation();
    m.add("x", AnimKind::Lua, [] { return std::unique_ptr<Animation>(new SolidAnim({0, 20, 0})); });
    TEST_ASSERT_TRUE(m.generation() != g);
    m.renderFrame(F, 1.0f / 60, A, I);
    TEST_ASSERT_EQUAL_UINT8(20, F.px[0].g);
    TEST_ASSERT_EQUAL_UINT8(0, F.px[0].r);
}

static void test_generation_changes_on_reselect_same_id() {
    AnimManager m;
    m.add("x", AnimKind::Lua, [] { return std::unique_ptr<Animation>(new SolidAnim({10, 0, 0})); });
    std::string err;
    m.select("x", err);
    const uint32_t g = m.generation();
    m.select("x", err);
    TEST_ASSERT_TRUE(m.generation() != g);
}

static void test_replacing_other_keeps_current() {
    AnimManager m;
    m.add("x", AnimKind::Lua, [] { return std::unique_ptr<Animation>(new SolidAnim({10, 0, 0})); });
    m.add("y", AnimKind::Lua, [] { return std::unique_ptr<Animation>(new SolidAnim({0, 0, 5})); });
    std::string err;
    m.select("x", err);
    const uint32_t g = m.generation();
    m.add("y", AnimKind::Lua, [] { return std::unique_ptr<Animation>(new SolidAnim({0, 0, 6})); });
    TEST_ASSERT_EQUAL_UINT32(g, m.generation());
    TEST_ASSERT_EQUAL_STRING("x", m.current().c_str());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_all_builtins_render);
    RUN_TEST(test_render_error_falls_back);
    RUN_TEST(test_select_unknown_fails);
    RUN_TEST(test_playlist_advances);
    RUN_TEST(test_playlist_applies_params);
    RUN_TEST(test_shake_next);
    RUN_TEST(test_shake_burst);
    RUN_TEST(test_sand_settles);
    RUN_TEST(test_origin_mode);
    RUN_TEST(test_lanes_mode_colors_by_output);
    RUN_TEST(test_replacing_current_reselects);
    RUN_TEST(test_generation_changes_on_reselect_same_id);
    RUN_TEST(test_replacing_other_keeps_current);
    return UNITY_END();
}
