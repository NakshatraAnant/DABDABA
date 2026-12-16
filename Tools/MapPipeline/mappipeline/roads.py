"""Roads stage: lanes, markings, footpaths, junctions, signals and one-ways (docs/02_Technical_design.md, step 4).

India drives on the left. Along an edge (from -> to), forward lanes lie to the left of the centreline and backward lanes
to the right. Widths are real-world metres; positions are game metres.
"""

import math
import os

from . import geo
from .meshkit import MeshBuilder
from .terrain import Heightfield
from .tile import tile_id, tile_index, zone_at, zone_polygons

MARK_W = "road_marking_white"
MARK_Y = "road_marking_yellow"
ASPHALT = "road_asphalt"
SIDEWALK = "road_sidewalk"
KERB = "road_kerb"
FOOTPATH = "road_footpath"
SURFACE_LIFT = 0.05
MARK_LIFT = 0.07


def densify(pts, max_seg=6.0):
    out = [tuple(pts[0])]
    for i in range(1, len(pts)):
        a, b = pts[i - 1], pts[i]
        d = geo.dist(a, b)
        k = int(math.ceil(d / max_seg))
        for s in range(1, k + 1):
            t = s / float(k)
            out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
    return out


def edge_layout(e, layers):
    """Lateral layout of an edge in metres: carriageway edges and lane boundaries."""
    spec = layers["road_classes"][e["class"]]
    w = spec["lane_width_m"]
    fwd, bwd = e["lanes_forward"], e["lanes_backward"]
    if spec.get("pedestrian_only"):
        return {"left": w / 2.0, "right": -w / 2.0, "lane_width": w, "lanes": [], "centre": None}
    if e["oneway"]:
        total = max(fwd, 1)
        left, right = total * w / 2.0, -total * w / 2.0
        lanes = [{"dir": "forward", "index": k, "offset": right + (k + 0.5) * w} for k in range(total)]
        lanes.reverse()  # index 0 = leftmost (kerb) lane, the slow lane in left-hand traffic
        for k, lane in enumerate(lanes):
            lane["index"] = k
        centre = None
    else:
        left, right = fwd * w, -bwd * w
        lanes = [{"dir": "forward", "index": k, "offset": left - (k + 0.5) * w} for k in range(fwd)]
        lanes += [{"dir": "backward", "index": k, "offset": right + (k + 0.5) * w} for k in range(bwd)]
        centre = 0.0
    return {"left": left, "right": right, "lane_width": w, "lanes": lanes, "centre": centre}


def bearing(a, b):
    return math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])) % 360.0


def detect_junctions(edges, nodes):
    incident = {}
    for e in edges:
        incident.setdefault(e["from"], []).append((e, "start"))
        incident.setdefault(e["to"], []).append((e, "end"))
    junctions = {}
    for nid, inc in incident.items():
        if len(inc) < 3:
            continue
        approaches = []
        for e, end in inc:
            pts = e["xy"]
            if end == "start":
                b = bearing(pts[0], pts[1])
                entering = e["lanes_backward"] > 0  # traffic toward the junction runs backward on this edge
                leaving = e["lanes_forward"] > 0
            else:
                b = bearing(pts[-1], pts[-2])
                entering = e["lanes_forward"] > 0
                leaving = e["lanes_backward"] > 0
            approaches.append({"edge": e["id"], "end": end, "bearing": round(b, 2), "class": e["class"],
                               "entering": entering, "leaving": leaving})
        approaches.sort(key=lambda a: a["bearing"])
        kind = "T" if len(inc) == 3 else ("cross" if len(inc) == 4 else "complex")
        if any(e.get("roundabout") for e, _ in inc):
            kind = "roundabout"
        junctions[nid] = {"id": "j_%s" % nid, "node": nid, "xy": nodes[nid], "kind": kind, "approaches": approaches}
    return junctions


def needs_signal(j, tagged_signals, layers, radius=25.0):
    if j["kind"] == "roundabout":
        return False, ""
    x, y = j["xy"]
    for sx, sy in tagged_signals:
        if math.hypot(sx - x, sy - y) <= radius:
            return True, "osm"
    classes = layers["road_classes"]
    major = [a for a in j["approaches"] if classes[a["class"]].get("signal_major") and a["entering"]]
    if len(major) >= 3:
        return True, "rule:major_approaches"
    if len(major) >= 2:
        axes = {round((a["bearing"] % 180) / 45.0) % 4 for a in major}
        if len(axes) >= 2:
            return True, "rule:crossing_majors"
    return False, ""


