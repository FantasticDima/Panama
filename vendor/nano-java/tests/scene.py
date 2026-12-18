"""Regenerate the small static M3G fixture used by LoaderTest."""
from pathlib import Path
from struct import pack
from zlib import adler32, compress


def section(data, compressed=False):
    payload = compress(data) if compressed else data
    body = pack('<BII', compressed, len(payload) + 13, len(data)) + payload
    return body + pack('<I', adler32(body))


def record(kind, data, uid=0):
    return pack('<BIIII', kind, len(data) + 12, uid, 0, 0) + data


def node(transform=b'\0'):
    return transform + pack('<BBBBIB', 0, 1, 1, 255, 0xffffffff, 0)


magic = b'\xabJSR184\xbb\r\n\x1a\n'
# Delta-coded signed coordinates, explicit byte indices and two triangle faces.
vertices = record(20, pack('<BBBH12b', 1, 3, 1, 4, -1,-1,0, 2,0,0, -2,2,0, 2,0,0))
buffer = record(21, pack('<II4fIII', 0xffffffff, 2, 0,0,0,1, 0,0,0))
strip = record(11, pack('<BI4BII', 129, 4, 0,1,2,3, 1,4))
geometry = section(vertices + buffer + strip)
material = record(13, bytes(3) + b'\xff\0\0\xff' + bytes(11))
appearance = record(3, pack('<B5I', 0, 0,0,0,5,0))
mesh = record(14, node() + pack('<4I', 3,1,4,6), 42)
camera = record(5, node(pack('<B10f', 1, 0,0,2, 1,1,1, 0,0,1,0)) +
                pack('<B4f', 50, 90,1,1,10))
light = record(12, node() + pack('<3f4B3f', 1,0,0, 255,255,255,129, 1,45,0))
world = record(22, node() + pack('<6I', 3,7,8,9,8,0))
scene = section(material + appearance + mesh + camera + light + world, True)


def header(size):
    data = pack('<BBBII', 1, 0, 0, size, 4096) + b'Panama\0'
    return section(pack('<BI', 0, len(data)) + data)


length = len(magic + header(0) + geometry + scene)
target = Path(__file__).parent / 'midlets/Prism/res/scene.m3g'
target.parent.mkdir(parents=True, exist_ok=True)
target.write_bytes(magic + header(length) + geometry + scene)
