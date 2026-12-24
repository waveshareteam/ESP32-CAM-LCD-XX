#include "../../../config.h"
#if CONFIG_LCD_MODULE_35
#include "../../camera_preview.h"

/* ESP32-CAM-LCD-XX local camera preview for the 3.5 inch ST7796S LCD. */

#include <stdbool.h>
#include <stdint.h>

#include "Board_IO.h"
#include "LCD_Driver/Display_ST7796.h"
#include "esp_camera.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "../../preview_display.h"
#include "../../preview_camera.h"

static const char *TAG = "lcd_preview";

static void camera_lcd_task(void *arg)
{
    (void)arg;

    int64_t start = esp_timer_get_time();
    int64_t wait_us = 0, submit_us = 0;
    unsigned frames = 0;
    while (true) {
        const int64_t request = esp_timer_get_time();
        camera_fb_t *fb = esp_camera_fb_get();
        if (fb == NULL) {
            ESP_LOGW(TAG, "camera capture failed");
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        const int64_t received = esp_timer_get_time();
        esp_err_t ret = preview_display_draw(fb);
        esp_camera_fb_return(fb);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "frame skipped: %s", esp_err_to_name(ret));
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        const int64_t done = esp_timer_get_time();
        wait_us += received - request;
        submit_us += done - received;
        ++frames;
        if (done - start >= 2000000) {
            ESP_LOGI(TAG, "ST7796S: avg camera wait %u us, avg submit %u us",
                     (unsigned)(wait_us / frames), (unsigned)(submit_us / frames));
            start = done;
            wait_us = submit_us = 0;
            frames = 0;
        }
    }
}

void camera_preview_start(void)
{
    if (I2C_Init() != ESP_OK) {
        ESP_LOGE(TAG, "shared I2C initialization failed; preview stopped");
        return;
    }
    if (LCD_Init() != ESP_OK) {
        ESP_LOGE(TAG, "LCD/CH32 initialization failed; preview stopped without rebooting");
        return;
    }

    if (preview_display_init(LCD_GetPanelHandle(), LCD_H_RES, LCD_V_RES,
                             false, LCD_WaitForFlush) != ESP_OK) {
        ESP_LOGE(TAG, "cannot initialize full-screen preview");
        return;
    }
    if (preview_camera_init(I2C_MASTER_NUM, Board_IO_SetCameraPower) != ESP_OK) {
        ESP_LOGE(TAG, "camera preview was not started");
        preview_display_deinit();
        return;
    }

    if (xTaskCreatePinnedToCore(camera_lcd_task, "camera_lcd", 8192, NULL, 5, NULL, 1) != pdPASS) {
        ESP_LOGE(TAG, "cannot create camera preview task");
        preview_camera_deinit();
        preview_display_deinit();
    }
}
#endif
