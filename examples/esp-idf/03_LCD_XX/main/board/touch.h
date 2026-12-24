#pragma once

#include "esp_lcd_touch.h"

/* V1 can return ESP_OK with a NULL touch handle for display-only operation. */
esp_err_t board_touch_init(esp_lcd_touch_handle_t *touch);
esp_err_t Board_SetBacklight(uint8_t percent);
