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
for folder in ('../App', '../Middlewares/Third_Party/lvgl'):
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

add_group('Watch/App', [*(root / 'App').glob('*.[ch]'), root / 'Core/Inc/lv_conf.h'])
for sub in sorted((lvgl / 'src').iterdir()):
    if sub.is_dir():
        add_group('LVGL/' + sub.name, sub.rglob('*.c'))
add_group('LVGL/widgets demo', (lvgl / 'demos/widgets').rglob('*.c'))

for entry in groups.iter('FilePath'):
    if not (project.parent / entry.text).is_file():
        raise FileNotFoundError(entry.text)
ET.indent(tree, space='  ')
if not any(k.startswith('{http://www.w3.org/2001/XMLSchema-instance}') for k in tree.getroot().attrib):
    tree.getroot().set('xmlns:xsi', 'http://www.w3.org/2001/XMLSchema-instance')
tree.write(project, encoding='UTF-8', xml_declaration=True)
