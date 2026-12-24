<div align="center">
  <h1>ESP32-CAM-LCD-XX</h1>
  <p><strong>ESP32-WROVER 摄像头与触摸屏开发板</strong></p>
  <p><a href="README.md">English</a> | <strong>简体中文</strong></p>
  <p><a href="examples/esp-idf/">ESP-IDF</a> &middot; <a href="examples/arduino/examples/">Arduino</a> &middot; <a href="hardware/schematic/ESP32-CAM-LCD-XX.pdf">原理图</a></p>
</div>

## 从哪个示例开始

只测屏幕和触摸时运行 **03**。要在屏幕上直接看摄像头画面，运行 **04**，无需配网。要在电脑或手机浏览器里看画面，运行 **02**。

| 示例 | 功能 | ESP-IDF | Arduino |
| --- | --- | --- | --- |
| 01_ch32_test | CH32V003 扩展口输出翻转和输入回读 | [运行说明](examples/esp-idf/01_ch32_test/README_ZH.md) | [运行说明](examples/arduino/examples/01_ch32_test/README_ZH.md) |
| 02_simple_video_server | OV3660 / OV3640 局域网视频与 MJPEG 推流 | [运行说明](examples/esp-idf/02_simple_video_server/README_ZH.md) | [运行说明](examples/arduino/examples/02_simple_video_server/README_ZH.md) |
| 03_LCD_XX | LVGL 控件、触摸和滑动切图 | [运行说明](examples/esp-idf/03_LCD_XX/README_ZH.md) | [运行说明](examples/arduino/examples/03_LCD_XX/README_ZH.md) |
| 04_dvp_camera_display | DVP 摄像头本地预览 | [运行说明](examples/esp-idf/04_dvp_camera_display/README_ZH.md) | [运行说明](examples/arduino/examples/04_dvp_camera_display/README_ZH.md) |

## 开发环境

本项目面向经典 ESP32-WROVER N16R8，配备 16 MB Flash 和 8 MB Quad PSRAM。断电后再插拔屏幕和摄像头。示例 01 会主动驱动 EXIO0 至 EXIO7，测试前断开可能与扩展口对驱的外部信号。

### ESP-IDF 6.1.0

在已激活的 ESP-IDF 终端中从仓库根目录运行以下命令。将 `COM5` 换成实际端口。首次编译需要下载托管组件。

```sh
cd examples/esp-idf/03_LCD_XX
idf.py menuconfig
idf.py build
idf.py -p COM5 flash monitor
```

目标芯片为 `esp32`。在 `ESP32-CAM-LCD-XX hardware` 下选择 `LCD module`。03 和 04 首次生成配置时均默认 1.46 寸，已有 `sdkconfig` 时沿用本机设置。02 在 `Example Connection Configuration` 中设置 Wi-Fi。

### Arduino-ESP32 4.0.0

将 Arduino IDE 的项目文件夹设为 `examples/arduino`，重启 IDE 并打开对应目录下的同名 `.ino` 文件。也可将[随附的两个库](examples/arduino/libraries/)放入现有项目文件夹的 `libraries` 目录。03 已包含定制的 LVGL 8.3.11。

| 工具菜单 | 取值 |
| --- | --- |
| 开发板 | ESP32 Dev Module |
| Flash Size | 16MB (128Mb) |
| Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) |
| PSRAM | Enabled |
| 串口监视器 | 115200 波特 |

在各草图的 `config.h` 里修改 `LCD_MODULE`。03 默认 `LCD_154`，04 默认 `LCD_28_V2`。更换屏幕后需重新编译上传。02 的网络凭据单独保存在 `wifi_local.h`。

## 屏幕选型

| 尺寸（英寸） | 原生分辨率 | LCD 控制器 | Arduino 宏 |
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

2.8 寸 V1 使用 CST328，V2 使用 CST3530。屏幕能显示但触摸无响应时，先核对版本。04 只显示预览画面，不提供触摸界面。

## 资料与发布

- [原理图](hardware/schematic/ESP32-CAM-LCD-XX.pdf) · [构建参数](.github/product.json) · [GitHub Actions](.github/workflows/build.yml)
- 本仓库提供示例源码。发布时排除 `sdkconfig`、`sdkconfig.old`、`wifi_local.h` 和已写入网络凭据的固件。第三方组件的许可文件保留在对应目录内。
