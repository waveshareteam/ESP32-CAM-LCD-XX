#pragma once
#include "esp_err.h"
#include "esp_log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_io_interface.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_heap_caps.h"

#include "esp_lcd_st77916/esp_lcd_st77916.h"



#define EXAMPLE_LCD_WIDTH                   (360)
#define EXAMPLE_LCD_HEIGHT                  (360)
#define EXAMPLE_LCD_COLOR_BITS              (16)

#define ESP_PANEL_HOST_SPI_ID_DEFAULT       (SPI2_HOST)
#define ESP_PANEL_LCD_SPI_MODE              (0)                   // 0/1/2/3, typically set to 0
#define ESP_PANEL_LCD_SPI_CLK_HZ            (80 * 1000 * 1000)
#define ESP_PANEL_LCD_SPI_TRANS_QUEUE_SZ    (10)
#define ESP_PANEL_LCD_SPI_CMD_BITS          (32)                  // Typically set to 32
#define ESP_PANEL_LCD_SPI_PARAM_BITS        (8)                   // Typically set to 8

/*
 * ESP32-CAM-LCD-XX (ESP32-WROVER-E-N16R8) display wiring.
 *
 * The LCD FPC has both SPI aliases and QSPI names.  It is used here in
 * four-data-line QSPI mode. LCD_RST and LCD_BL are driven by the on-board
 * CH32 EXIO controller, so they must not be configured as ESP32 GPIOs.
 */
#define ESP_PANEL_LCD_SPI_IO_SCK            (14) /* LCD_SCK / QSPI_SCK */
#define ESP_PANEL_LCD_SPI_IO_DATA0          (13) /* LCD_MOSI / QSPI_D0 */
#define ESP_PANEL_LCD_SPI_IO_DATA1          (4)  /* LCD_MISO / QSPI_D1 */
#define ESP_PANEL_LCD_SPI_IO_DATA2          (33) /* LCD_DC   / QSPI_D2 */
#define ESP_PANEL_LCD_SPI_IO_DATA3          (27) /* QSPI_D3 */
#define ESP_PANEL_LCD_SPI_IO_CS             (15) /* LCD_CS   / QSPI_CS */
#define EXAMPLE_LCD_PIN_NUM_RST             (-1) /* Driven by CH32 EXIO0 */
#define EXAMPLE_LCD_PIN_NUM_BK_LIGHT        (-1) /* Driven by CH32 EXIO_PWM */

#define EXAMPLE_LCD_BK_LIGHT_ON_LEVEL       (1)
#define EXAMPLE_LCD_BK_LIGHT_OFF_LEVEL !EXAMPLE_LCD_BK_LIGHT_ON_LEVEL

#define ESP_PANEL_HOST_SPI_MAX_TRANSFER_SIZE   (EXAMPLE_LCD_WIDTH * 16 * sizeof(uint16_t))

#define Backlight_MAX   100      

extern esp_lcd_panel_handle_t panel_handle;
extern uint8_t LCD_Backlight;

void ST77916_Init();

esp_err_t LCD_Init(void);
void LCD_addWindow(uint16_t Xstart, uint16_t Ystart, uint16_t Xend, uint16_t Yend,uint16_t* color);

void Backlight_Init(void);                             // Initialize the LCD backlight, which has been called in the LCD_Init function, ignore it                                                         
void Set_Backlight(uint8_t Light);                   // Call this function to adjust the brightness of the backlight. The value of the parameter Light ranges from 0 to 100
esp_lcd_panel_io_handle_t lcd_get_panel_io_handle(void);
esp_lcd_panel_handle_t lcd_get_panel_handle(void);
