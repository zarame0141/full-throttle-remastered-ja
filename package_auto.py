import argparse
from importlib import metadata
from pathlib import Path
import shutil
import struct
import re
import subprocess
import sys
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parent
DATA_FILES = ('uitext.json', 'speech.json', 'legacy_slots.json', 'font_names.json', 'ftr_unicode_slots.h')

def package(compiler, font, output):
    output = output.resolve()
    if output.exists():
        raise FileExistsError(output)
    with tempfile.TemporaryDirectory(prefix='ftr-ja-release-', dir=output.parent) as temp:
        temp = Path(temp)
        definition = temp / 'version.def'
        definition.write_text((ROOT / 'ftr_unicode.def').read_text().replace('=_proxy', '=proxy'), encoding='ascii')
        dll = temp / 'version.dll'
        subprocess.run([compiler, '-DFTR_FIRST_RUN', '-O2', '-shared', ROOT / 'ftr_unicode.c', definition, '-o', dll, '-luser32'], check=True)
        points = [int(c, 16) for c in re.findall(r'0x([0-9a-fA-F]{4})', (ROOT / 'ftr_unicode_slots.h').read_text())]
        if dll.read_bytes().count(struct.pack(f'<{len(points)}H', *points)) != 1:
            raise ValueError('Unexpected DLL glyph table')
        font_copy = temp / 'BIZUDPGothic-Regular.ttf'
        shutil.copyfile(font, font_copy)
        subprocess.run([sys.executable, '-m', 'PyInstaller', '--onedir', '--name', 'ftr-ja-setup',
                        '--distpath', temp / 'dist', '--workpath', temp / 'work', '--specpath', temp,
                        *[a for f in (*[ROOT / n for n in DATA_FILES], font_copy) for a in ('--add-data', f'{f};.')],
                        ROOT / 'first_run.py'], check=True)
        bundle(temp / 'dist' / 'ftr-ja-setup', dll, output)

def bundle(helper, dll, output):
    staging = output.with_suffix('.tmp')
    with ZipFile(staging, 'x', ZIP_DEFLATED, compresslevel=6) as z:
        z.write(dll, 'version.dll')
        for name in ('README-auto-ja.txt', 'OFL-BIZ-UDPGothic.txt'):
            z.write(ROOT / name, name)
        z.write(Path(sys.base_prefix) / 'LICENSE.txt', 'licenses/Python.txt')
        for name in ('numpy', 'Pillow', 'PyInstaller', 'PyYAML'):
            dist = metadata.distribution(name)
            for p in dist.files:
                if '.dist-info/licenses/' in str(p).replace('\\', '/'):
                    relative = str(p).replace('\\', '/').split('.dist-info/licenses/', 1)[1]
                    z.write(dist.locate_file(p), f'licenses/{name}/{relative}')
        for p in sorted(helper.rglob('*')):
            if p.is_file():
                member = 'ftr-ja-setup/' + p.relative_to(helper).as_posix()
                if p.suffix.lower() in {'.font', '.ftx', '.info', '.data'}:
                    raise ValueError(f'Game resource in distribution: {member}')
                z.write(p, member)
    with ZipFile(staging) as z:
        if z.testzip() is not None:
            raise ValueError('ZIP integrity check failed')
    staging.rename(output)

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='Package the first-launch generator without game assets.')
    for name in ('compiler', 'font', 'output'):
        parser.add_argument('--' + name, required=True, type=Path)
    args = parser.parse_args()
    package(args.compiler.resolve(), args.font.resolve(), args.output)
