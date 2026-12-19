"""Runtime road graph: one `tile_<x>_<y>.json` per 256 m tile, schema "dabdaba.roadgraph/1".

Read by Game/Source/Dabdaba/World/DabdabaRoadGraph (traffic, crowds and traffic law). Points are metres in Unreal axes
(X east, Y south, Z up) and tiles count from floor(position / 256 m) in those axes, so `y` here is -(iy + 1).

The reader resolves `next` and `signal_id` inside one file only, so lanes are cut at tile borders, a signal is written to
every tile that uses it, and the turning curves through a junction are lanes of the tile where the turn starts.
"""

import math
import os

from . import geo
from .config import REPO_ROOT, load_json
from .roads import edge_layout
from .tile import zone_at, zone_polygons

SCHEMA = "dabdaba.roadgraph/1"
MIN_PIECE_M = 1.0
NO_PARKING_MARGIN_M = 5.0
PLAN_BY_PHASES = {1: "pedestrian_crossing", 2: "two_phase", 3: "three_phase", 4: "four_phase"}


def runtime_tile(x, y, size):
    return int(math.floor(x / size)), int(math.floor(y / size))


def split_by_tile(points, size):
    """Cuts a polyline of (x, y, z) metres at tile borders. Returns [((tx, ty), points)] in travel order."""
    pieces = []

    def push(key, seg):
        if pieces and pieces[-1][0] == key:
            pieces[-1][1].append(seg[1])
        else:
            pieces.append((key, [seg[0], seg[1]]))

    for a, b in zip(points, points[1:]):
        cuts = {0.0, 1.0}
        for axis in (0, 1):
            lo, hi = sorted((a[axis], b[axis]))
            for k in range(int(math.ceil(lo / size)), int(math.floor(hi / size)) + 1):
                if hi > lo:
                    t = (k * size - a[axis]) / (b[axis] - a[axis])
                    if 0.0 < t < 1.0:
                        cuts.add(t)
        cuts = sorted(cuts)
        for t0, t1 in zip(cuts, cuts[1:]):
            p, q = ([a[i] + (b[i] - a[i]) * t for i in range(3)] for t in (t0, t1))
            if math.hypot(q[0] - p[0], q[1] - p[1]) < 1e-6:
                continue
            push(runtime_tile((p[0] + q[0]) / 2.0, (p[1] + q[1]) / 2.0, size), (p, q))
    long_enough = [pc for pc in pieces if geo.polyline_length(pc[1]) >= MIN_PIECE_M]
    return long_enough or pieces[:1]


def _metres(points_cm):
    return [[p[0] / 100.0, p[1] / 100.0, p[2] / 100.0] for p in points_cm]


def _rounded(points):
    return [[round(c, 2) for c in p] for p in points]


def zone_surfaces():
    path = os.path.join(REPO_ROOT, "data", "tables", "traffic.json")
    if not os.path.exists(path):
        return {}
    return {z["id"]: z for z in load_json(path).get("zone_traffic", [])}


