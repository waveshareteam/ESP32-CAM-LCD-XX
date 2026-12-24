# Unified Touch LCD Module

[简体中文](README_ZH.md) | [Board guide](../../../README.md)

This ESP-IDF project supports nine LCD modules (ten hardware selections) for ESP32-CAM-LCD-XX:

- 1.46-inch, 412x412, SPD2010 LCD and touch
- 1.47-inch, 172x320, JD9853 LCD and AXS5106L touch
- 1.54-inch, 240x240, ST7789S LCD and CST816D touch
- 1.85-inch, 360x360, ST77916 LCD and CST816S touch
- 1.83-inch, 240x284, ST7789P LCD and CST816D touch
- 1.9-inch, 170x320, ST7789V2 LCD and CST816 touch
- 2-inch, 240x320, ST7789T3 LCD and CST816D touch
- 2.8-inch, 240x320, ST7789 LCD, V1 CST328 or V2 CST3530 touch
- 3.5-inch, 320x480, ST7796S LCD and FT6336U touch

## Select the module

Run:

```text
idf.py menuconfig
```

Under `ESP32-CAM-LCD-XX hardware`, select the fitted `LCD module` and a
`Display mode`. Save and exit, then build and flash with ESP-IDF 6.1.0.

```text
idf.py build
idf.py -p COMx flash monitor
```

The default selection is the 1.46-inch module with `LVGL Widgets Demo`.
`Image Swipe` displays the same two photographs on every module. Swipe left
or right to switch images. Widgets builds skip all image conversion and assets.

## Project layout

- `main/main.c` selects the page and starts the board.
- `main/CMakeLists.txt` selects the resolution, bus and driver sources for each module.
- `main/board/` contains panel setup, command tables, touch, CH32 and LVGL integration.
  The SPD2010 uses two internal DMA buffers, a transfer callback and its own LVGL loop.
  It tries 32, 16, then 8 lines per buffer and logs the selected size at startup.
- `main/drivers/` contains the local LCD and touch drivers and the 1.47-inch license.
- `main/ui/` contains the Widgets demo adapter and image swipe page.
- `main/assets/` contains the two shared photographs and the build-time converter.

## Replace the photographs

Replace `main/assets/img1.bmp` and `main/assets/img2.bmp` with uncompressed
24-bit BMP files. The supplied pair comes from the 320x480 module. The IDF
Python environment runs `convert.py` during an Image Swipe build. It scales
each photo proportionally to fill the screen, crops the excess at the center,
and writes the RGB565 arrays to the build directory. Different aspect ratios
show different portions of the same photos. The round QSPI panels use swapped
image bytes. SPI panels swap bytes in the LVGL flush callback. No additional
Python packages or on-device scaling buffers are needed.

## LVGL Widgets Demo

`LVGL_Widgets_Demo_Init()` in `main/ui/widgets_demo.c` runs the LVGL 8 Widgets
demo after display and touch registration. The project settings provide a
64 KiB LVGL pool and a 10 KiB main task stack. Selecting this mode enables
the demo in LVGL automatically.

Swipe left or right to switch one tab immediately, without a horizontal
slide animation. The first and last tabs do not wrap. Vertical scrolling,
slider drags and tapping the tab bar remain available.

The project uses a 240 MHz CPU clock and a 1 kHz FreeRTOS tick in both modes.
LVGL schedules touch reads and display refreshes every 16 ms. Actual frame
times depend on the widgets being redrawn and the display bus. To check
scrolling, drag Profile slowly in both directions, then flick and release.

| Module | Widgets layout |
| --- | --- |
| 1.46-inch round | Native 412x412, full screen, no margins |
| 1.85-inch round | Native 360x360, full screen, no margins |
| 1.47-inch | Native 172x320, compact tabs and 12 px body text |
| 1.9-inch | Native 170x320, compact tabs and 12 px body text |
| 1.54, 1.83, 2, 2.8 V1/V2, 3.5-inch | Native resolution |

Both round panels use native touch coordinates. The circular edges clip
the corners of the Widgets layout. For these panels, Widgets selects
`LV_COLOR_16_SWAP` so LVGL renders high-byte-first RGB565 directly.
For SPI panels, the flush callback swaps Widgets pixels only when LVGL
has not already swapped them. Both narrow panels render directly at native
resolution and use native touch coordinates. The keyboard and date picker
use the same layout. On hardware, test all three tabs, scroll the Profile
page, open the keyboard and birthday calendar, and drag the slider to both ends.

