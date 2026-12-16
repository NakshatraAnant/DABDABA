"""History importer: places plaques, memorials and mission triggers from data/india_history_places.json.

Rules (docs/05_History_and_heritage.md, CLAUDE.md "Sensitive history rules"):

* Every row gets its plaque (its data row in the world).
* Playable, Witness and Exploration rows get a mission trigger. Visit + lore and Lore only rows get plaques only.
* High-sensitivity rows get only their plaque: no trigger and no memorial (CLAUDE.md hard stop: no gameplay beyond the
  data row).
* Places of worship of every faith are safe zones, found by keyword and by an explicit list (config/history.json).
* "Approximate" locations are flagged needs_verification and get no trigger until a researcher records a verified
  position in config/history_verifications.json.
* Places outside every built region go to a pending list, with the planned region that will hold them as a hint.
* Heritage boards in a region config offer a mission whose real site is not built yet (Quit India at Terminus Square,
  DECISIONS.md D-105); the true-site plaque stays in the pending list.

Coordinates use the same projection and city frame as the map (scale.CityFrame), so a plaque lands on the same spot as
the generated street.
"""

import os

from . import geo
from .config import REPO_ROOT, load_json
from .scale import CityFrame
from .tile import tile_id, tile_index, zone_at, zone_polygons

DATASET = os.path.join(REPO_ROOT, "data", "india_history_places.json")
MISSIONS = os.path.join(REPO_ROOT, "data", "tables", "history_missions.json")


class HistoryRuleError(Exception):
    pass


def load_rows(path=DATASET):
    return load_json(path)


def load_missions_by_place(path=MISSIONS):
    if not os.path.exists(path):
        return {}
    out = {}
    for m in load_json(path).get("missions", []):
        for pid in m.get("place_ids", []):
            out.setdefault(pid, m["id"])
    return out


def is_worship(row, cfg):
    if row["id"] in cfg["worship_ids"]:
        return True
    text = " ".join(str(row.get(k, "")) for k in ("name", "summary", "game_use")).lower()
    return any(k in text for k in cfg["worship_keywords"])


def verified_positions(verifications):
    return {v["id"]: v for v in verifications.get("verified", [])}


def classify(row, cfg, verified):
    """What a row may place in the world."""
    high = row["sensitivity"] == "High"
    approx = row["location_accuracy"] != "Exact"
    is_verified = row["id"] in verified
    needs_verification = approx and not is_verified
    mission_kind = row["playability"] in cfg["mission_playabilities"]
    trigger = mission_kind and not high and not needs_verification
    memorial = row["type"] in cfg["memorial_types"] and not high
    reasons = []
    if high:
        reasons.append("High sensitivity: plaque and data row only")
    if mission_kind and needs_verification and not high:
        reasons.append("Approximate location: trigger waits for verification")
    if row["playability"] in cfg["plaque_only_playabilities"]:
        reasons.append("%s: plaque only" % row["playability"])
    return {
        "plaque": True,
        "memorial": memorial,
        "mission_trigger": trigger,
        "safe_zone": is_worship(row, cfg),
        "needs_verification": needs_verification,
        "gameplay_allowed": not high,
        "reasons": reasons,
    }


def mission_id_for(row, missions_by_place, cfg):
    return missions_by_place.get(row["id"]) or cfg["mission_id_fallback"].format(id=row["id"], id_lower=row["id"].lower())


def position(row, verified):
    v = verified.get(row["id"])
    if v:
        return v["lat"], v["lon"]
    return row["lat"], row["lon"]


def in_bbox(lat, lon, bbox):
    return bbox["south"] <= lat <= bbox["north"] and bbox["west"] <= lon <= bbox["east"]


def _site(row, rules, mission_id, cfg, frame, region, zones, size, heightfield, lat, lon, kind="site", site_id=None, yaw=0.0):
    x, y = frame.to_game(lat, lon)
    z = heightfield.sample(x, y) if heightfield else 0.0
    trigger = rules["mission_trigger"]
    return {
        "site_id": site_id or "hs_%s" % row["id"],
        "kind": kind,
        "place_id": row["id"],
        "name": row["name"],
        "era": row["era"],
        "year": row["year"],
        "playability": row["playability"],
        "sensitivity": row["sensitivity"],
        "location_accuracy": row["location_accuracy"],
        "plaque": rules["plaque"],
        "memorial": rules["memorial"] and kind == "site",
        "mission_trigger": trigger,
        "mission_id": mission_id if trigger else "",
        "safe_zone": rules["safe_zone"] and kind == "site",
        "safe_radius_m": cfg["safe_zone_radius_m"] if rules["safe_zone"] and kind == "site" else 0.0,
        "trigger_radius_m": (cfg["board_trigger_radius_m"] if kind == "heritage_board" else cfg["trigger_radius_m"]) if trigger else 0.0,
        "needs_verification": rules["needs_verification"],
        "notes": rules["reasons"],
        "region": region["id"],
        "zone": zone_at((x, y), zones),
        "tile": tile_id(*tile_index(x, y, size)),
        "game_xy_m": [round(x, 3), round(y, 3)],
        "location_cm": [round(x * 100, 1), round(-y * 100, 1), round(z * 100, 1)],
        "yaw_deg": yaw,
    }


