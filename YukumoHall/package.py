"""Rebuild and verify the Windows Relink add-on from local inputs."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import argparse
import subprocess
import sys

files=['mod.ini','yukumo_hall.dll','hall.arc','actors.arc','actions.arc',
       'village.arc','clerk502.gmd','clerk503.gmd','hall.opus','towel.arc','landing.arc','clerk526.gmd','visitor.arc','clerk323.gmd']
src = Path(__file__).resolve().parent
ap = argparse.ArgumentParser(description=__doc__)
for name in ('scene', 'geometry', 'motion', 'romfs', 'mt', 'relink'):
    ap.add_argument('--'+name, type=Path, required=True)
ap.add_argument('--zig', default='zig')
ap.add_argument('--out', type=Path, default=src/'dist')
opts = ap.parse_args()
root = opts.out/'YukumoHall-0.9.1'
mod = root/'runtime_mods/yukumo-hall'
mod.mkdir(parents=True, exist_ok=True)
subprocess.run([sys.executable, src/'build.py', '--scene', opts.scene,
                '--geometry', opts.geometry, '--motion', opts.motion, '--romfs', opts.romfs,
                '--mt', opts.mt, '--out', root], check=True)
dll = opts.out/'yukumo_hall.dll'
subprocess.run([opts.zig, 'cc', '-target', 'x86_64-windows-gnu', '-O2',
                '-shared', '-I', root, '-I', opts.relink/'sdk/runtime-mod/lib', '-I', opts.relink/'runtime', src/'hall.c', '-o', dll, '-s'], check=True)
(mod/dll.name).write_bytes(dll.read_bytes())
(mod/'mod.ini').write_bytes((src/'mod.ini').read_bytes())
subprocess.run([sys.executable, opts.relink/'sdk/runtime-mod/rmod_check.py', mod], check=True)
target = opts.out/'MHGU_YukumoHall_Relink_v0.9.1_Win64.zip'
with ZipFile(target,'w',ZIP_DEFLATED) as out:
    for n in files:
        out.write(mod/n,(mod/n).relative_to(root).as_posix())
    out.write(src/'README.md','README.md')

with ZipFile(target) as check:
    assert check.testzip() is None
print(target)
rc=opts.out/'hall.rc'
rc.write_text(''.join(f'{i} RCDATA "{(mod/name).resolve().as_posix()}"\n'
                      for i,name in enumerate(files,1)),encoding='utf8')
res=opts.out/'hall.res'
subprocess.run([opts.zig,'rc','/fo',res,rc],check=True)
setup=opts.out/'MHGU_YukumoHall_Relink_v0.9.1_Setup.exe'
subprocess.run([opts.zig,'cc','-target','x86_64-windows-gnu','-O2','-s','-municode',
                '-Wl,/subsystem:windows',src/'install.c',res,'-luser32','-lcomdlg32','-o',setup],check=True)
print(setup)
