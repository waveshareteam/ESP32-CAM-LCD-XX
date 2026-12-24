#include "../../config.h"
#include "board.h"
#include <CamLCD_LVGL.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#if CONFIG_LCD_MODULE_146
#include "Board_IO.h"
#include "../drivers/Touch_SPD2010.h"
#else
#include "touch.h"
static esp_lcd_touch_handle_t touch;
#endif

static lcd_panel_t lcd;
static lv_disp_drv_t driver;
static lv_disp_draw_buf_t draw_buf;
static lv_indev_drv_t pointer;
#if LCD_DEFER_ON_UNTIL_FIRST_FRAME
static esp_err_t startup_flush_result;
#endif

static void init_draw_buf(void)
{
    // Retry with shorter DMA strips when internal RAM is fragmented.
    const uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA;
    for (int lines = LCD_BUFFER_LINES; lines >= 8; lines /= 2) {
        const size_t pixels = LCD_H_RES * lines;
        lv_color_t *a = heap_caps_malloc(pixels * sizeof(lv_color_t), caps);
        if (!a) continue;
        lv_color_t *b = heap_caps_malloc(pixels * sizeof(lv_color_t), caps);
        if (b) {
            lv_disp_draw_buf_init(&draw_buf, a, b, pixels);
            ESP_LOGI("LVGL", "DMA double buffer: %d lines", lines);
            return;
        }
        heap_caps_free(a);
    }
    ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
}

static void tick(void *arg)
{
    lv_tick_inc(2);
}

static bool transfer_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *event,
                          void *context)
{
    lv_disp_flush_ready(context);
    return false;
}

static void flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *pixels)
{
    // Both LVGL and the preconverted images already use panel byte order.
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

#if CONFIG_LCD_MODULE_146
static void round_area(lv_disp_drv_t *drv, lv_area_t *area)
{
    area->x1 &= ~3;
    area->x2 |= 3;
}

static void update_rotation(lv_disp_drv_t *drv)
{
    const lv_disp_rot_t rot = drv->rotated;
    esp_lcd_panel_swap_xy(lcd.panel, rot == LV_DISP_ROT_90 || rot == LV_DISP_ROT_270);
    esp_lcd_panel_mirror(lcd.panel, rot == LV_DISP_ROT_NONE || rot == LV_DISP_ROT_90,
                         rot == LV_DISP_ROT_90 || rot == LV_DISP_ROT_180);
}
#endif

static void read_pointer(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    uint8_t count = 0;
    data->state = LV_INDEV_STATE_RELEASED;
#if CONFIG_LCD_MODULE_146
    uint16_t x, y;
    if (Touch_Get_xy(&x, &y, NULL, &count, 1)) {
        data->point.x = x;
        data->point.y = y;
#else
    esp_lcd_touch_point_data_t point;
    if (esp_lcd_touch_read_data(touch) == ESP_OK &&
        esp_lcd_touch_get_data(touch, &point, &count, 1) == ESP_OK && count) {
        data->point.x = point.x;
        data->point.y = point.y;
#endif
        data->state = LV_INDEV_STATE_PRESSED;
    }
}

void board_start(void (*create_ui)(void))
{
#if CONFIG_LCD_MODULE_146
    I2C_Init();
    Board_IO_LCD_Reset();
    panel_init(&lcd, transfer_done, &driver);
    Board_IO_Set_Backlight(70);
    Touch_Init();
    const bool have_touch = true;
#else
    ESP_ERROR_CHECK(board_touch_init(&touch));
    const bool have_touch = touch != NULL;
    panel_init(&lcd, transfer_done, &driver);
#if !LCD_DEFER_ON_UNTIL_FIRST_FRAME
    esp_err_t backlight = Board_SetBacklight(80);
    if (have_touch) ESP_ERROR_CHECK(backlight);
    else if (backlight != ESP_OK) ESP_LOGW("LCD", "Backlight unavailable");
#endif
    esp_log_level_set("lcd_panel.io.i2c", ESP_LOG_NONE);
    esp_log_level_set("CST816S", ESP_LOG_NONE);
#endif
    lv_init();
    init_draw_buf();
    lv_disp_drv_init(&driver);
    driver.hor_res = LCD_H_RES;
    driver.ver_res = LCD_V_RES;
    driver.flush_cb = flush;
    driver.draw_buf = &draw_buf;
    driver.user_data = lcd.panel;
#if CONFIG_LCD_MODULE_146
    driver.drv_update_cb = update_rotation;
    driver.rounder_cb = round_area;
#endif
    lv_disp_t *display = lv_disp_drv_register(&driver);
    ESP_ERROR_CHECK(display ? ESP_OK : ESP_ERR_NO_MEM);
    if (have_touch) {
        lv_indev_drv_init(&pointer);
        pointer.type = LV_INDEV_TYPE_POINTER;
        pointer.disp = display;
        pointer.read_cb = read_pointer;
        ESP_ERROR_CHECK(lv_indev_drv_register(&pointer) ? ESP_OK : ESP_ERR_NO_MEM);
    }
    const esp_timer_create_args_t args = {.callback = tick, .name = "lvgl_tick"};
    esp_timer_handle_t timer;
    ESP_ERROR_CHECK(esp_timer_create(&args, &timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(timer, 2000));
    create_ui();
#if LCD_DEFER_ON_UNTIL_FIRST_FRAME
    lv_obj_invalidate(lv_scr_act());
    lv_refr_now(display);
    ESP_ERROR_CHECK(startup_flush_result);
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(lcd.panel, true));
    ESP_ERROR_CHECK(Board_SetBacklight(80));
#endif
}
