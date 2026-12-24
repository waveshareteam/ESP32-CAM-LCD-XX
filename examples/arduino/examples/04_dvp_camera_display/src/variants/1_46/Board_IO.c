#include "../../../config.h"
#if CONFIG_LCD_MODULE_146
#include "Board_IO.h"

#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "Touch_Driver/Touch_SPD2010.h"

static const char *TAG = "board_io";

/* CH32V003 I2C firmware protocol. */
#define CH32_IO_ADDR          0x24
#define CH32_IO_MODE_REG      0x02
#define CH32_IO_OUTPUT_REG    0x03
#define CH32_IO_PWM_REG       0x05

#define CH32_EXIO_LCD_RST     0
#define CH32_EXIO_TP_RST      1
#define CH32_EXIO_CAMERA_PWDN 2
#define CH32_EXIO_BAT_ADC_EN  4

/* Keep the camera in standby until XCLK is running. */
static uint8_t s_output_state = BIT(CH32_EXIO_LCD_RST) | BIT(CH32_EXIO_TP_RST) | BIT(CH32_EXIO_CAMERA_PWDN);

static void board_io_write(uint8_t reg, uint8_t value)
{
    esp_err_t ret = I2C_Write(CH32_IO_ADDR, reg, &value, 1);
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

void Board_IO_Init(void)
{
    /* EXIO0: LCD reset, EXIO1: TP reset, EXIO2: camera PWDN, EXIO4: BAT ADC. */
    board_io_write(CH32_IO_MODE_REG, BIT(CH32_EXIO_LCD_RST) | BIT(CH32_EXIO_TP_RST) |
                                    BIT(CH32_EXIO_CAMERA_PWDN) | BIT(CH32_EXIO_BAT_ADC_EN));
    board_io_write(CH32_IO_OUTPUT_REG, s_output_state);
}

esp_err_t Board_IO_SetCameraPower(bool enabled)
{
    const uint8_t levels = enabled ? s_output_state & ~BIT(CH32_EXIO_CAMERA_PWDN)
                                   : s_output_state | BIT(CH32_EXIO_CAMERA_PWDN);
    esp_err_t ret = I2C_Write(CH32_IO_ADDR, CH32_IO_OUTPUT_REG, &levels, 1);
    if (ret == ESP_OK) s_output_state = levels;
    return ret;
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
