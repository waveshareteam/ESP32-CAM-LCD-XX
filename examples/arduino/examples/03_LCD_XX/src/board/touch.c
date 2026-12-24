#include "../../config.h"
#if !CONFIG_LCD_MODULE_146
#include "board.h"
#include "touch.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#if CONFIG_LCD_MODULE_147
#include "../drivers/esp_lcd_touch_axs5106.h"
#elif CONFIG_LCD_MODULE_185
#include "../drivers/Touch_CST816S.h"
#elif CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
#include "../drivers/esp_lcd_touch_2_8.h"
#elif CONFIG_LCD_MODULE_35
#include "esp_lcd_touch_ft5x06.h"
#else
#include "esp_lcd_touch_cst816s.h"
#endif

#define TOUCH_SDA GPIO_NUM_25
#define TOUCH_SCL GPIO_NUM_23
#define CH32_DIRECTION 0x02
#define CH32_OUTPUT 0x03
#define CH32_PWM 0x05

#if CONFIG_LCD_MODULE_185 || CONFIG_LCD_MODULE_19 || CONFIG_LCD_MODULE_28
#define BUS_HZ 100000
#else
#define BUS_HZ 400000
#endif
#if CONFIG_LCD_MODULE_185
#define CH32_TIMEOUT_MS TOUCH185_I2C_TIMEOUT_MS
#else
#define CH32_TIMEOUT_MS 100
#endif

#if CONFIG_LCD_MODULE_147 || CONFIG_LCD_MODULE_183 || CONFIG_LCD_MODULE_35
#define RESET_MS 20
#define BOOT_MS 250
#elif CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
#define RESET_MS 200
#define BOOT_MS 500
#else
#define RESET_MS 200
#define BOOT_MS 300
#endif

static const char *TAG = "I2C";
static i2c_master_dev_handle_t ch32;

static esp_err_t write_ch32(uint8_t reg, uint8_t value)
{
    const uint8_t data[] = {reg, value};
    return i2c_master_transmit(ch32, data, sizeof(data), CH32_TIMEOUT_MS);
}

esp_err_t Board_SetBacklight(uint8_t percent)
{
    if (!ch32) {
        return ESP_ERR_INVALID_STATE;
    }
    if (percent > 100) {
        percent = 100;
    }
    uint8_t duty = percent * UINT8_MAX / 100;
#if CONFIG_LCD_MODULE_19
    duty = UINT8_MAX - duty; /* Active-low backlight */
#endif
    ESP_RETURN_ON_ERROR(write_ch32(CH32_PWM, duty), TAG, "CH32 backlight failed");
    ESP_LOGI(TAG, "CH32 backlight set to %u%% (PWM=%u)", percent, duty);
    return ESP_OK;
}

static esp_err_t add_device(i2c_master_bus_handle_t bus, uint8_t address, i2c_master_dev_handle_t *dev)
{
    const i2c_device_config_t device = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = address,
        .scl_speed_hz = BUS_HZ,
    };
    return i2c_master_bus_add_device(bus, &device, dev);
}

#if CONFIG_LCD_MODULE_185 || CONFIG_LCD_MODULE_28
static esp_err_t recover_touch(void *context)
{
    ESP_LOGW(TAG, "Touch bus recovery: SDA=%d, SCL=%d",
             gpio_get_level(TOUCH_SDA), gpio_get_level(TOUCH_SCL));
    ESP_RETURN_ON_ERROR(i2c_master_bus_reset(context), TAG, "Bus reset failed");
    /* Pulse only TP_RST and attempt release even if the first write failed. */
    esp_err_t ret = write_ch32(CH32_OUTPUT, 0xFD);
    vTaskDelay(pdMS_TO_TICKS(RESET_MS));
    esp_err_t release = write_ch32(CH32_OUTPUT, 0xFF);
    vTaskDelay(pdMS_TO_TICKS(BOOT_MS));
    return ret != ESP_OK ? ret : release;
}
#endif

#if CONFIG_LCD_MODULE_28
static bool cst328_communication_failed(esp_err_t err)
{
    return err == ESP_ERR_TIMEOUT || err == ESP_ERR_INVALID_RESPONSE || err == ESP_ERR_NOT_FOUND;
}
#endif

#if CONFIG_LCD_MODULE_19 && CONFIG_LCD_MODE_WIDGETS
static void filter_touch_19(esp_lcd_touch_handle_t tp, uint16_t *x, uint16_t *y,
                            uint16_t *strength, uint8_t *count, uint8_t max_count)
{
    /* CST816 reports one contact. Treat out-of-panel samples as releases. */
    if (*count && (x[0] >= tp->config.x_max || y[0] >= tp->config.y_max)) {
        *count = 0;
    }
}
#endif

