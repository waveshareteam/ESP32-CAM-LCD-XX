#include "../../../../config.h"
#if CONFIG_LCD_MODULE_35
#include "Display_ST7796.h"

#include "../Board_IO.h"
#include "esp_check.h"
#include "esp_lcd_st7796.h"
#include "esp_lcd_panel_io.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "ST7796S";
static esp_lcd_panel_handle_t s_panel_handle;
static SemaphoreHandle_t s_flush_done;

/* Initialization sequence supplied for Waveshare's 3.5-inch ST7796S module. */
static const st7796_lcd_init_cmd_t waveshare_init_cmds[] = {
    {0xF0, (uint8_t[]){0xC3}, 1, 0},
    {0xF0, (uint8_t[]){0x96}, 1, 0},
    {0xB4, (uint8_t[]){0x01}, 1, 0},
    {0xB6, (uint8_t[]){0x80, 0x22, 0x3B}, 3, 0},
    {0xE8, (uint8_t[]){0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33}, 8, 0},
    {0xC1, (uint8_t[]){0x06}, 1, 0},
    {0xC2, (uint8_t[]){0xA7}, 1, 0},
    {0xC5, (uint8_t[]){0x18}, 1, 0},
    {0xE0, (uint8_t[]){0xF0, 0x09, 0x0B, 0x06, 0x04, 0x15, 0x2F, 0x54,
                       0x42, 0x3C, 0x17, 0x14, 0x18, 0x1B}, 14, 0},
    {0xE1, (uint8_t[]){0xE0, 0x09, 0x0B, 0x06, 0x04, 0x03, 0x2B, 0x43,
                       0x42, 0x3B, 0x16, 0x14, 0x17, 0x1B}, 14, 0},
    {0xF0, (uint8_t[]){0x3C}, 1, 0},
    {0xF0, (uint8_t[]){0x69}, 1, 0},
    {0x38, NULL, 0, 0},
};

static bool lcd_color_trans_done(esp_lcd_panel_io_handle_t panel_io,
                                 esp_lcd_panel_io_event_data_t *event_data,
                                 void *user_ctx)
{
    (void)panel_io;
    (void)event_data;
    (void)user_ctx;

    BaseType_t high_priority_task_woken = pdFALSE;
    xSemaphoreGiveFromISR(s_flush_done, &high_priority_task_woken);
    /* IDF 6.1 SPI panel IO ignores the callback's yield request. */
    if (high_priority_task_woken) {
        portYIELD_FROM_ISR();
    }
    return high_priority_task_woken == pdTRUE;
}

esp_err_t LCD_WaitForFlush(void)
{
    if (s_flush_done == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return xSemaphoreTake(s_flush_done, portMAX_DELAY) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

esp_lcd_panel_handle_t LCD_GetPanelHandle(void)
{
    return s_panel_handle;
}

static esp_err_t lcd_init(void)
{
    s_flush_done = xSemaphoreCreateBinary();
    ESP_RETURN_ON_FALSE(s_flush_done != NULL, ESP_ERR_NO_MEM, TAG,
                        "cannot create LCD flush semaphore");

    const spi_bus_config_t bus_config = {
        .sclk_io_num = LCD_GPIO_SCLK,
        .mosi_io_num = LCD_GPIO_MOSI,
        .miso_io_num = GPIO_NUM_NC,
        .quadwp_io_num = GPIO_NUM_NC,
        .quadhd_io_num = GPIO_NUM_NC,
        .max_transfer_sz = LCD_H_RES * LCD_V_RES * sizeof(uint16_t),
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(LCD_SPI_HOST, &bus_config, SPI_DMA_CH_AUTO),
                        TAG, "SPI bus initialization failed");

    const esp_lcd_panel_io_spi_config_t io_config = {
        .dc_gpio_num = LCD_GPIO_DC,
        .cs_gpio_num = LCD_GPIO_CS,
        .pclk_hz = LCD_PIXEL_CLK_HZ,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .spi_mode = LCD_SPI_MODE,
        .trans_queue_depth = LCD_TRANS_QUEUE_DEPTH,
        .on_color_trans_done = lcd_color_trans_done,
    };
    esp_lcd_panel_io_handle_t io_handle = NULL;
    ESP_RETURN_ON_ERROR(
        esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_SPI_HOST,
                                 &io_config, &io_handle),
        TAG, "LCD panel IO initialization failed");

    st7796_vendor_config_t vendor_config = {
        .init_cmds = waveshare_init_cmds,
        .init_cmds_size = sizeof(waveshare_init_cmds) / sizeof(waveshare_init_cmds[0]),
    };
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = LCD_GPIO_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,
        .bits_per_pixel = LCD_BITS_PER_PIXEL,
        .vendor_config = &vendor_config,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7796(io_handle, &panel_config, &s_panel_handle),
                        TAG, "ST7796S panel initialization failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_panel_handle), TAG, "LCD reset failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_panel_handle), TAG, "LCD init failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_swap_xy(s_panel_handle, true), TAG, "LCD axis swap failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_mirror(s_panel_handle, true, false), TAG, "LCD rotation failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_invert_color(s_panel_handle, true),
                        TAG, "LCD color inversion failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(s_panel_handle, true),
                        TAG, "LCD display enable failed");

    ESP_LOGI(TAG, "ST7796S initialized at %dx%d, SPI %d MHz",
             LCD_H_RES, LCD_V_RES, LCD_PIXEL_CLK_HZ / 1000000);
    return ESP_OK;
}

esp_err_t LCD_Init(void)
{
    ESP_RETURN_ON_ERROR(Board_IO_Init(), TAG, "board I/O initialization failed");
    ESP_RETURN_ON_ERROR(lcd_init(), TAG, "LCD initialization failed");
    /* PWM=204 is the value used by the verified unified 3.5-inch demo. */
    ESP_RETURN_ON_ERROR(Board_IO_Set_Backlight(80), TAG, "LCD backlight failed");
    return ESP_OK;
}
#endif
