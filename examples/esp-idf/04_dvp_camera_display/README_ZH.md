# ESP32-CAM-LCD-XX 统一摄像头预览工程

[English](README.md) | [开发板说明与选型表](../../../README_ZH.md)

本工程支持九种尺寸屏幕、十个硬件选项。使用 `idf.py menuconfig` 选择当前连接的屏幕。每次编译只选用对应的预览程序和板级 LCD 初始化代码。屏幕参数可与 [03_LCD_XX](../03_LCD_XX/README_ZH.md) 对照。

屏幕选择为编译时配置，不会自动检测屏幕；更换屏幕后需要重新选择、编译和烧录。

## 硬件与软件环境

- 开发板：ESP32-CAM-LCD-XX，经典 **ESP32-WROVER / N16R8**，16 MB Flash、8 MB Quad PSRAM。
- 编译目标：`esp32`，不是 `esp32s3`。
- ESP-IDF：本工程以 **6.1.0** 为适配版本，最低要求为 6.1.0，CMake 最低版本为 3.22。
- 组件依赖：`espressif/esp32-camera`、`espressif/esp_jpeg`、`espressif/esp_lcd_st7796`，由组件管理器和 `dependencies.lock` 管理。

## 选择屏幕、编译和烧录

在 ESP-IDF 6.1.0 终端中进入工程目录，确认版本并选择屏幕。工程已指定 `esp32` 目标，无需重复运行 `set-target`。

```powershell
# 从仓库根目录进入示例
Set-Location 'examples/esp-idf/04_dvp_camera_display'
idf.py --version
idf.py menuconfig
```

进入以下菜单：

```text
ESP32-CAM-LCD-XX hardware
  -> LCD module
```

新建配置时默认选择 **1.46-inch 412x412 (SPD2010, QSPI)**。已有 `sdkconfig` 时沿用之前保存的屏幕。选中实际连接的屏幕后，保存并退出，然后执行：

```powershell
idf.py build
idf.py -p COMx flash monitor
```

将 `COMx` 替换为开发板实际串口。串口启动日志会输出 `Selected LCD:`，可核对当前固件的屏幕选择。

之后切换屏幕时，重新运行 `idf.py menuconfig`，修改 `LCD module` 并保存，再执行 `idf.py build` 和烧录即可。**无需删除 `build`、手工修改源码或重复执行 `set-target`。** 当前选择保存于工程的 `sdkconfig`。

选择 1.85 寸屏幕后，同一菜单还会显示摄像头 XCLK 频率选项，默认 20 MHz；原预览程序检测到 OV5640 后会将其调整为 16 MHz。

## 各屏幕的预览行为

长方形屏幕将摄像头 320×240 画面的长边对应屏幕长边，再按可视范围等比缩放并居中。默认保留完整的 4:3 画面，不裁剪。圆屏和方屏保持原方向，圆屏按内接矩形计算，确保四角可见。空白区域为黑色，只在启动时清屏一次。

`menuconfig` 中的分辨率是屏幕原生尺寸，下表列出旋转后的显示尺寸。2.0 和 2.8 寸默认刚好铺满。其他屏幕需要铺满时，可在 `ESP32-CAM-LCD-XX hardware` 中关闭 `Keep camera aspect ratio (4:3, with borders)`。铺满会改变画面比例，圆屏边缘的直线会弯曲。

| 屏幕选项 | LCD 控制器与接口 | 屏幕分辨率 | 默认预览尺寸 |
| --- | --- | --- | --- |
| 1.46 寸 | SPD2010，QSPI | 412×412 圆屏 | 324×243 |
| 1.47 寸 | JD9853，SPI | 320×172 横屏 | 228×171 |
| 1.54 寸 | ST7789S，SPI | 240×240 | 240×180 |
| 1.83 寸 | ST7789P，SPI | 284×240 横屏 | 284×213 |
| 1.85 寸 | ST77916，QSPI | 360×360 圆屏 | 284×213 |
| 1.9 寸 | ST7789V2，SPI | 320×170 横屏 | 224×168 |
| 2.0 寸 | ST7789T3，SPI | 320×240 横屏 | 320×240 |
| 2.8 寸 V1 / V2 | ST7789，SPI | 320×240 横屏 | 320×240 |
| 3.5 寸 | ST7796S，SPI | 480×320 横屏 | 424×318 |

### 摄像头自动识别

十个屏幕选项均支持 OV3660 和 OV3640。一次接一个模组，断电更换后重新上电即可，同一屏幕无需更改配置或重刷。启动时先输出 XCLK，再通过 CH32 拉低 PWDN，读取 SCCB 地址 `0x3C` 的 `0x300A`、`0x300B`。读失败会保持 XCLK 并用 PWDN 脉冲重试。串口输出原始 PID、驱动确认的型号、采集格式和实际 XCLK。

- OV3660 的 PID 为 `0x3660`，默认 20 MHz，硬件 JPEG 质量参数 6。解码为 LCD 字节序的 RGB565 后缩放。
- OV3640 的原始 PID 为 `0x3640` 至 `0x364F`，以 14 MHz 开始采集。首帧超时或不完整时依次尝试 12 MHz、10 MHz。只接收完整的 153600 字节 RGB565 帧，直接缩放，无需 JPEG 解码。

