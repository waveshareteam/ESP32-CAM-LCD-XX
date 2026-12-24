#include "../../config.h"
#if CONFIG_LCD_MODULE_147
/* AXS5106L protocol follows Waveshare's 1.47inch Touch LCD ESP-IDF demo. */
#include "esp_lcd_touch_axs5106.h"

#include <stdlib.h>
#include "esp_check.h"

typedef struct {
    esp_lcd_touch_t base;
    i2c_master_dev_handle_t dev;
} axs5106_touch_t;

static const char *TAG = "AXS5106L";

static esp_err_t axs5106_read(esp_lcd_touch_handle_t tp)
{
    axs5106_touch_t *touch = (axs5106_touch_t *)tp;
    const uint8_t reg = 0x01;
    uint8_t data[14];

    /* Also clear on I2C failure: LVGL's port reads coordinates even if the
     * read_data callback failed. A stale point must not remain pressed. */
    portENTER_CRITICAL(&tp->data.lock);
    tp->data.points = 0;
    portEXIT_CRITICAL(&tp->data.lock);

    /* The vendor uses separate transactions (STOP, not repeated START). */
    esp_err_t ret = i2c_master_transmit(touch->dev, &reg, sizeof(reg), 100);
    if (ret == ESP_OK) {
        ret = i2c_master_receive(touch->dev, data, sizeof(data), 100);
    }
    if (ret != ESP_OK) {
        ESP_LOGD(TAG, "Touch read failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Only one contact is needed for the existing swipe page. */
    if ((data[1] & 0x0F) == 0) {
        return ESP_OK;
    }
    uint16_t x = ((uint16_t)(data[2] & 0x0F) << 8) | data[3];
    uint16_t y = ((uint16_t)(data[4] & 0x0F) << 8) | data[5];
    /* Accept an inclusive endpoint reported by the controller, but reject
     * malformed coordinates instead of wrapping during software mirroring. */
    if (x > tp->config.x_max + 1 || y > tp->config.y_max + 1) {
        return ESP_OK;
    }
    if (x > tp->config.x_max) {
        x = tp->config.x_max;
    }
    if (y > tp->config.y_max) {
        y = tp->config.y_max;
    }

    portENTER_CRITICAL(&tp->data.lock);
    tp->data.coords[0].x = x;
    tp->data.coords[0].y = y;
    tp->data.coords[0].strength = 1;
    tp->data.points = 1;
    portEXIT_CRITICAL(&tp->data.lock);
    return ESP_OK;
}

static bool axs5106_get_xy(esp_lcd_touch_handle_t tp, uint16_t *x, uint16_t *y,
                          uint16_t *strength, uint8_t *point_num, uint8_t max_points)
{
    portENTER_CRITICAL(&tp->data.lock);
    *point_num = max_points > 0 ? tp->data.points : 0;
    if (*point_num) {
        x[0] = tp->data.coords[0].x;
        y[0] = tp->data.coords[0].y;
        if (strength) {
            strength[0] = tp->data.coords[0].strength;
        }
    }
    tp->data.points = 0;
    portEXIT_CRITICAL(&tp->data.lock);
    return *point_num > 0;
}

static esp_err_t axs5106_del(esp_lcd_touch_handle_t tp)
{
    free(tp);
    return ESP_OK;
}

esp_err_t esp_lcd_touch_new_i2c_axs5106(i2c_master_dev_handle_t dev,
                                      const esp_lcd_touch_config_t *config,
                                      esp_lcd_touch_handle_t *out_touch)
{
    ESP_RETURN_ON_FALSE(out_touch, ESP_ERR_INVALID_ARG, TAG, "Missing output");
    *out_touch = NULL;
    ESP_RETURN_ON_FALSE(dev && config, ESP_ERR_INVALID_ARG, TAG, "Invalid argument");
    ESP_RETURN_ON_FALSE(config->rst_gpio_num == GPIO_NUM_NC &&
                        config->int_gpio_num == GPIO_NUM_NC,
                        ESP_ERR_NOT_SUPPORTED, TAG, "Use CH32 reset and polling");

    axs5106_touch_t *touch = calloc(1, sizeof(*touch));
    ESP_RETURN_ON_FALSE(touch, ESP_ERR_NO_MEM, TAG, "Touch allocation failed");
    touch->dev = dev;
    touch->base.config = *config;
    touch->base.read_data = axs5106_read;
    touch->base.get_xy = axs5106_get_xy;
    touch->base.del = axs5106_del;
    touch->base.data.lock = (portMUX_TYPE)portMUX_INITIALIZER_UNLOCKED;
    *out_touch = &touch->base;
    return ESP_OK;
}
#endif
