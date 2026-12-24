<div align="center">
  <h1>ESP32-CAM-LCD-XX</h1>
  <p><strong>ESP32-WROVER camera and touch LCD development board</strong></p>
  <p><strong>English</strong> | <a href="README_ZH.md">简体中文</a></p>
  <p><a href="examples/esp-idf/">ESP-IDF</a> &middot; <a href="examples/arduino/examples/">Arduino</a> &middot; <a href="hardware/schematic/ESP32-CAM-LCD-XX.pdf">Schematic</a></p>
</div>

## Choose an example

Start with **03** to check the panel and touch input. Use **04** for a local camera preview without Wi-Fi or **02** to view the camera in a browser.

| Example | Function | ESP-IDF | Arduino |
| --- | --- | --- | --- |
| 01_ch32_test | Toggle and read CH32V003 expansion pins | [Guide](examples/esp-idf/01_ch32_test/README.md) | [Guide](examples/arduino/examples/01_ch32_test/README.md) |
| 02_simple_video_server | OV3660 / OV3640 web viewer and MJPEG stream | [Guide](examples/esp-idf/02_simple_video_server/README.md) | [Guide](examples/arduino/examples/02_simple_video_server/README.md) |
| 03_LCD_XX | LVGL widgets, touch input and photo swiping | [Guide](examples/esp-idf/03_LCD_XX/README.md) | [Guide](examples/arduino/examples/03_LCD_XX/README.md) |
| 04_dvp_camera_display | Local DVP camera preview | [Guide](examples/esp-idf/04_dvp_camera_display/README.md) | [Guide](examples/arduino/examples/04_dvp_camera_display/README.md) |

## Development environment

The board uses a classic ESP32-WROVER N16R8 with 16 MB flash and 8 MB Quad PSRAM. Disconnect power before changing the camera or display. Example 01 drives EXIO0 through EXIO7. Disconnect any external outputs driving these lines before testing.

### ESP-IDF 6.1.0

Run these commands from the repository root in an ESP-IDF shell. Substitute your serial port for `COM5`. The first build downloads managed components.

```sh
cd examples/esp-idf/03_LCD_XX
idf.py menuconfig
idf.py build
idf.py -p COM5 flash monitor
```

Use target `esp32`. Select `ESP32-CAM-LCD-XX hardware` > `LCD module`. Examples 03 and 04 default to the 1.46-inch panel on a clean build. An existing `sdkconfig` retains your selection. Configure Wi-Fi for 02 under `Example Connection Configuration`.

### Arduino-ESP32 4.0.0

Set the Arduino IDE sketchbook to `examples/arduino`, restart the IDE and open the matching `.ino` file. Alternatively, put [both bundled libraries](examples/arduino/libraries/) in your current sketchbook's `libraries` directory. Example 03 uses the bundled LVGL 8.3.11 configuration.

| Tools menu | Value |
| --- | --- |
| Board | ESP32 Dev Module |
| Flash Size | 16MB (128Mb) |
| Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) |
| PSRAM | Enabled |
| Serial monitor | 115200 baud |

Set `LCD_MODULE` in each sketch's `config.h`. Example 03 defaults to `LCD_154` and 04 to `LCD_28_V2`. Rebuild and upload after changing panels. Example 02 reads credentials from `wifi_local.h`.

## Panel selection

| Inches | Native pixels | Controller | Arduino macro |
| --- | --- | --- | --- |
| 1.46 | 412×412 | SPD2010 | `LCD_146` |
| 1.47 | 172×320 | JD9853 | `LCD_147` |
| 1.54 | 240×240 | ST7789S | `LCD_154` |
| 1.83 | 240×284 | ST7789P | `LCD_183` |
| 1.85 | 360×360 | ST77916 | `LCD_185` |
| 1.9 | 170×320 | ST7789V2 | `LCD_19` |
| 2.0 | 240×320 | ST7789T3 | `LCD_20` |
| 2.8 V1 / V2 | 240×320 | ST7789 | `LCD_28` / `LCD_28_V2` |
| 3.5 | 320×480 | ST7796S | `LCD_35` |

The 2.8-inch V1 and V2 use CST328 and CST3530 touch controllers respectively. Check the revision if the image appears but touch fails. Example 04 has no touch controls.

## Resources and distribution

- [Schematic](hardware/schematic/ESP32-CAM-LCD-XX.pdf) · [Board settings](.github/product.json) · [GitHub Actions](.github/workflows/build.yml)
- Keep `sdkconfig`, `sdkconfig.old`, `wifi_local.h` and firmware containing credentials out of public archives. Third-party license files remain with their components.