2.8 V2 与其他共用 SPI 驱动的屏幕启动时会先读取 SDA 和 SCL。总线空闲时直接交给 I2C 驱动，若有低电平则启动摄像头时钟并尝试恢复。若出现 `shared bus stuck before CH32 access`，程序尚未读到摄像头 PID。先完全断电，拔下摄像头再上电，观察 `CH32 initialized` 是否出现，随后断电检查摄像头及屏幕排线。

### 50 Hz 抗频闪

OV3660 和 OV3640 默认启用 50 Hz 抗频闪。程序根据实际 XCLK、行长和帧长计算 10 ms 对应的曝光行数，并写入各自的自动曝光寄存器。OV3640 以最终通过首帧检测的时钟计算。串口出现 `50 Hz anti-flicker: step=... lines, bands=...` 表示寄存器读回一致。若时序或读回异常，串口会报警并继续预览。此设置用于减轻灯光引起的明暗条纹，实际效果取决于光源的调光方式。

### 刷新与同步

CPU1 准备 PSRAM 后缓冲，CPU0 交替使用两个内部 DMA 缓冲区发送 RGB565 数据。2.8 寸 V1 / V2 每次最多发送 40 个面板原生行，其他屏幕最多 16 行。上一条传输完成后才提交下一条，最后一条传输完成后才允许复用前缓冲。1.46 寸 SPD2010 的默认预览起点为 (44,84)，满足起始列按 4 像素对齐的要求。各分支保留 `CAMERA_GRAB_LATEST`。

3.5 寸 ST7796S 使用两个 320×240 原帧缓冲。OV3660 直接解码到后缓冲，OV3640 将完整的 RGB565 原帧复制到后缓冲。发送上一条画面时，CPU0 把下一条直接缩放到内部 DMA 缓冲，无需在 PSRAM 中存取放大后的整帧。默认仍居中显示 424×318，关闭等比显示后铺满 480×320。

3.5 寸串口日志中的 `avg camera wait` 是平均等待摄像头取帧的时间，`avg submit` 包括解码或复制、等待前缓冲可用和归还摄像头帧。`avg LCD write` 包括分条缩放和传输。这些时间以微秒为单位，写屏与下一帧准备可以重叠，不能直接相加。

2.0 寸和 2.8 寸 V1 / V2 使用 40 MHz SPI，RGB565 高字节先发。串口的 `avg LCD write` 和 `max LCD write` 分别表示每个统计周期内的平均和最长单帧写屏时间，单位为微秒，不包含等待 TE 的时间。

2.8 寸 V1 / V2 在后台转置像素，保留控制器的单轴镜像，使横屏画面按面板原生行序写入。串口显示 `native scan order: 240 pixels x 320 rows` 时，320×240 全屏画面分 8 次写入。40 MHz 下纯像素传输至少需要 30.72 ms，超过默认约 39 Hz 面板的一个扫描周期。标准接口没有 TE 同步，仍可能出现撕裂。

全屏下移动物体仍明显错位时，可在 `idf.py menuconfig` 的 `ESP32-CAM-LCD-XX hardware` 菜单中打开 `Reduce tearing with a centered 248x186 preview`。保持等比显示开启、60 Hz 选项关闭。画面完整居中，左右各留 36 像素、上下各留 27 像素。每个原生行写入 186 像素，理论传输时间 74.4 微秒，接近面板标称的 74.6 微秒。实际写入还包括命令和调度开销。

若观察到屏幕闪烁，可启用 `Use original 60 Hz panel timing on 2.8-inch LCD` 恢复原始扫描时序，此时低撕裂缩放选项不可用。面板刷新率与摄像头的 50 Hz 抗频闪设置相互独立。

双缓冲避免覆盖正在发送的画面。LCD 面板独立扫描显存，未接 TE 同步信号时，快速移动画面仍可能出现撕裂。仅在确认圆屏的 TE 输出接到 GPIO12 时开启 `Synchronize round LCD to QSPI_TE on GPIO12`。此选项默认关闭，开启后每帧等待新的 TE 上升沿，超时后记录警告并继续异步刷新。即使接入 TE，也需上板确认整帧写入时间能匹配面板扫描周期。

### 新增 SPI 屏幕的参数与接线

| 屏幕 | SPI 时钟 / 模式 | LCD RAM 偏移 | CH32 背光 | LCD/TP 复位低电平 / 释放等待 |
| --- | --- | --- | --- | --- |
| 1.47 寸 | 40 MHz / 0 | (0, 34) | 高电平有效 | 20 / 250 ms |
| 1.54 寸 | 40 MHz / 0 | (0, 0) | 高电平有效 | 200 / 300 ms |
| 1.9 寸 | 40 MHz / 0 | (0, 35) | 低电平有效 | 200 / 300 ms |
| 2.0 寸 | 40 MHz / 3 | (0, 0) | 高电平有效 | 200 / 300 ms |
| 2.8 寸 V1 / V2 | 40 MHz / 3 | (0, 0) | 高电平有效 | 200 / 500 ms |

