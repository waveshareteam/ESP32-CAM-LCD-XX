# Camera web server

[简体中文](README_ZH.md) | [Board and library setup](../../../../README.md)

## Run

1. Connect an OV3660 or OV3640 with power off, then connect USB. Use Arduino-ESP32 4.0.0 and the bundled `CamLCD_Drivers`.
2. For a new checkout, duplicate [wifi_local.h.example](wifi_local.h.example) as `wifi_local.h` in this directory. Set `WIFI_SSID` and `WIFI_PASSWORD` for a trusted 2.4 GHz network. Edit the existing file if present.
3. Open [02_simple_video_server.ino](02_simple_video_server.ino). Select `ESP32 Dev Module`, 16 MB flash, a 3 MB APP partition and enabled PSRAM. Upload and open the serial monitor at 115200 baud.

## Expected output

Open the printed `Web` address from a device on the same LAN. The direct MJPEG feed is at `http://<IP>:81/stream`. Use the printed IP if `esp-web.local` does not resolve.

With a blank SSID, the sketch prints a configuration reminder and stops initialization. If the page loads without video, check camera and PSRAM logs. The default width is 320. The OV3660 also accepts 640 and 800 via `CAMERA_FRAME_WIDTH` in [config.h](config.h). The OV3640 uses QVGA.

Git ignores `wifi_local.h`. Keep credentials out of shared archives and firmware.
