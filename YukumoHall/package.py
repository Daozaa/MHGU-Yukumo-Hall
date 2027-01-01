"""Build and verify the Relink add-on from local game assets."""
import argparse
from pathlib import Path
from shutil import copyfile
import subprocess
import sys
from zipfile import ZipFile, ZIP_DEFLATED

VERSION = '0.9.7'
ASSETS = ['hall.arc', 'actors.arc', 'actions.arc', 'village.arc', 'clerk502.gmd',
          'clerk503.gmd', 'hall.opus', 'towel.arc', 'landing.arc', 'clerk526.gmd',
          'visitor.arc', 'clerk323.gmd']
MOD_PATH = Path('runtime_mods/yukumo-hall')
WINDOWS_DLL = 'yukumo_hall.dll'
ANDROID_SO = 'libyukumo_hall.so'
SRC = Path(__file__).resolve().parent


def ndk_clang(ndk):
    for host in ('windows-x86_64', 'linux-x86_64', 'darwin-x86_64'):
        for executable in ('clang.exe', 'clang'):
            path = ndk / 'toolchains/llvm/prebuilt' / host / 'bin' / executable
            if path.is_file():
                return path
    raise ValueError('No Clang executable found in the supplied Android NDK')


def manifest(native, **platforms):
    # Keep the generic entry for older hosts. A platform entry takes
    # precedence on Relink builds that support per-platform selection.
    lines = (SRC/'mod.ini').read_text(encoding='utf-8').splitlines()
    fields = ('native', 'native_windows_x86_64', 'native_android_aarch64')
    return '\n'.join([line for line in lines if line.partition('=')[0].strip() not in fields]
                     + [f'native = {native}']
                     + [f'native_{platform} = {library}' for platform, library in platforms.items()]
                     + [''])


def archive(opts, root, files, suffix):
    mod = root/MOD_PATH
    subprocess.run([sys.executable, opts.relink/'sdk/runtime-mod/rmod_check.py', mod], check=True)
    archive_path = opts.out/f'MHGU_YukumoHall_Relink_v{VERSION}_{suffix}.zip'
    with ZipFile(archive_path, 'w', ZIP_DEFLATED) as out:
        for name in files:
            out.write(mod/name, (MOD_PATH/name).as_posix())
        out.write(SRC/'README.md', 'README.md')
    with ZipFile(archive_path) as check:
        assert check.testzip() is None
    print(archive_path)


def windows(opts, root, includes):
    mod = root/MOD_PATH
    dll = mod/WINDOWS_DLL
    subprocess.run([opts.zig, 'cc', '-target', 'x86_64-windows-gnu', '-O2',
                    '-shared', *includes, SRC/'hall.c', '-o', dll, '-s'], check=True)
    (mod/'mod.ini').write_text(manifest(dll.name, windows_x86_64=dll.name), encoding='utf-8')
    files = ['mod.ini', dll.name, *ASSETS]
    archive(opts, root, files, 'Win64')
    rc = opts.out/'hall.rc'
    rc.write_text(''.join(f'{i} RCDATA "{(mod/name).resolve().as_posix()}"\n'
                         for i, name in enumerate(files, 1)), encoding='utf-8')
    res = opts.out/'hall.res'
    subprocess.run([opts.zig, 'rc', '/fo', res, rc], check=True)
    setup = opts.out/f'MHGU_YukumoHall_Relink_v{VERSION}_Setup.exe'
    subprocess.run([opts.zig, 'cc', '-target', 'x86_64-windows-gnu', '-O2', '-s', '-municode',
                    '-Wl,/subsystem:windows', SRC/'install.c', res, '-luser32', '-lcomdlg32',
                    '-o', setup], check=True)
    print(setup)
    return dll


def android(opts, root, includes, clang):
    target = opts.out/f'YukumoHall-{VERSION}-Android-ARM64'
    mod = target/MOD_PATH
    mod.mkdir(parents=True, exist_ok=True)
    so = mod/ANDROID_SO
    subprocess.run([clang, '--target=aarch64-linux-android29', '-std=c11', '-O2', '-fPIC',
                    '-fvisibility=hidden', '-shared', *includes, SRC/'hall.c',
                    '-Wl,-soname,libyukumo_hall.so', '-Wl,-z,max-page-size=16384',
                    '-Wl,--no-undefined', '-Wl,--strip-all', '-ldl', '-lm', '-o', so], check=True)
    for name in ASSETS:
        copyfile(root/MOD_PATH/name, mod/name)
    (mod/'mod.ini').write_text(manifest(so.name, android_aarch64=so.name), encoding='utf-8')
    archive(opts, target, ['mod.ini', so.name, *ASSETS], 'Android_ARM64')
    return so


def universal(opts, root, dll, so):
    target = opts.out/f'YukumoHall-{VERSION}-Win64-Android-ARM64'
    mod = target/MOD_PATH
    mod.mkdir(parents=True, exist_ok=True)
    for source in (dll, so, *(root/MOD_PATH/name for name in ASSETS)):
        copyfile(source, mod/source.name)
    (mod/'mod.ini').write_text(manifest(WINDOWS_DLL, windows_x86_64=WINDOWS_DLL,
                                       android_aarch64=ANDROID_SO), encoding='utf-8')
    archive(opts, target, ['mod.ini', WINDOWS_DLL, ANDROID_SO, *ASSETS], 'Win64_Android_ARM64')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('scene', 'geometry', 'motion', 'romfs', 'mt', 'relink'):
        parser.add_argument('--'+name, type=Path, required=True)
    parser.add_argument('--zig', default='zig')
    parser.add_argument('--ndk', type=Path, help='Android NDK directory')
    parser.add_argument('--target', choices=('windows', 'android', 'both'), default='windows')
    parser.add_argument('--out', type=Path, default=SRC/'dist')
    opts = parser.parse_args()
    build_android = opts.target in ('android', 'both')
    if build_android and not opts.ndk:
        parser.error('--target android/both requires --ndk')
    clang = ndk_clang(opts.ndk) if build_android else None

    root = opts.out/f'YukumoHall-{VERSION}'
    (root/MOD_PATH).mkdir(parents=True, exist_ok=True)
    subprocess.run([sys.executable, SRC/'build.py', '--scene', opts.scene, '--geometry', opts.geometry,
                    '--motion', opts.motion, '--romfs', opts.romfs, '--mt', opts.mt, '--out', root], check=True)
    includes = ['-I', root, '-I', opts.relink/'sdk/runtime-mod/lib', '-I', opts.relink/'runtime']
    dll = windows(opts, root, includes) if opts.target in ('windows', 'both') else None
    so = android(opts, root, includes, clang) if build_android else None
    if dll and so:
        universal(opts, root, dll, so)


if __name__ == '__main__':
    main()
