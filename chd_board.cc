#include "wifi_board.h"
#include "display/lcd_display.h"
#include "application.h"
#include "button.h"
#include "config.h"
#include "assets/lang_config.h"
#include "power_save_timer.h"
#include "settings.h"

#include <esp_log.h>
#include <esp_lcd_panel_vendor.h>
#include <driver/i2c_master.h>

#include "driver/touch_pad.h"   // 新代码
// #include "driver/touch_sens.h"
//#include "driver/touch_sens.h"
#include "mcp_server.h"

#include "chd_board.h"

#define STRINGIFY(x) #x
#define TOSTRING(x) STRINGIFY(x)
#define TAG "Chd_Board[" TOSTRING(__LINE__) "]"


Chd_board::Chd_board(){}

Chd_board::~Chd_board(){}

    void Chd_board::touch_init() {
        touch_pad_init();
        touch_pad_config(TOUCH_PAD_NUM4); // 配置 GPIO4 为触摸引脚
        touch_pad_config(TOUCH_PAD_NUM5); // 配置 GPIO5 为触摸引脚
        touch_pad_config(TOUCH_PAD_NUM6); // 配置 GPIO6 为触摸引脚
        touch_pad_set_fsm_mode(TOUCH_FSM_MODE_TIMER); // 设置 FSM 模式为定时器模式
        touch_pad_fsm_start();

        vTaskDelay(pdMS_TO_TICKS(30));
    }

    bool Chd_board::add_data(uint32_t data, uint32_t deta_data, std::vector<uint32_t>  * touch_values) {
        return false;
    }

    void Chd_board::touch_read_task(void* arg) {
        vTaskDelay(pdMS_TO_TICKS(10000));
        Chd_board* self = static_cast<Chd_board*>(arg);
        auto& app = Application::GetInstance();
        bool status0 = false;
        bool status1 = false;
        bool status2 = false;

        while (1) {
            touch_pad_read_raw_data(TOUCH_PAD_NUM4, &self->touch_value);
            touch_pad_read_raw_data(TOUCH_PAD_NUM5, &self->touch_value1);
            touch_pad_read_raw_data(TOUCH_PAD_NUM6, &self->touch_value2);
            if (self->touch_value > 30000) {        // 此处算法要根据玩偶具体情况实现
                if (status0 == false) {
                    // if (app.GetDeviceState() == kDeviceStateIdle) {
                        status0 = true;
                        app.WakeWordInvoke("(抚摸你的头)");
                        vTaskDelay(pdMS_TO_TICKS(3000));
                    // }
                }
            }
            else {
                status0 = false;
            }

            if (self->touch_value1 > 30000) {
                if (status1 == false) {
                    // if (app.GetDeviceState() == kDeviceStateIdle) {
                        status1 = true;
                        app.WakeWordInvoke("摸了一下你的手");
                        vTaskDelay(pdMS_TO_TICKS(3000));
                    // }
                }
            }
            else {
                status1 = false;
            }

            if (self->touch_value2 > 30000) {
                if (status2 == false) {
                    // if (app.GetDeviceState() == kDeviceStateIdle) {
                        status2 = true;
                        app.WakeWordInvoke("抚摸你的身体");
                        vTaskDelay(pdMS_TO_TICKS(3000));
                    // }
                }
            }
            else {
                status2 = false;
            }

            // ESP_LOGI(TAG, "Start touch_pad_read_raw_data %d %d %d", self->touch_value, self->touch_value1, value6);
            vTaskDelay(200 / portTICK_PERIOD_MS);
        }
    }

void Chd_board::Start(i2c_master_bus_handle_t i2c_bus){
    ESP_LOGI(TAG, "Start Chd_board");
    InitializeGpio();
    InitializePowerManager();
    InitializePowerSaveTimer();
    InitializeButtons();
    // touch_init();
    // xTaskCreate(touch_read_task, "touch_read_task", 2048, this, 5, NULL);
    // shake_app_ = new Shake_app(i2c_bus, 0x19);           // wifi版本没有贴加速度计
    // shake_app_->startshake_app();
    // InitializeTools();
}

