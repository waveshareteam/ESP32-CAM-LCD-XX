#include "sdkconfig.h"
#include "esp_log.h"
#include "camera_preview.h"

#if !CONFIG_IDF_TARGET_ESP32
#error "ESP32-CAM-LCD-XX requires the classic ESP32 target"
#endif

void app_main(void)
{
    ESP_LOGI("unified_camera", "Selected LCD: %s", CONFIG_LCD_MODULE_NAME);
    camera_preview_start();
}
