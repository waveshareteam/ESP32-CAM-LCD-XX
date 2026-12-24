# Local DVP camera preview

[简体中文](README_ZH.md) | [Board setup and panel list](../../../../README.md)

## Run

1. Connect the camera and LCD with power off. Use Arduino-ESP32 4.0.0 and the bundled `CamLCD_Drivers`. Open [04_dvp_camera_display.ino](04_dvp_camera_display.ino).
2. Set `LCD_MODULE` in [config.h](config.h) to match your screen. The default is `LCD_28_V2`. Keep `CONFIG_PREVIEW_KEEP_ASPECT` at `1` to see the full 4:3 frame.
3. Select `ESP32 Dev Module`, 16 MB flash, a 3 MB APP partition and enabled PSRAM. Upload and open the serial monitor at 115200 baud.

## Expected output

The serial log prints `DVP preview` and the panel name. Live video appears on the LCD. Black margins are normal on some panels when preserving aspect ratio. For `PSRAM unavailable`, check the PSRAM setting and upload again.

The preview runs offline without touch controls. Use [03_LCD_XX](../03_LCD_XX/README.md) to test touch.
