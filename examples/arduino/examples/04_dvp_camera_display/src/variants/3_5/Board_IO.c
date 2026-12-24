#include "../../../config.h"
#if CONFIG_LCD_MODULE_35
#include "Board_IO.h"

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define I2C_SCL_IO             GPIO_NUM_23
#define I2C_SDA_IO             GPIO_NUM_25
#define I2C_MASTER_FREQ_HZ     100000
#define I2C_MASTER_TIMEOUT_MS  1000
#define CH32_WRITE_RETRY_COUNT 10
#define CH32_RETRY_DELAY_MS    100
#define I2C_RECOVERY_CLOCKS    18

/* CH32V003 I/O-expander protocol used by ESP32-CAM-LCD-XX. */
#define CH32_IO_ADDR           0x24
#define CH32_IO_MODE_REG       0x02
#define CH32_IO_OUTPUT_REG     0x03
#define CH32_IO_PWM_REG        0x05

#define CH32_EXIO_LCD_RST      0
#define CH32_EXIO_TP_RST       1
#define CH32_EXIO_CAMERA_PWDN  2
#define CH32_EXIO_BAT_ADC_EN   4

/* EXIO5 is TP_INT (input); the other CH32 pins must remain outputs. */
#define CH32_IO_DIRECTION_MASK 0xDF
#define CH32_IO_RESET_ASSERTED 0xFC
#define CH32_IO_RESET_RELEASED 0xFF

static const char *TAG = "board_io";
static i2c_master_bus_handle_t s_i2c_bus;
static i2c_master_dev_handle_t s_ch32_device;

/* LCD/TP reset are active-low. Camera PWDN is active-high. */
static uint8_t s_output_state = CH32_IO_RESET_RELEASED;

static void board_io_recover_i2c_lines(void)
{
    const gpio_config_t config = {
        .pin_bit_mask = BIT64(I2C_SDA_IO) | BIT64(I2C_SCL_IO),
        .mode = GPIO_MODE_INPUT_OUTPUT_OD,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&config));

    gpio_set_level(I2C_SDA_IO, 1);
    gpio_set_level(I2C_SCL_IO, 1);
    esp_rom_delay_us(20);
    const int initial_sda = gpio_get_level(I2C_SDA_IO);
    const int initial_scl = gpio_get_level(I2C_SCL_IO);

    if (!initial_sda || !initial_scl) {
        for (int clock = 0; clock < I2C_RECOVERY_CLOCKS; ++clock) {
            gpio_set_level(I2C_SCL_IO, 0);
            esp_rom_delay_us(20);
            gpio_set_level(I2C_SCL_IO, 1);
            esp_rom_delay_us(20);
            if (gpio_get_level(I2C_SDA_IO) && gpio_get_level(I2C_SCL_IO)) {
                break;
            }
        }

        /* Generate a STOP condition after releasing a partially transferred byte. */
        gpio_set_level(I2C_SDA_IO, 0);
        esp_rom_delay_us(20);
        gpio_set_level(I2C_SCL_IO, 1);
        esp_rom_delay_us(20);
        gpio_set_level(I2C_SDA_IO, 1);
        esp_rom_delay_us(20);
    }

    ESP_LOGI(TAG, "I2C line recovery: SDA %d->%d, SCL %d->%d",
             initial_sda, gpio_get_level(I2C_SDA_IO),
             initial_scl, gpio_get_level(I2C_SCL_IO));
}

static esp_err_t board_io_write(uint8_t reg, uint8_t value)
{
    const uint8_t data[] = {reg, value};
    return i2c_master_transmit(s_ch32_device, data, sizeof(data), I2C_MASTER_TIMEOUT_MS);
}

static esp_err_t board_io_write_retry(uint8_t reg, uint8_t value)
{
    esp_err_t ret = ESP_FAIL;
    for (int attempt = 1; attempt <= CH32_WRITE_RETRY_COUNT; ++attempt) {
        ret = board_io_write(reg, value);
        if (ret == ESP_OK) {
            return ESP_OK;
        }

        ESP_LOGW(TAG, "CH32 write reg 0x%02X failed (%d/%d): %s",
                 reg, attempt, CH32_WRITE_RETRY_COUNT, esp_err_to_name(ret));
        esp_err_t reset_ret = i2c_master_bus_reset(s_i2c_bus);
        if (reset_ret != ESP_OK) {
            ESP_LOGW(TAG, "I2C bus reset failed: %s", esp_err_to_name(reset_ret));
        }
        vTaskDelay(pdMS_TO_TICKS(CH32_RETRY_DELAY_MS));
    }
    return ret;
}

