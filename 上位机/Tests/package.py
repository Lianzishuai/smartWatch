"""包中只放运行文件、说明、预览和依赖许可，校验 EXE 与 HEX 同编译输出一致。"""
from pathlib import Path
import hashlib
import os
import shutil
from zipfile import ZipFile, ZIP_DEFLATED
root = Path(__file__).resolve().parents[1]
os.chdir(root)
exe = Path('WatchLink.exe')
hexfile = Path('WatchLink_U575.hex')
assert exe.read_bytes() == Path('Desktop/bin/Release/net472/WatchLink.exe').read_bytes()
assert hexfile.read_bytes() == Path('Firmware/MDK-ARM/smartWatch/smartWatch.hex').read_bytes()
assert exe.read_bytes() == Path('Build/WatchLink.exe').read_bytes()
assert hexfile.read_bytes() == Path('Build/WatchLink_U575.hex').read_bytes()
shutil.copyfile('Build/connected.png','Preview.png')
files = [exe,hexfile,Path('README.md'),Path('Preview.png')]
archive=Path('WatchLink-1.0-Windows.zip')
with ZipFile(archive,'w',compression=ZIP_DEFLATED) as z:
    for f in files: z.write(f,f.name)
    for license_path in Path('Firmware').rglob('LIC*'):
        if license_path.is_file():
            z.write(license_path,'Licenses/'+license_path.relative_to('Firmware').as_posix())
with ZipFile(archive) as z:
    assert z.testzip() is None
    for f in files: assert z.read(f.name)==f.read_bytes()
    print('Validated',len(z.namelist()),'entries')
checks=''.join(hashlib.sha256(f.read_bytes()).hexdigest()+'  '+f.name+'\n' for f in [exe,hexfile,archive])
Path('Build/checksums.txt').write_text(checks)
print(checks)
