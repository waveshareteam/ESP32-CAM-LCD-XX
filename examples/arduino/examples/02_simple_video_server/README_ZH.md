# 摄像头网页服务

[English](README.md) | [开发板与库设置](../../../../README_ZH.md)

## 怎么运行

1. 断电后连接 OV3660 或 OV3640，接上 USB。使用 Arduino-ESP32 4.0.0 和随附的 `CamLCD_Drivers`。
2. 首次使用时，将 [wifi_local.h.example](wifi_local.h.example) 复制为同目录的 `wifi_local.h`，填写 `WIFI_SSID` 和 `WIFI_PASSWORD`。已有该文件时直接修改。请使用可信的 2.4 GHz 网络。
3. 打开 [02_simple_video_server.ino](02_simple_video_server.ino)，选择 `ESP32 Dev Module`、16 MB Flash、3 MB APP 分区并启用 PSRAM，上传并打开 115200 波特串口监视器。

## 预期现象

同一局域网内的设备可打开串口打印的 `Web` 地址。直接访问 `http://<IP>:81/stream` 可查看 MJPEG 视频。若 `esp-web.local` 无法解析，使用串口显示的 IP。

未填写 SSID 时程序会提示设置网络并停止初始化。页面有响应但无视频时，检查 PSRAM 和摄像头日志。默认宽度为 320，OV3660 还可在 [config.h](config.h) 中将 `CAMERA_FRAME_WIDTH` 改为 640 或 800。OV3640 固定使用 QVGA。

`wifi_local.h` 已加入忽略列表。分享源码或固件前检查其中是否包含网络凭据。
