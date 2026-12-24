#include "../../config.h"
#if CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
/* Protocols follow Waveshare's 2.8-inch V1/V2 ESP32S3 touch demos. */
#include "esp_lcd_touch_2_8.h"

#include <stdlib.h>
#include "esp_check.h"

typedef struct {
    esp_lcd_touch_t base;
    i2c_master_dev_handle_t dev;
    bool cst3530;
} touch_2_8_t;

static const char *TAG = "Touch2.8";

static size_t address_bytes(touch_2_8_t *touch, uint32_t reg, uint8_t *bytes)
{
    size_t size = touch->cst3530 ? 4 : 2;
    for (size_t i = 0; i < size; i++) {
        bytes[i] = reg >> (8 * (size - 1 - i));
    }
    return size;
}

static esp_err_t touch_read(touch_2_8_t *touch, uint32_t reg, uint8_t *data, size_t size)
{
    uint8_t bytes[4];
    size_t addr_size = address_bytes(touch, reg, bytes);
    if (touch->cst3530) {
        /* CST3530 vendor read uses a repeated START. */
        return i2c_master_transmit_receive(touch->dev, bytes, addr_size, data, size, 100);
    }
    /* CST328 vendor read puts a STOP between address and data. */
    esp_err_t ret = i2c_master_transmit(touch->dev, bytes, addr_size, 100);
    if (ret == ESP_OK) {
        ret = i2c_master_receive(touch->dev, data, size, 100);
    }
    return ret;
}

static esp_err_t touch_command(touch_2_8_t *touch, uint32_t reg)
{
    uint8_t bytes[4];
    size_t size = address_bytes(touch, reg, bytes);
    return i2c_master_transmit(touch->dev, bytes, size, 100);
}

static esp_err_t acknowledge(touch_2_8_t *touch)
{
    if (touch->cst3530) {
        return touch_command(touch, 0xD00002AB);
    }
    const uint8_t clear[] = {0xD0, 0x05, 0x00};
    return i2c_master_transmit(touch->dev, clear, sizeof(clear), 100);
}

static esp_err_t read_point(touch_2_8_t *touch, uint16_t *x, uint16_t *y,
                             uint16_t *strength, bool *pressed)
{
    *pressed = false;
    uint8_t data[29];
    if (touch->cst3530) {
        esp_err_t ret = touch_read(touch, 0xD0070000, data, 9);
        if (ret != ESP_OK) {
            return ret;
        }
        uint8_t count = data[3] & 0x0F;
        if (count == 0 || count > 5 || (data[8] & 0xF0) == 0) {
            return acknowledge(touch);
        }
        if (count > 1) {
            ret = touch_read(touch, 0xD0070900, data + 9, (count - 1) * 5);
        }
        esp_err_t ack = acknowledge(touch);
        if (ret != ESP_OK || ack != ESP_OK) {
            return ret != ESP_OK ? ret : ack;
        }
        *x = ((uint16_t)(data[7] & 0x0F) << 8) | data[4];
        *y = ((uint16_t)(data[7] & 0xF0) << 4) | data[5];
        *strength = data[6];
    } else {
        uint8_t count;
        esp_err_t ret = touch_read(touch, 0xD005, &count, 1);
        if (ret != ESP_OK) {
            return ret;
        }
        count &= 0x0F;
        if (count == 0 || count > 5) {
            return acknowledge(touch);
        }
        /* Read the full vendor packet, but publish only its first contact. */
        ret = touch_read(touch, 0xD000, data, 27);
        esp_err_t ack = acknowledge(touch);
        if (ret != ESP_OK || ack != ESP_OK) {
            return ret != ESP_OK ? ret : ack;
        }
        *x = ((uint16_t)data[1] << 4) | ((data[3] & 0xF0) >> 4);
        *y = ((uint16_t)data[2] << 4) | (data[3] & 0x0F);
        *strength = data[4];
    }
    *pressed = true;
    return ESP_OK;
}

