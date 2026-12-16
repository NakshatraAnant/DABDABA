"""16-bit greyscale PNG and RAW writers/readers for Unreal landscape heightmaps (standard library: zlib, struct)."""

import struct
import zlib
from array import array


def _chunk(kind, payload):
    return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", zlib.crc32(kind + payload) & 0xFFFFFFFF)


def encode_png16(width, height, values):
    """values: row-major list of ints 0..65535, first row = north (top of the image)."""
    if len(values) != width * height:
        raise ValueError("expected %d values, got %d" % (width * height, len(values)))
    rows = bytearray()
    row_bytes = array("H")
    for y in range(height):
        row_bytes = array("H", values[y * width:(y + 1) * width])
        if row_bytes.itemsize != 2:
            raise RuntimeError("unsigned short is not 16-bit on this platform")
        if struct.pack("=H", 1) == b"\x01\x00":
            row_bytes.byteswap()  # PNG is big-endian
        rows.append(0)  # filter type 0 (none)
        rows.extend(row_bytes.tobytes())
    ihdr = struct.pack(">IIBBBBB", width, height, 16, 0, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", ihdr) + _chunk(b"IDAT", zlib.compress(bytes(rows), 6)) + _chunk(b"IEND", b"")


def decode_png16(data):
    """Reads back a PNG written by encode_png16 (greyscale 16-bit, filter 0); returns (width, height, values)."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    pos = 8
    idat = b""
    width = height = None
    while pos < len(data):
        (length,) = struct.unpack(">I", data[pos:pos + 4])
        kind = data[pos + 4:pos + 8]
        payload = data[pos + 8:pos + 8 + length]
        crc = struct.unpack(">I", data[pos + 8 + length:pos + 12 + length])[0]
        if zlib.crc32(kind + payload) & 0xFFFFFFFF != crc:
            raise ValueError("bad CRC in %r" % kind)
        if kind == b"IHDR":
            width, height, depth, colour = struct.unpack(">IIBB", payload[:10])
            if depth != 16 or colour != 0:
                raise ValueError("only 16-bit greyscale is supported")
        elif kind == b"IDAT":
            idat += payload
        pos += 12 + length
    raw = zlib.decompress(idat)
    stride = width * 2 + 1
    values = []
    for y in range(height):
        row = raw[y * stride:(y + 1) * stride]
        if row[0] != 0:
            raise ValueError("unsupported PNG filter %d" % row[0])
        values.extend(struct.unpack(">%dH" % width, row[1:]))
    return width, height, values


def encode_r16(values):
    """Unreal's .r16 RAW format: little-endian unsigned 16-bit, row-major, first row = north."""
    a = array("H", values)
    if struct.pack("=H", 1) != b"\x01\x00":
        a.byteswap()
    return a.tobytes()


def decode_r16(data):
    a = array("H")
    a.frombytes(data)
    if struct.pack("=H", 1) != b"\x01\x00":
        a.byteswap()
    return list(a)
