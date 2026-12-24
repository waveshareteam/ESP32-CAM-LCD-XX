#include "../../../config.h"
#if CONFIG_LCD_MODULE_147 || CONFIG_LCD_MODULE_154 || CONFIG_LCD_MODULE_19 || CONFIG_LCD_MODULE_20 || CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
#include "../../camera_preview.h"

/* Shared preview for the additional SPI modules from Unified_Touch_LCD_Module. */

#include <stdbool.h>
#include <stdint.h>

#include "Board_IO.h"
#include "LCD_Driver/Display_SPI.h"
#include "esp_camera.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "../../preview_display.h"
#include "../../preview_camera.h"

static const char *TAG = "lcd_preview";
static bool s_preview_visible;

static esp_err_t display_camera_frame(const camera_fb_t *fb)
{
    ESP_RETURN_ON_ERROR(preview_display_draw(fb), TAG, "full-screen preview failed");
    if (!s_preview_visible) {
        ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(LCD_GetPanelHandle(), true),
                            TAG, "enable LCD failed");
#if CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
        vTaskDelay(pdMS_TO_TICKS(120));
#endif
        ESP_RETURN_ON_ERROR(Board_IO_Set_Backlight(80), TAG, "enable backlight failed");
        s_preview_visible = true;
        ESP_LOGI(TAG, "preview visible: panel %dx%d", LCD_H_RES, LCD_V_RES);
    }
    return ESP_OK;
}

static void camera_lcd_task(void *arg)
{
    (void)arg;

    while (true) {
        camera_fb_t *fb = esp_camera_fb_get();
        if (fb == NULL) {
            ESP_LOGW(TAG, "camera capture failed");
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        esp_err_t ret = display_camera_frame(fb);
        esp_camera_fb_return(fb);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "frame skipped: %s", esp_err_to_name(ret));
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
}

void camera_preview_start(void)
{
    if (I2C_Init() != ESP_OK) {
        preview_camera_deinit();
        ESP_LOGE(TAG, "shared I2C initialization failed; preview stopped");
        return;
    }
    if (LCD_Init() != ESP_OK) {
        preview_camera_deinit();
        ESP_LOGE(TAG, "LCD/CH32 initialization failed; preview stopped without rebooting");
        return;
    }

    if (preview_display_init(LCD_GetPanelHandle(), LCD_H_RES, LCD_V_RES,
                             false, LCD_WaitForFlush) != ESP_OK) {
        ESP_LOGE(TAG, "cannot initialize full-screen preview");
        preview_camera_deinit();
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
