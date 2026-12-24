# LVGL widgets and photo swiping

[简体中文](README_ZH.md) | [Board setup and panel list](../../../../README.md)

## Run

Connect the touch panel with power off. Use Arduino-ESP32 4.0.0 with both `CamLCD_Drivers` and `CamLCD_LVGL`. Open [03_LCD_XX.ino](03_LCD_XX.ino).

1. Set `LCD_MODULE` in [config.h](config.h). The default is `LCD_154`. For a 2.8-inch display use `LCD_28` for V1 or `LCD_28_V2` for V2.
2. Set `CONFIG_LCD_MODE_IMAGES` to `0` for widgets or `1` for two swipeable photos.
3. Select `ESP32 Dev Module`, 16 MB flash, a 3 MB APP partition and enabled PSRAM, then upload.

## Expected output

Check the `LCD` model and resolution at 115200 baud. Test touch by dragging a slider or tapping a tab. In photo mode, swipe left or right to change pictures. If the screen displays an image but ignores touch, check the revision and ribbon cable.