static esp_err_t read_data(esp_lcd_touch_handle_t tp)
{
    touch_2_8_t *touch = (touch_2_8_t *)tp;
    portENTER_CRITICAL(&tp->data.lock);
    tp->data.points = 0;
    portEXIT_CRITICAL(&tp->data.lock);

    uint16_t x = 0, y = 0, strength = 0;
    bool pressed;
    esp_err_t ret = read_point(touch, &x, &y, &strength, &pressed);
    if (ret != ESP_OK) {
        ESP_LOGD(TAG, "Touch read failed: %s", esp_err_to_name(ret));
        return ret;
    }
    if (!pressed || x > tp->config.x_max || y > tp->config.y_max) {
        return ESP_OK;
    }
    portENTER_CRITICAL(&tp->data.lock);
    tp->data.coords[0].x = x;
    tp->data.coords[0].y = y;
    tp->data.coords[0].strength = strength;
    tp->data.points = 1;
    portEXIT_CRITICAL(&tp->data.lock);
    return ESP_OK;
}

static bool get_xy(esp_lcd_touch_handle_t tp, uint16_t *x, uint16_t *y,
                    uint16_t *strength, uint8_t *count, uint8_t max_count)
{
    portENTER_CRITICAL(&tp->data.lock);
    *count = max_count ? tp->data.points : 0;
    if (*count) {
        x[0] = tp->data.coords[0].x;
        y[0] = tp->data.coords[0].y;
        if (strength) {
            strength[0] = tp->data.coords[0].strength;
        }
    }
    tp->data.points = 0;
    portEXIT_CRITICAL(&tp->data.lock);
    return *count > 0;
}

static esp_err_t delete_touch(esp_lcd_touch_handle_t tp)
{
    free(tp);
    return ESP_OK;
}

esp_err_t esp_lcd_touch_new_2_8(i2c_master_dev_handle_t dev, bool cst3530,
                               const esp_lcd_touch_config_t *config,
                               esp_lcd_touch_handle_t *out_touch)
{
    ESP_RETURN_ON_FALSE(out_touch, ESP_ERR_INVALID_ARG, TAG, "Missing output");
    *out_touch = NULL;
    ESP_RETURN_ON_FALSE(dev && config, ESP_ERR_INVALID_ARG, TAG, "Invalid argument");
    ESP_RETURN_ON_FALSE(config->rst_gpio_num == GPIO_NUM_NC &&
                        config->int_gpio_num == GPIO_NUM_NC,
                        ESP_ERR_NOT_SUPPORTED, TAG, "Use CH32 reset and polling");
    touch_2_8_t *touch = calloc(1, sizeof(*touch));
    ESP_RETURN_ON_FALSE(touch, ESP_ERR_NO_MEM, TAG, "Touch allocation failed");
    touch->dev = dev;
    touch->cst3530 = cst3530;
    if (!cst3530) {
        /* Enter debug mode, verify CST328, and always attempt normal mode. */
        uint8_t info[24];
        esp_err_t ret = touch_command(touch, 0xD101);
        if (ret == ESP_OK) {
            ret = touch_read(touch, 0xD1F4, info, sizeof(info));
        }
        esp_err_t restore = touch_command(touch, 0xD109);
        if (ret == ESP_OK && restore != ESP_OK) {
            ret = restore;
        }
        if (ret == ESP_OK && (info[10] != 0xCA || info[11] != 0xCA)) {
            ESP_LOGW(TAG, "Unexpected CST328 signature: %02X %02X (expected CA CA)", info[10], info[11]);
            ret = ESP_ERR_INVALID_RESPONSE;
        }
        if (ret != ESP_OK) {
            free(touch);
            return ret;
        }
    }
    touch->base.config = *config;
    touch->base.read_data = read_data;
    touch->base.get_xy = get_xy;
    touch->base.del = delete_touch;
    touch->base.data.lock = (portMUX_TYPE)portMUX_INITIALIZER_UNLOCKED;
    *out_touch = &touch->base;
    ESP_LOGI(TAG, "%s initialized", cst3530 ? "CST3530" : "CST328");
    return ESP_OK;
}
#endif
