#include "../../../../config.h"
#if CONFIG_LCD_MODULE_183
#include "Display_ST7789.h"

#include "../Board_IO.h"
#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "ST7789P";
static esp_lcd_panel_handle_t s_panel_handle;
static SemaphoreHandle_t s_flush_done;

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

    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = LCD_GPIO_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = LCD_BITS_PER_PIXEL,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7789(io_handle, &panel_config, &s_panel_handle),
                        TAG, "ST7789P panel initialization failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_panel_handle), TAG, "LCD reset failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_panel_handle), TAG, "LCD init failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_swap_xy(s_panel_handle, true), TAG, "LCD axis swap failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_mirror(s_panel_handle, true, false), TAG, "LCD rotation failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_invert_color(s_panel_handle, true),
                        TAG, "LCD color inversion failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(s_panel_handle, true),
                        TAG, "LCD display enable failed");

    ESP_LOGI(TAG, "ST7789P initialized at %dx%d, SPI clock %d MHz",
             LCD_H_RES, LCD_V_RES, LCD_PIXEL_CLK_HZ / 1000000);
    return ESP_OK;
}

esp_err_t LCD_Init(void)
{
    ESP_RETURN_ON_ERROR(Board_IO_Init(), TAG, "board I/O initialization failed");
    ESP_RETURN_ON_ERROR(lcd_init(), TAG, "LCD initialization failed");
    /* PWM=204 is the value used by the verified Unified 1.83-inch demo. */
    ESP_RETURN_ON_ERROR(Board_IO_Set_Backlight(80), TAG, "LCD backlight failed");
    return ESP_OK;
}
#endif
