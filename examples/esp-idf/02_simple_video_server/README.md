# Camera web server

[简体中文](README_ZH.md) | [Board guide](../../../README.md)

## Run

With power off, connect an OV3660 or OV3640. Connect USB and open an ESP-IDF 6.1.0 terminal in this directory.

1. Run `idf.py menuconfig`. Under `Example Connection Configuration`, set `WiFi SSID` and `WiFi Password` for a trusted 2.4 GHz network. Save and exit.
2. Run `idf.py build` and `idf.py -p COM5 flash monitor` with your port. The build embeds the files in [frontend/gzipped](frontend/gzipped/). No frontend build is needed for the supplied page.
3. Find the assigned IP address in the log. Open `http://<IP>/` from the same LAN. The MJPEG stream is at `http://<IP>:81/stream`.

## Expected output

Look for the camera PID and `camera web server is ready`. The default capture size is 320×240. If `http://esp-web.local/` does not resolve, use the IP address. If only the page loads, check camera initialization and access to port 81. Keep the server on a trusted LAN and keep local `sdkconfig` files and credential-bearing binaries private.

![Camera viewer](pic/camera_web_pic.png)