def signal_phases(j, layers, cfg=None):
    """Groups entering approaches into phases by axis (opposite approaches share a phase)."""
    cfg = cfg or {"major_green_s": 30, "minor_green_s": 20, "amber_s": 3, "all_red_s": 2}
    entering = [a for a in j["approaches"] if a["entering"]]
    used = set()
    phases = []
    for i, a in enumerate(entering):
        if i in used:
            continue
        group = [a]
        used.add(i)
        for k, b in enumerate(entering):
            if k in used:
                continue
            diff = abs(((a["bearing"] - b["bearing"]) + 180.0) % 360.0 - 180.0)
            if diff >= 145.0:
                group.append(b)
                used.add(k)
        rank = min(layers["road_classes"][g["class"]]["rank"] for g in group)
        green = cfg["major_green_s"] if rank <= 4 else cfg["minor_green_s"]
        phases.append({"approaches": [g["edge"] + ":" + g["end"] for g in group], "green_s": green, "amber_s": cfg["amber_s"], "all_red_s": cfg["all_red_s"]})
    cycle = sum(p["green_s"] + p["amber_s"] + p["all_red_s"] for p in phases)
    return phases, cycle


class RoadsBuilder:
    def __init__(self, ctx, heightfield=None):
        self.ctx = ctx
        self.layers = ctx.config.layers
        self.size = ctx.config.tile_size
        self.hf = heightfield
        self.meshes = {}
        self.zones = zone_polygons(ctx.frame, ctx.region)

    def z(self, x, y):
        return self.hf.sample(x, y) if self.hf else 0.0

    def mesh(self, tid):
        if tid not in self.meshes:
            self.meshes[tid] = MeshBuilder()
        return self.meshes[tid]

    def tile_pieces(self, pts):
        """Splits a polyline by tile; yields (tile_id, piece)."""
        x0, y0, x1, y1 = geo.bbox_of(pts)
        ix0, iy0 = tile_index(x0, y0, self.size)
        ix1, iy1 = tile_index(x1, y1, self.size)
        for ix in range(ix0, ix1 + 1):
            for iy in range(iy0, iy1 + 1):
                rect = (ix * self.size, iy * self.size, (ix + 1) * self.size, (iy + 1) * self.size)
                for piece in geo.clip_polyline_rect(pts, rect):
                    yield tile_id(ix, iy), piece

    def strip(self, material, pts, left, right, lift, uv_scale=4.0):
        for tid, piece in self.tile_pieces(pts):
            piece = densify(piece)
            zs = [self.z(x, y) + lift for x, y in piece]
            self.mesh(tid).ribbon(material, piece, zs, left, right, 0.0, uv_scale)

    def dashed(self, material, pts, offset, width, on, off, lift):
        total = geo.polyline_length(pts)
        d = off / 2.0
        while d < total:
            seg = geo.trim_polyline(pts, d, max(total - (d + on), 0.0))
            if len(seg) >= 2:
                self.strip(material, seg, offset + width / 2.0, offset - width / 2.0, lift, 1.0)
            d += on + off

    def speed_limit(self, e, mid):
        zone = zone_at(mid, self.zones)
        spec = self.layers["road_classes"][e["class"]]
        limit = e.get("maxspeed_kmh") or spec["speed_kmh"]
        row = self.ctx.config.zone_row(zone) if zone else None
        if row and row.get("speed_limit_kmh"):
            limit = min(limit, row["speed_limit_kmh"]) if limit else row["speed_limit_kmh"]
        return limit, zone


