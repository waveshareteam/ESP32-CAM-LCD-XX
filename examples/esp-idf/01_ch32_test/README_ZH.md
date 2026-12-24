# CH32V003 扩展口测试

[English](README.md) | [开发板说明](../../../README_ZH.md)

## 怎么运行

用 USB 数据线连接开发板。测试会主动驱动 EXIO0 至 EXIO7，请先断开接到这些引脚上的外部输出。使用 ESP-IDF 6.1.0 终端在当前目录执行以下命令，把 `COM5` 替换为实际端口。

```sh
idf.py build
idf.py -p COM5 flash monitor
```

## 预期现象

串口显示 `IO expander initialization completed` 后，八路扩展口同步输出低、高电平，循环 10 次。随后转为输入，打印 10 次掩码并显示 `Test completed`。每一位对应一路输入，数值取决于接线。

初始化失败时，检查 I2C 地址 `0x24`、SDA GPIO25 和 SCL GPIO23。此测试程序较小，默认采用 2 MB Flash 配置。
