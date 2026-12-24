# DVP 摄像头本地预览

[English](README.md) | [开发板设置与屏幕选型表](../../../../README_ZH.md)

## 怎么运行

1. 断电后连接屏幕与摄像头。使用 Arduino-ESP32 4.0.0 和随附的 `CamLCD_Drivers`，打开 [04_dvp_camera_display.ino](04_dvp_camera_display.ino)。
2. 在 [config.h](config.h) 中将 `LCD_MODULE` 改为实际屏幕，默认 `LCD_28_V2`。保留 `CONFIG_PREVIEW_KEEP_ASPECT` 为 `1` 可显示完整的 4:3 画面。
3. 选择 `ESP32 Dev Module`、16 MB Flash、3 MB APP 分区并启用 PSRAM，上传并打开 115200 波特串口监视器。

## 预期现象

串口输出 `DVP preview` 和屏幕型号，随后屏幕显示实时画面。等比模式下部分屏幕会有黑边。出现 `PSRAM unavailable` 时检查工具菜单的 PSRAM，重新编译上传。

此示例无需联网，也没有触摸操作。测试触摸请运行 [03_LCD_XX](../03_LCD_XX/README_ZH.md)。