static esp_err_t board_io_set_level(uint8_t pin, bool high)
{
    if (high) {
        s_output_state |= BIT(pin);
    } else {
        s_output_state &= (uint8_t)~BIT(pin);
    }
    return board_io_write_retry(CH32_IO_OUTPUT_REG, s_output_state);
}

esp_err_t I2C_Init(void)
{
    board_io_recover_i2c_lines();

    const i2c_master_bus_config_t config = {
        .i2c_port = I2C_MASTER_NUM,
        .sda_io_num = I2C_SDA_IO,
        .scl_io_num = I2C_SCL_IO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&config, &s_i2c_bus), TAG,
                        "create shared I2C bus failed");
    ESP_LOGI(TAG, "I2C0 initialized at %d Hz on SDA GPIO%d, SCL GPIO%d",
             I2C_MASTER_FREQ_HZ, I2C_SDA_IO, I2C_SCL_IO);
    return ESP_OK;
}

esp_err_t Board_IO_Init(void)
{
    const i2c_device_config_t device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CH32_IO_ADDR,
        .scl_speed_hz = I2C_MASTER_FREQ_HZ,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(s_i2c_bus, &device_config, &s_ch32_device),
                        TAG, "add CH32 I2C device failed");

    ESP_RETURN_ON_ERROR(board_io_write_retry(CH32_IO_MODE_REG, CH32_IO_DIRECTION_MASK),
                        TAG, "CH32 did not respond at I2C address 0x24");

    /* Reset the LCD and touch controller before panel initialization. */
    ESP_RETURN_ON_ERROR(board_io_write_retry(CH32_IO_OUTPUT_REG, CH32_IO_RESET_ASSERTED),
                        TAG, "assert LCD/touch reset failed");
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_RETURN_ON_ERROR(board_io_write_retry(CH32_IO_OUTPUT_REG, CH32_IO_RESET_RELEASED),
                        TAG, "release LCD/touch reset failed");
    vTaskDelay(pdMS_TO_TICKS(250));

    /* Leave LCD_RST and TP_RST released after the startup sequence. */
    s_output_state = CH32_IO_RESET_RELEASED;
    ESP_LOGI(TAG, "CH32 initialized: direction=0x%02X, output=0x%02X",
             CH32_IO_DIRECTION_MASK, s_output_state);
    return ESP_OK;
}

esp_err_t Board_IO_LCD_Reset(void)
{
    ESP_RETURN_ON_ERROR(board_io_set_level(CH32_EXIO_LCD_RST, false), TAG,
                        "assert LCD reset failed");
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_RETURN_ON_ERROR(board_io_set_level(CH32_EXIO_LCD_RST, true), TAG,
                        "release LCD reset failed");
    vTaskDelay(pdMS_TO_TICKS(120));
    return ESP_OK;
}

esp_err_t Board_IO_Set_Backlight(uint8_t percent)
{
    if (percent > 100) {
        percent = 100;
    }
    const uint8_t duty = (uint8_t)((percent * 255U) / 100U);
    ESP_RETURN_ON_ERROR(board_io_write_retry(CH32_IO_PWM_REG, duty), TAG,
                        "set CH32 backlight PWM failed");
    ESP_LOGI(TAG, "CH32 backlight set to %u%% (PWM=%u)", percent, duty);
    return ESP_OK;
}

esp_err_t Board_IO_SetCameraPower(bool enabled)
{
    s_output_state &= (uint8_t)~BIT(CH32_EXIO_BAT_ADC_EN);
    ESP_RETURN_ON_ERROR(board_io_write_retry(CH32_IO_MODE_REG, CH32_IO_DIRECTION_MASK),
                        TAG, "restore CH32 direction failed");
    return board_io_set_level(CH32_EXIO_CAMERA_PWDN, !enabled);
}
#endif
