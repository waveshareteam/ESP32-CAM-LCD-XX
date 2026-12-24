#include "../../config.h"
#if CONFIG_LCD_MODULE_146
#include "Board_IO.h"

#include "esp_bit_defs.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "../drivers/Touch_SPD2010.h"

static const char *TAG = "board_io";

/* CH32V003 I2C firmware protocol. */
#define CH32_IO_ADDR          0x24
#define CH32_IO_MODE_REG      0x02
#define CH32_IO_OUTPUT_REG    0x03
#define CH32_IO_PWM_REG       0x05

#define CH32_EXIO_LCD_RST     0
#define CH32_EXIO_TP_RST      1

static uint8_t s_output_state = 0xFF;
static i2c_master_dev_handle_t s_ch32;

static void board_io_write(uint8_t reg, uint8_t value)
{
    const uint8_t data[] = {reg, value};
    esp_err_t ret = i2c_master_transmit(s_ch32, data, sizeof(data), I2C_MASTER_TIMEOUT_MS);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "CH32 register 0x%02X write failed: %s", reg, esp_err_to_name(ret));
    }
}

static void board_io_set_level(uint8_t pin, bool high)
{
    if (high) {
        s_output_state |= BIT(pin);
    } else {
        s_output_state &= (uint8_t)~BIT(pin);
    }
    board_io_write(CH32_IO_OUTPUT_REG, s_output_state);
}

void Board_IO_Init(i2c_master_bus_handle_t bus)
{
    const i2c_device_config_t config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CH32_IO_ADDR,
        .scl_speed_hz = I2C_MASTER_FREQ_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &config, &s_ch32));

    /* EXIO0 drives LCD_RST and EXIO1 drives TP_RST; both are outputs. */
    board_io_write(CH32_IO_MODE_REG, BIT(CH32_EXIO_LCD_RST) | BIT(CH32_EXIO_TP_RST));
    board_io_write(CH32_IO_OUTPUT_REG, s_output_state);
}

void Board_IO_LCD_Reset(void)
{
    board_io_set_level(CH32_EXIO_LCD_RST, false);
    vTaskDelay(pdMS_TO_TICKS(10));
    board_io_set_level(CH32_EXIO_LCD_RST, true);
    vTaskDelay(pdMS_TO_TICKS(120));
}

void Board_IO_Set_Backlight(uint8_t percent)
{
    if (percent > 100) {
        percent = 100;
    }
    board_io_write(CH32_IO_PWM_REG, (uint8_t)((percent * 255U) / 100U));
}
#endif
