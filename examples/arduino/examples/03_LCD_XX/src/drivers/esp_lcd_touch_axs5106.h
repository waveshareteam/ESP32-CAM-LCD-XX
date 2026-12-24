#pragma once

#include "driver/i2c_master.h"
#include "esp_lcd_touch.h"

#define ESP_LCD_TOUCH_AXS5106_ADDRESS (0x63)

/* Reset is performed by the carrier's CH32 before this adapter is created.
 * The caller owns the I2C device and removes it after deleting the adapter. */
esp_err_t esp_lcd_touch_new_i2c_axs5106(i2c_master_dev_handle_t dev,
                                      const esp_lcd_touch_config_t *config,
                                      esp_lcd_touch_handle_t *out_touch);
