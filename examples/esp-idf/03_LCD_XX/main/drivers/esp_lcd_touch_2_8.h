#pragma once

#include <stdbool.h>
#include "driver/i2c_master.h"
#include "esp_lcd_touch.h"

#define TOUCH_2_8_CST328_ADDRESS  (0x1A)
#define TOUCH_2_8_CST3530_ADDRESS (0x58)

/* Carrier CH32 performs reset. The caller owns the I2C device. */
esp_err_t esp_lcd_touch_new_2_8(i2c_master_dev_handle_t dev, bool cst3530,
                               const esp_lcd_touch_config_t *config,
                               esp_lcd_touch_handle_t *out_touch);
