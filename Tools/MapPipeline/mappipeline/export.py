"""Export stage: per-tile JSON manifests for the Unreal editor import (Game/Content/Python/dabdaba_map_import.py).

Every coordinate in the export is Unreal space: centimetres, X = east, Y = south, Z = up, relative to the city centre
(the level origin of the city's World Partition map). The boundary guard checks the whole export before it is final.
"""

import math
import os

from . import boundary_guard, geo, roadgraph
from .config import PACKAGE_ROOT, PIPELINE_VERSION, load_json
from .rng import tile_seed
from .tile import tile_id, tile_index

PCG_RULE_DIR = os.path.join(PACKAGE_ROOT, "pcg_rules")
EXPORT_FORMAT = 1


def load_pcg_rules(folder=PCG_RULE_DIR):
    rules = []
    for name in sorted(os.listdir(folder)):
        if name.endswith(".json"):
            rules.append(load_json(os.path.join(folder, name)))
    return rules


def data_layer_name(zone):
    return "DL_" + "".join(p.capitalize() for p in zone.split("_")) if zone else "DL_Unzoned"


def ue_ring(ring_xy):
    return [[round(x * 100, 1), round(-y * 100, 1)] for x, y in ring_xy]


def pcg_volumes(tile, rules, areas, terrain_meta):
    out = []
    zmin = (terrain_meta.get("min_z_m", 0.0) - 5.0) * 100.0
    zmax = (terrain_meta.get("max_z_m", 0.0) + 30.0) * 100.0
    x0, y0, x1, y1 = tile["rect"]
    present_landuse = {a["layer"] for a in areas}
    for rule in rules:
        zones = rule["zones"]
        landuse = rule.get("landuse")
        if landuse and not (present_landuse & set(landuse)):
            continue
        share = 1.0 if "*" in zones else sum(v for z, v in tile["zones"].items() if z in zones)
        if share <= 0.0:
            continue
        out.append({
            "rule": rule["id"], "graph": rule["asset"], "zone_share": round(share, 3), "detail": rule["detail"],
            "seed": (tile_seed(0, tile["id"]) + rule.get("seed_offset", 0)) % 2147483647,
            "center_cm": [round((x0 + x1) * 50.0, 1), round(-(y0 + y1) * 50.0, 1), round((zmin + zmax) / 2.0, 1)],
            "extent_cm": [round((x1 - x0) * 50.0, 1), round((y1 - y0) * 50.0, 1), round((zmax - zmin) / 2.0, 1)],
        })
    return out


def region_safe_zones(ctx, clean, history_sites):
    frame = ctx.frame
    out = []
    for s in ctx.region.get("safe_zones", []):
        z = {"id": s["id"], "kind": s["kind"], "zone": s.get("zone", ""), "source": "region config"}
        if "polygon" in s:
            z["polygon"] = ue_ring([frame.to_game(lat, lon) for lon, lat in s["polygon"]])
        else:
            lon, lat = s["centre"]
            x, y = frame.to_game(lat, lon)
            r_local = math.hypot(*frame.to_local(lat, lon))
            z["center_cm"] = [round(x * 100, 1), round(-y * 100, 1)]
            z["radius_cm"] = round(s["radius_m"] * frame.inverse_scale(r_local) * 100, 1)
        out.append(z)
    for w in clean.get("worship", []):
        z = {"id": "worship_%s" % w["id"], "kind": "place_of_worship", "source": "openstreetmap", "religion": w.get("religion", "")}
        if w.get("polygon"):
            ring = [frame.to_game(lat, lon) for lon, lat in w["polygon"]]
            z["polygon"] = ue_ring(ring)
        lon, lat = w["coords"][0]
        x, y = frame.to_game(lat, lon)
        z["center_cm"] = [round(x * 100, 1), round(-y * 100, 1)]
        z["radius_cm"] = 2500.0  # 25 m of game space around the shrine, at least the whole compound
        out.append(z)
    for s in history_sites:
        if s["safe_zone"]:
            out.append({"id": "worship_%s" % s["place_id"], "kind": "place_of_worship", "source": "history dataset",
                        "center_cm": s["location_cm"][:2], "radius_cm": round(s["safe_radius_m"] * 100, 1)})
    return out


