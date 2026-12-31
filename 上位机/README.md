# WatchLink 1.3 · STM32U575 串口上位机

[桌面项目](Desktop/WatchLink.csproj) · [工作原理](WatchLink-1.3/原理.md) · [任务监控移植](WatchLink-1.3/Monitor/PORTING.md) · [返回主工程](../README.md)

![系统资源模拟预览](WatchLink-1.3/Tasks.png)

## 构建与使用

Windows 上安装 .NET SDK 和 .NET Framework 4.7.2 开发人员包。在本目录打开 PowerShell，运行以下命令。

\`\`\`powershell
.\build-desktop.ps1
.\WatchLink-1.3\WatchLink.exe
\`\`\`

连接智能手表时取消勾选「仅监控」，选择对应 COM 口，使用 921600、8N1。连接后可镜像、模拟触摸、调节背光或查看系统资源。内存池按 4 字节一字换算，任务栈按字节显示。

烧录时手动选择在[仓库根目录](../README.md)编译出的 smartWatch.hex。固件可能包含个人热点配置，请勿公开提交。桌面端默认的 UI_Test.hex 来自独立演示工程，此处不随源码分发。

## 目录

| 位置 | 用途 |
| --- | --- |
| [Desktop](Desktop) | WPF 界面、串口会话、镜像与任务帧解码、串口烧录 |
| [WatchLink-1.3](WatchLink-1.3) | 使用说明、示例截图、监控模块、第三方许可 |
| [Tests](Tests) | 桌面界面、通信协议、模拟串口和历史发行包测试 |
| [Firmware](Firmware) | 早期镜像演示固件，供本目录的旧版测试使用。当前手表固件在仓库根目录 |

验证当前手表和上位机的联动时，先编译主工程，再在仓库根目录运行 tools/test.ps1。它直接使用本目录的桌面解析器。本目录下的 build-firmware.ps1 和 test.ps1 用于早期演示工程。Tests 下的历史预览和打包脚本还依赖仓库外的 UI_Test 样本或旧发行包，构建桌面程序无需这些文件。
