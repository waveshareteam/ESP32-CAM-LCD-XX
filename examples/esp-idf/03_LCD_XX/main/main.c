#include "board.h"

#if CONFIG_LCD_MODE_WIDGETS
#include "widgets_demo.h"
#else
#include "image_swipe.h"
#endif

void app_main(void)
{
#if CONFIG_LCD_MODE_WIDGETS
    board_start(LVGL_Widgets_Demo_Init);
#else
    board_start(image_swipe_page_create);
#endif
}
