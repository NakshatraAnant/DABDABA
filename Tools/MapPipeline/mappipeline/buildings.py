"""Buildings stage: footprint extrusion with height/levels tags and the region's building kit.

Footprints follow the map's 1:2 compression; heights, floors and facade modules stay real size (people and cars are
real size). Each building gets a massing mesh (walls and roof, per tile) and facade runs: per wall, how many kit modules
of the chosen kit fit, for the editor to place as instanced meshes. Generated buildings under a hand-made landmark slot
are removed, so regenerating never fights hand work (pipeline step 6).
"""

import math
import os
import re

from . import geo
from .meshkit import MeshBuilder
from .rng import SplitMix64, fnv1a64
from .terrain import Heightfield
from .tile import tile_id, tile_index, zone_at, zone_polygons

_NUM = re.compile(r"^\s*([0-9]*\.?[0-9]+)\s*(m|meters|metres|ft|feet|')?\s*$", re.I)


def parse_height(value):
    if value is None:
        return None
    m = _NUM.match(str(value))
    if not m:
        return None
    v = float(m.group(1))
    unit = (m.group(2) or "m").lower()
    return v * 0.3048 if unit in ("ft", "feet", "'") else v


def parse_levels(value):
    try:
        v = float(str(value).split(";")[0])
        return v if 0 < v < 200 else None
    except (TypeError, ValueError):
        return None


def _tags_match(tags, rule_tags):
    for k, values in rule_tags.items():
        v = tags.get(k)
        if v is not None and ("*" in values or v in values):
            return True
    return False


def choose_kit(tags, zone, kit_cfg, rng):
    for rule in kit_cfg["tag_rules"]:
        if _tags_match(tags, rule["tags"]):
            return rule["kit"], "tag"
    weights = kit_cfg["zone_weights"].get(zone) or kit_cfg["zone_weights"].get("", {})
    return rng.weighted(weights), "zone"


def building_height(tags, kit, kits_cfg, rng):
    level_h = kit.get("level_height_m", kits_cfg["default_level_height_m"])
    h = parse_height(tags.get("height"))
    levels = parse_levels(tags.get("building:levels"))
    roof_levels = parse_levels(tags.get("roof:levels")) or 0.0
    min_h = parse_height(tags.get("min_height")) or 0.0
    if h is not None:
        levels = levels or max(1, int(round((h - min_h) / level_h)))
        source = "height"
    elif levels is not None:
        h = levels * level_h + roof_levels * level_h * 0.5
        source = "levels"
    else:
        base = kit["default_levels"]
        levels = max(1, base + rng.randint(-1, 1))
        h = levels * level_h
        source = "kit_default"
    return {"height_m": round(h, 2), "min_height_m": round(min_h, 2), "levels": int(round(levels)), "source": source, "level_height_m": level_h}


def clean_footprint(ring):
    pts = []
    for p in geo.open_ring(ring):
        p = (float(p[0]), float(p[1]))
        if not pts or geo.dist(pts[-1], p) > 0.05:
            pts.append(p)
    if len(pts) > 2 and geo.dist(pts[0], pts[-1]) <= 0.05:
        pts.pop()
    if len(pts) < 3:
        return None, "degenerate"
    if not geo.is_simple_polygon(pts):
        return geo.ensure_ccw(geo.convex_hull(pts)), "convex_hull_fallback"
    return geo.ensure_ccw(pts), "ok"