void Chd_board::InitializeGpio() {
    gpio_config_t config = {
        .pin_bit_mask = (1ULL << pwr_key_num_),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&config));

    config = {
        .pin_bit_mask = (1ULL << pwr_lock_num_),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&config));
    this->power_on();
}

void Chd_board::InitializePowerManager() {
    power_manager_ = new PowerManager(GPIO_NUM_16);          // charging_pin_
    power_manager_->OnChargingStatusChanged([this](bool is_charging) {
        ESP_LOGI(TAG, "Power connected changed: %d", is_charging);
        if (is_charging && power_save_timer_) {
            // 插电：退出省电并清零计时，仅跳过自动关机，不影响休眠定时器运行
            power_save_timer_->WakeUp();
        }
    });
}

void Chd_board::InitializePowerSaveTimer() {
    Settings settings("AutoShutDown", false);
    AutoShutDown_ = (settings.GetInt("ShutDownTime", 1) == 0) ? false : true;

    Settings settings2("ShutDownTime", false);
    ShutDownTime_ = settings2.GetInt("ShutDownTime", 1200);      // 20分钟
    ESP_LOGI(TAG, "ShutDownTime_ %d", ShutDownTime_);

    power_save_timer_ = new PowerSaveTimer(-1, 180, ShutDownTime_);
    power_save_timer_->OnShutdownRequest([this]() {
        if (power_manager_ && power_manager_->IsPowerConnected()) {
            ESP_LOGI(TAG, "Skip auto shutdown: external power connected");
            return;
        }
        ESP_LOGI(TAG, "Shut down");
        this->power_off();
    });
    power_save_timer_->SetEnabled(AutoShutDown_);
}

void Chd_board::InitializeButtons() {
    power_on_flag = false;
    power_button_ = new Button(pwr_key_num_, 0);

    power_button_->OnPressDown([this]() {
        power_save_timer_->WakeUp();
        press_down_ticks_ = xTaskGetTickCount();
    });

    power_button_->OnPressUp([this]() {
        power_save_timer_->WakeUp();
        int  press_ms_ = pdTICKS_TO_MS(xTaskGetTickCount() - press_down_ticks_);
        // Board::GetInstance().GetDisplay()->ShowNotification(Lang::Strings::WIFI_CONFIG_MODE);
        if (power_on_flag == false) {
            if (press_ms_ > 300 && press_ms_ < 8000) {
                power_on_flag = true;
                ESP_LOGI(TAG, "power on");
                this->power_on();
            }
            else {
                ESP_LOGI(TAG, "power off");
                this->power_off();
            }
        }
        else {
            if (press_ms_ > 900 && press_ms_ < 8000) {
                ESP_LOGI(TAG, "power off");
                this->power_off();
            }
            // if (press_ms_ > 100 && press_ms_ < 400) {
            //     ESP_LOGI(TAG, " Click");
            //     auto codec = Board::GetInstance().GetAudioCodec();
            //     auto volume = codec->output_volume() + 10;
            //     if (volume > 100) {
            //         volume = 100;
            //     }
            //     codec->SetOutputVolume(volume);
            //     Board::GetInstance().GetDisplay()->ShowNotification(Lang::Strings::VOLUME + std::to_string(volume));
            // }
        }
    });

    if (gpio_get_level(pwr_key_num_) == 0) {        // 按键按下
        power_on_flag = false;                      // 检测按键，根据按键时长加电源锁
    }
    else {
        power_on_flag = true;                       // 开机跳过对按键的检测
    }
}

void Chd_board::power_on() {
    gpio_set_level(pwr_lock_num_, 1);
}

void Chd_board::power_off() {
    gpio_set_level(pwr_lock_num_, 0);
    // auto led = Board::GetInstance().GetLed();
    // led->power_low(true);
    vTaskDelay(pdMS_TO_TICKS(100));
}