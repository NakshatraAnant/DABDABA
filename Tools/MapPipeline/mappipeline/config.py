"""Loads and validates the pipeline configuration in Tools/MapPipeline/config/."""

import json
import os

PACKAGE_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))  # Tools/MapPipeline
REPO_ROOT = os.path.dirname(os.path.dirname(PACKAGE_ROOT))
CONFIG_DIR = os.path.join(PACKAGE_ROOT, "config")
PIPELINE_VERSION = "1.0.0"


class ConfigError(Exception):
    pass


def load_json(path):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def write_json(path, data, indent=None):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8", newline="\n") as f:
        json.dump(data, f, indent=indent, ensure_ascii=False, sort_keys=False)
        f.write("\n")
    os.replace(tmp, path)


class Config:
    """All configuration a run needs. `overrides` lets tests replace any top-level file without touching disk."""

    def __init__(self, config_dir=CONFIG_DIR, overrides=None):
        self.dir = config_dir
        overrides = overrides or {}

        def get(name):
            if name in overrides:
                return overrides[name]
            return load_json(os.path.join(config_dir, name + ".json"))

        self.pipeline = get("pipeline")
        self.layers = get("layers")
        self.kits = get("building_kits")
        self.props = get("props")
        self.clutter = get("clutter")
        self.brands = get("fictional_brands")
        self.sources = get("sources")
        self.history = get("history")
        self.verifications = get("history_verifications")
        self.guard = get("boundary_guard")
        self.materials = get("materials")
        self.regions = {}
        region_dir = os.path.join(config_dir, "regions")
        if "regions" in overrides:
            for r in overrides["regions"]:
                self.regions[r["id"]] = r
        elif os.path.isdir(region_dir):
            for name in sorted(os.listdir(region_dir)):
                if name.endswith(".json"):
                    r = load_json(os.path.join(region_dir, name))
                    self.regions[r["id"]] = r
        self.zones_table = overrides.get("zones_table")
        if self.zones_table is None:
            zpath = os.path.join(REPO_ROOT, "data", "tables", "zones.json")
            self.zones_table = load_json(zpath) if os.path.exists(zpath) else {"zones": [], "turf_blocks": []}
        self.validate()

    @property
    def tile_size(self):
        return float(self.pipeline["tile_size_m"])

    def city(self, city_id):
        for c in self.pipeline["cities"]:
            if c["id"] == city_id:
                return c
        raise ConfigError("unknown city '%s'" % city_id)

    def region(self, region_id):
        if region_id not in self.regions:
            raise ConfigError("unknown region '%s' (known: %s)" % (region_id, ", ".join(sorted(self.regions))))
        return self.regions[region_id]

    def zone_row(self, zone_id):
        for z in self.zones_table.get("zones", []):
            if z["id"] == zone_id:
                return z
        return None

    def validate(self):
        problems = []
        ids = set()
        for c in self.pipeline.get("cities", []):
            if c["id"] in ids:
                problems.append("duplicate city %s" % c["id"])
            ids.add(c["id"])
            if not (c["city_ratio"] >= 1 and self.pipeline["highway_ratio"] >= c["city_ratio"]):
                problems.append("city %s: need 1 <= city_ratio <= highway_ratio" % c["id"])
            if c["core_radius_m"] <= 0 or c["transition_m"] <= 0:
                problems.append("city %s: radii must be > 0" % c["id"])
        for r in self.regions.values():
            where = "region %s" % r.get("id")
            if r.get("city") not in ids:
                problems.append("%s: unknown city %s" % (where, r.get("city")))
            b = r.get("bbox", {})
            if not (b.get("south", 0) < b.get("north", 0) and b.get("west", 0) < b.get("east", 0)):
                problems.append("%s: bbox must have south < north and west < east" % where)
            zone_ids = {z["id"] for z in r.get("zones", [])}
            for t in r.get("turf_blocks", []):
                if t["zone"] not in zone_ids:
                    problems.append("%s: turf %s in unknown zone %s" % (where, t["id"], t["zone"]))
            for item in r.get("safe_zones", []) + r.get("landmarks", []) + r.get("heritage_boards", []):
                if item.get("zone") and item["zone"] not in zone_ids:
                    problems.append("%s: %s in unknown zone %s" % (where, item["id"], item["zone"]))
            for poly_owner in r.get("zones", []) + r.get("turf_blocks", []):
                if len(poly_owner.get("polygon", [])) < 3:
                    problems.append("%s: %s polygon needs 3+ points" % (where, poly_owner["id"]))
        if problems:
            raise ConfigError("; ".join(problems))
