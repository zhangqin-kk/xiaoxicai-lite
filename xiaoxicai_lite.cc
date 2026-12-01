#include "dual_network_board.h"
#include "codecs/box_audio_codec.h"
#include "display/display.h"
#include "display/emote_display.h"
#include "display/lcd_display.h"
#include "esp_lcd_ili9341.h"
#include "application.h"
#include "button.h"
#include "config.h"

#include <esp_log.h>
#include <esp_lcd_panel_vendor.h>
#include <driver/i2c_master.h>
#include <driver/spi_common.h>
#include <driver/uart.h>
#include <cJSON.h>
#include <cstdio>
#include <cstring>


#include <nvs_flash.h>
#include "system_reset.h"
#include "chd_board.h"
#include "settings.h"
#include "led/single_led.h"
#include "assets/lang_config.h"
#include "mcp_server.h"
#include "settings.h"

#define TAG "XiaoXiCaiLiteBoard"

namespace {

// InsightFace 串口属性行：A,<sex>,<age>,<conf_pct>,<timestamp_ms>
bool TryParseInsightFaceAttrLine(const char* line) {
    if (line == nullptr || line[0] != 'A' || line[1] != ',') {
        return false;
    }

    char sex[8] = {0};
    float age = 0.0f;
    float conf_pct = 0.0f;
    int matched = sscanf(line, "A,%7[^,],%f,%f", sex, &age, &conf_pct);
    if (matched < 3) {
        return false;
    }

    const char* sex_desc = "未知";
    if (strcmp(sex, "M") == 0) {
        sex_desc = "男性";
    } else if (strcmp(sex, "F") == 0) {
        sex_desc = "女性";
    } else if (strcmp(sex, "U") != 0) {
        ESP_LOGW(TAG, "InsightFace attr invalid sex '%s', treat as unknown", sex);
    }

    ESP_LOGI(TAG, "InsightFace 对方: 性别=%s(%s), 年龄=%.1f, 置信度=%.1f%%",
             sex_desc, sex, age, conf_pct);

    auto& app = Application::GetInstance();
    char custom_buf[64];
    snprintf(custom_buf, sizeof(custom_buf), "A,%s,%.1f,%.1f", sex, age, conf_pct);
    std::string custom_text(custom_buf);
    if (app.GetDeviceState() == kDeviceStateIdle) {
        ESP_LOGI(TAG, "ParseJsonCommand: WakeWordInvoke");
        app.Schedule([&app, custom_text]() { app.WakeWordInvoke(custom_text); });
        app.Schedule([&app]() {
            app.GetAudioService().ResetDecoder();
            app.PlaySound(Lang::Sounds::OGG_POPUP);
        });
    } else {
        ESP_LOGI(TAG, "state not idle, wake word invoke failed");
    }
    return true;
}

/**
 * 解析人脸识别结果 JSON（含 matched 字段）。
 *
 * 已知人脸示例：
 *   {"matched":true,"face_id":"LPIW16","name":"默","score":0.7547,"threshold":0.4,"client_ms":133.5}
 * 未知人脸示例：
 *   {"matched":false,"score":0.0773,"threshold":0.4,"message":"未匹配到已知人脸",...}
 *
 * 识别后会转换为简写行协议 B,<face_id>,<name> 并通过 WakeWordInvoke 传给 AI：
 * - B：消息类型，表示 Face 人脸识别结果
 * - face_id：人脸库 ID（字符串），已知时填真实 ID，未知时填 "NULL"
 * - name：登记姓名（字符串），已知时填真实姓名，未知时填 "NULL"
 *
 * 简写示例：
 * - 已知：B,LPIW16,默
 * - 未知：B,NULL,NULL
 *
 * @return true 表示已识别并处理，不再走 ParseJsonCommand
 */
bool TryParseFaceRecognitionJson(const char* line) {
    cJSON* root = cJSON_Parse(line);
    if (!root || !cJSON_IsObject(root)) {
        if (root) {
            cJSON_Delete(root);
        }
        return false;
    }

    cJSON* matched_item = cJSON_GetObjectItem(root, "matched");
    if (!matched_item || !cJSON_IsBool(matched_item)) {
        cJSON_Delete(root);
        return false;
    }

    cJSON* score_item = cJSON_GetObjectItem(root, "score");
    double score = (score_item && cJSON_IsNumber(score_item)) ? score_item->valuedouble : 0.0;

    if (cJSON_IsTrue(matched_item)) {
        const char* face_id = "";
        const char* name = "";
        cJSON* face_id_item = cJSON_GetObjectItem(root, "face_id");
        cJSON* name_item = cJSON_GetObjectItem(root, "name");
        if (cJSON_IsString(face_id_item) && face_id_item->valuestring) {
            face_id = face_id_item->valuestring;
        }
        if (cJSON_IsString(name_item) && name_item->valuestring) {
            name = name_item->valuestring;
        }
        ESP_LOGI(TAG, "已知人脸: face_id=%s, name=%s, 置信度=%.4f", face_id, name, score);
        auto& app = Application::GetInstance();
        char custom_buf[64];
        snprintf(custom_buf, sizeof(custom_buf), "B,%s,%s", face_id, name);
        std::string custom_text(custom_buf);
        if (app.GetDeviceState() == kDeviceStateIdle) {
            ESP_LOGI(TAG, "ParseJsonCommand: WakeWordInvoke");
            app.Schedule([&app, custom_text]() { app.WakeWordInvoke(custom_text); });
            app.Schedule([&app]() {
                app.GetAudioService().ResetDecoder();
                app.PlaySound(Lang::Sounds::OGG_POPUP);
            });
        }
    } else {
        const char* message = "未知人脸";
        cJSON* msg_item = cJSON_GetObjectItem(root, "message");
        if (cJSON_IsString(msg_item) && msg_item->valuestring) {
            message = msg_item->valuestring;
        }
        ESP_LOGI(TAG, "未知人脸: %s, 最低置信度=%.4f", message, score);
        auto& app = Application::GetInstance();
        char custom_buf[64];
        snprintf(custom_buf, sizeof(custom_buf), "B,%s,%s", "NULL", "NULL");
        std::string custom_text(custom_buf);
        if (app.GetDeviceState() == kDeviceStateIdle) {
            ESP_LOGI(TAG, "ParseJsonCommand: WakeWordInvoke");
            app.Schedule([&app, custom_text]() { app.WakeWordInvoke(custom_text); });
            app.Schedule([&app]() {
                app.GetAudioService().ResetDecoder();
                app.PlaySound(Lang::Sounds::OGG_POPUP);
            });
        }
    }

    cJSON_Delete(root);
    return true;
}

}  // namespace

