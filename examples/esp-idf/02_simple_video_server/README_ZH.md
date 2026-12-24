# 摄像头网页服务

[English](README.md) | [开发板说明](../../../README_ZH.md)

## 怎么运行

断电后接入 OV3660 或 OV3640，然后连接 USB，在当前目录打开 ESP-IDF 6.1.0 终端。

1. 执行 `idf.py menuconfig`，进入 `Example Connection Configuration`，填写可信 2.4 GHz 网络的 `WiFi SSID` 和 `WiFi Password`，保存退出。
2. 执行 `idf.py build`，再用 `idf.py -p COM5 flash monitor` 烧录。请替换实际端口。工程直接嵌入 [frontend/gzipped](frontend/gzipped/) 下的资源，使用自带网页无需重新构建前端。
3. 在串口查看分配到的 IP。同一局域网内打开 `http://<IP>/` 查看网页，或访问 `http://<IP>:81/stream` 获取 MJPEG 流。

## 预期现象

串口输出摄像头 PID 和 `camera web server is ready`，默认采集分辨率为 320×240。若 `http://esp-web.local/` 无法解析，改用 IP。网页能打开但没有画面时，检查摄像头初始化日志和端口 81。仅在可信局域网使用，避免分享本地 `sdkconfig` 文件和含有网络凭据的固件。

![摄像头网页](pic/camera_web_pic.png)
