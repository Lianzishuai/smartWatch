# 单文件移植 · watch_monitor.h

适用于单核 FreeRTOS。随包示例按 STM32U575、FreeRTOS 10.6.2、STM32 HAL 编写。模块不依赖 LVGL 或 WatchLink 镜像。已有 UI_Test 工程已经集成，跳过以下步骤。其他项目不需要使用手表 HEX。

## 最短接入

1. 把 watch_monitor.h 复制到工程的公共头文件目录，例如 Core/Inc。确保内核编译单元也能找到它。
2. 在 FreeRTOSConfig.h 启用 configUSE_TRACE_FACILITY、INCLUDE_xTaskGetCurrentTaskHandle、INCLUDE_xTaskGetIdleTaskHandle，三者值均为 1。然后在该文件尾部的用户区加入下面这一行。已有的配置宏请修改原定义，避免重复定义。

    #include "watch_monitor.h"

3. 在一个已有 C 文件的用户区放入 example.c 的内容，或将 example.c 单独加入编译，两者选一。WLMON_IMPLEMENTATION 只定义一次，置于 FreeRTOS.h 和 task.h 之后，随后再次包含此头文件。工程使用 heap_4 时保留 WLMON_HEAP4。其他分配器没有对应指标时去掉它。
4. 示例使用 huart1 和 1 MHz 的 32 位 TIM5。把 WLMON_UART 改为可独占的 HAL UART 句柄。启用该串口全局中断，IRQ 中调用 HAL_UART_IRQHandler。外设初始化放在任务启动之前。不要与 printf、其他发送器或手表镜像争用。WLMON_U5_TIM5 仅在 STM32U5、APB1 不分频且 TIM5 空闲时启用，不会改变调试器设置。
5. 在一个现有任务的循环中调用 wlmon_poll()，例如每 20–100 ms 调用一次。若函数定义在其他文件，可在调用者的用户区声明 void wlmon_poll(void)。模块每约 1.5 秒生成一帧，串口忙时不等待。不要从 ISR 调用，不需要新建任务。
6. 编译并使用本工程自己的固件。上位机勾选「仅监控」，选择与固件一致的 8N1 波特率并连接。只要模块已接入，普通新增、删除任务都会自动进入或离开列表。

## 不同硬件和已有钩子

- 非 U5 或 TIM5 已占用时去掉 WLMON_U5_TIM5。在定义实现前提供 WLMON_US()，让它读取可在调度器切换路径使用的连续 32 位微秒计数器。例如定义为 ((uint32_t)TIMx->CNT)，前提是自行初始化好 1 MHz 的 32 位计时器。不要放阻塞调用。没有可靠时间源时可省略该宏，任务状态、优先级、栈和堆仍可用，CPU 显示未知。
- 非 STM32 HAL 可去掉 WLMON_UART 和 WLMON_U5_TIM5。在一个任务中每 1 至 2 秒调用 wlmon_frame(buffer, sizeof buffer, NULL)，返回值是完整帧字节数。buffer 至少有 WLMON_FRAME_SIZE 字节，DMA 完成之前不能改写。若使用 LVGL，最后一项可传由 LVGL 任务安全采集的三个 uint32_t 字节数，依次是容量、可用和最大空闲块。
- 默认使用 traceTASK_SWITCHED_IN 和 traceTASK_DELETE。已有 Tracealyzer 等钩子时应保留原逻辑，并分别追加 wlmon_switch((const void *)pxCurrentTCB) 和 wlmon_delete((const void *)(t))。不能丢失删除通知，否则句柄复用会混淆统计。任务编号使用 xTaskNumber，不发送指针。
- 统计使用 uxTaskGetSystemState，采样时短暂挂起调度并遍历任务栈，保持中断开启。高实时性工程需评估扫描成本。默认 24 个槽，最多 24 个，含系统任务。可在首次包含头文件前用 WLMON_LIMIT 调低容量。大量任务、长栈、深睡眠或更换内核版本后应重新测试。

## 可选的栈容量

FreeRTOS 10.6.2 的向下增长栈通常只能从公开任务快照读取高水位。没有原始容量时，本模块保留剩余字节，分配与峰值显示破折号。若希望所有新任务自动获得准确容量，可像 UI_Test 一样在 tasks.c 的 prvInitialiseNewTask 内、初始化栈后且交出句柄前，一次性插入下面的受控代码。替换内核时记得复查。若不修改内核也可在创建成功后调用 wlmon_stack(handle, bytes, kind)，kind 为 0 未知、1 动态、2 静态。不要在任务已经删除后补登记。

    #ifdef WLMON_RECORD
        #if ( tskSTATIC_AND_DYNAMIC_ALLOCATION_POSSIBLE != 0 )
            WLMON_RECORD(pxNewTCB, ulStackDepth, pxNewTCB->ucStaticallyAllocated ? 2u : 1u);
        #elif ( configSUPPORT_STATIC_ALLOCATION == 1 )
            WLMON_RECORD(pxNewTCB, ulStackDepth, 2u);
        #else
            WLMON_RECORD(pxNewTCB, ulStackDepth, 1u);
        #endif
    #endif

## 帧与统计

每帧含 A5 5A、类型 0x85、载荷长度 LE16、载荷、CRC16-CCITT-FALSE LE16。CRC 包含类型、长度和载荷。完整长度为 47 + 40 × 任务数，最多 1007 B。标准手表模式由 0x08 查询触发，只收模式无需查询。名称以 UTF-8 传输，最多 19 字节，另受内核 configMAX_TASK_NAME_LEN 限制。

40 B 载荷头依次为版本 1、标志、行数、上限四个单字节，后续小端 uint32 为窗口微秒、已删除任务微秒、任务总数、堆容量、堆可用、堆历史最低、LVGL 容量、LVGL 可用、最大空闲块。标志按位表示 1 有效 CPU、2 基线、4 超限、8 堆可用、16 LVGL 可用、32 计时无效。每行 40 B，含编号、耗时微秒、栈容量、栈余量四个 uint32，优先级 uint16，状态 uint8，来源和 Idle 位 uint8，名称 20 B。

使用无符号差分覆盖 32 位微秒计时器回绕。切入时结算上一任务，采样时补计当前任务。CPU 总占用等于非 Idle 时间份额，中断开销计入当前任务。采样跨度需在 250 至 4500 ms 内，计时器与 RTOS 节拍偏差超过 50 ms 会使 CPU 读数失效。低功耗模式需验证计时器是否持续走时。

## 1.3.1 可选当前栈扩展

向低地址生长的任务栈可定义 WLMON_STACK_POINTER(handle)，返回采样时的栈指针整数地址。只在暂停调度的任务上下文调用。主工程适配见 App/BSP/link_board.c。更换内核或移植层时需复核 TCB 首字段和 PSP。未定义时保留原帧。

0x85 每行仍为 40 字节。名称至多 15 个字节并有 NUL 结束时，行内偏移 36 为 0xA5，37 至 39 为小端 24 位已用字节数。超长名称、未知容量或无效指针不写扩展。旧读取器在名称结束符处停止。不上报地址。
