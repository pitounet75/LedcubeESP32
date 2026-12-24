#include "imu_mpu6050.h"
#include <mutex>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "imu";

bool Mpu6050::writeReg(uint8_t reg, uint8_t v) {
    const uint8_t b[2] = {reg, v};
    return i2c_master_transmit(dev_, b, 2, 20) == ESP_OK;
}

bool Mpu6050::begin() {
    if (!bus_) {
        i2c_master_bus_config_t bc = {};
        bc.i2c_port = I2C_NUM_0;
        bc.sda_io_num = (gpio_num_t)sda_;
        bc.scl_io_num = (gpio_num_t)scl_;
        bc.clk_source = I2C_CLK_SRC_DEFAULT;
        bc.glitch_ignore_cnt = 7;
        bc.flags.enable_internal_pullup = 1;
        if (i2c_new_master_bus(&bc, &bus_) != ESP_OK) { bus_ = nullptr; return false; }
    }
    uint16_t addr = 0;
    for (uint16_t a : {0x68, 0x69})
        if (i2c_master_probe(bus_, a, 20) == ESP_OK) { addr = a; break; }
    if (!addr) return false;
    if (!dev_) {
        i2c_device_config_t dc = {};
        dc.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        dc.device_address = addr;
        dc.scl_speed_hz = 400000;
        if (i2c_master_bus_add_device(bus_, &dc, &dev_) != ESP_OK) { dev_ = nullptr; return false; }
    }
    uint8_t who = 0, reg = 0x75;
    i2c_master_transmit_receive(dev_, &reg, 1, &who, 1, 20);
    const bool ok = writeReg(0x6B, 0x01)    // réveil, horloge PLL gyro X
                    && writeReg(0x1A, 0x03) // DLPF 44 Hz
                    && writeReg(0x1C, 0x08) // ±4 g
                    && writeReg(0x19, 9);   // 100 Hz
    if (ok) ESP_LOGI(TAG, "MPU6050 à 0x%02X (WHO_AM_I 0x%02X)", addr, who);
    return ok;
}

bool Mpu6050::read(ImuSample& s) {
    uint8_t reg = 0x3B, b[8];
    if (i2c_master_transmit_receive(dev_, &reg, 1, b, sizeof b, 20) != ESP_OK) return false;
    auto i16 = [&](int i) { return (int16_t)((b[i] << 8) | b[i + 1]); };
    s.ax = i16(0) / 8192.0f;
    s.ay = i16(2) / 8192.0f;
    s.az = i16(4) / 8192.0f;
    s.tempC = i16(6) / 340.0f + 36.53f;
    return true;
}

static std::mutex mu;
static Motion motion;
static ImuState shared;
static bool sharedShake = false;
static Mpu6050* sensor = nullptr;

static void imuTask(void*) {
    bool ok = false;
    int errors = 0;
    TickType_t wake = xTaskGetTickCount();
    while (true) {
        if (!ok) {
            ok = sensor->begin();
            if (!ok) {
                { std::lock_guard<std::mutex> lk(mu); shared.present = false; }
                vTaskDelay(pdMS_TO_TICKS(10000));
                wake = xTaskGetTickCount();
                continue;
            }
            errors = 0;
        }
        ImuSample s;
        if (sensor->read(s)) {
            errors = 0;
            std::lock_guard<std::mutex> lk(mu);
            motion.push(s, 0.01f);
            shared = motion.state();
            if (motion.takeShake()) sharedShake = true;
        } else if (++errors > 50) {
            ESP_LOGW(TAG, "IMU perdu, nouvel essai dans 10 s");
            ok = false;
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(10));
    }
}

void imuStart(const PinCfg& pins, const ImuCfg& cfg) {
    std::string err;
    if (!motion.configure(cfg, err)) ESP_LOGW(TAG, "%s, axes par défaut", err.c_str());
    sensor = new Mpu6050(pins.sda, pins.scl);
    xTaskCreatePinnedToCore(imuTask, "imu", 3072, nullptr, 5, nullptr, 0);
}

ImuState imuGetState() {
    std::lock_guard<std::mutex> lk(mu);
    return shared;
}

bool imuTakeShake() {
    std::lock_guard<std::mutex> lk(mu);
    const bool s = sharedShake;
    sharedShake = false;
    return s;
}

void imuConfigure(const ImuCfg& cfg) {
    std::lock_guard<std::mutex> lk(mu);
    std::string err;
    motion.configure(cfg, err);
}
