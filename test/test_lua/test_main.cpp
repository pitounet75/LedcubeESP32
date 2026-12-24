#include <unity.h>
#include <string.h>
#include <chrono>
#include <stdio.h>
#include "lua_anim.h"
#include "noise.h"

void setUp() {}
void tearDown() {}

static Frame F;
static AudioState A;
static ImuState I;
static ParamValues PV;

static bool run(LuaAnimation& a, std::string& err, int frames = 1) {
    for (int i = 0; i < frames; i++) {
        RenderCtx ctx{0.5f, 1.0f / 60, F, A, I, PV};
        if (!a.render(ctx, err)) return false;
    }
    return true;
}

static void test_voxel_mode() {
    LuaAnimation a("function voxel(x,y,z,t) return x*25,0,0 end");
    std::string err;
    TEST_ASSERT_TRUE_MESSAGE(a.begin(err), err.c_str());
    TEST_ASSERT_TRUE_MESSAGE(run(a, err), err.c_str());
    TEST_ASSERT_TRUE(F.at(4, 0, 0) == (Rgb{100, 0, 0}));
    TEST_ASSERT_TRUE(F.at(9, 3, 7) == (Rgb{225, 0, 0}));
}

static void test_frame_mode_api() {
    LuaAnimation a("function frame(t, dt) cube.clear() cube.set(1,2,3, hsv(0,1,1)) "
                   "cube.line(0,0,9, 9,0,9, 0,0,255) cube.box(5,5,0, 6,6,1, 0,255,0) end");
    std::string err;
    TEST_ASSERT_TRUE_MESSAGE(a.begin(err), err.c_str());
    TEST_ASSERT_TRUE_MESSAGE(run(a, err), err.c_str());
    TEST_ASSERT_TRUE(F.at(1, 2, 3) == (Rgb{255, 0, 0}));
    TEST_ASSERT_TRUE(F.at(4, 0, 9) == (Rgb{0, 0, 255}));
    TEST_ASSERT_TRUE(F.at(6, 6, 1) == (Rgb{0, 255, 0}));
    TEST_ASSERT_TRUE(F.at(0, 0, 0) == (Rgb{0, 0, 0}));
}

static void test_params_parsed() {
    LuaAnimation a("params = { vitesse = {type='float', min=0, max=5, default=1},"
                   " mode = {type='choice', choices={'a','b'}, default=1} } function frame() end");
    std::string err;
    TEST_ASSERT_TRUE_MESSAGE(a.begin(err), err.c_str());
    std::vector<ParamDef> p = a.params();
    TEST_ASSERT_EQUAL_INT(2, (int)p.size());
    TEST_ASSERT_EQUAL_STRING("mode", p[0].name.c_str());
    TEST_ASSERT_EQUAL_INT((int)ParamType::Choice, (int)p[0].type);
    TEST_ASSERT_EQUAL_INT(2, (int)p[0].choices.size());
    TEST_ASSERT_EQUAL_STRING("vitesse", p[1].name.c_str());
    TEST_ASSERT_TRUE(p[1].def == 1.0 && p[1].max == 5.0);
}

static void test_param_value() {
    LuaAnimation a("params = { vitesse = {type='float', min=0, max=5, default=1} } "
                   "function frame() cube.set(0,0,0, P.vitesse*10, 0, 0) end");
    std::string err;
    TEST_ASSERT_TRUE(a.begin(err));
    PV["vitesse"] = 3;
    TEST_ASSERT_TRUE_MESSAGE(run(a, err), err.c_str());
    PV.clear();
    TEST_ASSERT_EQUAL_UINT8(30, F.at(0, 0, 0).r);
}

static void test_infinite_loop_aborts() {
    LuaAnimation a("function frame() while true do end end");
    std::string err;
    TEST_ASSERT_TRUE(a.begin(err));
    auto t0 = std::chrono::steady_clock::now();
    TEST_ASSERT_FALSE(run(a, err));
    double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    TEST_ASSERT_NOT_NULL(strstr(err.c_str(), "trop lent"));
    TEST_ASSERT_TRUE(s < 2.0);
}

static void test_infinite_loop_at_load_aborts() {
    LuaAnimation a("while true do end");
    std::string err;
    TEST_ASSERT_FALSE(a.begin(err));
    TEST_ASSERT_NOT_NULL(strstr(err.c_str(), "trop lent"));
}

static void test_memory_bomb_errors() {
    LuaAnimation a("t = {} function frame() for i = 1, 1000000 do t[#t+1] = {i, i, i} end end");
    std::string err;
    TEST_ASSERT_TRUE(a.begin(err));
    TEST_ASSERT_FALSE(run(a, err));
    TEST_ASSERT_FALSE(err.empty());
    TEST_ASSERT_TRUE(a.memoryUsed() <= 64 * 1024);
}