The 1.83-inch and 3.5-inch variants follow the existing board wiring: LCD SCLK/MOSI/CS/DC
use GPIO 14/13/15/33, touch SCL/SDA use GPIO 23/25, and the on-board CH32
controller drives LCD reset, touch reset, and backlight PWM.

## 1.47-inch Touch LCD

Select `1.47-inch 172x320 (JD9853 + AXS5106L)` under
`ESP32-CAM-LCD-XX hardware` -> `LCD module` in menuconfig.
The active sdkconfig selects the last configured module; sdkconfig.defaults
retains the original 1.46-inch default for fresh configurations.

This variant uses the official Waveshare 1.47inch Touch LCD initialization
sequence, portrait orientation, RGB565 at 40 MHz, and LCD RAM offset (34, 0).
AXS5106L uses 7-bit I2C address 0x63 at 400 kHz, with a STOP between the register
write and the 14-byte read starting at register 0x01, as in the official demo.
Touch X is mirrored to match the LCD; coordinates remain within 0..171/0..319.
Touch is polled because TP_INT is connected through the CH32 expander.
The existing two pictures are center-cropped to 172x320; swipe left/right to switch.

The 1.47-inch startup sequence disables the CH32 backlight before reset and
waits at least 120 ms after JD9853 software reset. Both UI modes write the
first full frame before enabling the display and restoring 80% brightness.
Check for stray lines on both cold power-up and ESP32 reset.

| Module signal | ESP32-CAM-LCD-XX connection |
| --- | --- |
| SCLK / MOSI / CS / DC | GPIO14 / GPIO13 / GPIO15 / GPIO33 |
| MISO | Not used for display writes |
| TP_SCL / TP_SDA | GPIO23 / GPIO25 |
| LCD_RST / TP_RST | CH32 EXIO0 / EXIO1 |
| BL | CH32 PWM |
| TP_INT | CH32 EXIO5 (input; polling used) |

These are the existing carrier-board connections, not the ESP32-S3 GPIO numbers
in the generic Waveshare demo. A module connected with jumper wires must follow
this table and the carrier's reset/backlight connections.

Reference: https://www.waveshare.net/wiki/1.47inch_Touch_LCD
Vendor drivers: https://files.waveshare.net/wiki/1.47inch%20Touch%20LCD/1.47inch_Touch_LCD_Demo_ESP32.zip
The JD9853 driver retains the upstream Apache-2.0 notice and is adapted for the
project's ESP-IDF 6 panel API, with SPI transfer errors propagated to LVGL.
The touch adapter checks both I2C transactions and clears cached points on a
release or failed read, so a failed read cannot leave a stale pressed state.

Hardware check after flashing: confirm full-screen image alignment and colors,
touch all four corners, swipe in both directions, and check backlight operation.
Compilation does not validate physical wiring or panel behavior.

## 2-inch Capacitive Touch LCD

Select `2-inch 240x320 (ST7789T3 + CST816D)` under
`ESP32-CAM-LCD-XX hardware` -> `LCD module` in menuconfig.
Select `CONFIG_LCD_MODULE_20=y` to use the 2-inch module.

This variant follows the official ESP32S3 demo: portrait 240x320, RGB565,
RGB element order, no X/Y mirroring or swapping, and no LCD RAM offset.
The ST7789T3 power, porch and gamma settings come from the demo's bundled
Arduino_ST7789 driver. SPI uses mode 3 at 40 MHz. The CST816D touch controller
uses the existing CST816S-compatible driver at 7-bit I2C address 0x15, 400 kHz.
CH32 holds LCD/TP reset low for 200 ms and allows 300 ms for touch boot.
The two existing photographs are center-cropped to 240x320, with left/right
swipes switching between them.

The carrier wiring is the same table as the 1.47-inch variant: LCD
SCLK/MOSI/CS/DC = GPIO14/13/15/33, touch SCL/SDA = GPIO23/25, LCD/TP reset =
CH32 EXIO0/1, backlight = CH32 PWM, and TP_INT = CH32 EXIO5 (polled).
These are carrier-board connections; the generic ESP32S3 demo uses different
GPIO numbers. The module's separate SD card interface is not initialized by
this display/touch variant. For the 15-pin power header, the official ESP32S3
example connects 3V3 to 3.3 V and leaves VCC unconnected.

