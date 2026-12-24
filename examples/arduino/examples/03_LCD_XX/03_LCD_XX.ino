#include <Arduino.h>
#include <CamLCD_Drivers.h>
#include <CamLCD_LVGL.h>
#include "config.h"

extern "C" {
#include "src/board/board.h"
#include "src/ui/widgets_demo.h"
#include "src/ui/image_swipe.h"
}

SET_LOOP_TASK_STACK_SIZE(12 * 1024);

void setup() {
  Serial.begin(115200);
  Serial.printf("LCD: %s, %dx%d\n", CONFIG_LCD_MODULE_NAME, LCD_H_RES, LCD_V_RES);
#if CONFIG_LCD_MODE_IMAGES
  board_start(image_swipe_page_create);
#else
  board_start(LVGL_Widgets_Demo_Init);
#endif
}

void loop() {
  const uint32_t waitMs = lv_timer_handler();
  delay(constrain(waitMs, 1U, 20U));
}