def build(ctx, scaled, roads, nav):
    size = ctx.config.tile_size
    layers = ctx.config.layers
    zones = zone_polygons(ctx.frame, ctx.region)
    surfaces = zone_surfaces()
    junctions = {j["id"]: j for j in roads["junctions"]}
    edges = {e["id"]: e for e in scaled["road_graph"]["edges"]}
    tiles = {}

    def tile(key):
        return tiles.setdefault(key, {"schema": SCHEMA, "tile": {"x": key[0], "y": key[1]}, "signals": [], "lanes": [],
                                      "footpaths": [], "no_parking": []})

    def use_signal(key, junction_id, z):
        j = junctions[junction_id]
        doc = tile(key)
        sid = "sig_" + junction_id
        if all(s["id"] != sid for s in doc["signals"]):
            doc["signals"].append({"id": sid, "junction_id": junction_id, "plan": PLAN_BY_PHASES[min(max(len(j["phases"]), 1), 4)],
                                   "position": [round(j["xy"][0], 2), round(-j["xy"][1], 2), round(z, 2)]})
        return sid

    def ground(points):
        x, y, _ = points[len(points) // 2]
        z = surfaces.get(zone_at((x, -y), zones), {})
        return {"surface": z.get("surface", "tar"), "low_lying": bool(z.get("low_lying", False))}

    # Every connector leaving a signalised approach has the same phase; it decides the approach's signal group.
    turns, phase_of = {}, {}
    for c in nav["connectors"]:
        turns.setdefault(c["from_lane"], []).append(c["id"])
        if c["phase"] >= 0:
            phase_of[c["from_lane"]] = (c["junction"], min(c["phase"], 3))

    speed, width = {}, {}
    for l in nav["lanes"]:
        edge = edges[l["edge"]]
        pieces = split_by_tile(_metres(l["points"]), size)
        speed[l["id"]], width[l["id"]] = l["speed_limit_kmh"], edge_layout(edge, layers)["lane_width"]
        for k, (key, pts) in enumerate(pieces):
            last = k == len(pieces) - 1
            rec = {"id": l["id"] if k == 0 else "%s#%d" % (l["id"], k), "points": _rounded(pts), "speed_limit_kmh": l["speed_limit_kmh"],
                   "one_way": edge["lanes_forward"] == 0 or edge["lanes_backward"] == 0, "width_m": width[l["id"]],
                   "next": list(turns.get(l["id"], [])) if last else ["%s#%d" % (l["id"], k + 1)]}
            rec.update(ground(pts))
            if last and l["id"] in phase_of:
                jid, group = phase_of[l["id"]]
                rec.update({"signal_id": use_signal(key, jid, pts[-1][2]), "signal_group": group, "stop_line_back_m": 2.0})
            tile(key)["lanes"].append(rec)

    for c in nav["connectors"]:
        pts = _metres(c["points"])
        rec = {"id": c["id"], "points": _rounded(pts), "speed_limit_kmh": min(speed[c["from_lane"]], speed[c["to_lane"]]),
               "one_way": False, "width_m": width[c["from_lane"]], "next": [c["to_lane"]]}
        rec.update(ground(pts))
        tile(split_by_tile(pts, size)[0][0] if geo.polyline_length(pts) > 0 else runtime_tile(pts[0][0], pts[0][1], size))["lanes"].append(rec)

    for p in nav["ped_paths"]:
        pts = _metres(p["points"])
        crossing = p["kind"] == "crossing"
        pieces = split_by_tile(pts, size)
        if crossing and pieces:
            pieces = [(pieces[0][0], pts)]
        for k, (key, piece) in enumerate(pieces):
            rec = {"id": p["id"] if k == 0 else "%s#%d" % (p["id"], k), "points": _rounded(piece), "width_m": p["width_m"], "crossing": crossing}
            if crossing and p.get("signalised"):
                rec["signal_id"] = use_signal(key, p["junction"], piece[0][2])
            tile(key)["footpaths"].append(rec)

    # No parking on a junction or within 5 m of it.
    for j in roads["junctions"]:
        x, y, r = j["xy"][0], -j["xy"][1], j["radius_m"] + NO_PARKING_MARGIN_M
        ring = [[round(x + r * math.cos(math.pi * k / 4), 2), round(y + r * math.sin(math.pi * k / 4), 2)] for k in range(8)]
        for key in sorted({runtime_tile(px, py, size) for px, py in ring + [[x, y]]}):
            if key in tiles:
                tiles[key]["no_parking"].append({"id": "np_" + j["id"], "polygon": ring})
    return tiles


def write(ctx):
    """Writes export/roads/tile_<x>_<y>.json and returns the file names relative to the export folder."""
    tiles = build(ctx, ctx.read("scaled.json"), ctx.read("roads.json"), ctx.read("navigation.json"))
    names = []
    for (x, y), doc in sorted(tiles.items()):
        name = "roads/tile_%d_%d.json" % (x, y)
        ctx.write(os.path.join("export", "roads", "tile_%d_%d.json" % (x, y)), doc)
        names.append(name)
    return names