Reference: https://www.waveshare.net/wiki/2inch_Capacitive_Touch_LCD
Official ESP32S3 example: https://www.waveshare.net/w/upload/5/58/2inch_Capacitive_Touch_LCD_Demo_ESP32S3.zip
After flashing, check full-screen alignment, RGB colors, all four touch
corners, both swipe directions and backlight operation on the actual module.

## 2.8-inch Capacitive Touch LCD (V1 / V2)

Two hardware selections are available under `ESP32-CAM-LCD-XX hardware` ->
`LCD module`:

- `2.8-inch V1 240x320 (ST7789 + CST328)`: I2C address 0x1A,
  16-bit register addresses, debug signature 0xCACA, D005 packet acknowledgement.
- `2.8-inch V2 240x320 (ST7789 + CST3530)`: I2C address 0x58,
  32-bit register addresses, data at D0070000, end-of-read command D00002AB.

For the previously confirmed V1 module, select `CONFIG_LCD_MODULE_28=y`. V2 is identified by a V2 sticker or Rev1.1 PCB marking.
V1 uses 100 kHz I2C and checks the CST328 signature directly at 0x1A.
On a communication or signature failure it retries after 50 ms, then resets
the bus and pulses TP_RST before the final attempt. If all three attempts
fail, the UI starts without touch. Check the logged SDA/SCL levels and
module revision, then restart to retry. V2 retains its address probe at 0x58.

Both variants use the official ESP32S3 ST7789_3 initialization, 240x320 portrait,
RGB565, zero RAM offset, SPI mode 3 at 40 MHz, and unmirrored touch coordinates.
The 240x320 photo assets and swipe page use the same format as the 2-inch module.

Wiring follows the existing carrier: LCD SCLK/MOSI/CS/DC = GPIO14/13/15/33,
touch SCL/SDA = GPIO23/25, LCD/TP reset = CH32 EXIO0/1, backlight = CH32 PWM,
TP_INT = CH32 EXIO5. Reset is held low for 200 ms and released for 500 ms.
Touch is polled; each packet is acknowledged, including release packets.
Only the first contact is exposed to the swipe UI; remaining contacts are
read and acknowledged to complete the controller packet.
Failed reads, invalid counts, failed acknowledgements and out-of-range
coordinates do not leave a cached pressed point.

The 13-pin connector's MISO signal is unavailable per the Wiki and is unused.
Use the carrier wiring rather than the generic ESP32S3 demo's GPIO numbers.
After flashing, check colors, all screen edges, corner touches, release,
both swipe directions and backlight on the physical module.

Reference: https://www.waveshare.net/wiki/2.8inch_Capacitive_Touch_LCD
V1 demo: https://www.waveshare.net/w/upload/4/46/2.8inch_Capacitive_Touch_LCD.zip
V2 demo: https://www.waveshare.net/w/upload/b/b5/2.8inch-Capacitive-Touch-LCD_V2.zip

## 1.54-inch Touch LCD Module

Select `1.54-inch 240x240 (ST7789S + CST816D)` under
`ESP32-CAM-LCD-XX hardware` -> `LCD module` in menuconfig.
Select `CONFIG_LCD_MODULE_154=y` to use the 1.54-inch module.

This variant follows the module's official ESP-IDF demo: standard ST7789
initialization, RGB565, RGB element order, SPI mode 0 at 40 MHz, zero RAM
offset, color inversion enabled, and no X/Y mirroring or swapping.
The CST816D uses the existing CST816S-compatible driver, I2C address 0x15
at 400 kHz. CH32 holds LCD/TP reset low for 200 ms and waits 300 ms after
release. TP_INT is on EXIO5, so touch is polled. The two photographs are
center-cropped to 240x240; swipe left/right to switch.

The carrier wiring remains LCD SCLK/MOSI/CS/DC = GPIO14/13/15/33,
touch SCL/SDA = GPIO23/25, LCD/TP reset = CH32 EXIO0/1, backlight =
CH32 PWM, and TP_INT = CH32 EXIO5. The official generic ESP32-S3 example
uses different GPIO numbers. For jumper-wire connections use this mapping:

| Signal | 12-pin header pin | 18-pin FPC pin | Carrier connection |
| --- | --- | --- | --- |
| VCC | 1 | 1 | Module power (3.3 V / 5 V per official guide) |
| GND | 2 | 3 | GND |
| MOSI | 3 | 5 | GPIO13 |
| SCLK | 4 | 4 | GPIO14 |
| LCD_CS | 5 | 9 | GPIO15 |
| LCD_DC | 6 | 7 | GPIO33 |
| LCD_RST | 7 | 8 | CH32 EXIO0 |
| LCD_BL | 8 | 2 | CH32 PWM |
| TP_SDA | 9 | 14 | GPIO25 |
| TP_SCL | 10 | 13 | GPIO23 |
| TP_RST | 11 | 12 | CH32 EXIO1 |
| TP_INT | 12 | 15 | CH32 EXIO5 (polled) |

