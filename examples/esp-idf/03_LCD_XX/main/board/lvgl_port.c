#include "board.h"
#include "touch.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"

#define BACKLIGHT_PERCENT 80

static lcd_panel_t lcd;
#if LCD_DEFER_ON_UNTIL_FIRST_FRAME
static esp_err_t startup_flush_result;
#endif

#if !CONFIG_LCD_MODULE_185
static void spi_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *pixels)
{
#if CONFIG_LCD_MODE_IMAGES || !LV_COLOR_16_SWAP
    /* SPI photographs are native RGB565. Widgets may already be byte-swapped by LVGL. */
    const size_t count = (size_t)lv_area_get_width(area) * lv_area_get_height(area);
    for (size_t i = 0; i < count; ++i) {
        pixels[i].full = __builtin_bswap16(pixels[i].full);
    }
#endif
    esp_err_t err = esp_lcd_panel_draw_bitmap(lcd.panel, area->x1, area->y1,
                                               area->x2 + 1, area->y2 + 1, pixels);
    if (err != ESP_OK) {
#if LCD_DEFER_ON_UNTIL_FIRST_FRAME
        startup_flush_result = err;
#endif
        ESP_LOGE("LVGL", "LCD flush failed: %s", esp_err_to_name(err));
        lv_disp_flush_ready(drv);
    }
}
#endif

void board_start(void (*create_ui)(void))
{
    /* CH32 must release LCD_RST before the first panel command. */
    esp_lcd_touch_handle_t touch = NULL;
    ESP_ERROR_CHECK(board_touch_init(&touch));
    panel_init(&lcd, NULL, NULL);
#if !LCD_DEFER_ON_UNTIL_FIRST_FRAME
    esp_err_t backlight = Board_SetBacklight(BACKLIGHT_PERCENT);
    if (touch) {
        ESP_ERROR_CHECK(backlight);
    } else if (backlight != ESP_OK) {
        ESP_LOGW("LCD", "Shared I2C bus unavailable, backlight may remain off");
    }
#endif
    esp_log_level_set("lcd_panel.io.i2c", ESP_LOG_NONE);
    esp_log_level_set("CST816S", ESP_LOG_NONE);
    const lvgl_port_cfg_t port = {
        .task_priority = 4,
        .task_stack = 10240,
        .task_affinity = -1,
        .task_max_sleep_ms = 500,
        .timer_period_ms = 2,
    };
    ESP_ERROR_CHECK(lvgl_port_init(&port));
    const lvgl_port_display_cfg_t cfg = {
        .io_handle = lcd.io,
        .panel_handle = lcd.panel,
        .buffer_size = LCD_H_RES * LCD_BUFFER_LINES,
        .double_buffer = true,
        .hres = LCD_H_RES,
        .vres = LCD_V_RES,
        .flags.buff_dma = true,
    };
    lv_disp_t *display = lvgl_port_add_disp(&cfg);
    ESP_ERROR_CHECK(display ? ESP_OK : ESP_FAIL);
#if !CONFIG_LCD_MODULE_185
    display->driver->flush_cb = spi_flush;
#endif
    if (touch) {
        const lvgl_port_touch_cfg_t input = {.disp = display, .handle = touch};
        ESP_ERROR_CHECK(lvgl_port_add_touch(&input) ? ESP_OK : ESP_FAIL);
    }

    lvgl_port_lock(0);
    create_ui();
#if LCD_DEFER_ON_UNTIL_FIRST_FRAME
    /* The display-on command drains the final queued DMA transfer before lighting the LCD. */
    startup_flush_result = ESP_OK;
    lv_obj_invalidate(lv_scr_act());
    lv_refr_now(display);
    ESP_ERROR_CHECK(startup_flush_result);
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(lcd.panel, true));
    ESP_ERROR_CHECK(Board_SetBacklight(BACKLIGHT_PERCENT));
#endif
    lvgl_port_unlock();
}
