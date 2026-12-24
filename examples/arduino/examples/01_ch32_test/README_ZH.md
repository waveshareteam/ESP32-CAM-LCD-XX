# CH32V003 扩展口测试

[English](README.md) | [开发板与库设置](../../../../README_ZH.md)

## 怎么运行

测试会同时驱动 EXIO0 至 EXIO7。请断开可能与这些引脚对驱的外部信号，再用 USB 数据线连接开发板。

使用 Arduino-ESP32 4.0.0 和随附的 `CamLCD_Drivers`，打开 [01_ch32_test.ino](01_ch32_test.ino)，选择 `ESP32 Dev Module` 和实际串口，上传后打开 115200 波特串口监视器并复位。

## 预期现象

八路输出每 250 ms 翻转一次，完成 10 轮后切换为输入，每 500 ms 打印一次 `input mask`，共 10 次。看到 `CH32V003 test completed` 表示流程结束。输入掩码取决于外部接线。

若出现 `CH32 init failed`，检查 I2C 总线上的 SDA GPIO25、SCL GPIO23 和地址 `0x24`。
