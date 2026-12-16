"""Elevation sources: SRTM/Terrain-Tiles `.hgt` (standard library) and GeoTIFF through optional `rasterio`."""

import gzip
import math
import os
import struct
from array import array

VOID = -32768


def hgt_name(lat, lon):
    ns = "N" if lat >= 0 else "S"
    ew = "E" if lon >= 0 else "W"
    return "%s%02d%s%03d" % (ns, abs(int(math.floor(lat))), ew, abs(int(math.floor(lon))))


def tiles_for_bbox(bbox):
    out = []
    for la in range(int(math.floor(bbox["south"])), int(math.floor(bbox["north"])) + 1):
        for lo in range(int(math.floor(bbox["west"])), int(math.floor(bbox["east"])) + 1):
            out.append((la, lo))
    return out


class HgtTile:
    """One 1x1 degree SRTM tile. Row 0 is the north edge; the SW corner is named by the file (N18E072)."""

    def __init__(self, path):
        name = os.path.basename(path).split(".")[0]
        self.lat0 = int(name[1:3]) * (1 if name[0] in "Nn" else -1)
        self.lon0 = int(name[4:7]) * (1 if name[3] in "Ee" else -1)
        opener = gzip.open if path.endswith(".gz") else open
        with opener(path, "rb") as f:
            raw = f.read()
        n = int(round(math.sqrt(len(raw) // 2)))
        if n * n * 2 != len(raw):
            raise ValueError("%s: not a square .hgt grid" % path)
        self.size = n
        self.values = array("h")
        self.values.frombytes(raw)
        if struct.pack("=h", 1) == b"\x01\x00":
            self.values.byteswap()  # .hgt is big-endian

    def contains(self, lat, lon):
        return self.lat0 <= lat <= self.lat0 + 1 and self.lon0 <= lon <= self.lon0 + 1

    def _at(self, row, col):
        row = min(max(row, 0), self.size - 1)
        col = min(max(col, 0), self.size - 1)
        return self.values[row * self.size + col]

    def sample(self, lat, lon):
        """Bilinear elevation in metres, or None if every neighbour is a void."""
        fy = (self.lat0 + 1 - lat) * (self.size - 1)
        fx = (lon - self.lon0) * (self.size - 1)
        r0, c0 = int(math.floor(fy)), int(math.floor(fx))
        ty, tx = fy - r0, fx - c0
        acc = wsum = 0.0
        for dr, dc, w in ((0, 0, (1 - ty) * (1 - tx)), (0, 1, (1 - ty) * tx), (1, 0, ty * (1 - tx)), (1, 1, ty * tx)):
            v = self._at(r0 + dr, c0 + dc)
            if v != VOID and w > 0:
                acc += v * w
                wsum += w
        return acc / wsum if wsum > 0 else None


class GeoTiffTile:
    """Copernicus GLO-30 GeoTIFF through rasterio (optional accelerator)."""

    def __init__(self, path):
        import rasterio  # optional; imported only when a GeoTIFF is used

        self._ds = rasterio.open(path)
        self._band = self._ds.read(1)
        self._nodata = self._ds.nodata
        b = self._ds.bounds
        self.bounds = (b.left, b.bottom, b.right, b.top)

    def contains(self, lat, lon):
        return self.bounds[0] <= lon <= self.bounds[2] and self.bounds[1] <= lat <= self.bounds[3]

    def sample(self, lat, lon):
        fx, fy = ~self._ds.transform * (lon, lat)
        fx -= 0.5
        fy -= 0.5
        r0, c0 = int(math.floor(fy)), int(math.floor(fx))
        ty, tx = fy - r0, fx - c0
        h, w = self._band.shape
        acc = wsum = 0.0
        for dr, dc, wt in ((0, 0, (1 - ty) * (1 - tx)), (0, 1, (1 - ty) * tx), (1, 0, ty * (1 - tx)), (1, 1, ty * tx)):
            r, c = min(max(r0 + dr, 0), h - 1), min(max(c0 + dc, 0), w - 1)
            v = float(self._band[r, c])
            if (self._nodata is None or v != self._nodata) and wt > 0:
                acc += v * wt
                wsum += wt
        return acc / wsum if wsum > 0 else None


class Dem:
    """All elevation tiles found in a folder. Missing coverage returns None (treated as sea level by terrain)."""

    def __init__(self, folder):
        self.tiles = []
        if folder and os.path.isdir(folder):
            for name in sorted(os.listdir(folder)):
                full = os.path.join(folder, name)
                low = name.lower()
                if low.endswith(".hgt") or low.endswith(".hgt.gz"):
                    self.tiles.append(HgtTile(full))
                elif low.endswith(".tif") or low.endswith(".tiff"):
                    self.tiles.append(GeoTiffTile(full))
        # GeoTIFF (Copernicus, 30 m) wins over SRTM where both exist.
        self.tiles.sort(key=lambda t: 0 if isinstance(t, GeoTiffTile) else 1)

    def sample(self, lat, lon):
        for t in self.tiles:
            if t.contains(lat, lon):
                v = t.sample(lat, lon)
                if v is not None:
                    return v
        return None
