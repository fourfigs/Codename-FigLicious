"""Convert actual firmware SPI captures to portable PNGs, without dependencies."""
from pathlib import Path
import struct
import zlib


def chunk(kind, data):
    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))


for path in Path('docs/ui').glob('*.ppm'):
    with path.open('rb') as f:
        assert f.readline() == b'P6\n'
        width, height = map(int, f.readline().split())
        assert f.readline() == b'255\n'
        rgb = f.read()
    assert len(rgb) == width * height * 3
    data = b''.join(b'\0' + rgb[y * width * 3:(y + 1) * width * 3] for y in range(height))
    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>2I5B', width, height, 8, 2, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(data)) + chunk(b'IEND', b'')
    path.with_suffix('.png').write_bytes(png)
    path.unlink()
print('Rendered firmware captures to docs/ui/*.png (fixture data only).')
