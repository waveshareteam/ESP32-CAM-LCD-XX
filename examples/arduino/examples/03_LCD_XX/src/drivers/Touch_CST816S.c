#include "../../config.h"
#if CONFIG_LCD_MODULE_185
#include "Touch_CST816S.h"

#include <stdlib.h>
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define CST816S_DATA_REG 0x02
#define CST816S_ID_REG   0xA7
#define CST816T_ID       0xB5
#define CST816_DIS_AUTO_SLEEP 0xFE
#define RECOVERY_ERRORS 3

typedef struct {
    esp_lcd_touch_t base;
    i2c_master_dev_handle_t dev;
    touch185_recover_cb_t recover;
    void *context;
    bool disable_auto_sleep;
    unsigned errors;
    TickType_t failed_at;
    TickType_t backoff;
} touch185_t;

static const char *TAG = "Touch1.85";

static esp_err_t read_register(touch185_t *touch, uint8_t reg, uint8_t *data, size_t size)
{
    /* The IDF panel-IO I2C adapter uses -1 (infinite wait). A NACK while
     * the bus stays busy can then spin inside IDF and starve the watchdog.
     * Use the same repeated-START protocol with a finite transfer timeout. */
    return i2c_master_transmit_receive(touch->dev, &reg, 1, data, size,
                                       TOUCH185_I2C_TIMEOUT_MS);
}

static esp_err_t configure_polling(touch185_t *touch)
{
    if (!touch->disable_auto_sleep) {
        return ESP_OK;
    }
    /* TP_INT is behind CH32. Keep the CST816T responsive between touches. */
    const uint8_t command[] = {CST816_DIS_AUTO_SLEEP, 0x01};
    ESP_RETURN_ON_ERROR(i2c_master_transmit(touch->dev, command, sizeof(command),
                                            TOUCH185_I2C_TIMEOUT_MS), TAG, "Disable auto-sleep failed");
    uint8_t value;
    ESP_RETURN_ON_ERROR(read_register(touch, CST816_DIS_AUTO_SLEEP, &value, 1),
                        TAG, "Auto-sleep readback failed");
    ESP_RETURN_ON_FALSE(value == 0x01, ESP_ERR_INVALID_RESPONSE, TAG,
                        "Unexpected auto-sleep register: 0x%02X", value);
    ESP_LOGI(TAG, "CST816T auto-sleep disabled");
    return ESP_OK;
}

static esp_err_t read_data(esp_lcd_touch_handle_t tp)
{
    touch185_t *touch = (touch185_t *)tp;
    /* LVGL's port ignores read errors and still asks for coordinates. */
    portENTER_CRITICAL(&tp->data.lock);
    tp->data.points = 0;
    portEXIT_CRITICAL(&tp->data.lock);

    TickType_t now = xTaskGetTickCount();
    if (touch->backoff && (TickType_t)(now - touch->failed_at) < touch->backoff) {
        return ESP_OK;
    }

    uint8_t packet[5];
    esp_err_t ret = read_register(touch, CST816S_DATA_REG, packet, sizeof(packet));
    if (ret != ESP_OK) {
        touch->errors++;
        touch->backoff = pdMS_TO_TICKS(100);
        if (touch->errors == 1) {
            ESP_LOGW(TAG, "Touch read failed: %s; backing off", esp_err_to_name(ret));
        }
        if (touch->errors >= RECOVERY_ERRORS) {
            /* Recovery may yield while pulsing TP_RST; LCD_RST stays high. */
            esp_err_t recovery = touch->recover ? touch->recover(touch->context) : ESP_ERR_NOT_SUPPORTED;
            if (recovery == ESP_OK) {
                recovery = configure_polling(touch);
            }
            ESP_LOGW(TAG, "Touch recovery after %u errors: %s; retry in 1 s",
                     touch->errors, esp_err_to_name(recovery));
            touch->errors = 0;
            touch->backoff = pdMS_TO_TICKS(1000);
        }
        touch->failed_at = xTaskGetTickCount();
        return ret;
    }

    touch->errors = 0;
    touch->backoff = 0;
    /* CST816S: finger count, X high/low, Y high/low (one contact). */
    if ((packet[0] & 0x0F) != 1) {
        return ESP_OK;
    }
    uint16_t x = ((uint16_t)(packet[1] & 0x0F) << 8) | packet[2];
    uint16_t y = ((uint16_t)(packet[3] & 0x0F) << 8) | packet[4];
    if (x >= tp->config.x_max || y >= tp->config.y_max) {
        return ESP_OK;
    }
    portENTER_CRITICAL(&tp->data.lock);
    tp->data.coords[0].x = x;
    tp->data.coords[0].y = y;
    tp->data.coords[0].strength = 1;
    tp->data.points = 1;
    portEXIT_CRITICAL(&tp->data.lock);
    return ESP_OK;
}

