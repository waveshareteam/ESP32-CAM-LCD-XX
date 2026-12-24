#pragma once

#include "driver/i2c_master.h"
#include "esp_lcd_touch.h"

#define TOUCH185_I2C_TIMEOUT_MS 50

typedef esp_err_t (*touch185_recover_cb_t)(void *context);

/* The caller owns dev. Recovery runs in the polling task after three errors. */
esp_err_t touch185_new_cst816s(i2c_master_dev_handle_t dev,
                              const esp_lcd_touch_config_t *config,
                              touch185_recover_cb_t recover, void *context,
                              esp_lcd_touch_handle_t *out_touch);
