#pragma once

#include <stdint.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_err.h"
#include "esp_lcd_panel_ops.h"

#define LCD_NATIVE_H_RES       320
#define LCD_NATIVE_V_RES       480

/* Logical dimensions after the controller rotates the native portrait panel. */
#define LCD_H_RES              LCD_NATIVE_V_RES
#define LCD_V_RES              LCD_NATIVE_H_RES
#define LCD_BITS_PER_PIXEL     16

#define LCD_SPI_HOST           SPI2_HOST
#define LCD_PIXEL_CLK_HZ       (80 * 1000 * 1000)
#define LCD_SPI_MODE           3
#define LCD_TRANS_QUEUE_DEPTH  2

/* ESP32-CAM-LCD-XX wiring; reset and backlight are controlled by CH32. */
#define LCD_GPIO_SCLK          GPIO_NUM_14
#define LCD_GPIO_MOSI          GPIO_NUM_13
#define LCD_GPIO_CS            GPIO_NUM_15
#define LCD_GPIO_DC            GPIO_NUM_33
#define LCD_GPIO_RST           GPIO_NUM_NC

esp_err_t LCD_Init(void);
esp_err_t LCD_WaitForFlush(void);
esp_lcd_panel_handle_t LCD_GetPanelHandle(void);
