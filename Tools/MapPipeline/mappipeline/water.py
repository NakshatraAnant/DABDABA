"""Water stage: sea, lakes and rivers as outlines for Unreal Water bodies (docs/02_Technical_design.md, step 4).

OSM coastlines have land on the left and water on the right. The sea polygon is rebuilt inside the region's tile area by
following each coastline piece and then walking the area's border clockwise to the next piece.
"""

import math

from . import geo

EPS = 1e-6


def chain_lines(lines, tol=0.01):
    """Joins coastline pieces end-to-start (direction matters for coastlines)."""
    pieces = [list(map(tuple, l)) for l in lines if len(l) >= 2]
    chains = []
    while pieces:
        cur = pieces.pop(0)
        grown = True
        while grown:
            grown = False
            for i, p in enumerate(pieces):
                if geo.dist(cur[-1], p[0]) <= tol:
                    cur = cur + p[1:]
                elif geo.dist(p[-1], cur[0]) <= tol:
                    cur = p[:-1] + cur
                else:
                    continue
                pieces.pop(i)
                grown = True
                break
        chains.append(cur)
    return chains


def _perimeter_t(p, rect):
    x0, y0, x1, y1 = rect
    W, H = x1 - x0, y1 - y0
    x, y = p
    if abs(y - y1) < 1e-4:
        return x - x0
    if abs(x - x1) < 1e-4:
        return W + (y1 - y)
    if abs(y - y0) < 1e-4:
        return W + H + (x1 - x)
    return 2 * W + H + (y - y0)


def _corner_ts(rect):
    x0, y0, x1, y1 = rect
    W, H = x1 - x0, y1 - y0
    return [(W, (x1, y1)), (W + H, (x1, y0)), (2 * W + H, (x0, y0)), (2 * W + 2 * H, (x0, y1))]


def _on_border(p, rect):
    x0, y0, x1, y1 = rect
    return min(abs(p[0] - x0), abs(p[0] - x1), abs(p[1] - y0), abs(p[1] - y1)) < 1e-4


def _extend_to_border(p, q, rect):
    """Extends the segment q->p beyond p until it meets the rectangle border."""
    dx, dy = p[0] - q[0], p[1] - q[1]
    L = math.hypot(dx, dy)
    if L < EPS:
        return p
    dx, dy = dx / L, dy / L
    x0, y0, x1, y1 = rect
    ts = []
    if dx > EPS:
        ts.append((x1 - p[0]) / dx)
    if dx < -EPS:
        ts.append((x0 - p[0]) / dx)
    if dy > EPS:
        ts.append((y1 - p[1]) / dy)
    if dy < -EPS:
        ts.append((y0 - p[1]) / dy)
    t = min(t for t in ts if t >= 0) if ts else 0.0
    return (p[0] + dx * t, p[1] + dy * t)


def sea_polygons(coast_lines, rect):
    """Returns [(outer_ring, [island rings])] of sea inside `rect`."""
    chains = chain_lines(coast_lines)
    pieces = []
    islands = []
    for ch in chains:
        closed = geo.dist(ch[0], ch[-1]) < 0.01
        clipped = geo.clip_polyline_rect(ch, rect)
        if closed and len(clipped) == 1 and geo.dist(clipped[0][0], clipped[0][-1]) < 0.01:
            ring = geo.open_ring(clipped[0])
            if geo.signed_area(ring) > 0:
                islands.append(ring)  # counter-clockwise: land on the left, an island
            else:
                pieces.append(("lake_sea", ring))
            continue
        for piece in clipped:
            piece = [tuple(p) for p in piece]
            if not _on_border(piece[0], rect) and len(piece) >= 2:
                piece[0] = _extend_to_border(piece[0], piece[1], rect)
            if not _on_border(piece[-1], rect) and len(piece) >= 2:
                piece[-1] = _extend_to_border(piece[-1], piece[-2], rect)
            pieces.append(("open", piece))

    open_pieces = [p for kind, p in pieces if kind == "open"]
    results = []
    for kind, ring in pieces:
        if kind == "lake_sea":
            results.append((geo.ensure_ccw(ring), []))
    if open_pieces:
        perim = 2 * ((rect[2] - rect[0]) + (rect[3] - rect[1]))
        entries = sorted(((_perimeter_t(p[0], rect), i) for i, p in enumerate(open_pieces)))
        used = set()
        for start in range(len(open_pieces)):
            if start in used:
                continue
            ring = []
            cur = start
            for _ in range(len(open_pieces) + 1):
                used.add(cur)
                ring.extend(open_pieces[cur])
                t_exit = _perimeter_t(open_pieces[cur][-1], rect)
                # next entry clockwise from the exit point
                best = None
                for t_entry, idx in entries:
                    d = (t_entry - t_exit) % perim
                    if best is None or d < best[0]:
                        best = (d, idx, t_entry)
                d_next, nxt, t_entry = best
                passed = []
                for tc, corner in _corner_ts(rect):
                    dc = (tc - t_exit) % perim
                    if 1e-9 < dc < d_next:
                        passed.append((dc, corner))
                ring.extend(corner for _, corner in sorted(passed))  # clockwise from the exit point
                if nxt == start:
                    break
                cur = nxt
            ring = geo.open_ring(ring)
            if len(ring) >= 3 and abs(geo.signed_area(ring)) > 1.0:
                holes = [isl for isl in islands if geo.point_in_polygon(isl[0], ring)]
                results.append((geo.ensure_ccw(ring), holes))
    elif islands:
        x0, y0, x1, y1 = rect
        results.append(([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], islands))
    return results


