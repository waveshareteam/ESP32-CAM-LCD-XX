#pragma once

#include <stdbool.h>
#include "esp_camera.h"

#define PREVIEW_WIDTH  320
#define PREVIEW_HEIGHT 240
#define PREVIEW_BYTES  (PREVIEW_WIDTH * PREVIEW_HEIGHT * sizeof(uint16_t))

static inline bool preview_valid_rgb565(const camera_fb_t *frame)
{
    return frame && frame->buf && frame->format == PIXFORMAT_RGB565 &&
           frame->width == PREVIEW_WIDTH && frame->height == PREVIEW_HEIGHT &&
           frame->len == PREVIEW_BYTES;
}

/* Can be called before shared-bus recovery if the sensor needs XCLK. */
esp_err_t preview_camera_start_clock(void);
esp_err_t preview_camera_init(int i2c_port, esp_err_t (*set_power)(bool));
void preview_camera_deinit(void);
