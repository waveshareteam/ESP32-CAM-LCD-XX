#pragma once

#include <stdint.h>

#include "sdkconfig.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_err.h"
#include "esp_lcd_panel_ops.h"

/* Landscape coordinates. Native column offsets follow the short axis. */
#if CONFIG_LCD_MODULE_147
#define LCD_H_RES              320
#define LCD_V_RES              172
#define LCD_Y_GAP              34
#define LCD_SPI_MODE           0
#define LCD_RESET_HOLD_MS      20
#define LCD_RESET_RELEASE_MS   250
#elif CONFIG_LCD_MODULE_154
#define LCD_H_RES              240
#define LCD_V_RES              240
#define LCD_Y_GAP              0
#define LCD_SPI_MODE           0
#define LCD_RESET_HOLD_MS      200
#define LCD_RESET_RELEASE_MS   300
#elif CONFIG_LCD_MODULE_19
#define LCD_H_RES              320
#define LCD_V_RES              170
#define LCD_Y_GAP              35
#define LCD_SPI_MODE           0
#define LCD_RESET_HOLD_MS      200
#define LCD_RESET_RELEASE_MS   300
#elif CONFIG_LCD_MODULE_20
#define LCD_H_RES              320
#define LCD_V_RES              240
#define LCD_Y_GAP              0
#define LCD_SPI_MODE           3
#define LCD_RESET_HOLD_MS      200
#define LCD_RESET_RELEASE_MS   300
#elif CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
#define LCD_H_RES              320
#define LCD_V_RES              240
#define LCD_Y_GAP              0
#define LCD_SPI_MODE           3
#define LCD_RESET_HOLD_MS      200
#define LCD_RESET_RELEASE_MS   500
#else
#error "Select a supported SPI camera LCD module"
#endif

#define LCD_X_GAP              0
#define LCD_BITS_PER_PIXEL     16
#define LCD_SPI_HOST           SPI2_HOST
#define LCD_PIXEL_CLK_HZ       (40 * 1000 * 1000)
#define LCD_TRANS_QUEUE_DEPTH  2

/* ESP32-CAM-LCD-XX carrier pinout, shared with camera SCCB via CH32. */
#define LCD_GPIO_SCLK          GPIO_NUM_14
#define LCD_GPIO_MOSI          GPIO_NUM_13
#define LCD_GPIO_CS            GPIO_NUM_15
#define LCD_GPIO_DC            GPIO_NUM_33
#define LCD_GPIO_RST           GPIO_NUM_NC

esp_err_t LCD_Init(void);
esp_err_t LCD_WaitForFlush(void);
esp_lcd_panel_handle_t LCD_GetPanelHandle(void);
