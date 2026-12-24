#include "board.h"
#include "Board_IO.h"
#include "Touch_SPD2010.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

#define TICK_MS 2

static void init_draw_buf(lv_disp_draw_buf_t *buf)
{
    /* Keep both strips DMA-capable even when internal RAM is fragmented. */
    const uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA;
    for (int lines = LCD_BUFFER_LINES; lines >= 8; lines /= 2) {
        const size_t pixels = LCD_H_RES * lines;
        lv_color_t *a = heap_caps_malloc(pixels * sizeof(lv_color_t), caps);
        if (!a) {
            continue;
        }
        lv_color_t *b = heap_caps_malloc(pixels * sizeof(lv_color_t), caps);
        if (b) {
            lv_disp_draw_buf_init(buf, a, b, pixels);
            ESP_LOGI("LVGL", "DMA double buffer: %d lines, refresh %d ms, input %d ms",
                     lines, LV_DISP_DEF_REFR_PERIOD, LV_INDEV_DEF_READ_PERIOD);
            return;
        }
        heap_caps_free(a);
    }
    ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
}

static void tick(void *arg)
{
    lv_tick_inc(TICK_MS);
}

static void round_area(lv_disp_drv_t *drv, lv_area_t *area)
{
    area->x1 &= ~3;
    area->x2 |= 3;
}

static bool transfer_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *event,
                          void *context)
{
    lv_disp_flush_ready(context);
    return false;
}

static void flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *pixels)
{
    /* Widgets uses LV_COLOR_16_SWAP. Image Swipe assets are already high byte first. */
    esp_err_t err = esp_lcd_panel_draw_bitmap(drv->user_data, area->x1, area->y1,
                                               area->x2 + 1, area->y2 + 1, pixels);
    /* Successful transfers release the buffer from the SPI completion callback. */
    if (err != ESP_OK) {
        ESP_LOGE("LVGL", "LCD flush failed: %s", esp_err_to_name(err));
        lv_disp_flush_ready(drv);
    }
}

static void read_pointer(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    uint16_t x, y;
    uint8_t count;
    if (Touch_Get_xy(&x, &y, NULL, &count, 1)) {
        data->point.x = x;
        data->point.y = y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

static void update_rotation(lv_disp_drv_t *drv)
{
    const lv_disp_rot_t rot = drv->rotated;
    esp_lcd_panel_swap_xy(drv->user_data, rot == LV_DISP_ROT_90 || rot == LV_DISP_ROT_270);
    esp_lcd_panel_mirror(drv->user_data, rot == LV_DISP_ROT_NONE || rot == LV_DISP_ROT_90,
                        rot == LV_DISP_ROT_90 || rot == LV_DISP_ROT_180);
}

void board_start(void (*create_ui)(void))
{
    static lv_disp_drv_t driver;
    static lv_disp_draw_buf_t draw_buf;
    static lv_indev_drv_t pointer;
    lcd_panel_t lcd;
    I2C_Init();
    Board_IO_LCD_Reset();
    panel_init(&lcd, transfer_done, &driver);
    Board_IO_Set_Backlight(70);
    Touch_Init();

    lv_init();
    init_draw_buf(&draw_buf);
    lv_disp_drv_init(&driver);
    driver.hor_res = LCD_H_RES;
    driver.ver_res = LCD_V_RES;
    driver.flush_cb = flush;
    driver.drv_update_cb = update_rotation;
    driver.rounder_cb = round_area;
    driver.draw_buf = &draw_buf;
    driver.user_data = lcd.panel;
    lv_disp_t *display = lv_disp_drv_register(&driver);
    ESP_ERROR_CHECK(display ? ESP_OK : ESP_ERR_NO_MEM);

    lv_indev_drv_init(&pointer);
    pointer.type = LV_INDEV_TYPE_POINTER;
    pointer.disp = display;
    pointer.read_cb = read_pointer;
    ESP_ERROR_CHECK(lv_indev_drv_register(&pointer) ? ESP_OK : ESP_ERR_NO_MEM);

    const esp_timer_create_args_t args = {.callback = tick, .name = "lvgl_tick"};
    esp_timer_handle_t timer;
    ESP_ERROR_CHECK(esp_timer_create(&args, &timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(timer, TICK_MS * 1000));
    create_ui();
    while (true) {
        const uint32_t next_ms = lv_timer_handler();
        const TickType_t ticks = pdMS_TO_TICKS(LV_MIN(next_ms, 20U));
        vTaskDelay(ticks ? ticks : 1);
    }
}