static bool get_xy(esp_lcd_touch_handle_t tp, uint16_t *x, uint16_t *y,
                    uint16_t *strength, uint8_t *count, uint8_t max_count)
{
    if (!tp || !count) {
        return false;
    }
    *count = 0;
    if (!x || !y || !max_count) {
        return false;
    }
    portENTER_CRITICAL(&tp->data.lock);
    *count = tp->data.points;
    if (*count) {
        x[0] = tp->data.coords[0].x;
        y[0] = tp->data.coords[0].y;
        if (strength) {
            strength[0] = tp->data.coords[0].strength;
        }
    }
    tp->data.points = 0;
    portEXIT_CRITICAL(&tp->data.lock);
    return *count != 0;
}

static esp_err_t delete_touch(esp_lcd_touch_handle_t tp)
{
    free(tp);
    return ESP_OK;
}

esp_err_t touch185_new_cst816s(i2c_master_dev_handle_t dev,
                              const esp_lcd_touch_config_t *config,
                              touch185_recover_cb_t recover, void *context,
                              esp_lcd_touch_handle_t *out_touch)
{
    ESP_RETURN_ON_FALSE(out_touch, ESP_ERR_INVALID_ARG, TAG, "Missing output");
    *out_touch = NULL;
    ESP_RETURN_ON_FALSE(dev && config && config->x_max && config->y_max,
                        ESP_ERR_INVALID_ARG, TAG, "Invalid configuration");
    ESP_RETURN_ON_FALSE(config->rst_gpio_num == GPIO_NUM_NC && config->int_gpio_num == GPIO_NUM_NC,
                        ESP_ERR_NOT_SUPPORTED, TAG, "Use CH32 reset and polling");
    touch185_t *touch = calloc(1, sizeof(*touch));
    ESP_RETURN_ON_FALSE(touch, ESP_ERR_NO_MEM, TAG, "Touch allocation failed");
    touch->dev = dev;
    touch->recover = recover;
    touch->context = context;
#ifndef CONFIG_ESP_LCD_TOUCH_CST816S_DISABLE_READ_ID
    uint8_t id;
    esp_err_t ret = read_register(touch, CST816S_ID_REG, &id, 1);
    if (ret != ESP_OK) {
        free(touch);
        return ret;
    }
    ESP_LOGI(TAG, "CST816 ID: 0x%02X", id);
    touch->disable_auto_sleep = id == CST816T_ID;
    /* Leave the display usable if the touch controller needs another reset. */
    if (configure_polling(touch) != ESP_OK) {
        ESP_LOGW(TAG, "Continuing with default touch settings");
    }
#endif
    touch->base.config = *config;
    touch->base.read_data = read_data;
    touch->base.get_xy = get_xy;
    touch->base.del = delete_touch;
    touch->base.data.lock = (portMUX_TYPE)portMUX_INITIALIZER_UNLOCKED;
    *out_touch = &touch->base;
    return ESP_OK;
}
#endif
