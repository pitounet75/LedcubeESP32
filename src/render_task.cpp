#include "render_task.h"
#include <deque>
#include <mutex>
#include <stdint.h>
#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mapping.h"
#include "pipeline.h"

static const char* TAG = "render";

namespace {
struct State {
    std::mutex qMu;
    std::deque<RenderCmd> queue;
    std::mutex snapMu;
    RenderSnapshot snap;
    uint8_t preview[NVOX * 3];
    CubeConfig cfg;
    VoxelAddr map[NVOX];
    LedDriver* led = nullptr;
    SensorSources sensors;
    AnimManager mgr;
    Frame frame;
    Lanes lanes;
    int rawLane = -1, rawIndex = 0;
    uint32_t framesSent = 0;
};
State* S = nullptr;
}  // namespace

void renderPost(RenderCmd cmd) {
    if (!S) return;
    std::lock_guard<std::mutex> lk(S->qMu);
    if (S->queue.size() < 32) S->queue.push_back(std::move(cmd));
}

void renderApplyConfig(const CubeConfig& cfg) {
    renderPost([cfg](AnimManager& m) {
        std::string err;
        VoxelAddr tmp[NVOX];
        if (buildMap(cfg.mapping, tmp, err)) memcpy(S->map, tmp, sizeof(tmp));
        else ESP_LOGW(TAG, "mapping refusé : %s", err.c_str());
        const bool plChanged = cfg.playlist != S->cfg.playlist;
        S->cfg = cfg;
        if (plChanged) m.setPlaylist(cfg.playlist);
    });
}

void renderRawTest(int lane, int index) {
    renderPost([lane, index](AnimManager&) { S->rawLane = lane; S->rawIndex = index; });
}

RenderSnapshot renderSnapshot() {
    if (!S) return {};
    std::lock_guard<std::mutex> lk(S->snapMu);
    return S->snap;
}

void renderCopyPreview(uint8_t out[NVOX * 3]) {
    if (!S) { memset(out, 0, NVOX * 3); return; }
    std::lock_guard<std::mutex> lk(S->snapMu);
    memcpy(out, S->preview, NVOX * 3);
}

bool renderHealthy() { return S && S->framesSent > 60; }

static void publishSnapshot(float fps, uint32_t mA) {
    std::lock_guard<std::mutex> lk(S->snapMu);
    RenderSnapshot& s = S->snap;
    static uint32_t gen = UINT32_MAX;
    static size_t listSize = SIZE_MAX;
    if (gen != S->mgr.generation() || listSize != S->mgr.list().size()) {
        gen = S->mgr.generation();
        listSize = S->mgr.list().size();
        s.params = S->mgr.currentParams();
        s.list = S->mgr.list();
    }
    s.anim = S->mgr.current();
    s.values = S->mgr.paramValues();
    s.fps = fps;
    s.mA = mA;
    s.lastError = S->mgr.lastError();
    s.playlist = S->mgr.playlistActive();
    memcpy(S->preview, S->frame.px, NVOX * 3);
}

