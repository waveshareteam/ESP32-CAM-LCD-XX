# Local DVP camera preview

[简体中文](README_ZH.md) | [Board guide and panel list](../../../README.md)

## Run

Connect the camera and LCD with power off. Connect USB and open an ESP-IDF 6.1.0 terminal in this directory. Use target `esp32`.

1. Run `idf.py menuconfig` and open `ESP32-CAM-LCD-XX hardware` > `LCD module`. Choose the fitted display, including the correct revision for 2.8-inch panels. A clean configuration selects the 1.46-inch SPD2010.
2. Leave `Keep camera aspect ratio` enabled to see the whole frame. Save and exit.
3. Run `idf.py build` and `idf.py -p COM5 flash monitor`. Replace `COM5` with your serial port.

## Expected output

Check `Selected LCD` and `full frame` in the log. The preview centers the 4:3 image with black margins where needed. On a 2.8-inch V2 display the default 320×240 frame fills the landscape screen. Look for FPS and `max frame interval` to check smoothness.

The application runs locally without Wi-Fi or touch controls. If the preview is blank, check the selected panel, camera detection and PSRAM startup log. For touch testing use [03_LCD_XX](../03_LCD_XX/README.md). See the [detailed panel and timing notes](README_ZH.md) for driver-specific settings.