def facade_runs(ring, kit, height, base_z):
    """One run per wall: where the kit modules go. Corners get a corner module where the wall turns by > 20 degrees."""
    runs = []
    n = len(ring)
    mw = kit["module_width_m"]
    for i in range(n):
        a, b = ring[i], ring[(i + 1) % n]
        L = geo.dist(a, b)
        if L < 0.5:
            continue
        modules = max(1, int(L // mw))
        yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
        prev = ring[i - 1]
        turn = abs(((math.degrees(math.atan2(a[1] - prev[1], a[0] - prev[0])) - yaw) + 180.0) % 360.0 - 180.0)
        runs.append({
            "start_cm": [round(a[0] * 100, 1), round(-a[1] * 100, 1), round(base_z * 100, 1)],
            "yaw_deg": round(-yaw, 3),
            "length_cm": round(L * 100, 1),
            "modules": modules,
            "module_scale_x": round(L / (modules * mw), 4),
            "floors": height["levels"],
            "level_height_cm": round(height["level_height_m"] * 100, 1),
            "corner": turn > 20.0,
        })
    return runs


def landmark_rects(ctx):
    out = []
    for lm in ctx.region.get("landmarks", []):
        lon, lat = lm["centre"]
        c = ctx.frame.to_game(lat, lon)
        r = math.hypot(*ctx.frame.to_local(lat, lon))
        s = ctx.frame.inverse_scale(r)
        w, h = lm["footprint_m"][0] * s / 2.0, lm["footprint_m"][1] * s / 2.0
        yaw = math.radians(lm.get("yaw_deg", 0.0))
        corners = []
        for dx, dy in ((-w, -h), (w, -h), (w, h), (-w, h)):
            corners.append((c[0] + dx * math.cos(yaw) - dy * math.sin(yaw), c[1] + dx * math.sin(yaw) + dy * math.cos(yaw)))
        out.append((lm, corners))
    return out


def build(ctx, scaled, heightfield):
    kits_cfg = ctx.config.kits
    region_kits = kits_cfg["regions"][ctx.region["kit_region"]]
    zones = zone_polygons(ctx.frame, ctx.region)
    size = ctx.config.tile_size
    landmarks = landmark_rects(ctx)
    meshes = {}
    out = []
    report = {"suppressed_by_landmark": 0, "convex_hull_fallback": 0, "degenerate": 0}
    for f in scaled["features"]:
        if f["layer"] != "building" or f["geom"] != "polygon":
            continue
        ring, status = clean_footprint(f["xy"])
        if ring is None:
            report["degenerate"] += 1
            continue
        if status != "ok":
            report[status] += 1
        c = geo.centroid(ring)
        if any(geo.point_in_polygon(c, rect) for _, rect in landmarks):
            report["suppressed_by_landmark"] += 1
            continue
        rng = SplitMix64(fnv1a64("%d:%s" % (ctx.frame.seed, f["id"])))
        zone = zone_at(c, zones)
        tags = f.get("tags", {})
        kit_id, why = choose_kit(tags, zone, region_kits, rng)
        kit = region_kits["kits"][kit_id]
        height = building_height(tags, kit, kits_cfg, rng)
        zs = [heightfield.sample(x, y) for x, y in ring] if heightfield else [0.0]
        base_z = min(zs) + height["min_height_m"]
        top_z = base_z + height["height_m"] - height["min_height_m"]
        tid = tile_id(*tile_index(c[0], c[1], size))
        holes = [geo.open_ring(h) for h in f.get("holes_xy", [])]
        mb = meshes.setdefault(tid, MeshBuilder())
        mb.extrude("bld_%s_wall" % kit_id, "bld_roof", ring, base_z, top_z, 3.0, holes)
        worship = tags.get("amenity") == "place_of_worship" or kit_id == "worship"
        out.append({
            "id": f["id"], "tile": tid, "zone": zone, "kit": kit_id, "kit_reason": why,
            "levels": height["levels"], "height_m": height["height_m"], "height_source": height["source"],
            "base_z_cm": round(base_z * 100, 1), "top_z_cm": round(top_z * 100, 1),
            "footprint": [[round(x * 100, 1), round(-y * 100, 1)] for x, y in ring],
            "centroid_cm": [round(c[0] * 100, 1), round(-c[1] * 100, 1), round(base_z * 100, 1)],
            "area_m2": round(abs(geo.signed_area(ring)), 2),
            "roof": kit["roof"], "worship": worship, "indestructible": worship,
            "runs": facade_runs(ring, kit, height, base_z),
        })
    return out, meshes, report


def run(ctx):
    scaled = ctx.read("scaled.json")
    hf = Heightfield.load(ctx)
    buildings, meshes, report = build(ctx, scaled, hf)
    files = {}
    for tid, mb in sorted(meshes.items()):
        if mb.is_empty():
            continue
        name = "%s_buildings.json" % tid
        ctx.write(os.path.join("export", "meshes", name), mb.to_json())
        files[tid] = "meshes/" + name
    kits = ctx.config.kits["regions"][ctx.region["kit_region"]]["kits"]
    ctx.write("buildings.json", {"buildings": buildings, "mesh_files": files, "kits": kits,
                                 "fallback_module_mesh": ctx.config.kits["fallback_module_mesh"], "report": report})
    by_kit = {}
    for b in buildings:
        by_kit[b["kit"]] = by_kit.get(b["kit"], 0) + 1
    return {"buildings": len(buildings), "by_kit": by_kit, **report}
