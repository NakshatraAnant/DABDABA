"""Navigation stage: traffic lanes, pedestrian paths and parking spots from the road graph (pipeline step 5).

Lanes follow left-hand traffic. A lane connects to lanes on the other roads at its end junction: a left turn (the easy
kerb-side turn in India) only from the kerb lane, a right turn only from the lane nearest the centre, straight ahead
lane-to-lane. Connectors at signalised junctions carry the phase that releases them, which WS-E's traffic system uses.
"""

import math

from . import geo
from .roads import bearing, edge_layout
from .rng import tile_seed
from .terrain import Heightfield
from .tile import tile_id, tile_index, zone_at, zone_polygons

PARKING_CLASSES = ("tertiary", "unclassified", "residential", "service", "living_street")
NO_PARKING_VALUES = ("no", "no_parking", "no_stopping", "fire_lane", "separate")


def _ue(pts, hf, lift=0.0):
    return [[round(x * 100, 1), round(-y * 100, 1), round(((hf.sample(x, y) if hf else 0.0) + lift) * 100, 1)] for x, y in pts]


def bezier(p0, p1, p2, p3, n=8):
    out = []
    for k in range(n + 1):
        t = k / float(n)
        u = 1 - t
        out.append((u ** 3 * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t ** 3 * p3[0],
                    u ** 3 * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t ** 3 * p3[1]))
    return out


def turn_kind(in_bearing, out_bearing):
    d = ((out_bearing - in_bearing) + 180.0) % 360.0 - 180.0
    if abs(d) <= 30.0:
        return "straight"
    if abs(d) >= 150.0:
        return "uturn"
    return "left" if d > 0 else "right"


