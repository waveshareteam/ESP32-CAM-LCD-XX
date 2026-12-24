# CH32V003 I/O test

[简体中文](README_ZH.md) | [Board guide](../../../README.md)

## Run

Connect the board by USB. Disconnect external outputs from EXIO0 through EXIO7 because the test drives all eight pins. Run in this directory with ESP-IDF 6.1.0 and replace `COM5` with your port.

```sh
idf.py build
idf.py -p COM5 flash monitor
```

## Expected output

After `IO expander initialization completed`, the pins toggle low and high for ten cycles. The test then prints ten input masks followed by `Test completed`. Each bit reflects one pin. The value depends on the connected circuits.

If initialization fails, check the CH32V003 at I2C address `0x24` on SDA GPIO25 and SCL GPIO23. The small test image uses a 2 MB flash configuration.
