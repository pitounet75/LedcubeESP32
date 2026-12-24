// MPU6050 (I2C) + tâche 100 Hz qui alimente Motion.
#pragma once
#include "driver/i2c_master.h"
#include "motion.h"

class Mpu6050 : public ImuSensor {
public:
    Mpu6050(int sda, int scl) : sda_(sda), scl_(scl) {}
    bool begin() override;
    bool read(ImuSample& s) override;

private:
    bool writeReg(uint8_t reg, uint8_t v);
    int sda_, scl_;
    i2c_master_bus_handle_t bus_ = nullptr;
    i2c_master_dev_handle_t dev_ = nullptr;
};

void imuStart(const PinCfg& pins, const ImuCfg& cfg);
ImuState imuGetState();
bool imuTakeShake();
void imuConfigure(const ImuCfg& cfg);
