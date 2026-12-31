"""Build PC tests from the same drivers, application and LVGL as the board."""
from pathlib import Path
import subprocess as sp, concurrent.futures, os
os.chdir(Path(__file__).resolve().parents[1])
lv=Path("Middlewares/Third_Party/lvgl")
out=Path('Build/host')
out.mkdir(exist_ok=True,parents=True)
sources=[*sorted(Path('Tests').glob('*.c')),*sorted((lv/'src').rglob('*.c'))]
sources.extend(p for p in sorted(Path('App').rglob('*.c')) if p.name not in ('link_board.c','wifi_uart.c','watch_guard.c'))
flags=['-std=gnu11','-O1','-Wall','-DUI_HOST_TEST','-DLV_CONF_INCLUDE_SIMPLE','-ITests','-ICore/Inc','-I'+lv.as_posix()]
flags+=['-I'+p.as_posix() for p in Path('App').iterdir() if p.is_dir()]
def compile_source(src):
    obj=out/(src.as_posix().replace('/','_')+'.o')
    dep=obj.with_suffix('.d')
    if dep.exists() and obj.exists():
        files=dep.read_text().replace('\\\n',' ').split(':',1)[1].split()+[__file__]
        if all(Path(f).is_file() and Path(f).stat().st_mtime<obj.stat().st_mtime for f in files):return obj
    sp.run(['gcc',*flags,'-MMD','-MF',dep,'-c',src,'-o',obj],check=True)
    return obj
with concurrent.futures.ThreadPoolExecutor(6) as pool:
    objs=list(pool.map(compile_source,sources))
(out/'objects.txt').write_text('\n'.join(p.as_posix() for p in objs))
sp.run(['gcc','@Build/host/objects.txt','-o','Build/host/screen.exe'],check=True)
