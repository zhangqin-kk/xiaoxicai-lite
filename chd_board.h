#ifndef _CHD_BOARD_H_
#define _CHD_BOARD_H_

#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/task.h>
#include <esp_timer.h>

#include <string>
#include <mutex>
#include <list>


#include "power_save_timer.h"
#include "power_manager.h"
#include "shake_app.h"


class Chd_board {
public:
    Chd_board();
    ~Chd_board();
    PowerSaveTimer* power_save_timer_;
    PowerManager* power_manager_;
    Button *power_button_;
    /*static Application& GetInstance() {
        static Application instance;
        return instance;
    }*/
    void Start(i2c_master_bus_handle_t i2c_bus);
    //DeviceState GetDeviceState() const { return device_state_; }
    //bool IsVoiceDetected() const { return voice_detected_; }
    bool add_data(uint32_t data, uint32_t deta_data, std::vector<uint32_t> *touch_values);

private:
    TickType_t  press_down_ticks_ = 0;
    bool power_on_flag = false;
    gpio_num_t pwr_key_num_ = GPIO_NUM_11;
    gpio_num_t pwr_lock_num_ = GPIO_NUM_15;     // GPIO_NUM_12;
    bool AutoShutDown_ = true;
    int ShutDownTime_ = 60;
    uint32_t touch_value = 0;
    uint32_t touch_value1 = 0;
    uint32_t touch_value2 = 0;
    uint32_t merit = 0;
    Shake_app *shake_app_;

    const int kTouchDataCount = 10;
    std::vector<uint32_t> touch_values_;
    std::vector<uint32_t> touch_values1_;
    std::vector<uint32_t> touch_values2_;

    void InitializeGpio();
    void InitializeButtons();
    void InitializePowerSaveTimer();
    void InitializePowerManager();
    void InitializeTools();
    void power_on();
    void power_off();
    void touch_init();
    static void touch_read_task(void* arg);

};

#endif // _CHD_BOARD_H_
