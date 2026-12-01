#ifndef _SHAKE_APP_H_
#define _SHAKE_APP_H_

#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/task.h>
#include <esp_timer.h>

#include <string>
#include <mutex>
#include <list>

#include "i2c_device.h"




class Shake_app : public I2cDevice {
    // Exanpd IO Init
public:
    Shake_app(i2c_master_bus_handle_t i2c_bus, uint8_t addr) : I2cDevice(i2c_bus, addr) {}
    ~Shake_app();
    void startshake_app();
private:
    typedef struct {
        float accel_x;
        float accel_y;
        float accel_z;
        float last_delta;
        uint32_t last_shake_time;
        uint32_t shake_start_time;
        bool is_shaking;
    } shake_detector_t;

    shake_detector_t detector_ = {0};

    void sc7a20_init();
    void read_accelerometer(float *x, float *y, float *z);
    bool check_shake_event(shake_detector_t *detector);
    static void shake_detection_task(void *arg);
};

#endif // _SHAKE_APP_H_
