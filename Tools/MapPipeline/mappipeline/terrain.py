"""Terrain stage: one 16-bit heightmap per 256 m tile, ready for Unreal landscape import.

Layout (README "Terrain"): each tile is one landscape component of 255 quads (section size 255, 1x1 sections), so a tile
heightmap is 256 x 256 samples and neighbours share their edge row. Landscape scale is 25600/255 = 100.39 cm in X and Y.
Heights: value = 32768 + z_cm * 128 / ZScale, Unreal's landscape encoding, with ZScale chosen for the region's range.
Files are named heightmap_x<gx>_y<gy> (x0_y0 = north-west tile), the pattern Unreal's tiled heightmap import expects;
a stitched region heightmap is written too.

Before encoding, terrain is carved under the sea, lakes and rivers and flattened along roads so road meshes sit on it.
"""

import math
import os

from . import dem as dem_mod
from . import geo, png16, water
from .tile import tile_index


class ElevationSampler:
    """Real-world elevation (metres) at a game-space point, through the city frame's inverse mapping and the DEM."""

    def __init__(self, ctx):
        self.frame = ctx.frame
        folder = ctx.options.get("dem_dir") or ctx.path("extract", "dem")
        self.dem = dem_mod.Dem(folder)

    def real_m(self, x, y):
        lat, lon = self.frame.to_geo(x, y)
        return self.dem.sample(lat, lon)


def _grid_geo(frame, rect, n, step):
    """Lat/lon on a coarse grid (every `step` samples) for fast interpolation inside a tile."""
    x0, y0, x1, y1 = rect
    coarse = {}
    idx = sorted(set(list(range(0, n - 1, step)) + [n - 1]))
    for i in idx:
        for j in idx:
            x = x0 + (x1 - x0) * i / (n - 1)
            y = y1 - (y1 - y0) * j / (n - 1)
            coarse[(i, j)] = frame.to_geo(x, y)
    return coarse


