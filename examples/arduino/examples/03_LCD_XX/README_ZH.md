# LVGL 控件和滑动切图

[English](README.md) | [开发板设置与屏幕选型表](../../../../README_ZH.md)

## 怎么运行

断电安装触摸屏。使用 Arduino-ESP32 4.0.0，加载随附的 `CamLCD_Drivers` 和 `CamLCD_LVGL`，打开 [03_LCD_XX.ino](03_LCD_XX.ino)。

1. 在 [config.h](config.h) 中修改 `LCD_MODULE`，默认 `LCD_154`。2.8 寸 V1 选 `LCD_28`，V2 选 `LCD_28_V2`。
2. 设置 `CONFIG_LCD_MODE_IMAGES`。`0` 显示 LVGL 控件，`1` 显示可滑动切换的两张照片。
3. 选择 `ESP32 Dev Module`、16 MB Flash、3 MB APP 分区并启用 PSRAM，编译上传。

## 预期现象

在 115200 波特串口监视器中检查 `LCD` 后的型号与分辨率。默认模式下拖动滑块或点击标签页验证触摸。图片模式下左右滑动切换照片。若有画面但触摸无反应，先检查屏幕版本和排线。
