#include "../../config.h"
#if CONFIG_LCD_MODE_IMAGES
#include "image_swipe.h"
#include "esp_log.h"
#include <CamLCD_LVGL.h>

LV_IMG_DECLARE(img1);
LV_IMG_DECLARE(img2);

static void image_gesture_cb(lv_event_t *event)
{
    lv_indev_t *input = lv_indev_get_act();
    if (!input) {
        return;
    }
    lv_dir_t direction = lv_indev_get_gesture_dir(input);
    lv_indev_wait_release(input);
    if (direction == LV_DIR_LEFT || direction == LV_DIR_RIGHT) {
        lv_obj_t *image = lv_event_get_user_data(event);
        bool show_second = lv_img_get_src(image) == &img1;
        lv_img_set_src(image, show_second ? &img2 : &img1);
        ESP_LOGI("SWIPE", "%s -> img%d", direction == LV_DIR_LEFT ? "left" : "right",
                 show_second ? 2 : 1);
    }
}

void image_swipe_page_create(void)
{
    lv_obj_t *screen = lv_scr_act();
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *image = lv_img_create(screen);
    lv_img_set_src(image, &img1);
    lv_obj_center(image);
    lv_obj_add_event_cb(screen, image_gesture_cb, LV_EVENT_GESTURE, image);
}
#endif