新增屏幕使用载板接线：SCLK / MOSI / CS / DC = GPIO14 / GPIO13 / GPIO15 / GPIO33，I2C SCL / SDA = GPIO23 / GPIO25；LCD_RST / TP_RST = CH32 EXIO0 / EXIO1，摄像头 PWDN = EXIO2，背光由 CH32 PWM 控制，EXIO5 保留为输入。CH32 地址为 0x24，I2C0 同时供摄像头 SCCB 使用。1.9 寸 CH32 使用 100 kHz，其余新增屏幕为 400 kHz。使用载板引脚定义，不采用通用 ESP32-S3 示例的 GPIO 编号。

2.0 与 2.8 寸分别保留参考工程各自的电源、porch、RAMCTRL 和 gamma 设置。1.47 寸使用从参考工程复制的 JD9853 驱动及其授权文件。除 2.8 寸外的长方形屏幕通过控制器交换坐标轴和单轴镜像实现横屏。所有新增屏幕均使用 RGB565、RGB 顺序、颜色反转，JPEG 解码时交换 RGB565 字节以匹配 SPI 传输顺序。

新增分支在复位前关闭背光，清黑屏并写入第一帧后才打开显示和 80% 背光，避免启动时显示未初始化的显存。像素发送完成前不会覆盖 DMA 帧缓冲。2.8 寸 V1/V2 的 LCD 初始化相同，本工程不读取它们不同的触摸芯片。

各款屏幕的 CH32 I/O 扩展器设置、上电时序、I2C 总线、背光、SPI/QSPI 时钟和镜像方向均保留在各自的驱动中。1.85 寸仍保留 OV2640 预热和 OV5640 时钟调整，已移除原有的 8 FPS 限制。

## 功能范围

工程运行本地摄像头预览，不启动 Wi-Fi、HTTP 网页或其他网络服务，也没有引入 LVGL 前端。

仅 1.46 寸分支保留原来的 SPD2010 触摸控制器初始化和固件版本读取；当前应用没有触摸界面或触摸交互。选择屏幕不会自动增加触摸 UI。

## 统一默认配置

全部屏幕选项共用 `sdkconfig.defaults`，默认值如下：

| 配置 | 默认值 |
| --- | --- |
| Flash 容量 / 频率 | 16 MB / 40 MHz |
| PSRAM | Quad，40 MHz，启动初始化与内存测试开启 |
| PSRAM 分配方式 | `CONFIG_SPIRAM_USE_CAPS_ALLOC=y`，通过 capability 分配接口使用 |
| CPU 频率 | 240 MHz |
| 编译优化 | 性能优化 `CONFIG_COMPILER_OPTIMIZATION_PERF=y` |
| 摄像头驱动任务核心 | `CONFIG_CAMERA_CORE0=y` |
| CPU1 idle task 看门狗检查 | 关闭；CPU0 idle task 检查仍保留 |
| JPEG 帧缓冲配置 | 自定义 131072 字节 |

LCD 的 SPI/QSPI 时钟仍由所选分支驱动决定，不等同于 Flash/PSRAM 时钟。

`sdkconfig.defaults` 用于创建默认配置；已有 `sdkconfig` 的工程会保留用户保存的配置。如需调整内存频率或任务设置，请通过 `menuconfig` 修改。

## 工程结构与验证记录

```text
04_dvp_camera_display/
├── main/
│   ├── Kconfig.projbuild       # 屏幕选择菜单
│   ├── CMakeLists.txt          # 按选择编入对应源码
│   ├── main.c                 # 公共入口与当前屏幕日志
│   ├── camera_preview.h       # 预览启动接口
│   ├── preview_camera.c       # XCLK、SCCB 型号识别和采集参数
│   ├── preview_display.c      # JPEG / RGB565 全帧缩放、同步和 DMA 刷屏
│   ├── preview_display.h      # 公共显示接口
│   └── variants/
│       ├── 1_46/
│       ├── 1_83/
│       ├── 1_85/
│       ├── 3_5/
│       └── spi_camera/        # 新增 SPI 屏幕共用预览、CH32 和按配置选择的 LCD 初始化
├── sdkconfig.defaults
├── partitions.csv
└── dependencies.lock
```

各分支实现 `camera_preview_start()`，由公共入口调用。原有四个分支保留各自驱动；新增六个硬件选项共用 `spi_camera`，由配置选择屏幕尺寸、初始化序列、复位时序和背光极性，仅 1.47 寸编入 JD9853 驱动。工程不依赖参考工程目录，移植后可独立构建。

核对启动日志中的 `Selected LCD` 和 `full frame`。2.8 寸 V2 默认应显示 `full frame 320x240 -> 320x240 at (0,0), LCD 320x240`。用四角有标记的画面检查视野，用圆形物体检查比例，用移动的竖线检查撕裂。串口每约 2 秒输出完成传输的 FPS 和最大帧间隔 `max frame interval`，可用来定位卡顿。1.9 寸还应检查重启时背光及首帧。
