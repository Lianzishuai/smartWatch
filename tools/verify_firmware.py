"""核对 Keil 链接结果、HEX 向量表和本地热点配置。无需连接开发板。"""
import re
from pathlib import Path
from struct import unpack_from

root = Path(__file__).resolve().parents[1]
mdk = root / 'MDK-ARM'
target = mdk / 'smartWatch'
source = (target / 'smartWatch.hex').read_bytes()
assert source == (root / 'smartWatch.hex').read_bytes(), 'Root HEX is stale. Run tools/build.ps1'
base = 0x08000000
flash = bytearray(b'\xff' * 0x200000)
offset = 0
end = False
for line in source.splitlines():
    assert not end and line.startswith(b':')
    record = bytes.fromhex(line[1:].decode('ascii'))
    assert len(record) == record[0] + 5 and sum(record) % 256 == 0
    addr, kind, data = int.from_bytes(record[1:3], 'big'), record[3], record[4:-1]
    if kind == 4:
        offset = (int.from_bytes(data, 'big') << 16) - base
    elif kind == 0:
        pos = offset + addr
        assert 0 <= pos <= len(flash) - len(data)
        flash[pos:pos+len(data)] = data
    elif kind == 1:
        end = True
    else:
        assert kind == 5
assert end
symbols = (target / 'smartWatch.map').read_text(errors='replace')
functions = {name: (int(addr, 16), obj) for name, addr, obj in re.findall(
    r'^\s+(\w+)\s+0x([0-9a-fA-F]+)\s+Thumb Code\s+\d+\s+(\w+)\.o\(', symbols, re.M)}
startup = (mdk / 'startup_stm32u575xx.s').read_text(errors='replace')
slots = re.findall(r'^(?:__Vectors)?[ \t]+DCD[ \t]+(\w+)', startup, re.M)
assert slots[0] == '__initial_sp' and 0x20000000 < unpack_from('<I',flash)[0] <= 0x200c0000
for irq, owner in {
        'Reset_Handler': 'startup_stm32u575xx',
        'SVC_Handler': 'portasm', 'PendSV_Handler': 'portasm', 'SysTick_Handler': 'cmsis_os2',
        'TIM7_IRQHandler': 'stm32u5xx_it', 'UART5_IRQHandler': 'stm32u5xx_it',
        'USART1_IRQHandler': 'link_board', 'GPDMA1_Channel0_IRQHandler': 'link_board'
        }.items():
    vector = unpack_from('<I', flash, 4*slots.index(irq))[0]
    assert functions[irq] == (vector, owner) and vector & 1, irq
for fn in ('guard_start','guard_check','guard_report','guard_failure'):
    assert functions[fn][1]=='watch_guard', fn
for fn in ('vApplicationMallocFailedHook','vApplicationStackOverflowHook'):
    assert functions[fn][1]=='app_freertos',fn
assert 'heap_4.o(.text.pvPortMalloc) refers to app_freertos.o(.text.vApplicationMallocFailedHook)' in symbols
for task in 'LVGL Motion Health Environment Clock WatchLink Heartbeat'.split():
    assert functions['StartTask_' + task][1] == 'app_freertos'
assert functions['StartTask_I2C'][1]=='watch_board'
for symbol in ('watch_ui_sync motion_tick health_tick environment_tick clock_tick link_poll '
               'board_vibrate mpu6050_step_update maxim_heart_rate_and_oxygen_saturation '
               'sht20_poll ap3216c_read clock_store_save HAL_UART_RxCpltCallback '
               'watch_cpu_switch uxTaskGetSystemState lv_mem_monitor wlmon_frame board_task_frame '
               'link_sample_memory osThreadGetStackSpace xPortGetMinimumEverFreeHeapSize').split():
    assert symbol in functions, symbol
assert re.search(r'tasks[.]o[(][.]text[.]vTaskSwitchContext[)].*for watch_cpu_switch', symbols), 'Missing task switch hook'
# 不向控制台或日志输出 SSID、密码或 AT 命令。
local = root / 'App/Services/wifi_local.h'
if local.exists():
    fields = dict(re.findall(rb'#define\s+WIFI_(SSID|PASSWORD)\s+"([^"]*)"', local.read_bytes()))
    if fields.get(b'SSID') and all(b'\\' not in v for v in fields.values()):
        expected = b'AT+CWJAP="' + fields[b'SSID'] + b'","' + fields[b'PASSWORD'] + b'"\r\n'
        assert expected in flash, 'Build does not match local Wi-Fi configuration'
        print('Local Wi-Fi configuration matched')
print('HEX and map OK: 8 vectors, 8 tasks, WatchLink 1.3.2 guard + monitor, sensor and transport functions')
