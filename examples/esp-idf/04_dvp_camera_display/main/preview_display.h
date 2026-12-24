#pragma once

#include <stdbool.h>
#include "esp_camera.h"
#include "esp_lcd_panel_ops.h"

/* Single producer. The first draw waits for the LCD before enabling backlight.
 * The caller may return JPEG or RGB565 frames immediately after draw returns. */
esp_err_t preview_display_init(esp_lcd_panel_handle_t panel, int width, int height,
                               bool round_panel, esp_err_t (*wait_for_flush)(void));
esp_err_t preview_display_draw(const camera_fb_t *frame);
/* Release buffers on startup failure before the preview task is running. */
void preview_display_deinit(void);