static esp_err_t attach_touch(i2c_master_bus_handle_t bus, esp_lcd_touch_handle_t *touch)
{
    const esp_lcd_touch_config_t cfg = {
#if CONFIG_LCD_MODULE_147 || CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
        .x_max = LCD_H_RES - 1,
        .y_max = LCD_V_RES - 1,
#else
        .x_max = LCD_H_RES,
        .y_max = LCD_V_RES,
#endif
#if CONFIG_LCD_MODULE_147
        .flags.mirror_x = true,
#elif CONFIG_LCD_MODULE_19 && CONFIG_LCD_MODE_WIDGETS
        .process_coordinates = filter_touch_19,
#endif
        .rst_gpio_num = GPIO_NUM_NC,
        .int_gpio_num = GPIO_NUM_NC,
    };
#if CONFIG_LCD_MODULE_147 || CONFIG_LCD_MODULE_185 || CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
    i2c_master_dev_handle_t dev;
#if CONFIG_LCD_MODULE_147
    const uint8_t address = ESP_LCD_TOUCH_AXS5106_ADDRESS;
#elif CONFIG_LCD_MODULE_185
    const uint8_t address = 0x15;
#elif CONFIG_LCD_MODULE_28_V2
    const uint8_t address = TOUCH_2_8_CST3530_ADDRESS;
    ESP_RETURN_ON_ERROR(i2c_master_probe(bus, address, 100), TAG, "2.8-inch touch not found");
#else
    /* CST328 initialization already checks the 0xCACA signature. */
    const uint8_t address = TOUCH_2_8_CST328_ADDRESS;
#endif
    ESP_RETURN_ON_ERROR(add_device(bus, address, &dev), TAG, "Touch device creation failed");
#if CONFIG_LCD_MODULE_147
    esp_err_t ret = esp_lcd_touch_new_i2c_axs5106(dev, &cfg, touch);
#elif CONFIG_LCD_MODULE_185
    esp_err_t ret = touch185_new_cst816s(dev, &cfg, recover_touch, bus, touch);
#elif CONFIG_LCD_MODULE_28
    esp_err_t ret;
    for (unsigned attempt = 1; attempt <= 3; ++attempt) {
        ret = esp_lcd_touch_new_2_8(dev, false, &cfg, touch);
        if (!cst328_communication_failed(ret)) {
            break;
        }
        ESP_LOGW(TAG, "CST328 at 0x%02X attempt %u/3 failed: %s (SDA=%d SCL=%d)",
                 address, attempt, esp_err_to_name(ret), gpio_get_level(TOUCH_SDA), gpio_get_level(TOUCH_SCL));
        if (attempt == 1) {
            vTaskDelay(pdMS_TO_TICKS(50));
        } else if (attempt == 2 && recover_touch(bus) != ESP_OK) {
            ESP_LOGW(TAG, "CST328 reset failed, retrying communication");
        }
    }
#else
    esp_err_t ret = esp_lcd_touch_new_2_8(dev, true, &cfg, touch);
#endif
    if (ret != ESP_OK) {
        i2c_master_bus_rm_device(dev);
#if CONFIG_LCD_MODULE_28
        if (cst328_communication_failed(ret)) {
            ESP_LOGW(TAG, "CST328 unavailable, starting display without touch");
            *touch = NULL;
            return ESP_OK;
        }
#endif
    }
    return ret;
#else
    esp_lcd_panel_io_handle_t io;
#if CONFIG_LCD_MODULE_35
    const esp_lcd_panel_io_i2c_config_t io_cfg = ESP_LCD_TOUCH_IO_I2C_FT5x06_CONFIG();
#else
    const esp_lcd_panel_io_i2c_config_t io_cfg = {
        .dev_addr = ESP_LCD_TOUCH_IO_I2C_CST816S_ADDRESS,
        .control_phase_bytes = 1,
        .lcd_cmd_bits = 8,
        .flags.disable_control_phase = 1,
        .scl_speed_hz = BUS_HZ,
    };
#endif
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(bus, &io_cfg, &io), TAG, "Touch IO failed");
#if CONFIG_LCD_MODULE_35
    return esp_lcd_touch_new_i2c_ft5x06(io, &cfg, touch);
#else
    return esp_lcd_touch_new_i2c_cst816s(io, &cfg, touch);
#endif
#endif
}

esp_err_t board_touch_init(esp_lcd_touch_handle_t *touch)
{
    const i2c_master_bus_config_t cfg = {
        .i2c_port = 0,
        .sda_io_num = TOUCH_SDA,
        .scl_io_num = TOUCH_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&cfg, &bus), TAG, "I2C initialization failed");
    ESP_RETURN_ON_ERROR(add_device(bus, 0x24, &ch32), TAG, "CH32 initialization failed");
#if LCD_DEFER_ON_UNTIL_FIRST_FRAME
    /* CH32 retains its duty cycle across an ESP32 reset. */
    ESP_RETURN_ON_ERROR(Board_SetBacklight(0), TAG, "Backlight disable failed");
#endif
    /* EXIO5 stays an input for TP_INT. EXIO0 and EXIO1 release LCD_RST and TP_RST. */
    ESP_RETURN_ON_ERROR(write_ch32(CH32_DIRECTION, 0xDF), TAG, "CH32 direction failed");
    ESP_RETURN_ON_ERROR(write_ch32(CH32_OUTPUT, 0xFC), TAG, "Reset failed");
    vTaskDelay(pdMS_TO_TICKS(RESET_MS));
    ESP_RETURN_ON_ERROR(write_ch32(CH32_OUTPUT, 0xFF), TAG, "Reset release failed");
    vTaskDelay(pdMS_TO_TICKS(BOOT_MS));
    return attach_touch(bus, touch);
}
#endif
