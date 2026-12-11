from pathlib import Path
import sys
import tempfile
import traceback

from archive import Archive
from build import prepare, resources

MARKER = 'ftr-ja-generated-v2'
FOLDERS = ('fonts', 'localization')

def generate(game):
    if (game / 'build.version').read_text().strip() != 'Throttle-1.1.891868':
        raise ValueError('Unsupported game version')
    marker = game / MARKER
    if marker.is_file() and all((game / p).is_file() for p in (
        'fonts/fonts.dir', 'localization/en.uitext.info', 'localization/en.speech.info'
    )):
        return
    if any((game / name).exists() for name in FOLDERS):
        raise ValueError('Move the previous fonts and localization folders out of the game folder first.')
    font = Path(__file__).with_name('BIZUDPGothic-Regular.ttf')
    with tempfile.TemporaryDirectory(prefix='ftr-ja-', dir=game) as temp:
        temp = Path(temp)
        with Archive(game / 'full.data') as archive:
            for name, data in resources(archive, *prepare(font)):
                path = temp / name
                path.parent.mkdir(exist_ok=True)
                path.write_bytes(data)
        installed = []
        try:
            for name in FOLDERS:
                (temp / name).rename(game / name)
                installed.append(name)
            (temp / MARKER).touch()
            (temp / MARKER).replace(marker)
        except BaseException:
            for name in reversed(installed):
                (game / name).rename(temp / name)
            raise

if __name__ == '__main__':
    game = Path(sys.argv[1]).resolve()
    try:
        generate(game)
    except Exception:
        (game / 'ftr-ja-setup-error.log').write_text(traceback.format_exc(), encoding='utf-8')
        raise SystemExit(1)
