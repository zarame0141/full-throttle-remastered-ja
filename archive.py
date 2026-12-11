from pathlib import Path
import struct
class Archive:
    def __init__(self, path):
        self.stream = Path(path).open('rb')
        try:
            header = self.read(0, 48)
            if header[:8] != b'KAPL\x00\x00\xc0\x3f':
                raise ValueError('Unsupported full.data archive')
            index, names, self.data, size = struct.unpack_from('<I4xII4xI', header, 8)
            if size % 24 or not 48 <= index <= index + size <= names <= self.data <= self.stream.seek(0, 2):
                raise ValueError('Invalid archive index')
            paths = self.read(names, self.data - names).split(b'\0')
            entries = list(struct.iter_unpack('<QIIII', self.read(index, size)))
            self.entries = dict(zip((p.decode('ascii') for p in paths[:len(entries)]), entries, strict=True))
        except BaseException:
            self.stream.close()
            raise

    def read(self, offset, size):
        self.stream.seek(offset)
        data = self.stream.read(size)
        if len(data) != size:
            raise ValueError('Truncated archive')
        return data

    def get(self, name):
        offset, _, size, unpacked, compression = self.entries[name]
        if size != unpacked or compression:
            raise ValueError(f'Unsupported compression: {name}')
        return self.read(self.data + offset, size)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.stream.close()
