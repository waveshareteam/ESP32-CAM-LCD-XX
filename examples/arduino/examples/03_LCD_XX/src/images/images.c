#include "../../config.h"
#if CONFIG_LCD_MODE_IMAGES
#include <CamLCD_LVGL.h>
#if CONFIG_LCD_MODULE_146
#include "412x412.h"
#elif CONFIG_LCD_MODULE_147
#include "172x320.h"
#elif CONFIG_LCD_MODULE_154
#include "240x240.h"
#elif CONFIG_LCD_MODULE_183
#include "240x284.h"
#elif CONFIG_LCD_MODULE_185
#include "360x360.h"
#elif CONFIG_LCD_MODULE_19
#include "170x320.h"
#elif CONFIG_LCD_MODULE_35
#include "320x480.h"
#else
#include "240x320.h"
#endif
#endif