static void test_no_os() {
    LuaAnimation a("function frame() os.execute('x') end");
    std::string err;
    TEST_ASSERT_TRUE(a.begin(err));
    TEST_ASSERT_FALSE(run(a, err));
}

static void test_no_load_or_dofile() {
    LuaAnimation a("function frame() load('return 1')() end");
    std::string err;
    TEST_ASSERT_TRUE(a.begin(err));
    TEST_ASSERT_FALSE(run(a, err));
    LuaAnimation b("function frame() dofile('x') end");
    TEST_ASSERT_TRUE(b.begin(err));
    TEST_ASSERT_FALSE(run(b, err));
}

static void test_syntax_error_line() {
    LuaAnimation a("function frame()\n  local x = 1\n  x = = 2\nend");
    std::string err;
    TEST_ASSERT_FALSE(a.begin(err));
    TEST_ASSERT_NOT_NULL(strstr(err.c_str(), ":3:"));
}

static void test_requires_frame_or_voxel() {
    LuaAnimation a("x = 1");
    std::string err;
    TEST_ASSERT_FALSE(a.begin(err));
}

static void test_runtime_error_reported() {
    LuaAnimation a("function frame() local t = nil; t.x = 1 end");
    std::string err;
    TEST_ASSERT_TRUE(a.begin(err));
    TEST_ASSERT_FALSE(run(a, err));
    TEST_ASSERT_NOT_NULL(strstr(err.c_str(), "script:1:"));
}

static void test_audio_visible() {
    LuaAnimation a("function frame() cube.set(0,0,0, audio.bands[1]*100, audio.level*100, audio.beat and 255 or 0) "
                   "cube.set(1,0,0, (imu.gz+1)*100, 0, 0) end");
    std::string err;
    TEST_ASSERT_TRUE(a.begin(err));
    A.bands[0] = 0.5f; A.level = 0.25f; A.beat = true;
    I.gz = 0.0f;
    TEST_ASSERT_TRUE_MESSAGE(run(a, err), err.c_str());
    A = AudioState(); I = ImuState();
    TEST_ASSERT_TRUE(F.at(0, 0, 0) == (Rgb{50, 25, 255}));
    TEST_ASSERT_EQUAL_UINT8(100, F.at(1, 0, 0).r);
}

static void test_state_kept_between_frames() {
    LuaAnimation a("n = 0 function frame() n = n + 1 cube.set(0,0,0, n,0,0) end");
    std::string err;
    TEST_ASSERT_TRUE(a.begin(err));
    TEST_ASSERT_TRUE(run(a, err, 5));
    TEST_ASSERT_EQUAL_UINT8(5, F.at(0, 0, 0).r);
}

static void test_noise_range() {
    float mn = 10, mx = -10;
    for (int i = 0; i < 2000; i++) {
        float v = noise3(i * 0.37f, i * 0.11f, i * 0.23f);
        if (v < mn) mn = v;
        if (v > mx) mx = v;
    }
    TEST_ASSERT_TRUE(mn >= -1.0f && mx <= 1.0f);
    TEST_ASSERT_TRUE(mx - mn > 0.5f);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, noise3(1, 2, 3));
}

static void runSample(const char* name) {
    std::string path = std::string("data/scripts/") + name;
    FILE* f = fopen(path.c_str(), "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, path.c_str());
    std::string src; char buf[512]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) src.append(buf, n);
    fclose(f);
    LuaAnimation a(src);
    std::string err;
    TEST_ASSERT_TRUE_MESSAGE(a.begin(err), err.c_str());
    for (int b = 0; b < 16; b++) A.bands[b] = 0.5f;
    A.beat = true;
    TEST_ASSERT_TRUE_MESSAGE(run(a, err, 120), err.c_str());
    A = AudioState();
}
static void test_sample_scripts_run() {
    runSample("vagues.lua");
    runSample("pluie_couleur.lua");
    runSample("spectre_sphere.lua");
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_voxel_mode);
    RUN_TEST(test_frame_mode_api);
    RUN_TEST(test_params_parsed);
    RUN_TEST(test_param_value);
    RUN_TEST(test_infinite_loop_aborts);
    RUN_TEST(test_infinite_loop_at_load_aborts);
    RUN_TEST(test_memory_bomb_errors);
    RUN_TEST(test_no_os);
    RUN_TEST(test_no_load_or_dofile);
    RUN_TEST(test_syntax_error_line);
    RUN_TEST(test_requires_frame_or_voxel);
    RUN_TEST(test_runtime_error_reported);
    RUN_TEST(test_audio_visible);
    RUN_TEST(test_state_kept_between_frames);
    RUN_TEST(test_noise_range);
    RUN_TEST(test_sample_scripts_run);
    return UNITY_END();
}
