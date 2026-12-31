# smartWatch · STM32U575 智能手表

[Keil 工程](MDK-ARM/smartWatch.uvprojx) · [CubeMX 配置](smartWatch.ioc) · [工程导航与流程图](docs/工程导航.md) · [测试报告与验收清单](docs/测试报告.md)

面向 FS-STM32U5 V2.0 核心板、FS-STM32db V3.2 底板、扩展板和 FS_2.8_SPI V5.5 电容屏。STM32U575RIT6 主频 160 MHz，FreeRTOS 10.6.2 调度六个任务，LVGL 8.3.11 绘制 320 × 240 横屏界面。主工程已包含传感器驱动和界面，编译固件不依赖独立测试目录。

**本机烧录文件为工程根目录的 `smartWatch.hex`。** 用现有 WatchLink 时需手动选中它。程序默认的 `WatchLink_U575.hex` 和以前的 `UI_Test.hex` 都是旧固件。当前本地 HEX 已带入热点配置，请勿上传或公开分发。

![电脑端用模拟传感器驱动实际 LVGL 和 WatchLink 得到的六页预览](docs/preview.png)

预览图中的数据来自电脑测试输入。板端从真实外设读取，未接好传感器或数据无效时会显示占位符或离线状态。表盘右上角仅显示 Wi-Fi 连接状态。

## 首次上板

1. 断电后接好核心板、底板、扩展板和屏幕。核心板 J1 接屏板 J3，灰色排线朝上。底板 S2、S3、S4 均接 2–1，S2、S3 选择 MCU 一侧，S4 让 ESP-12F 的 GPIO0 保持上拉。开通有互联网的 2.4 GHz 手机热点。
2. 需要整板掉电后保持时间和当日步数时，装好 CR1220，将底板 S1 接 2–1 选择 BT1。无电池测试用 2–3 选择板载 3.3 V。只有主电源供电时，断电后不能保证保留备份域。
3. 烧录前确认芯片使用默认 Flash 映射、TrustZone 关闭、应用起始地址 `0x08000000`，先备份原固件中需要保留的数据。选择下面任一下载途径。
4. 复位后默认手动亮度 65%。首次启动未获得有效日期时显示「待校时」。热点连接后再等网络时间通过校验。点表盘右上角查看最近四条运行日志。

### 用现有 WatchLink 烧录和镜像

- 核心板 J6 接 3–5 和 2–4 选择 CH340E，或接 1–3 和 4–6 选择板载 Link 虚拟串口。只选一路，接对应 USB 数据口，关闭占用同一 COM 的软件。
- 打开 `WatchLink.exe`，选 COM 和本工程的 `smartWatch.hex`，点「开始烧录」。在确认框出现后按住 BOOT，按下并松开 RESET，再松开 BOOT。核对后确认，等待回读校验完成，在 BOOT 松开时按 RESET。片内下载使用 USART1、115200、8E1，需要板上启动选项允许 BOOT0 选择系统存储器。
- 表盘出现后点「连接设备」。镜像使用同一个 USART1、921600、8N1，可用鼠标点按、滑动和拖动亮度条。需要重发全屏时点「同步」。不连接电脑时板端仍可独立工作。
- 电脑亮度控件会退出自动调光。0% 会关闭背光，可从电脑拉回或复位。镜像显示数字像素，实际背光变化看实物屏幕。串口只传二进制协议，运行日志在表盘查看。

### 用 Keil 和 ST-Link 下载

打开 [smartWatch.uvprojx](MDK-ARM/smartWatch.uvprojx)，选择 `smartWatch` 目标，执行 Rebuild。确认 Debug 中选择对应 ST-Link 和 SWD，Utilities 使用调试驱动，再执行 Download。Keil 原生输出在 `MDK-ARM/smartWatch/smartWatch.hex`。下方构建脚本会在成功后同步根目录副本。

## 六个页面