static void renderTask(void*) {
    int64_t last = esp_timer_get_time();
    float fpsAvg = 0;
    uint32_t frameCount = 0;
    TickType_t wake = xTaskGetTickCount();
    PipelineStats st{};
    int64_t lastLog = esp_timer_get_time(), renderUs = 0, pipeUs = 0;
    while (true) {
        // 1) commandes
        std::deque<RenderCmd> cmds;
        {
            std::lock_guard<std::mutex> lk(S->qMu);
            cmds.swap(S->queue);
        }
        for (RenderCmd& c : cmds) c(S->mgr);

        // 2) capteurs
        AudioState audio = S->sensors.audio ? S->sensors.audio() : AudioState();
        // beat = au moins un beat détecté depuis la frame précédente (l'analyse tourne à ~43 Hz)
        static uint32_t lastBeatCount = 0;
        audio.beat = audio.beatCount != lastBeatCount;
        lastBeatCount = audio.beatCount;
        const ImuState imu = S->sensors.imu ? S->sensors.imu() : ImuState();
        if (S->sensors.takeShake && S->sensors.takeShake()) S->mgr.onShake(S->cfg.imu.shakeAction);

        // 3) rendu
        const int64_t now = esp_timer_get_time();
        float dt = (now - last) / 1e6f;
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        if (S->rawLane >= 0) {
            S->frame.clear();
            memset(&S->lanes, 0, sizeof(S->lanes));
            uint16_t len[NLANES];
            laneLengths(S->map, len);
            for (int l = 0; l < NLANES; l++) S->lanes.lenBytes[l] = len[l] * 3;
            if (S->rawLane < NLANES && S->rawIndex >= 0 && S->rawIndex < len[S->rawLane])
                memset(&S->lanes.data[S->rawLane][S->rawIndex * 3], 64, 3);
            st.estimatedmA = NVOX + 2;
        } else {
            const int64_t r0 = esp_timer_get_time();
            S->mgr.renderFrame(S->frame, dt, audio, imu);
            const int64_t r1 = esp_timer_get_time();
            pipelineProcess(S->frame, S->cfg.led, S->map, S->lanes, st);
            renderUs += r1 - r0;
            pipeUs += esp_timer_get_time() - r1;
        }
        if (S->led->show(S->lanes)) S->framesSent++;
        if (now - lastLog > 3000000) {
            const LedDriver::Timing t = S->led->takeTiming();
            const uint32_t n = t.frames ? t.frames : 1;
            ESP_LOGI(TAG, "%.1f fps | anim %lu µs, pipeline %lu µs, encodage %lu µs, attente DMA %lu µs, envoi %lu µs, délais dépassés %lu",
                     t.frames / ((now - lastLog) / 1e6f), (unsigned long)(renderUs / n), (unsigned long)(pipeUs / n),
                     (unsigned long)(t.encodeUs / n), (unsigned long)(t.waitUs / n), (unsigned long)(t.txUs / n), (unsigned long)t.timeouts);
            int bi = 0;
            for (int b = 1; b < 16; b++) if (audio.bands[b] > audio.bands[bi]) bi = b;
            ESP_LOGI(TAG, "audio : niveau %.3f, bande max %.3f (n°%d), pic des bandes sans bruit %.4f, beats %lu, micro %s",
                     audio.level, audio.bands[bi], bi, audio.bandPeakRaw, (unsigned long)audio.beatCount,
                     audio.present ? "oui" : "non");
            lastLog = now;
            renderUs = pipeUs = 0;
        }

        fpsAvg = fpsAvg * 0.95f + (dt > 0 ? 1.0f / dt : 0) * 0.05f;
        if ((++frameCount % 4) == 0) publishSnapshot(fpsAvg, st.estimatedmA);

        const TickType_t period = pdMS_TO_TICKS(1000 / (S->cfg.fps ? S->cfg.fps : 60));
        if (xTaskDelayUntil(&wake, period ? period : 1) == pdFALSE) wake = xTaskGetTickCount();
    }
}

bool renderStart(const CubeConfig& cfg, LedDriver* led, SensorSources sensors, std::function<void(AnimManager&)> registerAll) {
    S = new State();
    S->cfg = cfg;
    S->led = led;
    S->sensors = std::move(sensors);
    std::string err;
    if (!buildMap(cfg.mapping, S->map, err)) {
        ESP_LOGW(TAG, "mapping invalide (%s), mapping par défaut", err.c_str());
        buildMap(defaultMapping(), S->map, err);
    }
    uint16_t len[NLANES];
    laneLengths(S->map, len);
    ESP_LOGI(TAG, "LEDs par sortie : %u %u %u %u %u %u %u %u", len[0], len[1], len[2], len[3], len[4], len[5], len[6], len[7]);
    registerAll(S->mgr);
    if (cfg.playlist.enabled && !cfg.playlist.items.empty()) S->mgr.setPlaylist(cfg.playlist);
    else if (!S->mgr.select(cfg.startup, err)) S->mgr.select(AnimManager::kFallback, err);
    publishSnapshot(0, 0);
    return xTaskCreatePinnedToCore(renderTask, "render", 12288, nullptr, 10, nullptr, 1) == pdPASS;
}
