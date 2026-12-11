import gzip
import struct
import numpy as np
from PIL import Image, ImageDraw, ImageFont

def render_masks(charset, font_path):
    font = ImageFont.truetype(str(font_path), size=48)
    masks = []
    for ch in charset:
        image = Image.new('L', (52, 52))
        left, top, right, bottom = font.getbbox(ch, anchor='ls')
        ImageDraw.Draw(image).text(((52 - right + left) / 2 - left, 45), ch,
                                   font=font, fill=255, anchor='ls')
        assert image.getbbox(), ch
        masks.append(image)
    return masks


def patch_font(font, texture, masks, codes):
    count, slots = struct.unpack_from('<II', font, 4)
    base = 28 + slots * 2
    assert base + count * 16 == len(font)
    width, height, raw_size = struct.unpack_from('<HHI', texture, 4)
    channels = raw_size // (width * height)
    assert raw_size == width * height * channels and channels in (1, 2)
    original = gzip.decompress(texture[16:])
    assert len(original) == raw_size
    bottom = max(struct.unpack_from('<H', font, base + i * 16 + 6)[0] for i in range(count)) + 1
    ref = struct.unpack_from('<H', font, 28 + 2 * (0xA1 - 1))[0]
    rx0, ry0, rx1, ry1 = struct.unpack_from('<HHHH', font, base + 16 * ref)
    # The original inverted exclamation mark is tall and unusually narrow.
    # Use its height as the scale reference, with a wider cell for Japanese.
    gh = ry1 - ry0
    gw = max(1, round(gh * 0.78))
    new_width = width
    columns = new_width // (gw + 1)
    assert columns > 0
    end = bottom + ((len(codes) + columns - 1) // columns) * (gh + 1)
    while end > 4096 and new_width < 4096:
        new_width *= 2
        columns = new_width // (gw + 1)
        end = bottom + ((len(codes) + columns - 1) // columns) * (gh + 1)
    while end > 4096 and gh > 1:
        gh -= 1
        gw = max(1, round(gh * 0.78))
        columns = new_width // (gw + 1)
        end = bottom + ((len(codes) + columns - 1) // columns) * (gh + 1)
    new_height = max(height, 1 << (end - 1).bit_length())
    assert new_height <= 4096
    pixels = np.zeros((new_height, new_width, channels), dtype=np.uint8)
    if channels == 2:
        pixels[:, :, 0] = 255
    pixels[:height, :width] = np.frombuffer(original, dtype=np.uint8).reshape((height, width, channels))
    result = bytearray(font)
    struct.pack_into('<I', result, 4, count + len(codes))
    for i, (code, alias, mask) in enumerate(zip(codes, codes, masks, strict=True)):
        glyph = count + i
        for value in (code, alias):
            assert 0 < value <= slots
            struct.pack_into('<H', result, 28 + 2 * (value - 1), glyph)
        x = 1 + i % columns * (gw + 1)
        y = bottom + i // columns * (gh + 1)
        result.extend(struct.pack('<8H', x, y, x + gw, y + gh, 0, gw, gw + 1, 0))
        cell = np.asarray(mask.resize((gw, gh), Image.Resampling.LANCZOS))
        assert cell.any()
        pixels[y:y + gh, x:x + gw, -1] = cell
    raw = pixels.tobytes()
    compressed = gzip.compress(raw, compresslevel=6, mtime=0)
    header = texture[:4] + struct.pack('<HHII', new_width, new_height, len(raw), len(compressed))
    return result, header + compressed