def build(ctx):
    tiles_doc = ctx.read("tiles.json")
    terrain = ctx.read(os.path.join("export", "terrain", "terrain.json"))
    roads = ctx.read("roads.json")
    water = ctx.read("water.json")
    buildings = ctx.read("buildings.json")
    props = ctx.read("props.json")
    nav = ctx.read("navigation.json")
    clean = ctx.read("clean.json")
    scaled = ctx.read("scaled.json")
    hist_name = os.path.join("history", "placements.json")
    history_sites = ctx.read(hist_name)["sites"] if ctx.exists(hist_name) else []
    rules = load_pcg_rules()
    frame = ctx.frame
    size = ctx.config.tile_size
    terrain_by_tile = {t["id"]: t for t in terrain["tiles"]}

    def bucket(items, key="tile"):
        out = {}
        for it in items:
            out.setdefault(it.get(key, ""), []).append(it)
        return out

    edges_by_tile = {}
    for e in roads["edges"]:
        for tid in e["tiles"]:
            edges_by_tile.setdefault(tid, []).append({k: e[k] for k in e if k != "tiles"})
    junctions = bucket(roads["junctions"])
    signals = bucket(roads["signals"])
    decals = bucket(roads["decals"])
    water_tiles = bucket([b for b in water["bodies"] if b["kind"] != "ocean"])
    bld = bucket(buildings["buildings"])
    lanes, conns, paths, parking = bucket(nav["lanes"]), bucket(nav["connectors"]), bucket(nav["ped_paths"]), bucket(nav["parking"])
    sites = bucket(history_sites)

    tile_files = []
    for t in tiles_doc["tiles"]:
        tid = t["id"]
        dominant = t["dominant_zone"]
        manifest = {
            "format": EXPORT_FORMAT,
            "tile": tid, "ix": t["ix"], "iy": t["iy"], "grid_x": t["grid_x"], "grid_y": t["grid_y"],
            "rect_cm": [round(t["rect"][0] * 100, 1), round(-t["rect"][3] * 100, 1), round(t["rect"][2] * 100, 1), round(-t["rect"][1] * 100, 1)],
            "zones": t["zones"], "dominant_zone": dominant, "data_layer": data_layer_name(dominant),
            "traffic_seed": str(tile_seed(frame.seed, tid)),
            "terrain": terrain_by_tile.get(tid, {}),
            "meshes": {k: v for k, v in (("roads", roads["mesh_files"].get(tid)), ("buildings", buildings["mesh_files"].get(tid))) if v},
            "roads": {"edges": edges_by_tile.get(tid, []), "junctions": junctions.get(tid, []), "signals": signals.get(tid, []), "decals": decals.get(tid, [])},
            "water": water_tiles.get(tid, []),
            "buildings": bld.get(tid, []),
            "props": props["items"].get(tid, []),
            "wires": props["wires"].get(tid, []),
            "navigation": {"lanes": lanes.get(tid, []), "connectors": conns.get(tid, []), "ped_paths": paths.get(tid, []), "parking": parking.get(tid, [])},
            "history": sites.get(tid, []),
            "areas": [{"id": a["id"], "layer": a["layer"], "polygon": ue_ring(a["xy"])} for a in t["areas"]],
            "pcg_volumes": pcg_volumes(t, rules, t["areas"], terrain),
        }
        name = os.path.join("tiles", tid + ".json")
        ctx.write(os.path.join("export", name), manifest)
        tile_files.append({"id": tid, "file": name.replace("\\", "/"), "grid_x": t["grid_x"], "grid_y": t["grid_y"], "data_layer": manifest["data_layer"]})

    def place_point(lon, lat):
        x, y = frame.to_game(lat, lon)
        return [round(x * 100, 1), round(-y * 100, 1)], tile_id(*tile_index(x, y, size))

    landmarks = []
    for lm in ctx.region.get("landmarks", []):
        loc, tid = place_point(*lm["centre"])
        r = math.hypot(*frame.to_local(lm["centre"][1], lm["centre"][0]))
        s = frame.inverse_scale(r)
        landmarks.append({"id": lm["id"], "name": lm["name"], "zone": lm["zone"], "asset": lm["asset"], "location_cm": loc, "tile": tid,
                          "yaw_deg": -lm.get("yaw_deg", 0.0), "footprint_cm": [round(lm["footprint_m"][0] * s * 100, 1), round(lm["footprint_m"][1] * s * 100, 1)]})
    zones = [{"id": z["id"], "data_layer": data_layer_name(z["id"]), "polygon": ue_ring([frame.to_game(lat, lon) for lon, lat in z["polygon"]])}
             for z in ctx.region.get("zones", [])]
    turf = [{"id": tb["id"], "zone": tb["zone"], "polygon": ue_ring([frame.to_game(lat, lon) for lon, lat in tb["polygon"]])}
            for tb in ctx.region.get("turf_blocks", [])]
    bbox_ring = scaled["bbox_game"]
    region = {
        "format": EXPORT_FORMAT,
        "pipeline_version": PIPELINE_VERSION,
        "region": ctx.region["id"], "name": ctx.region["name"], "map": ctx.region["map"], "city": frame.id,
        "frame": scaled["frame"],
        "game_area_km2": round(abs(geo.signed_area(bbox_ring)) / 1e6, 4),
        "bbox_cm": ue_ring(bbox_ring),
        "tile_size_cm": size * 100.0,
        "terrain": "terrain/terrain.json",
        "tiles": tile_files,
        "road_graph": roadgraph.write(ctx),
        "zones": zones,
        "data_layers": sorted({z["data_layer"] for z in zones} | {t["data_layer"] for t in tile_files}),
        "turf_blocks": turf,
        "safe_zones": region_safe_zones(ctx, clean, history_sites),
        "landmarks": landmarks,
        "ocean": [b for b in water["bodies"] if b["kind"] == "ocean"],
        "kits": buildings["kits"],
        "fallback_module_mesh": buildings["fallback_module_mesh"],
        "prop_meshes": {**ctx.config.props["meshes"], **ctx.config.clutter["meshes"]},
        "materials": ctx.config.materials,
        "pcg_rules": rules,
        "clean_report": clean["report"],
        "source": clean.get("source", {}),
        "attribution": "attribution/credits.json",
    }
    ctx.write(os.path.join("export", "region_manifest.json"), region, indent=1)
    return region


def run(ctx):
    region = build(ctx)
    boundary_guard.check_export_dir(ctx.export_dir, ctx.config.guard, ctx.frame)
    return {"tiles": len(region["tiles"]), "game_area_km2": region["game_area_km2"], "guard": "pass"}