def lake_surface(ring, elevation):
    """Lake surface: 10th percentile of the shore elevation (metres), so the water meets the lowest banks."""
    samples = []
    for x, y, _ in geo.resample(list(ring) + [ring[0]], 5.0):
        h = elevation(x, y)
        if h is not None:
            samples.append(h)
    if not samples:
        return 0.0
    samples.sort()
    return samples[max(0, int(len(samples) * 0.1) - 1)]


def river_width(tags, default=8.0):
    try:
        return float(str(tags.get("width", "")).split()[0])
    except (ValueError, IndexError):
        return {"river": 20.0, "canal": 10.0, "stream": 3.0, "drain": 2.0}.get(tags.get("waterway"), default)


def collect(scaled, tile_area_rect):
    coast = [f["xy"] for f in scaled["features"] if f["layer"] == "coastline"]
    lakes = [f for f in scaled["features"] if f["layer"] == "water" and f["geom"] == "polygon"]
    rivers = [f for f in scaled["features"] if f["layer"] == "waterway" or (f["layer"] == "water" and f["geom"] == "line")]
    return sea_polygons(coast, tile_area_rect), lakes, rivers


def tile_area_rect(tiles_doc):
    rects = [t["rect"] for t in tiles_doc["tiles"]]
    return (min(r[0] for r in rects), min(r[1] for r in rects), max(r[2] for r in rects), max(r[3] for r in rects))


def run(ctx):
    from . import terrain
    from .tile import tile_id, tile_index

    scaled = ctx.read("scaled.json")
    tiles_doc = ctx.read("tiles.json")
    rect = tile_area_rect(tiles_doc)
    seas, lakes, rivers = collect(scaled, rect)
    elevation = terrain.ElevationSampler(ctx)
    size = ctx.config.tile_size
    known = {t["id"] for t in tiles_doc["tiles"]}

    def ue_ring(ring, z):
        return [[round(x * 100, 1), round(-y * 100, 1), round(z * 100, 1)] for x, y in ring]

    bodies = []
    for i, (outer, holes) in enumerate(seas):
        bodies.append({"id": "ocean_%d" % i, "kind": "ocean", "tile": "", "surface_z_cm": 0.0, "outline": ue_ring(outer, 0.0),
                       "islands": [ue_ring(h, 0.0) for h in holes]})
    for f in lakes:
        ring = geo.open_ring(f["xy"])
        surface = ctx.frame.height_to_game(lake_surface(ring, elevation.real_m))
        c = geo.centroid(ring)
        tid = tile_id(*tile_index(c[0], c[1], size))
        bodies.append({"id": "lake_%s" % f["id"], "kind": "lake", "tile": tid if tid in known else "", "surface_z_cm": round(surface * 100, 1),
                       "outline": ue_ring(geo.ensure_ccw(ring), surface), "name": f["tags"].get("name", "")})
    for f in rivers:
        pts = f["xy"]
        width = river_width(f["tags"])
        mid = pts[len(pts) // 2]
        tid = tile_id(*tile_index(mid[0], mid[1], size))
        zs = []
        for x, y in pts:
            h = elevation.real_m(x, y)
            zs.append(ctx.frame.height_to_game(h if h is not None else 0.0))
        # Rivers never flow uphill in the export: clamp to a running minimum along the line direction.
        for k in range(1, len(zs)):
            zs[k] = min(zs[k], zs[k - 1])
        bodies.append({"id": "river_%s" % f["id"], "kind": "river", "tile": tid if tid in known else "", "width_cm": round(width * 100, 1),
                       "spline": [[round(x * 100, 1), round(-y * 100, 1), round(z * 100, 1)] for (x, y), z in zip(pts, zs)],
                       "name": f["tags"].get("name", "")})
    ctx.write("water.json", {"bodies": bodies, "sea_polygons_game": [[[round(x, 3), round(y, 3)] for x, y in o] for o, _ in seas]})
    return {"ocean": len(seas), "lakes": len(lakes), "rivers": len(rivers)}
