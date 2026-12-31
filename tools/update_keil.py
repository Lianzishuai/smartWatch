"""Reattach application and LVGL files after a clean CubeMX generation."""
from pathlib import Path
from xml.etree import ElementTree as ET

root = Path(__file__).resolve().parents[1]
project = root / 'MDK-ARM/smartWatch.uvprojx'
lvgl = root / 'Middlewares/Third_Party/lvgl'
tree = ET.parse(project)
target = tree.find('./Targets/Target')
groups = target.find('Groups')

# CubeMX generates an older compiler placeholder on a clean machine.
if target.findtext('pCCUsed') == '6140001::V6.14.1::ARMCLANG':
    target.find('pCCUsed').text = '6220000::V6.22::ARMCLANG'
common = target.find('TargetOption/TargetCommonOption')
if common.find('PackID') is None:
    pack = ET.Element('PackID')
    pack.text = 'Keil.STM32U5xx_DFP.3.0.0'
    common.insert(list(common).index(common.find('Vendor')) + 1, pack)

paths = target.find('.//Cads/VariousControls/IncludePath')
includes = paths.text.split(';')
rt = root / 'Middlewares/Third_Party/FreeRTOS/Source'
appdirs = sorted(d for d in (root/'App').iterdir() if d.is_dir())
rtincs = ['include','CMSIS_RTOS_V2','portable/GCC/ARM_CM33_NTZ/non_secure']
for folder in (['../Middlewares/Third_Party/lvgl','../Middlewares/Third_Party/CMSIS/RTOS2/Include/']
               + ['../App/'+d.name for d in appdirs]
               + ['../Middlewares/Third_Party/FreeRTOS/Source/'+d+'/' for d in rtincs]):
    if folder not in includes:
        includes.append(folder)
paths.text = ';'.join(includes)

for group in list(groups):
    if group.findtext('GroupName').startswith(('Watch/', 'LVGL/')):
        groups.remove(group)

def add_group(name, sources):
    group = ET.SubElement(groups, 'Group')
    ET.SubElement(group, 'GroupName').text = name
    files = ET.SubElement(group, 'Files')
    for path in sorted(sources):
        entry = ET.SubElement(files, 'File')
        ET.SubElement(entry, 'FileName').text = path.name
        ET.SubElement(entry, 'FileType').text = '1' if path.suffix == '.c' else '5'
        ET.SubElement(entry, 'FilePath').text = '../' + path.relative_to(root).as_posix()

for directory in appdirs:
    add_group("Watch/"+directory.name, [f for f in directory.glob("*.[ch]") if f.name!="wifi_local.h"])
# 外设由 CubeMX 维护。新生成的空白工程也能重新挂载本地 FreeRTOS 和应用。
names={item.text for item in groups.iter('FileName')}
required=[root/'Core/Inc/lv_conf.h',root/'Core/Inc/FreeRTOSConfig.h',
          root/'Core/Src/app_freertos.c', root/'Core/Src/rtc.c',
          *sorted((root/'Drivers/STM32U5xx_HAL_Driver/Src').glob("stm32u5xx_hal_rtc*.c")),
          *sorted(rt.glob("*.c")),rt/'CMSIS_RTOS_V2/cmsis_os2.c',rt/'portable/MemMang/heap_4.c',
          rt/rtincs[-1]/'port.c',rt/rtincs[-1]/'portasm.c']
add_group('Watch/Platform',[f for f in required if f.name not in names])
for sub in sorted((lvgl / 'src').iterdir()):
    if sub.is_dir():
        add_group('LVGL/' + sub.name, sub.rglob('*.c'))


for entry in groups.iter('FilePath'):
    if not (project.parent / entry.text).is_file():
        raise FileNotFoundError(entry.text)
ET.indent(tree, space='  ')
if not any(k.startswith('{http://www.w3.org/2001/XMLSchema-instance}') for k in tree.getroot().attrib):
    tree.getroot().set('xmlns:xsi', 'http://www.w3.org/2001/XMLSchema-instance')
tree.write(project, encoding='UTF-8', xml_declaration=True)

if project.with_suffix('.uvoptx').exists():
    from keil_stlink import restore
    restore()
ioc=root/'smartWatch.ioc'
cfg=ioc.read_text(encoding='utf8').replace(',FamilyName,',',').replace(',SAI1Freq_Value,',',')
ioc.write_text('\n'.join(l for l in cfg.splitlines() if not l.startswith(('RCC.FamilyName=','RCC.SAI1Freq_Value=')))+'\n',encoding='utf8')
irq=(root/'Core/Src/stm32u5xx_it.c').read_text(encoding='utf8')
assert irq.count('HAL_TIM_IRQHandler(&htim7);')==1 and 'HAL_UART_IRQHandler(&huart5)' in irq
assert not any(('void '+name+'_Handler(') in irq for name in ('SysTick','SVC','PendSV'))
assert 'MX_FREERTOS_Init();' in (root/'Core/Src/main.c').read_text(encoding='utf8')