def import_history(config, rows, missions_by_place=None, heightfields=None):
    """Returns {"regions": {region_id: [sites]}, "pending": [...], "summary": {...}}."""
    cfg = config.history
    missions_by_place = missions_by_place or {}
    heightfields = heightfields or {}
    verified = verified_positions(config.verifications)
    size = config.tile_size
    # Present-day plaques belong on present-day maps. A mission's period map covers the same ground but takes none,
    # otherwise the real site would count as placed and go missing from the modern city.
    modern = [r for r in config.regions.values() if not r.get("period_map")]
    built = [r for r in modern if r.get("status") == "built"]
    planned = [r for r in modern if r.get("status") != "built"]
    frames = {}

    def frame_of(region):
        if region["city"] not in frames:
            frames[region["city"]] = CityFrame(config.city(region["city"]), config.pipeline)
        return frames[region["city"]]

    out = {r["id"]: [] for r in built}
    pending = []
    by_id = {r["id"]: r for r in rows}
    national = None
    for row in sorted(rows, key=lambda r: r["id"]):
        rules = classify(row, cfg, verified)
        lat, lon = position(row, verified)
        mid = mission_id_for(row, missions_by_place, cfg)
        home = next((r for r in sorted(built, key=lambda r: r["id"]) if in_bbox(lat, lon, r["bbox"])), None)
        if home is not None:
            frame = frame_of(home)
            out[home["id"]].append(_site(row, rules, mid, cfg, frame, home, zone_polygons(frame, home), size, heightfields.get(home["id"]), lat, lon))
            continue
        hint = next((r for r in sorted(planned, key=lambda r: r["id"]) if in_bbox(lat, lon, r["bbox"])), None)
        if national is None:
            national = geo.LambertConformalConic.from_config(config.pipeline["projection"])
        nx, ny = national.forward(lat, lon)
        entry = {
            "place_id": row["id"], "name": row["name"], "state": row["state"], "lat": lat, "lon": lon,
            "national_lcc_m": [round(nx, 1), round(ny, 1)],
            "region_hint": hint["id"] if hint else "",
            "opens": hint.get("opens", "") if hint else "",
            "plaque": True, "memorial": rules["memorial"], "mission_trigger": rules["mission_trigger"],
            "mission_id": mid if rules["mission_trigger"] else "",
            "safe_zone": rules["safe_zone"], "needs_verification": rules["needs_verification"],
            "playability": row["playability"], "sensitivity": row["sensitivity"], "notes": rules["reasons"],
            "reason": "outside every built region",
        }
        if hint:
            f = frame_of(hint)
            gx, gy = f.to_game(lat, lon)
            entry["city_game_xy_m"] = [round(gx, 3), round(gy, 3)]
            entry["city"] = hint["city"]
        pending.append(entry)

    pending_ids = {p["place_id"] for p in pending}
    for region in sorted(built, key=lambda r: r["id"]):
        frame = frame_of(region)
        zones = zone_polygons(frame, region)
        for board in region.get("heritage_boards", []):
            row = by_id.get(board["place_id"])
            if row is None:
                raise HistoryRuleError("heritage board %s: place %s is not in the dataset" % (board["id"], board["place_id"]))
            rules = classify(row, cfg, verified)
            if not rules["mission_trigger"]:
                raise HistoryRuleError("heritage board %s: place %s may not offer a mission (%s)" % (board["id"], row["id"], "; ".join(rules["reasons"]) or row["playability"]))
            lon, lat = board["centre"]
            if not in_bbox(lat, lon, region["bbox"]):
                raise HistoryRuleError("heritage board %s is outside region %s" % (board["id"], region["id"]))
            site = _site(row, rules, mission_id_for(row, missions_by_place, cfg), cfg, frame, region, zones, size,
                         heightfields.get(region["id"]), lat, lon, kind="heritage_board", site_id=board["id"], yaw=board.get("yaw_deg", 0.0))
            site["true_site_pending"] = row["id"] in pending_ids
            site["board_reason"] = board.get("reason", "")
            out[region["id"]].append(site)

    summary = {"rows": len(rows), "placed": sum(len(v) for v in out.values()), "pending": len(pending)}
    return {"regions": out, "pending": pending, "summary": summary}


def run(ctx):
    from .terrain import Heightfield

    rows = load_rows(ctx.options.get("history_file") or DATASET)
    hf = Heightfield.load(ctx) if ctx.exists(os.path.join("export", "terrain", "terrain.json")) else None
    result = import_history(ctx.config, rows, load_missions_by_place(), {ctx.region["id"]: hf})
    sites = result["regions"].get(ctx.region["id"], [])
    ctx.write(os.path.join("history", "placements.json"), {"region": ctx.region["id"], "sites": sites})
    ctx.write(os.path.join("history", "pending.json"), {"pending": result["pending"]})
    from .config import write_json

    write_json(os.path.join(os.path.dirname(ctx.workspace), "history_pending.json"), {"pending": result["pending"], "summary": result["summary"]}, indent=1)
    return {"sites": len(sites), "triggers": sum(1 for s in sites if s["mission_trigger"]), "pending": len(result["pending"])}
