"""Props stage: stalls, poles, wires, trees, benches, signals and hoardings with fictional brands.

Placement is deterministic per tile: every tile has its own SplitMix64 stream seeded from the city seed and the tile id
(rng.tile_seed), and inputs are visited in sorted order, so regenerating one tile never moves props in another.
"""

import math

from . import clutter, geo
from .roads import edge_layout
from .rng import SplitMix64, tile_seed
from .terrain import Heightfield
from .tile import tile_id, tile_index, zone_at, zone_polygons


class Placer:
    def __init__(self, ctx, heightfield, buildings, junctions):
        self.ctx = ctx
        self.cfg = ctx.config.props
        self.hf = heightfield
        self.size = ctx.config.tile_size
        self.items = {}
        self.wires = {}
        self.taken = geo.GridIndex(4.0)
        self.blocked = geo.GridIndex(16.0)
        for b in buildings:
            ring = [(x / 100.0, -y / 100.0) for x, y in b["footprint"]]
            self.blocked.insert_box(geo.bbox_of(ring), ("building", ring))
        self.junctions = [((j["xy"][0], j["xy"][1]), j["radius_m"]) for j in junctions]
        self.jgrid = geo.GridIndex(32.0)
        for k, (p, r) in enumerate(self.junctions):
            self.jgrid.insert_point(p[0], p[1], k)
        self.worship = []
        self.rngs = {}

    def rng(self, tid):
        if tid not in self.rngs:
            self.rngs[tid] = SplitMix64(tile_seed(self.ctx.frame.seed, tid))
        return self.rngs[tid]

    def free(self, x, y, min_gap=None):
        clear = self.cfg["clearance"]
        gap = clear["prop_m"] if min_gap is None else min_gap
        for qx, qy, _ in self.taken.query(x, y, gap):
            if math.hypot(qx - x, qy - y) < gap:
                return False
        for qx, qy, k in self.jgrid.query(x, y, 64.0):
            if math.hypot(qx - x, qy - y) < self.junctions[k][1] + clear["junction_m"]:
                return False
        for box, _none, (kind, ring) in self.blocked.query(x, y, clear["building_m"]):
            if box[0] - 1 <= x <= box[2] + 1 and box[1] - 1 <= y <= box[3] + 1 and geo.point_in_polygon((x, y), ring):
                return False
        for ring in self.worship:
            if geo.point_in_polygon((x, y), ring):
                return False
        return True

    def add(self, kind, x, y, yaw, lift=0.0, extra=None, check=True, gap=None):
        if check and not self.free(x, y, gap):
            return False
        tid = tile_id(*tile_index(x, y, self.size))
        z = self.hf.sample(x, y) + lift if self.hf else lift
        item = {"type": kind, "mesh": self.cfg["meshes"].get(kind, ""), "tile": tid,
                "location_cm": [round(x * 100, 1), round(-y * 100, 1), round(z * 100, 1)], "yaw_deg": round(-yaw, 2)}
        if extra:
            item.update(extra)
        self.items.setdefault(tid, []).append(item)
        self.taken.insert_point(x, y, kind)
        return item