| 页面 | 入口与操作 | 数据规则 |
| --- | --- | --- |
| 主表盘 | 点时钟、温湿度、心率或底部步数进入相应页面。点顶部无线区打开日志 | 时钟取 RTC，无线图标反映模块连接状态。累计步数按北京时间日期统计 |
| 运动 | 底部步数区，切换「开始时振动」后点「开始运动」 | 开启时 PC7 驱动马达短振约 200 ms，只在开始时触发。计步屏蔽振动和停转后 100 ms |
| 运动中 | 暂停、继续、停止和完成。返回表盘后可再点底部进入 | 暂停期间全天计步继续，本次计时和步数冻结。停止后保留小结。跨日只清全天数 |
| 血氧 | 轻放手指覆盖 MAX30102 光窗，点右下按钮可重新测量 | 心率信号分为未按上、不稳定（含初次采集）、正常（已有有效心率），硬件离线单独提示。后台持续采样，手指移开清空读数。5 秒形成首个心率窗口，连续三窗有效时约 7 秒得到首个稳定血氧值。波形来自红外样本 |
| 环境 | 点温湿度，关闭自动时拖动亮度条 | SHT20 读温度和相对湿度，AP3216C 读环境光。光感掉线时维持当前亮度，切回手动 |
| 时间设置 | 点表盘指针区，点「立即校时」 | 启动和成功校时一小时后自动同步。断网后有效 RTC 继续走时，首次无效时显示 `--:--:--` |

左右滑动可循环切换页面，子页左上角返回表盘。运动进行中，运动入口会直接回到正在记录的页面。

![运行日志、暂停、小结、测量、自动亮度和同步状态](docs/controls.png)

## 接线与外设分工

| 外设 | 引脚或地址 | 实现 |
| --- | --- | --- |
| ILI9341 | PA5 SCK、PA6 MISO、PA7 MOSI、PA4 DC、PA8 RST | SPI1 模式 0，10 MHz，屏板 CSX 接地。MADCTL 为 `MY \| MV \| BGR`，即 `0xA8` |
| 背光 | PB10 | 上电先置低，运行时改为 TIM2_CH3，2 kHz PWM |
| FT6336G | PB6 SCL、PB7 SDA，地址 0x38，PA11 复位、PB5 INT | 轮询首点，显示坐标为 `(319 - raw_y, raw_x)` |
| 四颗传感器 | 共用 PB6、PB7 | MPU6050 先探测 0x69 再试 0x68，MAX30102 为 0x57，AP3216C 为 0x1E，SHT20 为 0x40。均为 7 位地址 |
| 运动马达 | PC7 → 底板 J6 第 9 脚 → 扩展板 J1 第 9 脚 → Q11 → M1 | 输出高电平驱动，默认低电平。这里的底板 J6 与核心板串口跳线位置不同 |
| ESP-12F | PC12 TX → 模块 RX，PD2 RX ← 模块 TX | UART5，AF8，115200、8N1。底板网络标记 UART3，经 R1、R2 接到核心板 UART5 |
| RTC | PC14、PC15 | LSE 32768 Hz，预分频 127 和 255，24 小时制。BT1 仅给备份域供电 |
| WatchLink | PA9 TX、PA10 RX | USART1，GPDMA1 通道 0 发送，中断接收 |
| 调试与系统 | PA13、PA14，PH0、PH1 | SWD，12 MHz HSE。TIM7 给 HAL 计时，SysTick 给 FreeRTOS 计时 |

## 数据处理

