"""Build the 1.3 portable folder and verify the shipped WPF and Keil files."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from shutil import copyfile
from hashlib import sha256
root = Path(__file__).resolve().parents[1]
ui = root.parent/'Freertos/Demo/Test_Demo/UI_Test'
release = root/'WatchLink-1.3'
preview = root/'Build/TasksTest'
for name in ('WatchLink.exe', 'UI_Test.hex'):
    assert (release/name).read_bytes()==(preview/name).read_bytes(), 'Re-run tasks-preview.ps1'
assert (release/'UI_Test.hex').read_bytes()==(ui/'MDK-ARM/Tasks/UI_Test.hex').read_bytes()
assert '62 checkpoints passed' in (ui/'Build/host/protocol.log').read_text(encoding='utf-8-sig')
assert 'disconnect OK' in (preview/'ui.log').read_text(encoding='utf-8-sig')
files = ['WatchLink.exe','WatchLink.exe.config','UI_Test.hex','README.md','Tasks.png','Mirror.png','Compact.png','Scrolled.png']
for name in ('Tasks.png','Mirror.png','Compact.png','Scrolled.png'):
    copyfile(preview/name, release/name)
assert (release/'Monitor/watch_monitor.h').read_bytes()==(ui/'App/watch_monitor.h').read_bytes()
files.extend(['Monitor/watch_monitor.h','Monitor/PORTING.md','Monitor/example.c'])
for origin in [ui/'docs/NotoSansSC.txt', *sorted((ui/'Drivers').rglob('LIC*')), *sorted((ui/'Middlewares').rglob('LIC*'))]:
    if not origin.is_file(): continue
    name = 'Licenses/' + origin.relative_to(ui).as_posix()
    (release/name).parent.mkdir(parents=True,exist_ok=True)
    copyfile(origin,release/name)
    files.append(name)
manifest = ''.join(sha256((release/name).read_bytes()).hexdigest()+'  '+name+'\n' for name in files)
(release/'SHA256SUMS.txt').write_bytes(manifest.encode())
files.append('SHA256SUMS.txt')
archive=root/'WatchLink-1.3-Windows.zip'
with ZipFile(archive,'w',compression=ZIP_DEFLATED) as z:
    for name in files: z.write(release/name,'WatchLink-1.3/'+name)
with ZipFile(archive) as z:
    assert z.testzip() is None
    for name in files: assert z.read('WatchLink-1.3/'+name)==(release/name).read_bytes()
    print('ZIP verified:',archive,len(files),'entries')