class XiaoXiCaiLiteBoard : public DualNetworkBoard {
private:
    static constexpr uart_port_t UART_CTRL_PORT_NUM = UART_NUM_1;
    static constexpr size_t UART_CTRL_RX_BUF_SIZE = 1024;

    i2c_master_bus_handle_t i2c_bus_;
    Button boot_button_;
    Display* display_;
    Chd_board *chd_board_;

    void InitializeI2c() { // Initialize I2C peripheral
        i2c_master_bus_config_t i2c_bus_cfg = {
            .i2c_port = (i2c_port_t)1,
            .sda_io_num = AUDIO_CODEC_I2C_SDA_PIN,
            .scl_io_num = AUDIO_CODEC_I2C_SCL_PIN,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .intr_priority = 0,
            .trans_queue_depth = 0,
            .flags = {
                .enable_internal_pullup = 1,
            },
        };
        ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_bus_cfg, &i2c_bus_));
    }

    void InitializeSpi() {
        spi_bus_config_t buscfg = {};
        buscfg.mosi_io_num = LCD_MOSI_GPIO;
        buscfg.miso_io_num = GPIO_NUM_NC;
        buscfg.sclk_io_num = LCD_SCL_GPIO;
        buscfg.quadwp_io_num = GPIO_NUM_NC;
        buscfg.quadhd_io_num = GPIO_NUM_NC;
        buscfg.max_transfer_sz = DISPLAY_WIDTH * DISPLAY_HEIGHT * sizeof(uint16_t);
        ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &buscfg, SPI_DMA_CH_AUTO));
    }

    void ResetNvsFlash() {
        ESP_LOGI(TAG, "Resetting NVS flash");
        esp_err_t ret = nvs_flash_erase();
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to erase NVS flash");
        }
        ret = nvs_flash_init();
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to initialize NVS flash");
        }
        vTaskDelay(1000 / portTICK_PERIOD_MS);
        esp_restart();
    }


    void InitializeButtons() {
        boot_button_.OnClick([this]() {
            auto& app = Application::GetInstance();
            if (GetNetworkType() == NetworkType::WIFI) {
                if (app.GetDeviceState() == kDeviceStateStarting) {
                    auto& wifi_board = static_cast<WifiBoard&>(GetCurrentBoard());
                    wifi_board.EnterWifiConfigMode();
                }
            }
            app.ToggleChatState();
        });

        boot_button_.OnDoubleClick([this]() {
#if CONFIG_USE_DEVICE_AEC
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateIdle) {
                app.SetAecMode(app.GetAecMode() == kAecOff ? kAecOnDeviceSide : kAecOff);
                Settings settings("aec_mode", kAecOnDeviceSide);
                settings.SetInt("aec_mode", app.GetAecMode());
            }
#endif
            // if (app.GetDeviceState() == kDeviceStateStarting || app.GetDeviceState() == kDeviceStateWifiConfiguring) {
            //     SwitchNetworkType();
            // }
        });

        boot_button_.OnMultipleClick([this]() {
            ESP_LOGD(TAG, "OnMultipleClick");
            ResetNvsFlash();
            ESP_LOGD(TAG, "OnMultipleClick");
        }, 5);
    }

    void InitializeModemPwr(void) {
        gpio_config_t config = {
            .pin_bit_mask = (1ULL << MODEM_PWR_EN_PIN),
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        ESP_ERROR_CHECK(gpio_config(&config));

        if (GetNetworkType() == NetworkType::ML307) {
            gpio_set_level(MODEM_PWR_EN_PIN, 1);
        } else {
            gpio_set_level(MODEM_PWR_EN_PIN, 0);
        }
    }

    void InitializeSt7789Display() {
        esp_lcd_panel_io_handle_t panel_io = nullptr;
        esp_lcd_panel_handle_t panel = nullptr;

        // 液晶屏控制IO初始化
        ESP_LOGD(TAG, "Install panel IO");
        esp_lcd_panel_io_spi_config_t io_config = {};
        io_config.cs_gpio_num = LCD_CS_GPIO;
        io_config.dc_gpio_num = LCD_DC_GPIO;
        io_config.spi_mode = 0;
        io_config.pclk_hz = 80 * 1000 * 1000;
        io_config.trans_queue_depth = 10;
        io_config.lcd_cmd_bits = 8;
        io_config.lcd_param_bits = 8;
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI3_HOST, &io_config, &panel_io));

        // 初始化液晶屏驱动芯片ST7789
        ESP_LOGD(TAG, "Install LCD driver");
        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = GPIO_NUM_NC;          // STM32 PB5
        panel_config.flags.reset_active_high = 1,
        panel_config.rgb_ele_order = DISPLAY_RGB_ORDER;
        panel_config.bits_per_pixel = 16;
        ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(panel_io, &panel_config, &panel));



        Settings settings("xiaoxicai_lite", false); // 横屏模式1 竖屏0
        bool display_mode = static_cast<bool>(settings.GetInt("display_mode", 0));
        int width = DISPLAY_WIDTH;
        int height = DISPLAY_HEIGHT;
        bool mirror_x = DISPLAY_MIRROR_X;
        bool mirror_y = DISPLAY_MIRROR_Y;
        bool swap_xy = DISPLAY_SWAP_XY;
        if (display_mode) {         // 横屏模式
            width = DISPLAY_HEIGHT;
            height = DISPLAY_WIDTH;
            mirror_x = mirror_x ? false : true;
            // mirror_y = DISPLAY_MIRROR_Y;
            swap_xy = swap_xy ? false : true;
        }

        esp_lcd_panel_reset(panel);
        esp_lcd_panel_init(panel);
        esp_lcd_panel_invert_color(panel, DISPLAY_INVERT_COLOR);
        esp_lcd_panel_swap_xy(panel, swap_xy);
        esp_lcd_panel_mirror(panel, mirror_x, mirror_y);
        esp_lcd_panel_disp_on_off(panel, true);

        display_ = new SpiLcdDisplay(panel_io, panel,
            width, height, DISPLAY_OFFSET_X, DISPLAY_OFFSET_Y, mirror_x, mirror_y, swap_xy);

    }

    // 虫洞小智AI初始化
    void InitializeCHD() {
        ESP_LOGI(TAG, "Install CHD driver");
        chd_board_ = new Chd_board();
        chd_board_->Start(i2c_bus_);
        chd_board_->power_button_->OnDoubleClick([this]() {
            ESP_LOGI(TAG, "Double Click");
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting || app.GetDeviceState() == kDeviceStateWifiConfiguring ||
                app.GetDeviceState() == kDeviceStateIdle) {
                SwitchNetworkType();
            }
        });
    }

    void InitializeMcpTools() {
        auto& mcp_server = McpServer::GetInstance();
		ESP_LOGI(TAG, "mcp_server AddTool start...");

        mcp_server.AddTool(
            "self.AEC.set_mode",
            "设置AEC对话打断模式。当用户意图切换对话打断模式时或者用户觉得ai对话容易被打断时或者用户觉得无法实现对话打断时都使用此工具。\n"
            "参数：\n"
            "   `mode`: 对话打断模式，可选值只有`kAecOff`(关闭）和`kAecOnDeviceSide`（开启）\n"
            "返回值：\n"
            "   反馈状态信息，不需要确认，立即播报相关数据\n",
            PropertyList({
                Property("mode", kPropertyTypeString)
            }),
            [](const PropertyList& properties) -> ReturnValue {
                auto mode = properties["mode"].value<std::string>();
                auto& app = Application::GetInstance();
                vTaskDelay(pdMS_TO_TICKS(2000));
                if (mode == "kAecOff") {
                    app.SetAecMode(kAecOff);
                    return "{\"success\": true, \"message\": \"AEC对话打断模式已关闭\"}";
                }else {
                    app.SetAecMode(kAecOnDeviceSide);

                    return "{\"success\": true, \"message\": \"AEC对话打断模式已开启\"}";
                }
            }
        );

        mcp_server.AddTool(
            "self.AEC.get_mode",
            "获取AEC对话打断模式状态。当用户意图获取对话打断模式状态时使用此工具。\n"
            "返回值：\n"
            "   反馈状态信息，不需要确认，立即播报相关数据\n",
            PropertyList(),
            [](const PropertyList&) -> ReturnValue {
                auto& app = Application::GetInstance();
                const bool is_currently_off = (app.GetAecMode() == kAecOff);
            if (is_currently_off) {
                    return "{\"success\": true, \"message\": \"AEC对话打断模式处于关闭状态\"}";
                }else {
                    return "{\"success\": true, \"message\": \"AEC对话打断模式处于开启状态\"}";
                }
            }
        );
        if (GetNetworkType() == NetworkType::WIFI) {
            mcp_server.AddTool("self.system.reconfigure_wifi",
                "End this conversation and enter WiFi configuration mode.\n"
                "**CAUTION** You must ask the user to confirm this action.",
                PropertyList(), [this](const PropertyList& properties) {
                    auto& wifi_board = static_cast<WifiBoard&>(GetCurrentBoard());
                    wifi_board.EnterWifiConfigMode();
                    return true;
                });
        }

        mcp_server.AddTool("self.screen.set_display_mode",
            "Set display mode to landscape or portrait: 0=portrait, 1=landscape\n"
            "Set display mode to landscape, display_mode = 1\n"
            "Set display mode to portrait, display_mode = 0\n"
            "**CAUTION** You must ask the user to confirm this action.\n"
            "最后提示：重新开机后生效",
            PropertyList({
                Property("display_mode", kPropertyTypeInteger, 0, 1)
            }),
            [this](const PropertyList& properties) -> ReturnValue {
                int is_landscape = static_cast<bool>(properties["display_mode"].value<int>());
                Settings settings("xiaoxicai_lite", true);
                settings.SetInt("display_mode", is_landscape ? 1 : 0);
                ESP_LOGE(TAG, "set display_mode %d changed, restart to apply", is_landscape ? 1 : 0);
                return true;
            }
        );
        mcp_server.AddTool("self.screen.get_display_mode",
            "Get display mode: 0=portrait, 1=landscape",
            PropertyList(),
            [this](const PropertyList& properties) -> ReturnValue {
                Settings settings("xiaoxicai_lite", false);
                int display_mode = static_cast<int>(settings.GetInt("display_mode", 0));
                return display_mode;
            }
        );
        ESP_LOGI(TAG, "mcp_server AddTool end");
    }

    void InitializeUartControl() {
        const uart_config_t uart_config = {
            .baud_rate = UART_CTRL_BAUD_RATE,
            .data_bits = UART_DATA_8_BITS,
            .parity = UART_PARITY_DISABLE,
            .stop_bits = UART_STOP_BITS_1,
            .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
            .source_clk = UART_SCLK_DEFAULT,
        };
        if (!uart_is_driver_installed(UART_CTRL_PORT_NUM)) {
            ESP_ERROR_CHECK(uart_driver_install(UART_CTRL_PORT_NUM, UART_CTRL_RX_BUF_SIZE * 2, 0, 0, NULL, 0));
        }
        ESP_ERROR_CHECK(uart_param_config(UART_CTRL_PORT_NUM, &uart_config));
        ESP_ERROR_CHECK(uart_set_pin(UART_CTRL_PORT_NUM, UART_CTRL_TX_PIN, UART_CTRL_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
        ESP_LOGI(TAG, "UART1 control init: TX=%d RX=%d baud=%d", UART_CTRL_TX_PIN, UART_CTRL_RX_PIN, UART_CTRL_BAUD_RATE);
        xTaskCreate(uart_rx_task, "uart_ctrl_rx", 4096, this, configMAX_PRIORITIES - 1, NULL);
    }

    static void uart_rx_task(void* pvParameters) {
        auto* board = static_cast<XiaoXiCaiLiteBoard*>(pvParameters);
        if (board) {
            board->HandleUartRx();
        }
        vTaskDelete(NULL);
    }

    void ParseUartLine(const char* line) {
        if (TryParseInsightFaceAttrLine(line)) {
            return;
        }
        if (TryParseFaceRecognitionJson(line)) {
            return;
        }
        ParseJsonCommand(line);
    }

    void HandleUartRx() {
        uint8_t buf[512];
        const size_t cap = sizeof(buf) - 1;
        for (;;) {
            size_t available = 0;
            uart_get_buffered_data_len(UART_CTRL_PORT_NUM, &available);
            if (available > 0) {
                size_t total = 0;
                while (total < cap) {
                    int n = uart_read_bytes(UART_CTRL_PORT_NUM, buf + total, (int)(cap - total), pdMS_TO_TICKS(20));
                    if (n <= 0) {
                        break;
                    }
                    total += (size_t)n;
                    vTaskDelay(pdMS_TO_TICKS(10));
                    uart_get_buffered_data_len(UART_CTRL_PORT_NUM, &available);
                    if (available == 0) {
                        break;
                    }
                }
                if (total > 0) {
                    buf[total] = '\0';
                    char* p = reinterpret_cast<char*>(buf);
                    while (*p) {
                        char* start = p;
                        while (*p && *p != '\r' && *p != '\n') {
                            p++;
                        }
                        if (p > start) {
                            char save = *p;
                            *p = '\0';
                            char* w = start;
                            for (char* r = start; *r; r++) {
                                if (*r != '\r' && *r != '\n') {
                                    *w++ = *r;
                                }
                            }
                            *w = '\0';
                            ParseUartLine(start);
                            *p = save;
                        }
                        if (*p) {
                            p++;
                        }
                    }
                }
                uart_flush(UART_CTRL_PORT_NUM);
            }
            vTaskDelay(pdMS_TO_TICKS(20));
        }
    }

    /**
     * 解析 UART1 收到的单字段 JSON 控制指令（115200，TX=GPIO6，RX=GPIO5）。
     *
     * 约束：
     * 1) 顶层必须是 JSON 对象；
     * 2) 仅允许 1 个字段（多字段判为无效）；
     * 3) 字段值必须为字符串。
     *
     * 已支持字段与行为：
     * - {"custom":"你好"}
     *   设备空闲时触发 WakeWordInvoke，并播放提示音。
     * - {"state":"ToggleChatState"}
     *   切换对话状态（等同按键 ToggleChatState）。
     * - {"state":"StartListening"}
     *   进入监听。
     * - {"state":"StopListening"}
     *   停止监听。
     *
     * 使用示例（串口助手发送，每行一条，以 \r\n 结尾）：
     *   {"custom":"今天天气怎么样"}
     *   {"state":"StartListening"}
     *   {"state":"StopListening"}
     *   {"state":"ToggleChatState"}
     *
     * 常见无效示例：
     * - {"state":"StartListening","custom":"你好"}  // 多字段
     * - {"custom":123}                             // 值非字符串
     * - [] / "text" / 非 JSON 文本                  // 顶层非对象
     */
    void ParseJsonCommand(const char* line) {
        cJSON* root = cJSON_Parse(line);
        if (!root || !cJSON_IsObject(root)) {
            ESP_LOGI(TAG, "JSON invalid (not object): %s", line);
            if (root) {
                cJSON_Delete(root);
            }
            return;
        }

        int count = 0;
        for (cJSON* c = root->child; c != NULL; c = c->next) {
            count++;
        }
        if (count != 1) {
            ESP_LOGI(TAG, "JSON invalid (expect one field): %s", line);
            cJSON_Delete(root);
            return;
        }
        cJSON* item = root->child;
        const char* key = item ? item->string : NULL;
        if (!key) {
            ESP_LOGI(TAG, "JSON invalid (no key): %s", line);
            cJSON_Delete(root);
            return;
        }
        if (strcmp(key, "custom") == 0) {
            if (!cJSON_IsString(item)) {
                ESP_LOGI(TAG, "JSON invalid (custom not string): %s", line);
                cJSON_Delete(root);
                return;
            }
            const char* str = item->valuestring;
            if (!str || str[0] == '\0') {
                ESP_LOGI(TAG, "JSON invalid (custom empty): %s", line);
                cJSON_Delete(root);
                return;
            }
            ESP_LOGI(TAG, "custom=%s", str);
            auto& app = Application::GetInstance();
            std::string custom_text(str);
            if (app.GetDeviceState() == kDeviceStateIdle) {
                ESP_LOGI(TAG, "ParseJsonCommand: WakeWordInvoke");
                app.Schedule([&app, custom_text]() { app.WakeWordInvoke(custom_text); });
                app.Schedule([&app]() {
                    app.GetAudioService().ResetDecoder();
                    app.PlaySound(Lang::Sounds::OGG_POPUP);
                });
            } else {
                ESP_LOGI(TAG, "ParseJsonCommand: SendWakeWordDetected");
            }
            cJSON_Delete(root);
            return;
        }
        if (strcmp(key, "state") == 0) {
            if (!cJSON_IsString(item)) {
                ESP_LOGI(TAG, "JSON invalid (state not string): %s", line);
                cJSON_Delete(root);
                return;
            }
            const char* str = item->valuestring;
            if (str && strcmp(str, "ToggleChatState") == 0) {
                ESP_LOGI(TAG, "state=ToggleChatState");
                Application::GetInstance().ToggleChatState();
            } else if (str && strcmp(str, "StartListening") == 0) {
                ESP_LOGI(TAG, "state=StartListening");
                Application::GetInstance().StartListening();
            } else if (str && strcmp(str, "StopListening") == 0) {
                ESP_LOGI(TAG, "state=StopListening");
                Application::GetInstance().StopListening();
            }
            cJSON_Delete(root);
            return;
        }
        ESP_LOGI(TAG, "JSON invalid (unknown field): %s", line);
        cJSON_Delete(root);
    }

public:
        XiaoXiCaiLiteBoard() : DualNetworkBoard(ML307_TX_PIN, ML307_RX_PIN, GPIO_NUM_NC, 1), 
        boot_button_(BOOT_BUTTON_GPIO) {
        InitializeModemPwr();
        InitializeI2c();
        InitializeSpi();
        InitializeSt7789Display();
        InitializeButtons();
        InitializeCHD();
        InitializeUartControl();
        GetBacklight()->RestoreBrightness();

        chd_board_->power_save_timer_->OnEnterSleepMode([this]() {
            ESP_LOGI(TAG, "OnEnterSleepMode");
            GetDisplay()->SetPowerSaveMode(true);
            GetBacklight()->SetBrightness(1);
        });
        chd_board_->power_save_timer_->OnExitSleepMode([this]() {
            ESP_LOGI(TAG, "OnExitSleepMode");
            GetDisplay()->SetPowerSaveMode(false);
            GetBacklight()->RestoreBrightness();
        });
        InitializeMcpTools();
    }

    virtual AudioCodec* GetAudioCodec() override {
        static BoxAudioCodec audio_codec(
            i2c_bus_,
            AUDIO_INPUT_SAMPLE_RATE,
            AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_GPIO_MCLK,
            AUDIO_I2S_GPIO_BCLK,
            AUDIO_I2S_GPIO_WS,
            AUDIO_I2S_GPIO_DOUT,
            AUDIO_I2S_GPIO_DIN,
            AUDIO_CODEC_PA_PIN,
            AUDIO_CODEC_ES8311_ADDR,
            AUDIO_CODEC_ES7210_ADDR,
            AUDIO_INPUT_REFERENCE);
        return &audio_codec;
    }

    virtual Display* GetDisplay() override {
        return display_;
    }

    virtual Backlight* GetBacklight() override {
        static PwmBacklight backlight(DISPLAY_BACKLIGHT_PIN, DISPLAY_BACKLIGHT_OUTPUT_INVERT);
        return &backlight;
    }

    virtual Led* GetLed() override {
        static SingleLed led(BUILTIN_LED_GPIO);
        return &led;
    }

    virtual bool GetBatteryLevel(int& level, bool& charging, bool& discharging) override {
        charging = chd_board_->power_manager_->IsCharging();
        discharging = chd_board_->power_manager_->IsDischarging();
        level = chd_board_->power_manager_->GetBatteryLevel();
        return true;
    }

    virtual void SetPowerSaveLevel(PowerSaveLevel level) override {
        if (level != PowerSaveLevel::LOW_POWER) {
            chd_board_->power_save_timer_->WakeUp();
        }
        DualNetworkBoard::SetPowerSaveLevel(level);
    }
};

DECLARE_BOARD(XiaoXiCaiLiteBoard);
