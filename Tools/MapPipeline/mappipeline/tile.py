"""Tile stage: 256 m x 256 m game-space tiles (docs/02_Technical_design.md, pipeline step 4).

The grid is anchored at the city centre (game origin), so a tile id never changes when a region grows:
tile (ix, iy) covers x in [ix*S, (ix+1)*S) and y in [iy*S, (iy+1)*S), with x east and y north in game metres.
`grid_x`/`grid_y` count from the region's north-west tile, matching Unreal's tiled heightmap names (_x0_y0 = top left).
"""

import math

from . import geo


def tile_index(x, y, size):
    return (int(math.floor(x / size)), int(math.floor(y / size)))


def tile_id(ix, iy):
    return "T_%d_%d" % (ix, iy)


def parse_tile_id(tid):
    _, ix, iy = tid.split("_")
    return int(ix), int(iy)


def tile_rect(ix, iy, size):
    return (ix * size, iy * size, (ix + 1) * size, (iy + 1) * size)


def tiles_for_bbox(bbox_ring, size):
    x0, y0, x1, y1 = geo.bbox_of(bbox_ring)
    ix0, iy0 = tile_index(x0, y0, size)
    ix1, iy1 = tile_index(x1 - 1e-9, y1 - 1e-9, size)
    tiles = []
    for iy in range(iy1, iy0 - 1, -1):
        for ix in range(ix0, ix1 + 1):
            if geo.clip_polygon_rect(bbox_ring, tile_rect(ix, iy, size)):
                tiles.append({"id": tile_id(ix, iy), "ix": ix, "iy": iy, "grid_x": ix - ix0, "grid_y": iy1 - iy,
                              "rect": list(tile_rect(ix, iy, size))})
    return tiles


def zone_polygons(frame, region):
    return [(z["id"], [frame.to_game(lat, lon) for lon, lat in z["polygon"]]) for z in region.get("zones", [])]


def zone_at(point, zones):
    for zid, ring in zones:
        if geo.point_in_polygon(point, ring):
            return zid
    return ""


def tile_zone_cover(rect, zones, samples=8):
    """Fraction of the tile in each zone, sampled on a grid (used for data layers and PCG rules)."""
    counts = {}
    n = 0
    x0, y0, x1, y1 = rect
    for i in range(samples):
        for j in range(samples):
            p = (x0 + (i + 0.5) * (x1 - x0) / samples, y0 + (j + 0.5) * (y1 - y0) / samples)
            z = zone_at(p, zones)
            counts[z] = counts.get(z, 0) + 1
            n += 1
    return {k: round(v / float(n), 3) for k, v in sorted(counts.items())}


def run(ctx):
    scaled = ctx.read("scaled.json")
    size = ctx.config.tile_size
    tiles = tiles_for_bbox(scaled["bbox_game"], size)
    zones = zone_polygons(ctx.frame, ctx.region)
    by_id = {t["id"]: t for t in tiles}
    for t in tiles:
        t["zones"] = tile_zone_cover(t["rect"], zones)
        dominant = max(t["zones"].items(), key=lambda kv: (kv[1], kv[0]))[0]
        t["dominant_zone"] = dominant
        t["areas"] = []
        t["lines"] = []
        t["buildings"] = []
        t["points"] = []

    for f in scaled["features"]:
        if f["geom"] == "polygon" and f["layer"] == "building":
            c = geo.centroid(f["xy"])
            tid = tile_id(*tile_index(c[0], c[1], size))
            if tid in by_id:
                by_id[tid]["buildings"].append(f["id"])
        elif f["geom"] == "polygon":
            x0, y0, x1, y1 = geo.bbox_of(f["xy"])
            for t in tiles:
                r = t["rect"]
                if x1 < r[0] or x0 > r[2] or y1 < r[1] or y0 > r[3]:
                    continue
                piece = geo.clip_polygon_rect(f["xy"], r)
                if piece:
                    t["areas"].append({"id": f["id"], "layer": f["layer"], "xy": [[round(x, 3), round(y, 3)] for x, y in piece]})
        elif f["geom"] == "line":
            for t in tiles:
                for piece in geo.clip_polyline_rect(f["xy"], t["rect"]):
                    t["lines"].append({"id": f["id"], "layer": f["layer"], "xy": [[round(x, 3), round(y, 3)] for x, y in piece]})
        else:
            x, y = f["xy"][0]
            tid = tile_id(*tile_index(x, y, size))
            if tid in by_id:
                by_id[tid]["points"].append(f["id"])

    ctx.write("tiles.json", {"tile_size_m": size, "tiles": tiles})
    return {"tiles": len(tiles)}
