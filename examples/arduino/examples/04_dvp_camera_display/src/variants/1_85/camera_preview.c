#include "../../../config.h"
#if CONFIG_LCD_MODULE_185
#include "../../camera_preview.h"

/*
 * ESP32-CAM-LCD-XX camera preview
 *
 * The OV camera and the 1.85 inch ST77916 LCD share the I2C bus and the
 * on-board CH32V003 I/O expander.
 */

#include "driver/i2c_master.h"
#include "esp_camera.h"
#include "esp_check.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include "LCD_Driver/ST77916.h"
#include "../../preview_display.h"
#include "../../preview_camera.h"

#define CAMERA_SCCB_SCL_GPIO        23
#define CAMERA_SCCB_SDA_GPIO        25
#define SHARED_I2C_PORT             I2C_NUM_1
#define CH32_EXIO_I2C_ADDRESS       0x24
#define CH32_EXIO_DIRECTION_REG     0x02
#define CH32_EXIO_OUTPUT_REG        0x03
#define CH32_EXIO_PWM_REG           0x05
#define EXIO_LCD_RESET               (1U << 0)
#define EXIO_TOUCH_RESET             (1U << 1)
#define EXIO_CAMERA_PWDN             (1U << 2)
#define EXIO_BAT_ADC_ENABLE          (1U << 4)
#define EXIO_TOUCH_INT               (1U << 5)
#define EXIO_OUTPUT_MASK             (0xFFU & ~EXIO_TOUCH_INT)
#define OV2640_WARMUP_FRAME_COUNT    8

static const char *TAG = "camera_lcd";
static i2c_master_bus_handle_t s_i2c_bus;
static i2c_master_dev_handle_t s_ch32_exio;

static esp_err_t lcd_wait_for_pending_transfer(void)
{
    esp_lcd_panel_io_handle_t io = lcd_get_panel_io_handle();
    ESP_RETURN_ON_FALSE(io != NULL, ESP_ERR_INVALID_STATE, TAG, "LCD panel I/O is not initialized");

    /* A parameter transaction waits for all queued color transfers to finish. */
    return esp_lcd_panel_io_tx_param(io, -1, NULL, 0);
}

static esp_err_t ch32_write(uint8_t reg, uint8_t value)
{
    const uint8_t command[] = {reg, value};
    return i2c_master_transmit(s_ch32_exio, command, sizeof(command), 100);
}

static esp_err_t init_shared_i2c_and_board(void)
{
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = SHARED_I2C_PORT,
        .sda_io_num = CAMERA_SCCB_SDA_GPIO,
        .scl_io_num = CAMERA_SCCB_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_config, &s_i2c_bus), TAG,
                        "create shared I2C bus failed");

    const i2c_device_config_t exio_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CH32_EXIO_I2C_ADDRESS,
        .scl_speed_hz = 400000,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(s_i2c_bus, &exio_config, &s_ch32_exio), TAG,
                        "add CH32V003 I/O expander failed");

    /* Match the known-good LCD demo: release all CH32 outputs before LCD init. */
    ESP_RETURN_ON_ERROR(ch32_write(CH32_EXIO_DIRECTION_REG, EXIO_OUTPUT_MASK), TAG,
                        "configure CH32V003 directions failed");
    ESP_RETURN_ON_ERROR(ch32_write(CH32_EXIO_OUTPUT_REG, 0xFF), TAG,
                        "release LCD reset failed");
    vTaskDelay(pdMS_TO_TICKS(250));
    return ESP_OK;
}

static esp_err_t set_camera_power(bool enabled)
{
    /* Camera PWDN and the battery ADC enable are active high. */
    const uint8_t output_levels = 0xFF & ~(EXIO_BAT_ADC_ENABLE | (enabled ? EXIO_CAMERA_PWDN : 0));
    return ch32_write(CH32_EXIO_OUTPUT_REG, output_levels);
}

static void warm_up_ov2640(void)
{
    sensor_t *sensor = esp_camera_sensor_get();
    if (sensor == NULL || sensor->id.PID != OV2640_PID) {
        return;
    }

    int discarded = 0;
    for (int attempt = 0; attempt < OV2640_WARMUP_FRAME_COUNT; ++attempt) {
        camera_fb_t *frame = esp_camera_fb_get();
        if (frame == NULL) {
            ESP_LOGW(TAG, "OV2640 warm-up frame capture failed");
            continue;
        }
        esp_camera_fb_return(frame);
        ++discarded;
    }
    ESP_LOGI(TAG, "OV2640 AWB/AEC warm-up complete: discarded %d frames", discarded);
}

static void camera_preview_task(void *argument)
{
    (void)argument;
    warm_up_ov2640();

    while (true) {
        camera_fb_t *frame = esp_camera_fb_get();
        if (frame != NULL) {
            const esp_err_t ret = preview_display_draw(frame);
            esp_camera_fb_return(frame);
            if (ret != ESP_OK) {
                ESP_LOGW(TAG, "LCD update failed: %s", esp_err_to_name(ret));
            }
        } else {
            ESP_LOGW(TAG, "camera frame capture failed");
        }
    }
}

void camera_preview_start(void)
{
    ESP_ERROR_CHECK(init_shared_i2c_and_board());
    ESP_ERROR_CHECK(LCD_Init());
    ESP_ERROR_CHECK(panel_handle != NULL ? ESP_OK : ESP_FAIL);
    ESP_ERROR_CHECK(ch32_write(CH32_EXIO_PWM_REG, 204));
    ESP_ERROR_CHECK(preview_display_init(panel_handle, EXAMPLE_LCD_WIDTH, EXAMPLE_LCD_HEIGHT,
                                         true, lcd_wait_for_pending_transfer));
    if (preview_camera_init(SHARED_I2C_PORT, set_camera_power) != ESP_OK) {
        ESP_LOGE(TAG, "camera preview was not started");
        preview_display_deinit();
        return;
    }

    if (xTaskCreatePinnedToCore(camera_preview_task, "camera_preview", 8192,
                                NULL, 5, NULL, 1) != pdPASS) {
        ESP_LOGE(TAG, "cannot create camera preview task");
        preview_camera_deinit();
        preview_display_deinit();
    }
}
#endif
