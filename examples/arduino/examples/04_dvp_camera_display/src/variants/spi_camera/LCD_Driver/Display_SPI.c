#include "../../../../config.h"
#if CONFIG_LCD_MODULE_147 || CONFIG_LCD_MODULE_154 || CONFIG_LCD_MODULE_19 || CONFIG_LCD_MODULE_20 || CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
#include "Display_SPI.h"

#include "../Board_IO.h"
#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#if CONFIG_LCD_MODULE_147
#include "esp_lcd_jd9853.h"
#endif
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "spi_camera_lcd";
static esp_lcd_panel_handle_t s_panel_handle;
static SemaphoreHandle_t s_flush_done;

#if CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
/* ST7789T3 FRCTRL2, with 12 lines in each porch. Keep inversion bits unchanged. */
#if CONFIG_PREVIEW_28_PANEL_60HZ
#define LCD_28_FRCTRL2 0x0F  /* 49.0 us per scan line */
#else
#define LCD_28_FRCTRL2 0x1F  /* 74.6 us per scan line */
#endif
#endif

/* Power, porch, RAMCTRL and gamma tables copied from the corresponding
 * Unified_Touch_LCD_Module LCD drivers. V1/V2 share the 2.8-inch LCD. */
#if CONFIG_LCD_MODULE_20 || CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
static esp_err_t lcd_vendor_init(esp_lcd_panel_io_handle_t io)
{
    vTaskDelay(pdMS_TO_TICKS(20));
    static const struct {
        uint8_t cmd;
        uint8_t size;
        uint8_t data[14];
    } init_cmds[] = {
#if CONFIG_LCD_MODULE_20
        {0xB2, 5, {0x0C, 0x0C, 0x00, 0x33, 0x33}},
        {0xB7, 1, {0x35}},
        {0xBB, 1, {0x19}},
        {0xC0, 1, {0x2C}},
        {0xC2, 1, {0x01}},
        {0xC3, 1, {0x12}},
        {0xC4, 1, {0x20}},
        {0xC6, 1, {0x0F}},
        {0xD0, 2, {0xA4, 0xA1}},
        {0xE0, 14, {0xF0, 0x09, 0x13, 0x12, 0x12, 0x2B, 0x3C,
                    0x44, 0x4B, 0x1B, 0x18, 0x17, 0x1D, 0x21}},
        {0xE1, 14, {0xF0, 0x09, 0x13, 0x0C, 0x0D, 0x27, 0x3B,
                    0x44, 0x4D, 0x0B, 0x17, 0x17, 0x1D, 0x21}},
#else
        {0xB6, 2, {0x0A, 0x82}},
        {0xB0, 2, {0x00, 0xE0}},
        {0xB2, 5, {0x0C, 0x0C, 0x00, 0x33, 0x33}},
        {0xB7, 1, {0x35}},
        {0xBB, 1, {0x28}},
        {0xC0, 1, {0x2C}},
        {0xC2, 2, {0x01, 0xFF}},
        {0xC3, 1, {0x10}},
        {0xC4, 1, {0x20}},
        {0xC6, 1, {LCD_28_FRCTRL2}},
        {0xD0, 2, {0xA4, 0xA1}},
        {0xE0, 14, {0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x32,
                    0x44, 0x42, 0x06, 0x0E, 0x12, 0x14, 0x17}},
        {0xE1, 14, {0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x31,
                    0x54, 0x47, 0x0E, 0x1C, 0x17, 0x1B, 0x1E}},
#endif
    };
    for (size_t i = 0; i < sizeof(init_cmds) / sizeof(init_cmds[0]); ++i) {
        ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, init_cmds[i].cmd,
                                                     init_cmds[i].data, init_cmds[i].size),
                            TAG, "vendor initialization failed");
    }
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, 0x13, NULL, 0),
                        TAG, "LCD normal-display mode failed");
    vTaskDelay(pdMS_TO_TICKS(10));
    return ESP_OK;
}
#endif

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
        .data_endian = LCD_RGB_DATA_ENDIAN_BIG,
        .bits_per_pixel = LCD_BITS_PER_PIXEL,
    };
#if CONFIG_LCD_MODULE_147
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_jd9853(io_handle, &panel_config, &s_panel_handle),
                        TAG, "JD9853 panel initialization failed");
#else
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7789(io_handle, &panel_config, &s_panel_handle),
                        TAG, "ST7789 panel initialization failed");
#endif
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_panel_handle), TAG, "LCD reset failed");
#if !CONFIG_LCD_MODULE_147
    /* The base driver waits 20 ms after SWRESET; these modules need 120 ms. */
    vTaskDelay(pdMS_TO_TICKS(100));
#endif
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_panel_handle), TAG, "LCD init failed");
#if CONFIG_LCD_MODULE_20 || CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
    ESP_RETURN_ON_ERROR(lcd_vendor_init(io_handle), TAG, "LCD vendor init failed");
#endif
#if LCD_H_RES > LCD_V_RES
#if CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
    /* The preview producer transposes each frame so RAMWR follows native rows. */
    ESP_RETURN_ON_ERROR(esp_lcd_panel_swap_xy(s_panel_handle, false), TAG, "LCD native rows failed");
#else
    ESP_RETURN_ON_ERROR(esp_lcd_panel_swap_xy(s_panel_handle, true), TAG, "LCD axis swap failed");
#endif
    ESP_RETURN_ON_ERROR(esp_lcd_panel_mirror(s_panel_handle, true, false), TAG, "LCD rotation failed");
#endif
    ESP_RETURN_ON_ERROR(esp_lcd_panel_set_gap(s_panel_handle, LCD_X_GAP, LCD_Y_GAP),
                        TAG, "LCD RAM gap setup failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_invert_color(s_panel_handle, true),
                        TAG, "LCD color inversion failed");
#if CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
    ESP_LOGI(TAG, "ST7789 nominal scan %d Hz, FRCTRL2=0x%02X", LCD_28_FRCTRL2 == 0x1F ? 39 : 60,
             LCD_28_FRCTRL2);
    vTaskDelay(pdMS_TO_TICKS(120));
#endif
    /* The preview task enables the display after clearing GRAM and writing
     * its first camera frame. CH32 backlight remains off until then. */
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(s_panel_handle, false),
                        TAG, "LCD display disable failed");

    ESP_LOGI(TAG, "%s initialized, SPI %d MHz mode %d, RAM gap (%d,%d)",
             CONFIG_LCD_MODULE_NAME, LCD_PIXEL_CLK_HZ / 1000000, LCD_SPI_MODE,
             LCD_X_GAP, LCD_Y_GAP);
    return ESP_OK;
}

esp_err_t LCD_Init(void)
{
    ESP_RETURN_ON_ERROR(Board_IO_Init(), TAG, "board I/O initialization failed");
    ESP_RETURN_ON_ERROR(lcd_init(), TAG, "LCD initialization failed");
    return ESP_OK;
}
#endif