- **步数**由 [MPU6050 驱动](App/Sensors/mpu6050.c)每次连读六轴，STM32 以 50 Hz 对三轴合加速度跟踪重力和零偏。正峰超过 0.055 g 并回落后，要求至少两个采样支持、峰宽 38–440 ms，步间隔至少 280 ms。这是软件计步算法，未加载 DMP 固件。RTC 的 DR0 保存日历有效标记，DR1 保存日期标记，DR2 每步更新。上电后首次得到有效日期时合并同日备份和等待校时期间的步数。
- **心率和血氧**沿用独立工程移植的 [Maxim MAXREFDES117 / RD117_MBED](App/Sensors/maxim_algorithm.c)。红光、红外各 100 Hz，每秒前移 100 组。保留峰间距筛选、有效范围检查、滤波边界保护及本板信号质量判定。心率按红外峰间距估算，血氧按双通道比值查表，连续三窗极差不超过 4 个百分点才取中位数。光路未做精度标定，结果仅供开发验证。
- **温湿度**沿用 Sensirion SHT2x Sample Code V1.2 的轮询、CRC 和换算方法，移植为[非阻塞状态机](App/Sensors/sht20.c)。约每秒采集一次，温湿两帧均通过校验后一起发布。
- **背光**每 125 ms 更新一次照度，用权重 0.25 的指数平滑。相邻锚点间线性插值，目标变化不到 3 个百分点时通常保持原目标，端点除外。每 50 ms 最多调整 3 个百分点。

| 照度 lx | 0 | 50 | 200 | 500 | 1000 | 2000 及以上 |
| --- | --- | --- | --- | --- | --- | --- |
| 背光 | 15% | 30% | 50% | 70% | 85% | 100% |

- **时间**沿用 ESP8266 AT 的 `CIPSNTPCFG` 和 `CIPSNTPTIME?`，模块直接返回 UTC+8。STM32 检查年月日、星期和时分秒，再写入并回读 RTC。确认连接失败后等待 5 秒重试（单次入网最多等 25 秒），已联网但取时失败约 30 秒重试。板端运行中仅时钟任务读写日历。
- **屏幕镜像**在 LVGL 刷新回调把同一份 RGB565 像素写给 SPI1 和 WatchLink。串口只重发变化的 32 × 16 图块，使用游程压缩或原始像素。串口带宽有限，画面快速变化时允许合并中间更新。远端按下后若 500 ms 没有后续输入会自动松手。

## 编译、重新生成和测试

本机验证环境为 CubeMX 6.19.0、STM32Cube FW_U5 V1.9.0、Keil µVision 5、Arm Compiler 6.22 和 Keil.STM32U5xx_DFP 3.0.0。

从公开源码构建时，可将 [wifi_local.example.h](App/Services/wifi_local.example.h) 复制为同目录的 `wifi_local.h`，填写 `WIFI_SSID` 和 `WIFI_PASSWORD`。已有本地配置时请保留原文件。未配置也能离线编译，首次需要联网取得时间。配置和包含凭据的固件都已加入 Git 忽略规则。

在工程根目录用 PowerShell 运行以下命令。

```powershell
.\tools\build.ps1
.\tools\test.ps1
python -X utf8 tools/preview.py
```

首条命令执行 Keil 全量编译。后两条用于电脑测试和截图，依赖 Python、Pillow、MinGW GCC、.NET SDK、.NET Framework 4.7.2 引用程序集及现有 WatchLink 桌面源码。上位机移到其他目录时给 `test.ps1` 传入 `-WatchLink` 参数。只核对 HEX 和中断映射可运行 `python -X utf8 tools/verify_firmware.py`。

**重新生成工程时**，关闭 Keil，打开现有 [smartWatch.ioc](smartWatch.ioc)，保留用户代码并 Generate Code。CubeMX 维护时钟、GPIO、SPI、I²C、USART1、UART5、RTC 和 HAL 时基。本机 X-CUBE-FREERTOS 1.3.1 生成曾出现 `Invalid RefComponent list`，当前使用工程内的 FreeRTOS 源码及 [app_freertos.c](Core/Src/app_freertos.c) 管理任务。不要同时生成第二套 RTOS。PB10 的 PWM 和串口 DMA 在 [link_board.c](App/BSP/link_board.c) 中初始化。

```powershell
python -X utf8 tools/update_keil.py
.\tools\build.ps1
.\tools\test.ps1
```

脚本重新挂载应用、LVGL 和本地 FreeRTOS，并检查关键中断和调度入口。它依赖现有工程中的用户代码和中间件。备份或迁移请保留整个源码目录。
