from pathlib import Path
import subprocess as sp, os, concurrent.futures
root=Path(__file__).resolve().parents[1]
os.chdir(root)
cache=Path("Build/mock")
cache.mkdir(exist_ok=True,parents=True)
lv=Path('Firmware/Middlewares/Third_Party/lvgl')
sources=[Path("Tests/screen.c"),*map(Path,['Firmware/App/watch_ui.c','Firmware/App/watch_display.c','Firmware/App/watch_link.c']),*sorted((lv/'src').rglob('*.c'))]
def compile_one(p):
 out=cache/str(p).replace('\\','_').replace('/','_').replace('.c','.o')
 if not out.exists() or out.stat().st_mtime<p.stat().st_mtime:
  sp.run(['gcc','-std=gnu11','-O1','-DLV_CONF_INCLUDE_SIMPLE','-ITests','-IFirmware/App','-IFirmware/Core/Inc','-I'+str(lv),'-c',str(p),'-o',str(out)],check=True)
 return out
with concurrent.futures.ThreadPoolExecutor(6) as pool:
 objs=list(pool.map(compile_one,sources))
(cache/'files.txt').write_text(' '.join(p.as_posix() for p in objs))
sp.run(['gcc','@Build/mock/files.txt','-o','Build/screen.exe'],check=True)
