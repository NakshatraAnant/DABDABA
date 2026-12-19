"""Street clutter on walls, roofs and wires: water tanks, tarpaulins, signboards, laundry, sacks and tangled cables.

Ground clutter comes from the PCG rules (pcg_rules/*.json). This part needs the buildings and the poles, so it runs after
them, with its own random stream: changing a density never moves a stall or a lamp. Nothing is put on a place of worship.
"""

import math

from . import geo
from .rng import SplitMix64, fnv1a64


def outward(yaw_deg):
    """Unit vector out of a wall. Walls run counter-clockwise round the building, so outside is on the right."""
    a = math.radians(yaw_deg)
    return math.sin(a), -math.cos(a)


def walls(building, min_wall_m):
    """Yields (middle x, middle y, yaw, length, base z in cm, floors, level height in cm) in game metres, y north."""
    for run in building["runs"]:
        length = run["length_cm"] / 100.0
        if length < min_wall_m:
            continue
        yaw = -run["yaw_deg"]
        a = math.radians(yaw)
        x0, y0 = run["start_cm"][0] / 100.0, -run["start_cm"][1] / 100.0
        yield x0 + math.cos(a) * length / 2.0, y0 + math.sin(a) * length / 2.0, yaw, length, run["start_cm"][2], run["floors"], run["level_height_cm"]


def place(ctx, buildings, items, wires):
    """Adds clutter to the items and wires of the props stage."""
    cfg = ctx.config.clutter
    rings = geo.GridIndex(16.0)
    for b in buildings:
        ring = [(x / 100.0, -y / 100.0) for x, y in b["footprint"]]
        rings.insert_box(geo.bbox_of(ring), ring)
    rngs = {}

    def rng(tile):
        if tile not in rngs:
            rngs[tile] = SplitMix64(fnv1a64("%d:%s:clutter" % (ctx.frame.seed, tile)))
        return rngs[tile]

    def blocked(x, y):
        return any(geo.point_in_polygon((x, y), ring) for _box, _none, ring in rings.query(x, y, 1.0))

    def add(tile, kind, x, y, z_cm, yaw, **extra):
        item = {"type": kind, "mesh": cfg["meshes"][kind], "tile": tile, "detail": cfg["detail"][kind],
                "location_cm": [round(x * 100, 1), round(-y * 100, 1), round(z_cm, 1)], "yaw_deg": round(-yaw, 2)}
        item.update(extra)
        items.setdefault(tile, []).append(item)

    anchors = {}
    for b in sorted(buildings, key=lambda b: b["id"]):
        zone = cfg["zones"].get(b["zone"])
        if b["worship"] or zone is None:
            continue
        tile, r = b["tile"], rng(b["tile"])
        cx, cy = b["centroid_cm"][0] / 100.0, -b["centroid_cm"][1] / 100.0
        on_roof = geo.point_in_polygon((cx, cy), [(x / 100.0, -y / 100.0) for x, y in b["footprint"]])
        for kind, offset in (("water_tank", 0.0), ("roof_tarp", 1.8)):
            if r.random() < zone[kind] and on_roof:
                add(tile, kind, cx + offset, cy, b["top_z_cm"], r.uniform(0, 360), building=b["id"])
        for x, y, yaw, _length, base_z, floors, level_cm in walls(b, cfg["min_wall_m"]):
            nx, ny = outward(yaw)
            if blocked(x + nx * cfg["clear_in_front_m"], y + ny * cfg["clear_in_front_m"]):
                continue  # A wall against the next building.
            anchors.setdefault(tile, []).append((x, y, base_z + level_cm))
            if r.random() < zone["signboard"]:
                sign = r.choice(cfg["signs"])
                add(tile, "signboard", x + nx * 0.15, y + ny * 0.15, base_z + 0.85 * level_cm, yaw, sign_id=sign["id"], building=b["id"])
            for floor in range(1, min(floors, cfg["max_laundry_floors"] + 1)):
                if r.random() < zone["laundry"]:
                    add(tile, "laundry", x + nx * 0.6, y + ny * 0.6, base_z + (floor + 0.7) * level_cm, yaw, building=b["id"])

    zone_of = {b["tile"]: b["zone"] for b in sorted(buildings, key=lambda b: b["id"], reverse=True)}
    for tile in sorted(items):
        zone = cfg["zones"].get(zone_of.get(tile))
        if zone is None:
            continue
        r = rng(tile)
        for stall in [i for i in items[tile] if i["type"] in ("stall", "stall_alt")]:
            if r.random() < zone["sacks"]:
                a = math.radians(-stall["yaw_deg"])
                x, y = stall["location_cm"][0] / 100.0 + math.cos(a) * 1.1, -stall["location_cm"][1] / 100.0 + math.sin(a) * 1.1
                if not blocked(x, y):
                    add(tile, "sacks", x, y, stall["location_cm"][2], r.uniform(0, 360))
        extra = []
        for wire in wires.get(tile, []):
            for k in range(zone["extra_cables"]):
                lift = -20.0 * (k + 1)
                extra.append({"from_cm": wire["from_cm"][:2] + [wire["from_cm"][2] + lift], "to_cm": wire["to_cm"][:2] + [wire["to_cm"][2] + lift],
                              "sag_cm": round(wire["sag_cm"] * r.uniform(0.6, 1.8), 1), "detail": min(3, 1 + k)})
            if r.random() < zone["cable_drops"]:
                px, py = wire["from_cm"][0] / 100.0, -wire["from_cm"][1] / 100.0
                near = min(((math.hypot(x - px, y - py), x, y, z) for x, y, z in anchors.get(tile, [])), default=None)
                if near and near[0] <= cfg["drop_reach_m"]:
                    extra.append({"from_cm": wire["from_cm"], "to_cm": [round(near[1] * 100, 1), round(-near[2] * 100, 1), round(near[3], 1)],
                                  "sag_cm": 40.0, "detail": cfg["detail"]["cable_drops"]})
        if extra:
            wires[tile].extend(extra)
    return items, wires
