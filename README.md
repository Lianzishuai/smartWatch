# smartWatch · STM32U575 智能手表

[上位机 WatchLink 1.3.1](上位机/README.md) · [Keil 工程](MDK-ARM/smartWatch.uvprojx) · [CubeMX 配置](smartWatch.ioc) · [工程导航与流程图](docs/工程导航.md) · [测试报告与验收清单](docs/测试报告.md)

面向 FS-STM32U5 V2.0 核心板、FS-STM32db V3.2 底板、扩展板和 FS_2.8_SPI V5.5 电容屏。STM32U575RIT6 主频 160 MHz，FreeRTOS 10.6.2 调度七个应用任务，LVGL 8.3.11 绘制 320 × 240 横屏界面。主工程已包含传感器驱动和界面，编译固件不依赖独立测试目录。

**手表最新标签为 v1.2.0，主分支包含后续更新，配套 WatchLink 1.3.1。** 请从主分支编译固件。上位机优先选择 EXE 同目录的 `smartWatch.hex`，若文件不在该目录，请手动选择仓库根目录下新编译的 HEX。请勿公开含热点凭据的固件。

## 最新更新 · 2026-12-31

| 提交 | 北京时间 | 变化 |
| --- | --- | --- |
| [d60cb5d](https://github.com/Lianzishuai/smartWatch/commit/d60cb5d) | 2026-12-31 17:38:28 | 统一表盘和时间页的 Wi-Fi 图标颜色，验证断开与重连 |
| [487bd1d](https://github.com/Lianzishuai/smartWatch/commit/487bd1d) | 2026-12-31 17:32:45 | 增加 PC4 心跳灯，任务管理器显示 7 个应用任务和 2 个系统任务 |
| [0e3d04c](https://github.com/Lianzishuai/smartWatch/commit/0e3d04c) | 2026-12-31 17:29:21 | WatchLink 1.3.1 同时显示当前栈占用和历史峰值 |

- **Wi-Fi 图标**　主表盘和时间设置页均用绿色表示已连接、灰色表示未连接。图标变绿后若仍显示“待校时”，请进入时间设置页查看取时状态。网络连接和 RTC 写入是两个独立步骤。此项修复只需更新手表固件。

- **系统心跳灯**　扩展板 LD1 亮 1 秒、灭 1 秒。低优先级任务 `taskHeartbeat` 使用 1024 B 栈，每次写 PC4 后调用 `osDelay(osKernelGetTickFreq())` 阻塞等待。无需额外定时器或中断。
- **怎么看灯**　启动后应以约 2 秒为周期闪烁。若一直亮或灭，先检查扩展板供电和排线，再检查系统节拍、调度器及高优先级任务。心跳只说明该任务有运行机会，不能排除单个任务阻塞，也不负责自动复位。
- **当前栈与历史峰值**　配套固件和上位机都要更新。系统资源页约每 1.5 秒采样一次，支持按当前栈排序。旧固件或无效采样显示横线。当前任务取 PSP，其他任务取切出时保存的 SP，包含已保存的上下文。反复在同一位置阻塞时读数可保持不变。

[查看 v1.2.0 以来的代码变化](https://github.com/Lianzishuai/smartWatch/compare/v1.2.0...main) · [查看模拟测试与实板验收清单](docs/测试报告.md)

## 版本历史

[查看全部提交及时间](https://github.com/Lianzishuai/smartWatch/commits/main/) · [浏览版本标签](https://github.com/Lianzishuai/smartWatch/tags) · [对比 v1.1.0 与 v1.2.0](https://github.com/Lianzishuai/smartWatch/compare/v1.1.0...v1.2.0)

| 手表版本 | 原提交时间（北京时间） | 主要变化 |
| --- | --- | --- |
| [v1.2.0](https://github.com/Lianzishuai/smartWatch/tree/v1.2.0) | 2026-12-31 16:49 | 纳入 WatchLink 1.3 桌面源码，接入任务监控，改进血氧、校时和运行日志 |
| [v1.1.0](https://github.com/Lianzishuai/smartWatch/tree/v1.1.0) | 2026-12-31 16:05 | 六页界面接入真实传感器、RTC 和 Wi-Fi，支持串口镜像与反控 |
| [v1.0.0](https://github.com/Lianzishuai/smartWatch/tree/v1.0.0) | 2026-12-25 11:52 | STM32U575 基础工程，移植 FreeRTOS 与 LVGL 8.3 |

旧标签 `v0.1.0` 和 `v1.0.0` 指向同一份首版代码。后续每完成一个独立功能单独提交一次，提交说明写明功能变化。版本标签用于标记阶段性版本。

## 主分支功能概览

- **上位机与任务监控**　[WatchLink 1.3.1](上位机/README.md) 支持屏幕镜像、鼠标反控、亮度调节、串口烧录和系统资源监控。查看七个应用任务、Idle 和定时器服务的 CPU 占比、状态、优先级与栈余量。
- **[心率与血氧](docs/signals.png)**　MAX30102 以 400 Hz 采样，硬件每四次平均后输出 100 组/秒。首次采样显示「采集中」，短时干扰显示「重新确认」并最多保留旧读数 2 秒。移开手指立即清空。
- **[联网校时](docs/sync.png)**　ESP8266 内置校时失败时，STM32 可通过 UDP 获取网络时间。首次校准前显示灰色示意指针，时间页区分网络取时和 RTC 写入错误。
- **[运行日志](docs/logs.png)**　最近 64 条记录保存在 RAM 中，每屏显示 4 条。支持触屏上下滑动和鼠标拖动滚动条。

[集成测试报告](docs/测试报告.md)记录了 88 个电脑模拟检查点。实板验收项目单独列出。

## 界面预览

![电脑端用模拟传感器驱动实际 LVGL 和 WatchLink 得到的六页预览](docs/preview.png)

预览图中的数据来自电脑测试输入。板端从真实外设读取，未接好传感器或数据无效时会显示占位符或离线状态。表盘右上角仅显示 Wi-Fi 连接状态。

## 首次上板

1. 断电后接好核心板、底板、扩展板和屏幕。核心板 J1 接屏板 J3，灰色排线朝上。底板 S2、S3、S4 均接 2–1，S2、S3 选择 MCU 一侧，S4 让 ESP-12F 的 GPIO0 保持上拉。开通有互联网的 2.4 GHz 手机热点。
2. 需要整板掉电后保持时间和当日步数时，装好 CR1220，将底板 S1 接 2–1 选择 BT1。无电池测试用 2–3 选择板载 3.3 V。只有主电源供电时，断电后不能保证保留备份域。
3. 烧录前确认芯片使用默认 Flash 映射、TrustZone 关闭、应用起始地址 `0x08000000`，先备份原固件中需要保留的数据。选择下面任一下载途径。
4. 复位后默认手动亮度 65%。首次启动未获得有效日期时显示「待校时」。热点连接后再等网络时间通过校验。点表盘右上角打开运行日志，上滑查看较早记录。

## WatchLink 1.3.1 上位机

[桌面源码](上位机/Desktop) · [通信和监控原理](上位机/WatchLink-1.3/原理.md) · [通用监控移植指南](上位机/WatchLink-1.3/Monitor/PORTING.md)

Windows 安装 .NET SDK 和 .NET Framework 4.7.2 开发人员包后，从仓库根目录执行以下 PowerShell 命令。

```powershell
Push-Location .\上位机
try {
    .\build-desktop.ps1
    .\WatchLink-1.3\WatchLink.exe
} finally {
    Pop-Location
}
```

![WatchLink 1.3.1 系统资源页，示例数据由模拟器生成](上位机/WatchLink-1.3/Tasks.png)

### 系统资源

烧录主工程新版 HEX 后，使用手表模式，USART1 921600、8N1。取消勾选「仅监控」，连接后点「系统资源」。第一帧给出任务和内存，第二帧起显示 CPU 占用，通常需等 2～4 秒。仅监控模式不会发送请求，此固件按需上报。

- 内存池按 32 位字显示，1 字等于 4 字节。FreeRTOS 堆为 16,384 字，LVGL 池配置为 24,576 字。下方任务栈表以字节为单位。
- 任务列表含七个应用任务、Idle 和定时器服务。共 9 行。每行展示当前栈字节数和占比，另用分配容量减去历史最小余量估算峰值。动态任务栈已计入 FreeRTOS 堆。
- TIM5 作为 1 MHz 自由计数器，无需额外引脚或定时器中断。CPU 总占用按非空闲时间计算，中断时间归到被打断的任务。LVGL 任务读取独立内存池，WatchLink 任务组装并发送综合帧。
- 新增任务时在 [register_stacks](App/BSP/link_board.c) 登记栈容量和分配方式。监控最多支持 24 个任务。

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
| 主表盘 | 点时钟、温湿度、心率或底部步数进入相应页面。点顶部无线区打开日志，上下滑动列表或拖动右侧滚动条。WatchLink 支持鼠标拖动。每屏 4 条，最近 64 条保存在内存中，最新在上，重新打开回到顶部，复位清空 | 时钟取 RTC，表盘和时间设置页的无线图标在 Wi-Fi 已连接时为绿色，未连接时为灰色。联网与 RTC 校时结果分别显示。累计步数按北京时间日期统计 |
| 运动 | 底部步数区，切换「开始时振动」后点「开始运动」 | 开启时 PC7 驱动马达短振约 200 ms，只在开始时触发。计步屏蔽振动和停转后 100 ms |
| 运动中 | 暂停、继续、停止和完成。返回表盘后可再点底部进入 | 暂停期间全天计步继续，本次计时和步数冻结。停止后保留小结。跨日只清全天数 |
| 血氧 | 轻放手指覆盖 MAX30102 光窗，点右下按钮可重新测量 | 首次积累样本或等待血氧连续确认时显示“采集中”。已有读数遇到短暂质量异常时，表盘和详情页标注“重新确认”。心率、血氧各自从首次失效起最多保留 2 秒，到期仍无效则清空相应数字。离线、移开手指、FIFO 溢出或手动重测均清空旧值。后台持续采样，手指移开清空读数。5 秒形成首个心率窗口，连续三窗有效时约 7 秒得到首个稳定血氧值。波形来自红外样本 |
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
| 系统心跳灯 LD1 | PC4 → 底板 J6 第 4 脚 → 扩展板 J1 第 4 脚 → Q1 | 低速推挽输出，无上下拉。初始低电平，高电平点亮 |
| 运动马达 | PC7 → 底板 J6 第 9 脚 → 扩展板 J1 第 9 脚 → Q11 → M1 | 输出高电平驱动，默认低电平。这里的底板 J6 与核心板串口跳线位置不同 |
| ESP-12F | PC12 TX → 模块 RX，PD2 RX ← 模块 TX | UART5，AF8，115200、8N1。底板网络标记 UART3，经 R1、R2 接到核心板 UART5 |
| RTC | PC14、PC15 | LSE 32768 Hz，预分频 127 和 255，24 小时制。BT1 仅给备份域供电 |
| WatchLink | PA9 TX、PA10 RX | USART1，GPDMA1 通道 0 发送，中断接收 |
| 调试与系统 | PA13、PA14，PH0、PH1 | SWD，12 MHz HSE。TIM7 给 HAL 计时，SysTick 给 FreeRTOS 计时 |

## 数据处理

- **步数**由 [MPU6050 驱动](App/Sensors/mpu6050.c)每次连读六轴，STM32 以 50 Hz 对三轴合加速度跟踪重力和零偏。正峰超过 0.055 g 并回落后，要求至少两个采样支持、峰宽 38–440 ms，步间隔至少 280 ms。这是软件计步算法，未加载 DMP 固件。RTC 的 DR0 保存日历有效标记，DR1 保存日期标记，DR2 每步更新。上电后首次得到有效日期时合并同日备份和等待校时期间的步数。
- **心率和血氧**沿用独立工程移植的 [Maxim MAXREFDES117 / RD117_MBED](App/Sensors/maxim_algorithm.c)。红光、红外各 400 Hz，芯片每 4 次平均输出一组，有效速率 100 Hz（FIFO 配置 0x40，SpO2 配置 0x2F）。窗口 500 组，每秒前移 100 组。保留峰间距筛选、有效范围检查、滤波边界保护及本板信号质量判定。心率按红外峰间距估算，血氧按双通道比值查表，连续三窗极差不超过 4 个百分点才取中位数。光路未做精度标定，结果仅供开发验证。
- **温湿度**沿用 Sensirion SHT2x Sample Code V1.2 的轮询、CRC 和换算方法，移植为[非阻塞状态机](App/Sensors/sht20.c)。约每秒采集一次，温湿两帧均通过校验后一起发布。
- **背光**每 125 ms 更新一次照度，用权重 0.25 的指数平滑。相邻锚点间线性插值，目标变化不到 3 个百分点时通常保持原目标，端点除外。每 50 ms 最多调整 3 个百分点。

| 照度 lx | 0 | 50 | 200 | 500 | 1000 | 2000 及以上 |
| --- | --- | --- | --- | --- | --- | --- |
| 背光 | 15% | 30% | 50% | 70% | 85% | 100% |

- **时间**沿用 ESP8266 AT 的 `CIPSNTPCFG` 和 `CIPSNTPTIME?`，模块直接返回 UTC+8。内置 SNTP 指令报错、超时或连续十次未获得有效日期时，切换到 UDP 123，STM32 检查 48 字节 NTP 回复的模式、层级、请求匹配及日期，再转换成北京时间。手动点击后短暂显示“已请求校时”，失败时区分网络取时和 RTC 写入。首次获得有效时间前，灰色表针仅作示意，显示“待校时”。STM32 检查年月日、星期和时分秒，再写入并回读 RTC。确认连接失败后等待 5 秒重试（单次入网最多等 25 秒），已联网但取时失败约 30 秒重试。板端运行中仅时钟任务读写日历。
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

首条命令执行 Keil 全量编译。后两条用于电脑测试和截图，依赖 Python、Pillow、MinGW GCC、.NET SDK、.NET Framework 4.7.2 引用程序集及现有 WatchLink 桌面源码。默认使用仓库内的上位机源码，移到其他目录时给 `test.ps1` 传入 `-WatchLink` 参数。只核对 HEX 和中断映射可运行 `python -X utf8 tools/verify_firmware.py`。

**重新生成工程时**，关闭 Keil，打开现有 [smartWatch.ioc](smartWatch.ioc)，保留用户代码并 Generate Code。CubeMX 维护时钟、GPIO、SPI、I²C、USART1、UART5、RTC 和 HAL 时基。本机 X-CUBE-FREERTOS 1.3.1 生成曾出现 `Invalid RefComponent list`，当前使用工程内的 FreeRTOS 源码及 [app_freertos.c](Core/Src/app_freertos.c) 管理任务。不要同时生成第二套 RTOS。PB10 的 PWM 和串口 DMA 在 [link_board.c](App/BSP/link_board.c) 中初始化。

```powershell
python -X utf8 tools/update_keil.py
.\tools\build.ps1
.\tools\test.ps1
```

脚本重新挂载应用、LVGL 和本地 FreeRTOS，并检查关键中断和调度入口。它依赖现有工程中的用户代码和中间件。备份或迁移请保留整个源码目录。