def _interp_geo(step, n, coarse, i, j):
    lo_i = min((i // step) * step, n - 1)
    hi_i = min(lo_i + step, n - 1)
    lo_j = min((j // step) * step, n - 1)
    hi_j = min(lo_j + step, n - 1)
    ti = 0.0 if hi_i == lo_i else (i - lo_i) / float(hi_i - lo_i)
    tj = 0.0 if hi_j == lo_j else (j - lo_j) / float(hi_j - lo_j)
    a, b = coarse[(lo_i, lo_j)], coarse[(hi_i, lo_j)]
    c, d = coarse[(lo_i, hi_j)], coarse[(hi_i, hi_j)]
    lat = (a[0] * (1 - ti) + b[0] * ti) * (1 - tj) + (c[0] * (1 - ti) + d[0] * ti) * tj
    lon = (a[1] * (1 - ti) + b[1] * ti) * (1 - tj) + (c[1] * (1 - ti) + d[1] * ti) * tj
    return lat, lon


def _crossings(ring, y):
    """Sorted x positions where a horizontal line crosses the ring (even-odd scanline fill)."""
    xs = []
    n = len(ring)
    for k in range(n):
        (x1, y1), (x2, y2) = ring[k], ring[(k + 1) % n]
        if (y1 > y) != (y2 > y):
            xs.append(x1 + (y - y1) * (x2 - x1) / (y2 - y1))
    xs.sort()
    return xs


def _inside(xs, x):
    count = 0
    for c in xs:
        if c > x:
            break
        count += 1
    return count % 2 == 1


def road_half_width(edge, layers):
    spec = layers["road_classes"][edge["class"]]
    lanes = max(edge["lanes_forward"] + edge["lanes_backward"], 1)
    half = lanes * spec["lane_width_m"] / 2.0
    if edge.get("sidewalk", "no") != "no":
        half += layers["sidewalk_width_m"]
    return half


def smooth_profile(values, window):
    if window <= 1 or len(values) < 3:
        return list(values)
    out = []
    h = window // 2
    for i in range(len(values)):
        seg = values[max(0, i - h):i + h + 1]
        out.append(sum(seg) / len(seg))
    return out


def build_heights(ctx, tiles, resolution, scaled):
    """Returns {tile_id: [game-metre heights, row-major, north row first]}."""
    frame = ctx.frame
    terrain_cfg = ctx.region.get("terrain", {})
    sea_floor = terrain_cfg.get("sea_floor_m", -4.0)
    water_depth = terrain_cfg.get("water_depth_m", 1.5)
    margin = terrain_cfg.get("road_flatten_margin_m", 2.0)
    elev = ElevationSampler(ctx)
    dem = elev.dem
    area = water.tile_area_rect({"tiles": tiles})
    seas, lakes, rivers = water.collect(scaled, area)
    lake_info = [(geo.open_ring(f["xy"]), water.lake_surface(geo.open_ring(f["xy"]), elev.real_m)) for f in lakes]
    step = 16 if resolution > 32 else 4

    heights = {}
    for t in tiles:
        rect = t["rect"]
        n = resolution
        coarse = _grid_geo(frame, rect, n, step)
        vals = [0.0] * (n * n)
        sx = (rect[2] - rect[0]) / (n - 1)
        sy = (rect[3] - rect[1]) / (n - 1)
        for j in range(n):
            y = rect[3] - j * sy
            sea_x = [_crossings(outer, y) for outer, _ in seas]
            island_x = [[_crossings(isl, y) for isl in holes] for _, holes in seas]
            lake_x = [_crossings(ring, y) for ring, _ in lake_info]
            for i in range(n):
                x = rect[0] + i * sx
                lat, lon = _interp_geo(step, n, coarse, i, j)
                h = dem.sample(lat, lon)
                h = 0.0 if h is None else h
                in_sea = any(_inside(xs, x) and not any(_inside(ix, x) for ix in island_x[k]) for k, xs in enumerate(sea_x))
                if in_sea:
                    h = min(h, sea_floor)
                else:
                    for k, (_ring, surface) in enumerate(lake_info):
                        if _inside(lake_x[k], x):
                            h = min(h, surface - water_depth)
                            break
                vals[j * n + i] = h
        heights[t["id"]] = vals

    # Rivers: carve a channel below the banks (min() keeps overlapping segments from digging twice).
    for f in rivers:
        width = water.river_width(f["tags"])
        line = [(p[0], p[1]) for p in geo.resample(f["xy"], 2.0)] or [tuple(p) for p in f["xy"]]
        bed = []
        for x, y in line:
            h = elev.real_m(x, y)
            bed.append((h if h is not None else 0.0) - water_depth)
        _stamp_corridor(tiles, resolution, line, bed, width / 2.0, 1.0, heights, lambda old, target, w: old * (1 - w) + min(old, target) * w)

    # Roads: flatten a corridor to a smoothed longitudinal profile.
    layers = ctx.config.layers
    for e in scaled["road_graph"]["edges"]:
        if e.get("bridge") or e.get("tunnel"):
            continue
        pts = e["xy"]
        dense = geo.resample(pts, 2.0)
        if len(dense) < 2:
            continue
        line = [(p[0], p[1]) for p in dense]
        raw = []
        for x, y in line:
            h = elev.real_m(x, y)
            raw.append(max(h if h is not None else 0.0, 0.3))  # roads stay above high water
        prof = smooth_profile(raw, 9)
        half = road_half_width(e, layers)
        _stamp_corridor(tiles, resolution, line, prof, half, margin, heights, lambda old, target, w: old * (1 - w) + target * w)

    vs = frame.vertical_scale
    return {tid: [h * vs for h in vals] for tid, vals in heights.items()}


def _stamp_corridor(tiles, resolution, line, profile, half_width, margin, heights, blend):
    """Blends samples within half_width (+ margin falloff) of a polyline toward the profile height."""
    if len(line) < 2:
        return
    reach = half_width + margin
    x0, y0, x1, y1 = geo.bbox_of(line)
    for t in tiles:
        r = t["rect"]
        if x1 + reach < r[0] or x0 - reach > r[2] or y1 + reach < r[1] or y0 - reach > r[3]:
            continue
        n = resolution
        sx = (r[2] - r[0]) / (n - 1)
        sy = (r[3] - r[1]) / (n - 1)
        vals = heights[t["id"]]
        for s in range(len(line) - 1):
            a, b = line[s], line[s + 1]
            bx0, bx1 = min(a[0], b[0]) - reach, max(a[0], b[0]) + reach
            by0, by1 = min(a[1], b[1]) - reach, max(a[1], b[1]) + reach
            i0 = max(0, int(math.floor((bx0 - r[0]) / sx)))
            i1 = min(n - 1, int(math.ceil((bx1 - r[0]) / sx)))
            j0 = max(0, int(math.floor((r[3] - by1) / sy)))
            j1 = min(n - 1, int(math.ceil((r[3] - by0) / sy)))
            for j in range(j0, j1 + 1):
                y = r[3] - j * sy
                for i in range(i0, i1 + 1):
                    x = r[0] + i * sx
                    d, tt = geo.point_segment_distance((x, y), a, b)
                    if d > reach:
                        continue
                    w = 1.0 if d <= half_width else 1.0 - (d - half_width) / max(margin, 1e-6)
                    target = None
                    if profile is not None:
                        target = profile[s] * (1 - tt) + profile[s + 1] * tt
                    k = j * n + i
                    vals[k] = blend(vals[k], target, w)


def choose_z_scale(all_heights_m):
    """Landscape Z scale (cm) so every height fits the 16-bit range with a little headroom."""
    peak = max((abs(h) for vals in all_heights_m for h in vals), default=0.0)
    needed = peak * 100.0 * 128.0 / 32000.0
    return max(100.0, math.ceil(needed))


def encode_heights(vals_m, z_scale):
    out = []
    for h in vals_m:
        v = int(round(32768 + h * 100.0 * 128.0 / z_scale))
        out.append(min(65535, max(0, v)))
    return out


class Heightfield:
    """Reads the written heightmaps back for road, building and prop placement."""

    def __init__(self, meta, folder):
        self.meta = meta
        self.res = meta["resolution"]
        self.z_scale = meta["z_scale_cm"]
        self.size = meta["tile_size_m"]
        self.tiles = {}
        for t in meta["tiles"]:
            with open(os.path.join(folder, t["png"]), "rb") as f:
                _, _, values = png16.decode_png16(f.read())
            self.tiles[(t["ix"], t["iy"])] = values

    @classmethod
    def load(cls, ctx):
        meta = ctx.read(os.path.join("export", "terrain", "terrain.json"))
        return cls(meta, ctx.path("export", "terrain"))

    def sample(self, x, y):
        """Game height in metres (0 outside the built tiles)."""
        ix, iy = tile_index(x, y, self.size)
        vals = self.tiles.get((ix, iy))
        if vals is None:
            return 0.0
        n = self.res
        fx = (x - ix * self.size) / self.size * (n - 1)
        fy = ((iy + 1) * self.size - y) / self.size * (n - 1)
        i0, j0 = min(int(fx), n - 2), min(int(fy), n - 2)
        tx, ty = fx - i0, fy - j0

        def v(i, j):
            return (vals[j * n + i] - 32768) * self.z_scale / 128.0 / 100.0

        return (v(i0, j0) * (1 - tx) + v(i0 + 1, j0) * tx) * (1 - ty) + (v(i0, j0 + 1) * (1 - tx) + v(i0 + 1, j0 + 1) * tx) * ty


def run(ctx):
    scaled = ctx.read("scaled.json")
    tiles_doc = ctx.read("tiles.json")
    tiles = tiles_doc["tiles"]
    res = int(ctx.options.get("terrain_resolution") or ctx.region.get("terrain", {}).get("resolution", 256))
    if res not in (8, 16, 32, 64, 128, 256):
        raise ValueError("terrain resolution must be quads+1 of a valid landscape section (8..256), got %d" % res)
    heights = build_heights(ctx, tiles, res, scaled)
    z_scale = choose_z_scale(heights.values())
    out_dir = ctx.path("export", "terrain")
    os.makedirs(out_dir, exist_ok=True)
    size = ctx.config.tile_size
    meta_tiles = []
    gx_max = max(t["grid_x"] for t in tiles)
    gy_max = max(t["grid_y"] for t in tiles)
    stitched_w = (gx_max + 1) * (res - 1) + 1
    stitched_h = (gy_max + 1) * (res - 1) + 1
    stitched = [32768] * (stitched_w * stitched_h)
    lo, hi = float("inf"), float("-inf")
    for t in tiles:
        vals = encode_heights(heights[t["id"]], z_scale)
        name = "heightmap_x%d_y%d" % (t["grid_x"], t["grid_y"])
        with open(os.path.join(out_dir, name + ".png"), "wb") as f:
            f.write(png16.encode_png16(res, res, vals))
        with open(os.path.join(out_dir, name + ".r16"), "wb") as f:
            f.write(png16.encode_r16(vals))
        for j in range(res):
            row = (t["grid_y"] * (res - 1) + j) * stitched_w + t["grid_x"] * (res - 1)
            stitched[row:row + res] = vals[j * res:(j + 1) * res]
        lo = min(lo, min(heights[t["id"]]))
        hi = max(hi, max(heights[t["id"]]))
        meta_tiles.append({"id": t["id"], "ix": t["ix"], "iy": t["iy"], "grid_x": t["grid_x"], "grid_y": t["grid_y"],
                           "png": name + ".png", "r16": name + ".r16",
                           "location_cm": [round(t["rect"][0] * 100, 1), round(-t["rect"][3] * 100, 1), 0.0]})
    with open(os.path.join(out_dir, "region_heightmap.png"), "wb") as f:
        f.write(png16.encode_png16(stitched_w, stitched_h, stitched))
    with open(os.path.join(out_dir, "region_heightmap.r16"), "wb") as f:
        f.write(png16.encode_r16(stitched))
    nw = min(tiles, key=lambda t: (t["grid_y"], t["grid_x"]))
    meta = {
        "resolution": res,
        "tile_size_m": size,
        "quads_per_component": res - 1,
        "section_size_quads": res - 1,
        "sections_per_component": 1,
        "landscape_scale_cm": [round(size * 100.0 / (res - 1), 6), round(size * 100.0 / (res - 1), 6), z_scale],
        "z_scale_cm": z_scale,
        "encoding": "value = 32768 + z_cm * 128 / z_scale_cm",
        "min_z_m": round(lo, 3),
        "max_z_m": round(hi, 3),
        "region_heightmap": {"png": "region_heightmap.png", "r16": "region_heightmap.r16", "width": stitched_w, "height": stitched_h,
                             "location_cm": [round(nw["rect"][0] * 100, 1), round(-nw["rect"][3] * 100, 1), 0.0]},
        "tiles": meta_tiles,
    }
    ctx.write(os.path.join("export", "terrain", "terrain.json"), meta, indent=1)
    return {"tiles": len(tiles), "z_range_m": [round(lo, 2), round(hi, 2)], "z_scale_cm": z_scale}