def place(ctx, scaled, roads, buildings, heightfield):
    cfg = ctx.config.props
    layers = ctx.config.layers
    zones = zone_polygons(ctx.frame, ctx.region)
    edges = sorted(scaled["road_graph"]["edges"], key=lambda e: e["id"])
    p = Placer(ctx, heightfield, buildings, [dict(j, xy=scaled["road_graph"]["nodes"][j["node"]]) for j in roads["junctions"]])
    for f in scaled["features"]:
        if f["layer"] == "worship" and f["geom"] == "polygon":
            p.worship.append(f["xy"])
    for b in buildings:
        if b["worship"]:
            p.worship.append([(x / 100.0, -y / 100.0) for x, y in b["footprint"]])
    kerb = layers["kerb_height_m"] + 0.05
    side_w = layers["sidewalk_width_m"]

    # Signals first: they must never be displaced by decoration.
    for s in sorted(roads["signals"], key=lambda s: s["approach"]):
        x, y = s["location_cm"][0] / 100.0, -s["location_cm"][1] / 100.0
        p.add("signal", x, y, -s["yaw_deg"], kerb, {"junction": s["junction"], "approach": s["approach"]}, check=False)

    for e in edges:
        spec = layers["road_classes"][e["class"]]
        if spec.get("pedestrian_only"):
            continue
        lay = edge_layout(e, layers)
        pts = [tuple(q) for q in e["xy"]]
        has_left = e.get("sidewalk") in ("both", "left")
        has_right = e.get("sidewalk") in ("both", "right")
        left_kerb = lay["left"] + (0.4 if has_left else 0.8)
        right_kerb = lay["right"] - (0.4 if has_right else 0.8)
        mid = geo.point_along(pts, geo.polyline_length(pts) / 2.0)
        zone = zone_at(mid, zones)
        lift = kerb if has_left else 0.0

        # Electric poles on the left kerb; wires between neighbours in dense zones.
        if spec["rank"] >= cfg["poles"]["min_rank"]:
            prev = None
            line = geo.offset_polyline(pts, left_kerb)
            for x, y, yaw in geo.resample(line, cfg["poles"]["spacing_m"], cfg["poles"]["spacing_m"] / 2.0):
                item = p.add("pole", x, y, yaw, lift)
                if item and prev is not None and zone in cfg["poles"]["wires_in_zones"]:
                    tid = item["tile"]
                    top = cfg["poles"]["pole_height_m"] * 100.0
                    a = list(prev["location_cm"])
                    b = list(item["location_cm"])
                    a[2] += top
                    b[2] += top
                    p.wires.setdefault(tid, []).append({"from_cm": a, "to_cm": b, "sag_cm": round(cfg["poles"]["wire_sag_m"] * 100, 1)})
                prev = item if item else prev

        # Street lamps on major roads, right kerb.
        if spec["rank"] <= cfg["lamps"]["max_rank"]:
            line = geo.offset_polyline(pts, right_kerb)
            for x, y, yaw in geo.resample(line, cfg["lamps"]["spacing_m"], cfg["lamps"]["spacing_m"] / 3.0):
                p.add("lamp", x, y, yaw + 180.0, kerb if has_right else 0.0)

        # Street trees on the outer edge of the sidewalk.
        if zone in cfg["trees"]["zones"] and (has_left or has_right):
            off = (lay["left"] + side_w - 0.6) if has_left else (lay["right"] - side_w + 0.6)
            line = geo.offset_polyline(pts, off)
            for x, y, yaw in geo.resample(line, cfg["trees"]["spacing_m"], cfg["trees"]["spacing_m"] / 2.0):
                tid = tile_id(*tile_index(x, y, p.size))
                r = p.rng(tid)
                if r.random() < cfg["trees"]["probability"]:
                    kind = "tree" if r.random() < 0.6 else "tree_alt"
                    p.add(kind, x, y, r.uniform(0, 360), kerb, {"scale": round(r.uniform(0.85, 1.2), 3)})

        # Stalls on sidewalks in market zones, facing the road.
        prob = cfg["stalls"]["probability"].get(zone, 0.0)
        if zone in cfg["stalls"]["zones"] and prob > 0:
            for sign, ok, base in ((1, has_left, lay["left"]), (-1, has_right, lay["right"])):
                if not ok:
                    continue
                line = geo.offset_polyline(pts, base + sign * side_w * 0.55)
                for x, y, yaw in geo.resample(line, cfg["stalls"]["spacing_m"], 1.0):
                    tid = tile_id(*tile_index(x, y, p.size))
                    r = p.rng(tid)
                    if r.random() < prob:
                        kind = "stall" if r.random() < 0.5 else "stall_alt"
                        facing = yaw - 90.0 if sign > 0 else yaw + 90.0
                        p.add(kind, x, y, facing, kerb, None, True, 2.0)

        # Benches along the promenade.
        if zone in cfg["benches"]["zones"] and has_left:
            line = geo.offset_polyline(pts, lay["left"] + side_w - 0.5)
            for x, y, yaw in geo.resample(line, cfg["benches"]["spacing_m"], 5.0):
                p.add("bench", x, y, yaw + 90.0, kerb)

    # OSM tree points and park planting.
    for f in sorted(scaled["features"], key=lambda f: f["id"]):
        if f["geom"] == "point" and f.get("tags", {}).get("natural") == "tree":
            x, y = f["xy"][0]
            p.add("tree", x, y, 0.0, 0.0, {"source": "osm"}, check=False)
        elif f["layer"] == "park" and f["geom"] == "polygon":
            ring = f["xy"]
            area = abs(geo.signed_area(ring))
            count = int(area / 100.0 * cfg["park_trees"]["density_per_100m2"])
            x0, y0, x1, y1 = geo.bbox_of(ring)
            c = geo.centroid(ring)
            tid = tile_id(*tile_index(c[0], c[1], p.size))
            r = p.rng(tid)
            placed = tries = 0
            while placed < count and tries < count * 6:
                tries += 1
                x, y = r.uniform(x0, x1), r.uniform(y0, y1)
                if geo.point_in_polygon((x, y), ring) and p.add("tree" if r.random() < 0.5 else "tree_alt", x, y, r.uniform(0, 360), 0.0, {"scale": round(r.uniform(0.8, 1.3), 3)}, True, 3.0):
                    placed += 1

    # Hoardings on the roofs nearest busy junctions; fictional brands only.
    brands = ctx.config.brands["brands"]
    hcfg = cfg["hoardings"]
    for j in sorted(roads["junctions"], key=lambda j: j["id"]):
        if not j.get("signalised"):
            continue
        jx, jy = scaled["road_graph"]["nodes"][j["node"]]
        best = None
        for b in buildings:
            if b["worship"] or b["height_m"] < hcfg["min_building_height_m"]:
                continue
            bx, by = b["centroid_cm"][0] / 100.0, -b["centroid_cm"][1] / 100.0
            d = math.hypot(bx - jx, by - jy)
            if d <= hcfg["search_radius_m"] and (best is None or d < best[0] or (d == best[0] and b["id"] < best[1]["id"])):
                best = (d, b)
        if best is None:
            continue
        b = best[1]
        bx, by = b["centroid_cm"][0] / 100.0, -b["centroid_cm"][1] / 100.0
        tid = tile_id(*tile_index(bx, by, p.size))
        brand = p.rng(tid).choice(brands)
        yaw = math.degrees(math.atan2(jy - by, jx - bx))
        item = {"type": "hoarding", "mesh": cfg["meshes"]["hoarding"], "tile": tid,
                "location_cm": [round(bx * 100, 1), round(-by * 100, 1), b["top_z_cm"]], "yaw_deg": round(-yaw, 2),
                "brand_id": brand["id"], "brand_name": brand["name"], "brand_texture": brand["texture"], "building": b["id"], "junction": j["id"]}
        p.items.setdefault(tid, []).append(item)

    return clutter.place(ctx, buildings, p.items, p.wires)


def run(ctx):
    scaled = ctx.read("scaled.json")
    roads = ctx.read("roads.json")
    buildings = ctx.read("buildings.json")["buildings"]
    hf = Heightfield.load(ctx)
    items, wires = place(ctx, scaled, roads, buildings, hf)
    ctx.write("props.json", {"items": items, "wires": wires})
    counts = {}
    for lst in items.values():
        for it in lst:
            counts[it["type"]] = counts.get(it["type"], 0) + 1
    return {"props": counts, "wires": sum(len(w) for w in wires.values())}
