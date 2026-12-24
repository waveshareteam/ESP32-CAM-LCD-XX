# CH32V003 I/O test

[简体中文](README_ZH.md) | [Board and library setup](../../../../README.md)

## Run

Disconnect external outputs from EXIO0 through EXIO7 before connecting USB. This test drives all eight lines together.

Use Arduino-ESP32 4.0.0 and the bundled `CamLCD_Drivers`. Open [01_ch32_test.ino](01_ch32_test.ino), select `ESP32 Dev Module` and your port, then upload. Open the serial monitor at 115200 baud and reset the board.

## Expected output

The outputs alternate every 250 ms for ten cycles. The sketch switches to input mode and prints ten `input mask` readings 500 ms apart, followed by `CH32V003 test completed`. Readings depend on the external circuit.

For `CH32 init failed`, check SDA GPIO25, SCL GPIO23 and I2C address `0x24`.