def build(ctx, scaled, roads, heightfield):
    layers = ctx.config.layers
    size = ctx.config.tile_size
    zones = zone_polygons(ctx.frame, ctx.region)
    road_info = {e["id"]: e for e in roads["edges"]}
    junctions = {j["node"]: j for j in roads["junctions"]}
    edges = sorted(scaled["road_graph"]["edges"], key=lambda e: e["id"])
    degree = {}
    for e in edges:
        degree[e["from"]] = degree.get(e["from"], 0) + 1
        degree[e["to"]] = degree.get(e["to"], 0) + 1

    lanes = []
    by_end = {}
    by_start = {}
    for e in edges:
        info = road_info[e["id"]]
        lay = edge_layout(e, layers)
        pts = [tuple(p) for p in e["xy"]]
        core = geo.trim_polyline(pts, info["trim_start_m"], info["trim_end_m"]) or pts
        for lane in lay["lanes"]:
            line = geo.offset_polyline(core, lane["offset"])
            if lane["dir"] == "backward":
                line = list(reversed(line))
                start_node, end_node = e["to"], e["from"]
            else:
                start_node, end_node = e["from"], e["to"]
            lid = "%s:%s%d" % (e["id"], lane["dir"][0], lane["index"])
            n_dir = sum(1 for l in lay["lanes"] if l["dir"] == lane["dir"])
            rec = {"id": lid, "edge": e["id"], "dir": lane["dir"], "index": lane["index"], "lanes_in_dir": n_dir,
                   "start_node": start_node, "end_node": end_node, "speed_limit_kmh": info["speed_limit_kmh"],
                   "tile": tile_id(*tile_index(line[0][0], line[0][1], size)), "xy": line, "next": []}
            lanes.append(rec)
            by_end.setdefault(end_node, []).append(rec)
            by_start.setdefault(start_node, []).append(rec)

    connectors = []
    for node, incoming in sorted(by_end.items()):
        outgoing = by_start.get(node, [])
        j = junctions.get(node)
        phase_of = {}
        if j and j.get("signalised"):
            for k, ph in enumerate(j["phases"]):
                for a in ph["approaches"]:
                    phase_of[a] = k
        for a in incoming:
            in_b = bearing(a["xy"][-2], a["xy"][-1])
            approach = "%s:%s" % (a["edge"], "end" if a["dir"] == "forward" else "start")
            for b in outgoing:
                same_edge = b["edge"] == a["edge"]
                if same_edge and degree.get(node, 0) > 1:
                    continue
                out_b = bearing(b["xy"][0], b["xy"][1])
                kind = "uturn" if same_edge else turn_kind(in_b, out_b)
                if kind == "uturn" and not same_edge:
                    continue
                # Left-hand traffic: index 0 is the kerb (left) lane.
                if kind == "left" and not (a["index"] == 0 and b["index"] == 0):
                    continue
                if kind == "right" and not (a["index"] == a["lanes_in_dir"] - 1 and b["index"] == b["lanes_in_dir"] - 1):
                    continue
                if kind == "straight" and b["index"] != min(a["index"], b["lanes_in_dir"] - 1):
                    continue
                p0, p3 = a["xy"][-1], b["xy"][0]
                d = geo.dist(p0, p3) / 3.0
                ia, ib = math.radians(in_b), math.radians(out_b)
                p1 = (p0[0] + math.cos(ia) * d, p0[1] + math.sin(ia) * d)
                p2 = (p3[0] - math.cos(ib) * d, p3[1] - math.sin(ib) * d)
                cid = "%s>%s" % (a["id"], b["id"])
                connectors.append({"id": cid, "from_lane": a["id"], "to_lane": b["id"], "turn": kind, "junction": j["id"] if j else "",
                                   "phase": phase_of.get(approach, -1), "tile": tile_id(*tile_index(p0[0], p0[1], size)),
                                   "xy": bezier(p0, p1, p2, p3)})
                a["next"].append(b["id"])

    # Pedestrian network: sidewalks, footways, crossings and junction corners.
    paths = []
    side = layers["sidewalk_width_m"]
    sidewalk_ends = []
    for e in edges:
        info = road_info[e["id"]]
        lay = edge_layout(e, layers)
        pts = [tuple(p) for p in e["xy"]]
        core = geo.trim_polyline(pts, info["trim_start_m"], info["trim_end_m"]) or pts
        if layers["road_classes"][e["class"]].get("pedestrian_only"):
            paths.append({"id": "fw_%s" % e["id"], "kind": "footway", "xy": pts, "width_m": lay["lane_width"]})
            continue
        sw = e.get("sidewalk", "no")
        for name, ok, off in (("l", sw in ("both", "left"), lay["left"] + side / 2.0), ("r", sw in ("both", "right"), lay["right"] - side / 2.0)):
            if not ok:
                continue
            line = geo.offset_polyline(core, off)
            pid = "sw_%s_%s" % (e["id"], name)
            paths.append({"id": pid, "kind": "sidewalk", "xy": line, "width_m": side, "edge": e["id"]})
            sidewalk_ends.append((line[0], pid, e["from"]))
            sidewalk_ends.append((line[-1], pid, e["to"]))
        for end, node in (("start", e["from"]), ("end", e["to"])):
            j = junctions.get(node)
            if not j or sw != "both":
                continue
            seq = core if end == "end" else list(reversed(core))
            L = geo.polyline_length(seq)
            c = geo.point_along(seq, max(L - 2.25, 0.0))
            q = geo.point_along(seq, max(L - 1.25, 0.0))
            b = math.atan2(q[1] - c[1], q[0] - c[0])
            nx, ny = -math.sin(b), math.cos(b)
            lo, hi = (lay["right"], lay["left"]) if end == "end" else (-lay["left"], -lay["right"])
            a_pt = (c[0] + nx * (hi + side / 2.0), c[1] + ny * (hi + side / 2.0))
            b_pt = (c[0] + nx * (lo - side / 2.0), c[1] + ny * (lo - side / 2.0))
            paths.append({"id": "cx_%s_%s" % (e["id"], end), "kind": "crossing", "xy": [a_pt, b_pt], "width_m": 3.0,
                          "signalised": bool(j.get("signalised")), "junction": j["id"]})
    # Corners: join sidewalk ends that meet at the same junction.
    by_node = {}
    for pt, pid, node in sidewalk_ends:
        by_node.setdefault(node, []).append((pt, pid))
    for node, ends in sorted(by_node.items()):
        j = junctions.get(node)
        if not j:
            continue
        for k, (pa, ida) in enumerate(ends):
            best = None
            for pb, idb in ends[k + 1:]:
                if idb.rsplit("_", 1)[0] == ida.rsplit("_", 1)[0]:
                    continue
                d = geo.dist(pa, pb)
                if d <= 2.5 * j["radius_m"] and (best is None or d < best[0]):
                    best = (d, pb, idb)
            if best:
                paths.append({"id": "co_%s_%s_%s" % (node, ida, best[2]), "kind": "corner", "xy": [pa, best[1]], "width_m": side, "junction": j["id"]})

    # Parking: parallel bays along the kerb of minor roads, perpendicular stalls in parking lots.
    parking = []
    for e in edges:
        info = road_info[e["id"]]
        if e["class"] not in PARKING_CLASSES and not e.get("parking"):
            continue
        if e.get("parking") in NO_PARKING_VALUES:
            continue
        mid = geo.point_along([tuple(p) for p in e["xy"]], info["length_m"] / 2.0)
        zone = zone_at(mid, zones)
        if zone == "terminus_square" and e["class"] != "service":
            continue  # the station forecourt is a safe zone and a taxi stand, not a car park
        lay = edge_layout(e, layers)
        pts = [tuple(p) for p in e["xy"]]
        core = geo.trim_polyline(pts, info["trim_start_m"] + 12.0, info["trim_end_m"] + 12.0)
        if len(core) < 2:
            continue
        sides = [("l", lay["left"] - 1.1, 0.0)]
        if not e["oneway"]:
            sides.append(("r", lay["right"] + 1.1, 180.0))
        for name, off, yaw_add in sides:
            line = geo.offset_polyline(core, off)
            for k, (x, y, yaw) in enumerate(geo.resample(line, 6.0, 3.0)):
                parking.append({"id": "pk_%s_%s%d" % (e["id"], name, k), "kind": "parallel", "edge": e["id"],
                                "tile": tile_id(*tile_index(x, y, size)), "xy": (x, y), "yaw": yaw + yaw_add, "size_m": [5.5, 2.3]})
    for f in sorted(scaled["features"], key=lambda f: f["id"]):
        if f["layer"] != "parking" or f["geom"] != "polygon":
            continue
        ring = f["xy"]
        x0, y0, x1, y1 = geo.bbox_of(ring)
        k = 0
        y = y0 + 2.5
        while y <= y1 - 2.5:
            x = x0 + 1.25
            while x <= x1 - 1.25:
                if geo.point_in_polygon((x, y), ring):
                    parking.append({"id": "pl_%s_%d" % (f["id"], k), "kind": "perpendicular", "edge": "",
                                    "tile": tile_id(*tile_index(x, y, size)), "xy": (x, y), "yaw": 90.0, "size_m": [5.0, 2.5]})
                    k += 1
                x += 2.5
            y += 6.0  # 5 m stall + 1 m aisle share

    hf = heightfield
    for l in lanes:
        l["points"] = _ue(l.pop("xy"), hf, 0.1)
    for c in connectors:
        c["points"] = _ue(c.pop("xy"), hf, 0.1)
    for pth in paths:
        pth["tile"] = tile_id(*tile_index(pth["xy"][0][0], pth["xy"][0][1], size))
        pth["points"] = _ue(pth.pop("xy"), hf, layers["kerb_height_m"])
    for pk in parking:
        x, y = pk.pop("xy")
        pk["location_cm"] = [round(x * 100, 1), round(-y * 100, 1), round((hf.sample(x, y) if hf else 0.0) * 100, 1)]
        pk["yaw_deg"] = round(-pk.pop("yaw"), 2)

    tiles = sorted({l["tile"] for l in lanes} | {p["tile"] for p in paths} | {p["tile"] for p in parking})
    seeds = {t: str(tile_seed(ctx.frame.seed, t)) for t in tiles}
    return {"lanes": lanes, "connectors": connectors, "ped_paths": paths, "parking": parking, "traffic_seeds": seeds}


def run(ctx):
    scaled = ctx.read("scaled.json")
    roads = ctx.read("roads.json")
    hf = Heightfield.load(ctx)
    nav = build(ctx, scaled, roads, hf)
    ctx.write("navigation.json", nav)
    return {"lanes": len(nav["lanes"]), "connectors": len(nav["connectors"]), "ped_paths": len(nav["ped_paths"]), "parking": len(nav["parking"])}
