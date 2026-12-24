#include "../../config.h"
#if CONFIG_LCD_MODE_WIDGETS
#include "widgets_demo.h"

#include "sdkconfig.h"
#include "esp_log.h"
#include <CamLCD_LVGL.h>

static void fit_calendar(lv_event_t *event)
{
    lv_obj_t *child = lv_event_get_param(event);
    if (child && lv_obj_check_type(child, &lv_calendar_class)) {
        /* Widgets centers its 200 px calendar 30 px below the midpoint. */
        lv_obj_set_style_max_width(child, LV_HOR_RES - 4, 0);
        lv_obj_set_style_max_height(child, LV_VER_RES - 64, 0);
    }
}

static void switch_tab(lv_event_t *event)
{
    lv_indev_t *input = lv_event_get_indev(event);
    if (!input) {
        return;
    }
    lv_dir_t direction = lv_indev_get_gesture_dir(input);
    if (direction != LV_DIR_LEFT && direction != LV_DIR_RIGHT) {
        return;
    }

    /* Leave horizontal drags on sliders and text fields with those controls. */
    lv_obj_t *tabs = lv_event_get_current_target(event);
    for (lv_obj_t *obj = lv_indev_get_obj_act(); obj && obj != tabs; obj = lv_obj_get_parent(obj)) {
        if (lv_obj_check_type(obj, &lv_slider_class) || lv_obj_check_type(obj, &lv_textarea_class)) {
            return;
        }
    }

    /* Consume the release even at the first/last tab to avoid a stray click. */
    lv_indev_wait_release(input);
    int next = (int)lv_tabview_get_tab_act(tabs) + (direction == LV_DIR_LEFT ? 1 : -1);
    if (next >= 0 && (uint32_t)next < lv_obj_get_child_cnt(lv_tabview_get_content(tabs))) {
        lv_tabview_set_act(tabs, next, LV_ANIM_OFF);
        lv_event_send(tabs, LV_EVENT_VALUE_CHANGED, NULL);
    }
}

#if CONFIG_LCD_MODULE_147 || CONFIG_LCD_MODULE_19
static void fit_native_page(lv_obj_t *page)
{
    lv_obj_set_style_pad_hor(page, 3, 0);
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(page); ++i) {
        lv_obj_t *panel = lv_obj_get_child(page, i);
        lv_obj_set_style_pad_hor(panel, 5, 0);
        lv_obj_set_style_pad_column(panel, 2, 0);
        for (uint32_t j = 0; j < lv_obj_get_child_cnt(panel); ++j) {
            lv_obj_t *label = lv_obj_get_child(panel, j);
            if (!lv_obj_check_type(label, &lv_label_class)) {
                continue;
            }
            if (lv_obj_get_style_text_font(label, 0) == &lv_font_montserrat_18) {
                lv_obj_set_style_text_font(label, LV_FONT_DEFAULT, 0);
            }
            /* Wrap long labels within their own grid cell, including the skills row. */
            if (lv_obj_get_style_layout(panel, 0) == LV_LAYOUT_GRID &&
                lv_obj_get_style_grid_cell_x_align(label, 0) == LV_GRID_ALIGN_START) {
                lv_obj_set_style_grid_cell_x_align(label, LV_GRID_ALIGN_STRETCH, 0);
            }
        }
    }
}
#endif

static void configure_tabs(lv_obj_t *screen)
{
    /* The demo creates the tabview and keyboard as siblings on the screen. */
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(screen); ++i) {
        lv_obj_t *tabs = lv_obj_get_child(screen, i);
        if (!lv_obj_check_type(tabs, &lv_tabview_class)) {
            continue;
        }
        lv_obj_t *content = lv_tabview_get_content(tabs);
#if CONFIG_LCD_MODULE_147 || CONFIG_LCD_MODULE_19
        /* Give Analytics more room than Profile and Shop on narrow displays. */
        lv_obj_t *buttons = lv_tabview_get_tab_btns(tabs);
        lv_btnmatrix_set_btn_width(buttons, 0, 3);
        lv_btnmatrix_set_btn_width(buttons, 1, 4);
        lv_btnmatrix_set_btn_width(buttons, 2, 3);
#endif
        lv_obj_set_scroll_dir(content, LV_DIR_NONE);
        for (uint32_t page = 0; page < lv_obj_get_child_cnt(content); ++page) {
            lv_obj_t *tab = lv_obj_get_child(content, page);
            lv_obj_set_scroll_dir(tab, LV_DIR_VER);
#if CONFIG_LCD_MODULE_147 || CONFIG_LCD_MODULE_19
            fit_native_page(tab);
#endif
        }
        lv_obj_clear_flag(tabs, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_event_cb(tabs, switch_tab, LV_EVENT_GESTURE, NULL);
        break;
    }
}

void LVGL_Widgets_Demo_Init(void)
{
    lv_disp_t *disp = lv_disp_get_default();
    lv_disp_drv_t *drv = disp->driver;

    drv->dpi = LV_MIN(LV_DPI_DEF, drv->hor_res / 2);
    if (drv->hor_res < 184 || drv->ver_res < 264) {
        lv_obj_add_event_cb(lv_layer_top(), fit_calendar, LV_EVENT_CHILD_CREATED, NULL);
    }
    ESP_LOGI("Widgets", "LCD %dx%d, UI %dx%d, offset (%d,%d), LV_COLOR_16_SWAP=%d",
             LCD_H_RES, LCD_V_RES, drv->hor_res, drv->ver_res, drv->offset_x, drv->offset_y, LV_COLOR_16_SWAP);
    lv_demo_widgets();
    configure_tabs(lv_scr_act());
}
#endif
