# smartWatch

[工程文件导航](docs/工程导航.md) · 从启动流程、界面、任务和外设定位源文件。

本工程面向 FS-STM32U5 V2.0 核心板和 FS_2.8_SPI V5.5 电容屏，使用 STM32U575RIT6、FreeRTOS 10.6.2 和 LVGL 8.3.11。默认显示横屏触摸测试页。

| 启动界面 | 点击两次后 |
| --- | --- |
| ![首屏](docs/first.png) | ![点击两次](docs/tapped.png) |

预览图由电脑端模拟 SPI 接口接收 LVGL 刷新数据后还原。右下角的 FPS 和 CPU 数值来自模拟时钟，不能用于判断开发板性能。

## 编译与上板

1. 用 Keil µVision 5 打开 [smartWatch.uvprojx](MDK-ARM/smartWatch.uvprojx)。本机验证环境为 Arm Compiler 6.22 和 Keil.STM32U5xx_DFP 3.0.0。HAL、FreeRTOS、LVGL 源码已放在工程内。
2. 选择 smartWatch 目标并执行 Rebuild。生成的固件为 `MDK-ARM/smartWatch/smartWatch.hex`，应用起始地址为 `0x08000000`。工程面向 TrustZone 关闭的芯片。
3. 断电后连接核心板 J1 和屏幕 J3，核对排线方向。连接 SWD 下载器后上电，按实际调试器选择下载配置并烧录。
4. 复位后检查 LED3 每 500 ms 翻转一次，USART1 每秒输出一次 `smartWatch taskLog #N`。串口使用 115200、8N1，按核心板 J6 跳线选择串口通路。
5. 屏幕应显示 **Hello Makeru!**。按下并松开 **Click Me**，观察计数变为 **Taps: 1**，再次点击应继续递增。右下角为 LVGL 性能监视器。

要运行官方 Widgets 示例，在 [watch_ui.c](App/watch_ui.c) 中把 `WATCH_WIDGETS_DEMO` 改为 `1` 后重新编译。恢复为 `0` 即可切回测试页。

## 接线与时序

| 功能 | MCU 引脚 | 配置 |
| --- | --- | --- |
| 外部晶振 | PH0、PH1 | 12 MHz，PLL1 M=3、N=40、R=1，系统主频 160 MHz |
| ILI9341 SPI1 | PA5、PA6、PA7 | SCK、MISO、MOSI，模式 0，10 MHz，8 位，MSB 优先 |
| 屏幕控制 | PA4、PA8、PB10 | D/CX、复位、背光。屏上 CSX 接地，PA4 用作普通输出 |
| FT6336G I²C1 | PB6、PB7 | SCL、SDA，7 位地址 0x38 |
| 触摸控制 | PA11、PB5 | 复位、INT。按屏板 R18 接通、R19 未装配置，轮询读取坐标 |
| 调试与状态 | PA13、PA14、PC13 | SWDIO、SWCLK、LED3 |
| USART1 | PA9、PA10 | TX、RX |

[watch_display.c](App/watch_display.c) 采用屏幕供应商的 2.8 英寸初始化序列。横屏 320 × 240，以照片中的灰色排线朝上为正向。ILI9341 的 `0x36` 命令写入 `0xA8`（MY、MV、BGR），对应 FT6336G 触摸映射 `x = 319 - raw_y`、`y = raw_x`。核对时看标题是否在上方、性能数据是否在右下角，再点击按钮并检查四角触摸。

## 调度与内存

- TIM7 提供 HAL 毫秒时基，SysTick 用于 FreeRTOS。LVGL 直接读取 1 kHz 的 `xTaskGetTickCount()`。
- [app_freertos.c](Core/Src/app_freertos.c) 中的 taskLVGL 独占 LVGL，栈 4096 个 32 位字。每轮 `lv_timer_handler()` 返回后延时 5 ms。其他任务更新 UI 时应通过队列传递数据。
- 显示使用 20 行 RGB565 单缓冲区，共 12,800 字节。LVGL 交换像素字节序，SPI 阻塞发送完成后才释放缓冲区。全屏刷新时处理时间会超过 5 ms。
- FreeRTOS 配置 heap_4、64 KiB 堆、栈溢出检查和浮点上下文保存。LVGL 内存池独立分配 96 KiB。启动文件的主栈和 C 堆各为 4 KiB。

## CubeMX 维护

使用 STM32CubeMX 6.19.0、STM32Cube FW_U5 V1.9.0 和 X-CUBE-FREERTOS 1.3.1 打开 [smartWatch.ioc](smartWatch.ioc)。保留用户代码选项已开启。板级驱动和界面位于 `App/`，LVGL 配置位于 [lv_conf.h](Core/Inc/lv_conf.h)。

如重新生成后 Keil 缺少应用或 LVGL 分组，请关闭工程，在本目录执行 `python tools/update_keil.py`（Python 3.9 及以上），再打开工程重编译。该脚本根据本地源码重建分组及头文件路径。

LVGL 源码和 Widgets 示例来自随附的 8.3.11 源码目录，许可见 [LVGL LICENCE](Middlewares/Third_Party/lvgl/LICENCE.txt)。其他第三方许可随对应组件保留。
