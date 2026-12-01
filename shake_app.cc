
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c.h"
#include <driver/i2c_master.h>
#include "driver/gpio.h"
#include "esp_log.h"
#include "shake_app.h"

#include "application.h"

#define SHAKE_THRESHOLD     3.0f    // 加速度阈值(g)
#define SHAKE_DURATION_MS   700     // 持续1秒
#define POLL_INTERVAL       80      // 检测间隔(ms)


#define STRINGIFY(x) #x
#define TOSTRING(x) STRINGIFY(x)
#define TAG "shake[" TOSTRING(__LINE__) "]"

Shake_app::~Shake_app(){}

void Shake_app::sc7a20_init() {
    WriteReg(0x20, 0x57);
    ESP_LOGI(TAG, "read 0x20 reg: %x" , ReadReg(0x20));
    vTaskDelay(pdMS_TO_TICKS(10));
}

void Shake_app::read_accelerometer(float *x, float *y, float *z) {
    // 实现SC7A20加速度计数据读取 返回g单位的加速度值
    uint8_t buffer[6];
    uint8_t reg = 0x28 | 0x80; // AUTO_INCREMENT flag // i2c_master_write_read_device(I2C_MASTER_NUM, SC7A20_ADDR, &reg, 1, buffer, 6, pdMS_TO_TICKS(1000));
    ReadRegs(reg, buffer, 6);
    *x = (int16_t)((buffer[1] << 8) | buffer[0]) / 16384.0f;
    *y = (int16_t)((buffer[3] << 8) | buffer[2]) / 16384.0f;
    *z = (int16_t)((buffer[5] << 8) | buffer[4]) / 16384.0f;
    // ESP_LOGI(TAG, "%d x %f, y %f, z %f" ,buffer[0], *x, *y, *z );
}

bool Shake_app::check_shake_event(shake_detector_t *detector) {
    float x, y, z;
    read_accelerometer(&x, &y, &z);

    // 计算合加速度变化量, 此处算法要根据玩偶具体情况实现

    return false;
}

void Shake_app::shake_detection_task(void *arg) {
    Shake_app* self = static_cast<Shake_app*>(arg);
    vTaskDelay(pdMS_TO_TICKS(3000));
    auto& app = Application::GetInstance();

    while(1) {
        if (self->check_shake_event(&self->detector_)) {
            ESP_LOGI(TAG, "Valid shake detected!");
            // if (app.GetDeviceState() == kDeviceStateIdle) {
                // app.Shake("(你被摇一摇，心情开心，请提供相关的情绪价值，回答)");
                app.WakeWordInvoke("(摇一摇，心情开心)");
            // }
            vTaskDelay(pdMS_TO_TICKS(1000));
            self->detector_.is_shaking = false; // 重置状态
        }
        vTaskDelay(pdMS_TO_TICKS(POLL_INTERVAL));
    }
}


void Shake_app::startshake_app()
{
    ESP_LOGI(TAG, "startshake_app start");

    sc7a20_init();

    xTaskCreate(shake_detection_task, "shake_task", 2048, this, 5, NULL);

}

