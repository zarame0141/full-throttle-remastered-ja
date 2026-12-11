import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED

from archive import Archive
from fonts import patch_font, render_masks

ROOT = Path(__file__).resolve().parent

def load(name):
    return json.loads((ROOT / name).read_text(encoding='utf-8'))

def patch_text(raw, name, stride, codepoints, legacy):
    changes = load(name + '.json')
    if hashlib.sha256(raw).hexdigest() != changes['base_sha256']:
        raise ValueError(f'Unsupported {name} resource')
    count, = struct.unpack_from('<I', raw)
    result = bytearray(raw)
    for index, value in changes['entries'].items():
        index = int(index)
        payload = bytes.fromhex(value)
        if not 0 <= index < count or b'\0' in payload:
            raise ValueError(f'Invalid translation: {name}/{index}')
        tokens = re.compile(rb'\x81([\xe0-\xef][\x80-\xbf]{2})|([\x80-\xff])')
        for match in tokens.finditer(payload):
            if match[1] and ord(match[1].decode('utf-8')) in codepoints:
                continue
            if match[2] and match[2][0] in legacy:
                continue
            raise ValueError(f'Missing glyph: {name}/{index}')
        field = (index + 1) * stride
        struct.pack_into('<I', result, field, len(result) - field)
        result.extend(payload + b'\0')
    return result

def prepare(font):
    header = (ROOT / 'ftr_unicode_slots.h').read_text(encoding='ascii')
    codepoints = [int(h, 16) for h in re.findall(r'0x([0-9a-fA-F]{4})', header)]
    if codepoints != sorted(set(codepoints)):
        raise ValueError('Invalid glyph table')
    legacy = {int(k): v for k, v in load('legacy_slots.json').items()}
    codes = [*range(0x400, 0x400 + len(codepoints)), *legacy]
    masks = render_masks(''.join(map(chr, codepoints)) + ''.join(legacy.values()), font)

    return codepoints, legacy, codes, masks

def resources(archive, codepoints, legacy, codes, masks):
    valid = set(codepoints)
    yield 'fonts/fonts.dir', archive.get('fonts/fonts.dir')
    for name, stride in [('uitext', 8), ('speech', 32)]:
        path = f'localization/en.{name}.info'
        yield path, patch_text(archive.get(path), name, stride, valid, legacy)
    for name in load('font_names.json'):
        texture = name[:-5] + '.ftx'
        metrics, atlas = patch_font(archive.get(name), archive.get(texture), masks, codes)
        yield name, metrics
        yield texture, atlas

def build(game, font, compiler, output):
    game = game.resolve()
    output = output.resolve()
    if output.is_relative_to(game) or output.exists():
        raise ValueError('Choose a new ZIP path outside the game folder')
    if (game / 'build.version').read_text().strip() != 'Throttle-1.1.891868':
        raise ValueError('Unsupported game version')
    codepoints, legacy, codes, masks = prepare(font)

    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        tmp = Path(tmp)
        dll = tmp / 'version.dll'
        definition = tmp / 'version.def'
        definition.write_text((ROOT / 'ftr_unicode.def').read_text().replace('=_proxy', '=proxy'), encoding='ascii')
        subprocess.run([compiler, '-O2', '-shared', ROOT / 'ftr_unicode.c', definition, '-o', dll], check=True)
        table = struct.pack(f'<{len(codepoints)}H', *codepoints)
        if dll.read_bytes().count(table) != 1:
            raise ValueError('DLL and font mapping do not match')
        staging = tmp / 'patch.zip'
        with Archive(game / 'full.data') as archive, ZipFile(staging, 'w', ZIP_DEFLATED, compresslevel=5) as z:
            z.write(dll, 'version.dll')
            z.write(ROOT / 'OFL-BIZ-UDPGothic.txt', 'OFL-BIZ-UDPGothic.txt')
            z.writestr('ftr-unicode-mode.txt', '2\r\n')
            for name, data in resources(archive, codepoints, legacy, codes, masks):
                z.writestr(name, data)
        with ZipFile(staging) as z:
            if z.testzip() is not None:
                raise ValueError('ZIP integrity check failed')
        staging.rename(output)

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='Build the Japanese patch from a local Steam installation.')
    for name in ('game', 'font', 'compiler', 'output'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    build(args.game, args.font.resolve(), args.compiler.resolve(), args.output)
