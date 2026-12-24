#pragma once

#include "sdkconfig.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"

#if CONFIG_LCD_MODULE_147 || CONFIG_LCD_MODULE_19
#define LCD_DEFER_ON_UNTIL_FIRST_FRAME 1
#else
#define LCD_DEFER_ON_UNTIL_FIRST_FRAME 0
#endif

#if CONFIG_LCD_MODULE_146
#define LCD_BUFFER_LINES 32
#else
#define LCD_BUFFER_LINES 50
#endif

/* The UI is created once, in the board's LVGL context. */
void board_start(void (*create_ui)(void));

typedef struct {
    esp_lcd_panel_io_handle_t io;
    esp_lcd_panel_handle_t panel;
} lcd_panel_t;

void panel_init(lcd_panel_t *lcd, esp_lcd_panel_io_color_trans_done_cb_t done, void *context);