Reference: https://docs.waveshare.net/1.54inch_Touch_LCD_Module
Official example: https://github.com/waveshareteam/1.54inch-Touch-LCD-Module/tree/main/example/ESP32-IDF/1.54-demo
After flashing, check colors, all four edges and corners, touch release,
both swipe directions, and backlight operation on the physical module.

## 1.9-inch Touch LCD

Select `1.9-inch 170x320 (ST7789V2 + CST816)` under
`ESP32-CAM-LCD-XX hardware` -> `LCD module` in menuconfig.
This selection sets `CONFIG_LCD_MODULE_19=y`.

The display follows the official ESP-IDF lvgl_image example: standard ST7789
initialization, portrait 170x320, RGB565, RGB element order, SPI mode 0 at
40 MHz, color inversion enabled, and LCD RAM offset (35, 0). Display and
touch axes are neither mirrored nor swapped. Touch limits use the logical
screen dimensions (170x320); the 35-column LCD RAM offset is not added to
touch coordinates.

The CST816 uses the existing CST816S-compatible driver at 7-bit address 0x15.
Touch and CH32 communication use 100 kHz; the official IDF touch IO macro
also selects 100 kHz. CH32 holds LCD/TP reset low for 200 ms, then waits
300 ms after release. TP_IRQ is on CH32 EXIO5 and touch is polled.
The two existing photographs are center-cropped to 170x320, with left/right
swipes switching between them.

| Module signal | ESP32-CAM-LCD-XX connection |
| --- | --- |
| SCLK / MOSI / LCD_CS / LCD_DC | GPIO14 / GPIO13 / GPIO15 / GPIO33 |
| TP_SCL / TP_SDA | GPIO23 / GPIO25 |
| LCD_RST / TP_RST | CH32 EXIO0 / EXIO1 |
| LCD_BL | CH32 PWM |
| TP_IRQ | CH32 EXIO5 (input; polling used) |
| VCC / GND | 3.3 V / GND for the ESP32 carrier |

Use the carrier wiring above; the official generic ESP32-S3 example uses
different GPIO numbers. The Wiki requires matching supply and logic levels;
use 3.3 V with the ESP32 carrier. Check connector signal labels when using
the module's 12-pin header or 18-pin FPC connector.

Reference: https://www.waveshare.net/wiki/1.9inch_Touch_LCD
Official example: https://files.waveshare.net/wiki/1.9inch%20Touch%20LCD/1.9inch_Touch_LCD_ESP32.zip
After flashing, check full-screen alignment, RGB colors, all four touch
corners, touch release, both swipe directions and backlight operation.

### 1.9-inch startup image

The 1.9-inch adapter turns off CH32 backlight PWM before resetting the LCD,
including when CH32 retains a previous brightness across an ESP32 restart.
This module's LCD_BL is active-low: 0% brightness writes PWM=255, while
100% brightness writes PWM=0, matching the vendor's inverted PWM setup.
The panel remains off while LVGL creates and draws the first image. A full
refresh is forced under the LVGL lock, then the SPI display-on command
waits for queued pixel transfers to finish before the backlight is enabled.
This prevents uninitialized LCD RAM from appearing as startup noise.

## 1.85-inch touch timeout recovery

The 1.85-inch variant uses a local CST816S adapter with 100 kHz I2C and a
50 ms transfer timeout. This avoids the stock ESP-IDF panel-IO adapter's
infinite wait on a stuck I2C transaction, which can starve taskLVGL's CPU
and trigger the idle-task watchdog. CH32 also uses 100 kHz for this variant.

A failed read clears the cached contact and backs off for 100 ms. After
three consecutive failures the adapter resets the I2C bus and pulses only
TP_RST through CH32 EXIO1, then waits 1 s before trying again. LCD_RST stays
released during touch recovery. Recovery delays yield to other tasks; a
permanent wiring fault still requires hardware correction. Diagnostics
include SDA/SCL levels and recovery status. No managed dependency is edited.

The initial CH32 sequence now holds LCD/TP reset low for 200 ms and waits
300 ms after release. Test touch release, swipes, long idle periods and
recovery on the actual 1.85-inch module after rebuilding and flashing.
