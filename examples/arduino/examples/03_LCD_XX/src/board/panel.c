#include "../../config.h"
#include "board.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#if CONFIG_LCD_MODULE_146
#include "../drivers/esp_lcd_spd2010.h"
#elif CONFIG_LCD_MODULE_185
#include "../drivers/esp_lcd_st77916.h"
#include "st77916_init.h"
#elif CONFIG_LCD_MODULE_147
#include "../drivers/esp_lcd_jd9853.h"
#elif CONFIG_LCD_MODULE_35
#include "esp_lcd_st7796.h"
#include "st7796_init.h"
#endif

#if CONFIG_LCD_MODULE_20 || CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
typedef struct {
    uint8_t cmd;
    uint8_t size;
    uint8_t data[14];
} st7789_cmd_t;

#if CONFIG_LCD_MODULE_20
#include "st7789_20_init.h"
#else
#include "st7789_28_init.h"
#endif

static void st7789_power_and_gamma(esp_lcd_panel_io_handle_t io)
{
    vTaskDelay(pdMS_TO_TICKS(20));
    for (size_t i = 0; i < sizeof(init_cmds) / sizeof(init_cmds[0]); ++i) {
        const st7789_cmd_t *cmd = &init_cmds[i];
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(io, cmd->cmd, cmd->data, cmd->size));
    }
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(io, 0x13, NULL, 0));
    vTaskDelay(pdMS_TO_TICKS(10));
}
#endif

static void install_panel(lcd_panel_t *lcd)
{
    esp_lcd_panel_dev_config_t config = {
        .reset_gpio_num = GPIO_NUM_NC, /* CH32 EXIO0 */
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
#if CONFIG_LCD_MODULE_146
    spd2010_vendor_config_t vendor = {.flags.use_qspi_interface = 1};
    config.vendor_config = &vendor;
    ESP_ERROR_CHECK(esp_lcd_new_panel_spd2010(lcd->io, &config, &lcd->panel));
#elif CONFIG_LCD_MODULE_185
    /* The board cannot read a reliable panel ID. Always use the module table. */
    st77916_vendor_config_t vendor = {
        .init_cmds = vendor_specific_init_new,
        .init_cmds_size = sizeof(vendor_specific_init_new) / sizeof(vendor_specific_init_new[0]),
        .flags.use_qspi_interface = 1,
    };
    config.vendor_config = &vendor;
    ESP_ERROR_CHECK(esp_lcd_new_panel_st77916(lcd->io, &config, &lcd->panel));
#elif CONFIG_LCD_MODULE_35
    st7796_vendor_config_t vendor = {
        .init_cmds = waveshare_init_cmds,
        .init_cmds_size = sizeof(waveshare_init_cmds) / sizeof(waveshare_init_cmds[0]),
    };
    config.vendor_config = &vendor;
    config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR;
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7796(lcd->io, &config, &lcd->panel));
#elif CONFIG_LCD_MODULE_147
    ESP_ERROR_CHECK(esp_lcd_new_panel_jd9853(lcd->io, &config, &lcd->panel));
#else
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(lcd->io, &config, &lcd->panel));
#endif
}

void panel_init(lcd_panel_t *lcd, esp_lcd_panel_io_color_trans_done_cb_t done, void *context)
{
    const spi_bus_config_t bus = {
        .sclk_io_num = GPIO_NUM_14,
        .data0_io_num = GPIO_NUM_13,
        .max_transfer_sz = LCD_H_RES * LCD_BUFFER_LINES * sizeof(uint16_t),
#if CONFIG_LCD_MODULE_146 || CONFIG_LCD_MODULE_185
        .data1_io_num = GPIO_NUM_4,
        .data2_io_num = GPIO_NUM_33,
        .data3_io_num = GPIO_NUM_27,
        .data4_io_num = -1, .data5_io_num = -1, .data6_io_num = -1, .data7_io_num = -1,
        .flags = SPICOMMON_BUSFLAG_MASTER,
#else
        .data1_io_num = GPIO_NUM_NC,
        .data2_io_num = GPIO_NUM_NC,
        .data3_io_num = GPIO_NUM_NC,
#endif
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
    const esp_lcd_panel_io_spi_config_t io = {
        .cs_gpio_num = GPIO_NUM_15,
        .lcd_param_bits = 8,
        .trans_queue_depth = 10,
        .on_color_trans_done = done,
        .user_ctx = context,
#if CONFIG_LCD_MODULE_146 || CONFIG_LCD_MODULE_185
        .dc_gpio_num = GPIO_NUM_NC,
        .pclk_hz = 80000000,
        .lcd_cmd_bits = 32,
        .flags.quad_mode = 1,
#else
        .dc_gpio_num = GPIO_NUM_33,
        .pclk_hz = 40000000,
        .lcd_cmd_bits = 8,
#endif
#if CONFIG_LCD_MODULE_20 || CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2 || CONFIG_LCD_MODULE_35
        .spi_mode = 3,
#endif
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io, &lcd->io));
    install_panel(lcd);
    ESP_ERROR_CHECK(esp_lcd_panel_reset(lcd->panel));
#if CONFIG_LCD_MODULE_154 || CONFIG_LCD_MODULE_19 || CONFIG_LCD_MODULE_20 || CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
    vTaskDelay(pdMS_TO_TICKS(100)); /* 120 ms total including the IDF software reset */
#endif
    ESP_ERROR_CHECK(esp_lcd_panel_init(lcd->panel));
#if CONFIG_LCD_MODULE_20 || CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
    st7789_power_and_gamma(lcd->io);
#endif
#if CONFIG_LCD_MODULE_147
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(lcd->panel, 34, 0));
#elif CONFIG_LCD_MODULE_19
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(lcd->panel, 35, 0));
#elif CONFIG_LCD_MODULE_154 || CONFIG_LCD_MODULE_20 || CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(lcd->panel, 0, 0));
#endif
#if !CONFIG_LCD_MODULE_146 && !CONFIG_LCD_MODULE_185
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(lcd->panel, true));
#endif
#if CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
    vTaskDelay(pdMS_TO_TICKS(120));
#endif
#if LCD_DEFER_ON_UNTIL_FIRST_FRAME
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(lcd->panel, false));
#else
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(lcd->panel, true));
#endif
#if CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
    vTaskDelay(pdMS_TO_TICKS(120));
#endif
    ESP_LOGI("LCD", "Panel initialized at %dx%d", LCD_H_RES, LCD_V_RES);
}