def build(ctx, scaled, heightfield):
    layers = ctx.config.layers
    rb = RoadsBuilder(ctx, heightfield)
    edges = scaled["road_graph"]["edges"]
    nodes = scaled["road_graph"]["nodes"]
    junctions = detect_junctions(edges, nodes)
    edge_by_id = {e["id"]: e for e in edges}

    # Junction radius: the widest road meeting there, plus a metre for the turning corner.
    radius = {}
    for nid, j in junctions.items():
        r = 0.0
        for a in j["approaches"]:
            e = edge_by_id[a["edge"]]
            lay = edge_layout(e, layers)
            side = layers["sidewalk_width_m"] if e.get("sidewalk", "no") != "no" else 0.0
            r = max(r, max(lay["left"], -lay["right"]) + side)
        radius[nid] = r + 1.0

    signals = []
    junction_out = []
    for nid, j in sorted(junctions.items()):
        sig, why = needs_signal(j, scaled["road_graph"].get("signals", []), layers)
        j["signalised"] = sig
        j["signal_source"] = why
        j["radius_m"] = round(radius[nid], 2)
        if sig:
            phases, cycle = signal_phases(j, layers)
            j["phases"] = phases
            j["cycle_s"] = cycle
        junction_out.append(j)

    edge_out = []
    decals = []
    for e in edges:
        lay = edge_layout(e, layers)
        spec = layers["road_classes"][e["class"]]
        pts = [tuple(p) for p in e["xy"]]
        total = geo.polyline_length(pts)
        t_start = radius.get(e["from"], 0.0) if e["from"] in junctions else 0.0
        t_end = radius.get(e["to"], 0.0) if e["to"] in junctions else 0.0
        if t_start + t_end >= total - 0.5:
            t_start = t_end = max(0.0, (total - 0.5) / 2.0)
        core = geo.trim_polyline(pts, t_start, t_end) or pts
        mid = geo.point_along(pts, total / 2.0)
        limit, zone = rb.speed_limit(e, mid)
        side = layers["sidewalk_width_m"]
        kerb_h = layers["kerb_height_m"]

        if spec.get("pedestrian_only"):
            rb.strip(FOOTPATH, core, lay["left"], lay["right"], 0.02)
        else:
            rb.strip(ASPHALT, core, lay["left"], lay["right"], SURFACE_LIFT)
            sw = e.get("sidewalk", "no")
            if sw in ("both", "left"):
                rb.strip(SIDEWALK, core, lay["left"] + side, lay["left"], SURFACE_LIFT + kerb_h)
                for tid, piece in rb.tile_pieces(core):
                    piece = densify(piece)
                    rb.mesh(tid).kerb(KERB, piece, [rb.z(x, y) + SURFACE_LIFT for x, y in piece], lay["left"], kerb_h, -1)
            if sw in ("both", "right"):
                rb.strip(SIDEWALK, core, lay["right"], lay["right"] - side, SURFACE_LIFT + kerb_h)
                for tid, piece in rb.tile_pieces(core):
                    piece = densify(piece)
                    rb.mesh(tid).kerb(KERB, piece, [rb.z(x, y) + SURFACE_LIFT for x, y in piece], lay["right"], kerb_h, 1)
            # Markings.
            style = spec["centre_line"]
            if lay["centre"] is not None and style != "none":
                if style == "dashed":
                    rb.dashed(MARK_W, core, 0.0, 0.12, 3.0, 6.0, MARK_LIFT)
                elif style == "solid":
                    rb.strip(MARK_W, core, 0.075, -0.075, MARK_LIFT, 1.0)
                else:
                    rb.strip(MARK_Y, core, 0.22, 0.10, MARK_LIFT, 1.0)
                    rb.strip(MARK_Y, core, -0.10, -0.22, MARK_LIFT, 1.0)
            by_dir = {}
            for lane in lay["lanes"]:
                by_dir.setdefault(lane["dir"], []).append(lane["offset"])
            for offs in by_dir.values():
                offs.sort()
                for a, b in zip(offs, offs[1:]):
                    rb.dashed(MARK_W, core, (a + b) / 2.0, 0.10, 3.0, 6.0, MARK_LIFT)
            if spec["rank"] <= 4:
                rb.strip(MARK_W, core, lay["left"] - 0.3, lay["left"] - 0.45, MARK_LIFT, 1.0)
                rb.strip(MARK_W, core, lay["right"] + 0.45, lay["right"] + 0.3, MARK_LIFT, 1.0)
            if e["oneway"] and total > 30.0:
                p = geo.point_along(pts, total / 2.0)
                q = geo.point_along(pts, total / 2.0 + 1.0)
                decals.append({"kind": "oneway_arrow", "tile": tile_id(*tile_index(p[0], p[1], rb.size)),
                               "location_cm": [round(p[0] * 100, 1), round(-p[1] * 100, 1), round((rb.z(*p) + MARK_LIFT) * 100, 1)],
                               "yaw_deg": round(-bearing(p, q), 2)})
            # Stop lines and zebra crossings on signalised approaches.
            for end, node in (("start", e["from"]), ("end", e["to"])):
                j = junctions.get(node)
                if not j or not j.get("signalised"):
                    continue
                seq = core if end == "end" else list(reversed(core))
                L = geo.polyline_length(seq)
                if L < 8.0:
                    continue
                # crossing: the last 3.5 m before the junction patch, stripes across the whole carriageway
                cross = geo.trim_polyline(seq, L - 4.0, 0.5)
                if len(cross) >= 2:
                    left, right = (lay["left"], lay["right"]) if end == "end" else (-lay["right"], -lay["left"])
                    o = right
                    while o + 0.5 <= left:
                        rb.strip(MARK_W, cross, o + 0.5, o, MARK_LIFT, 1.0)
                        o += 1.0
                # stop line across the lanes that enter the junction
                entering_lanes = e["lanes_forward"] if end == "end" else e["lanes_backward"]
                stop = geo.trim_polyline(seq, L - 5.3, 5.0)
                if entering_lanes > 0 and len(stop) >= 2:
                    if e["oneway"]:
                        lo, hi = lay["right"], lay["left"]
                    else:
                        lo, hi = 0.0, (lay["left"] if end == "end" else -lay["right"])
                    if hi > lo:
                        rb.strip(MARK_W, stop, hi, lo, MARK_LIFT, 1.0)
                if entering_lanes > 0:
                    sp = geo.point_along(seq, max(L - 5.5, 0.0))
                    sq = geo.point_along(seq, max(L - 4.5, 0.0))
                    head_bearing = bearing(sp, sq)
                    kerb_off = (lay["left"] if end == "end" else -lay["right"]) + 0.6
                    nx, ny = -math.sin(math.radians(head_bearing)), math.cos(math.radians(head_bearing))
                    hx, hy = sp[0] + nx * kerb_off, sp[1] + ny * kerb_off
                    signals.append({"junction": j["id"], "approach": "%s:%s" % (e["id"], end), "tile": tile_id(*tile_index(hx, hy, rb.size)),
                                    "location_cm": [round(hx * 100, 1), round(-hy * 100, 1), round((rb.z(hx, hy) + kerb_h) * 100, 1)],
                                    "yaw_deg": round(-((head_bearing + 180.0) % 360.0), 2),
                                    "faces": "oncoming traffic"})

        spline = [[round(x * 100, 1), round(-y * 100, 1), round((rb.z(x, y) + SURFACE_LIFT) * 100, 1)] for x, y in densify(pts, 12.0)]
        edge_out.append({
            "id": e["id"], "from": e["from"], "to": e["to"], "class": e["class"], "name": e.get("name", ""),
            "oneway": e["oneway"], "lanes_forward": e["lanes_forward"], "lanes_backward": e["lanes_backward"],
            "lane_width_cm": round(lay["lane_width"] * 100, 1), "left_edge_cm": round(lay["left"] * 100, 1), "right_edge_cm": round(lay["right"] * 100, 1),
            "sidewalk": e.get("sidewalk", "no"), "bridge": e.get("bridge", False), "tunnel": e.get("tunnel", False),
            "speed_limit_kmh": limit, "zone": zone, "trim_start_m": round(t_start, 2), "trim_end_m": round(t_end, 2),
            "length_m": round(total, 2), "tiles": sorted({tid for tid, _ in rb.tile_pieces(pts)}), "spline": spline,
        })

    # Junction surfaces: hull of the trimmed carriageway corners.
    for j in junction_out:
        corners = []
        for a in j["approaches"]:
            e = edge_by_id[a["edge"]]
            lay = edge_layout(e, layers)
            pts = [tuple(p) for p in e["xy"]]
            seq = pts if a["end"] == "start" else list(reversed(pts))
            r = j["radius_m"]
            L = geo.polyline_length(seq)
            p = geo.point_along(seq, min(r, L))
            q = geo.point_along(seq, min(r + 1.0, L))
            b = math.atan2(q[1] - p[1], q[0] - p[0])
            nx, ny = -math.sin(b), math.cos(b)
            left, right = (lay["left"], lay["right"]) if a["end"] == "start" else (-lay["right"], -lay["left"])
            corners.append((p[0] + nx * left, p[1] + ny * left))
            corners.append((p[0] + nx * right, p[1] + ny * right))
        corners.append(tuple(j["xy"]))
        hull = geo.convex_hull(corners)
        if len(hull) >= 3:
            cx, cy = j["xy"]
            tid = tile_id(*tile_index(cx, cy, rb.size))
            rb.mesh(tid).polygon(ASPHALT, hull, rb.z(cx, cy) + SURFACE_LIFT + 0.005, (0, 0, 1), 4.0)
        j["tile"] = tile_id(*tile_index(j["xy"][0], j["xy"][1], rb.size))
        j["location_cm"] = [round(j["xy"][0] * 100, 1), round(-j["xy"][1] * 100, 1), round(rb.z(*j["xy"]) * 100, 1)]

    return {"edges": edge_out, "junctions": junction_out, "signals": signals, "decals": decals}, rb.meshes


def run(ctx):
    scaled = ctx.read("scaled.json")
    hf = Heightfield.load(ctx)
    data, meshes = build(ctx, scaled, hf)
    mesh_dir = ctx.path("export", "meshes")
    os.makedirs(mesh_dir, exist_ok=True)
    files = {}
    for tid, mb in sorted(meshes.items()):
        if mb.is_empty():
            continue
        name = "%s_roads.json" % tid
        ctx.write(os.path.join("export", "meshes", name), mb.to_json())
        files[tid] = "meshes/" + name
    data["mesh_files"] = files
    ctx.write("roads.json", data)
    return {"edges": len(data["edges"]), "junctions": len(data["junctions"]),
            "signalised": sum(1 for j in data["junctions"] if j["signalised"]), "signal_heads": len(data["signals"])}
