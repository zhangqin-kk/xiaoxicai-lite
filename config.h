#ifndef _BOARD_CONFIG_H_
#define _BOARD_CONFIG_H_

#include <driver/gpio.h>

// 硬件版本选择
#define HW_MODEM_PWR_EN             1    // V1.1及以前的版本硬件，不支持4G模块电源控制，注释这一行

#define AUDIO_INPUT_SAMPLE_RATE     24000
#define AUDIO_OUTPUT_SAMPLE_RATE    24000

#define AUDIO_INPUT_REFERENCE       true

#define AUDIO_I2S_GPIO_MCLK         GPIO_NUM_38
#define AUDIO_I2S_GPIO_WS           GPIO_NUM_40
#define AUDIO_I2S_GPIO_BCLK         GPIO_NUM_41
#define AUDIO_I2S_GPIO_DIN          GPIO_NUM_42
#define AUDIO_I2S_GPIO_DOUT         GPIO_NUM_39

#ifdef HW_MODEM_PWR_EN
    #define MODEM_PWR_EN_PIN        GPIO_NUM_46
    #define AUDIO_CODEC_PA_PIN      GPIO_NUM_45
#else
    #define AUDIO_CODEC_PA_PIN      GPIO_NUM_46
#endif
#define AUDIO_CODEC_I2C_SDA_PIN     GPIO_NUM_17
#define AUDIO_CODEC_I2C_SCL_PIN     GPIO_NUM_18
#define AUDIO_CODEC_ES8311_ADDR     ES8311_CODEC_DEFAULT_ADDR
#define AUDIO_CODEC_ES7210_ADDR     ES7210_CODEC_DEFAULT_ADDR

#define BUILTIN_LED_GPIO            GPIO_NUM_21
#define BOOT_BUTTON_GPIO            GPIO_NUM_0
#define VOLUME_UP_BUTTON_GPIO       GPIO_NUM_NC
#define VOLUME_DOWN_BUTTON_GPIO     GPIO_NUM_NC

#define LCD_MOSI_GPIO               GPIO_NUM_7
#define LCD_SCL_GPIO                GPIO_NUM_3
#define LCD_CS_GPIO                 GPIO_NUM_10
#define LCD_DC_GPIO                 GPIO_NUM_8
#define LCD_RST_GPIO                GPIO_NUM_NC

#define DISPLAY_OFFSET_X            0
#define DISPLAY_OFFSET_Y            0      // 0        160-115

#define USE_LCD_3_5                     // 3.5寸屏幕        ST7796

#ifdef USE_LCD_3_5                      // 90度
    #define USE_LCD_ST7796_480X320_3_5
#ifdef USE_LCD_ST7796_480X320_3_5       // 3.5寸
    #define DISPLAY_WIDTH               320
    #define DISPLAY_HEIGHT              480
    #define DISPLAY_INVERT_COLOR        true
    #define DISPLAY_MIRROR_X            true
    #define DISPLAY_MIRROR_Y            false
    #define DISPLAY_SWAP_XY             false
    #define DISPLAY_RGB_ORDER           LCD_RGB_ELEMENT_ORDER_BGR
#endif
#endif

#ifdef USE_LCD_2_8
    #define USE_LCD_ST7789_240X320_2_8
#ifdef USE_LCD_ST7789_240X320_2_8       // 2.8寸
    #define DISPLAY_WIDTH               320
    #define DISPLAY_HEIGHT              240
    #define DISPLAY_INVERT_COLOR        false
    #define DISPLAY_MIRROR_X            false
    #define DISPLAY_MIRROR_Y            true
    #define DISPLAY_SWAP_XY             false
    #define DISPLAY_RGB_ORDER           LCD_RGB_ELEMENT_ORDER_BGR
#endif
#endif

#define DISPLAY_BACKLIGHT_PIN           GPIO_NUM_2
#define DISPLAY_BACKLIGHT_OUTPUT_INVERT false

#define ML307_RX_PIN                    GPIO_NUM_12
#define ML307_TX_PIN                    GPIO_NUM_13

/* 外设控制串口 UART1 */
#define UART_CTRL_RX_PIN                GPIO_NUM_5
#define UART_CTRL_TX_PIN                GPIO_NUM_6
#define UART_CTRL_BAUD_RATE             115200

#endif // _BOARD_CONFIG_H_
