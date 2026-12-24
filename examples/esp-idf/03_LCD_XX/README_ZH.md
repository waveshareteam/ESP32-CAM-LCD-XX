# 触摸屏与 LVGL 演示

[English](README.md) | [开发板说明与选型表](../../../README_ZH.md)

## 怎么运行

断电后接好屏幕，连接 USB。在当前目录的 ESP-IDF 6.1.0 终端运行 `idf.py menuconfig`，进入 `ESP32-CAM-LCD-XX hardware`。

1. 在 `LCD module` 中选择实物型号。全新配置默认 1.46 寸。2.8 寸 V1 和 V2 的触摸控制器不同，需要分开选择。
2. 在 `Display mode` 中选择 `LVGL Widgets Demo` 或 `Image Swipe`。保存退出。
3. 运行 `idf.py build` 和 `idf.py -p COM5 flash monitor`，把 `COM5` 替换成实际端口。

## 预期现象

默认控件模式下，左右滑动切换标签页，上下滚动列表，点击输入框测试键盘。圆屏边角会裁去部分矩形内容。图片模式下，左右滑动切换两张照片。

## 替换图片与排查

用未压缩的 24 位 BMP 替换 `main/assets/img1.bmp` 和 `img2.bmp`。图片模式构建时，[convert.py](main/assets/convert.py) 会按目标尺寸等比缩放、居中裁剪并生成 RGB565 数据。控件模式不转换图片。

黑屏时先核对 `LCD module` 与 PSRAM 启动日志。显示正常但触摸失效时，核对模组版本和触摸排线。各屏幕的初始化、触摸恢复和测试记录见[英文技术说明](README.md)。
