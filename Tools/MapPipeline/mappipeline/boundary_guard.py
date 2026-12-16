"""Boundary guard (CLAUDE.md: "Never draw India's national boundary on any map in the game").

The clean stage already drops every administrative boundary. The guard is the independent check that fails the run if
anything that could draw a national or state boundary reaches the clean data or the export:

* any feature tagged as an admin_level 2 or 4 boundary, a national/disputed/maritime boundary, a border, a country or a
  state (config/boundary_guard.json `forbidden_tags`);
* any clean feature in a layer the pipeline does not produce (`allowed_layers`), or any exported layer or file whose
  name mentions boundaries, borders, countries or outlines (`forbidden_layer_words`);
* any single geometry wider than `max_feature_extent_real_km` of real ground. City tiles never need one; a national
  outline always is one.
"""

import json
import math
import os

from . import geo


class BoundaryGuardError(Exception):
    pass


def _tag_violation(tags, guard):
    for rule in guard["forbidden_tags"]:
        v = tags.get(rule["key"])
        if v is None:
            continue
        values = rule.get("values", ["*"])
        if "*" not in values and str(v) not in values:
            continue
        ok = True
        for k, allowed in rule.get("when", {}).items():
            w = tags.get(k)
            if w is None or ("*" not in allowed and str(w) not in allowed):
                ok = False
        if ok:
            return "%s=%s" % (rule["key"], v)
    return None


def _layer_violation(name, guard):
    low = str(name).lower()
    for word in guard["forbidden_layer_words"]:
        if word in low:
            return word
    return None


def _extent_km(points_local):
    if len(points_local) < 2:
        return 0.0
    x0, y0, x1, y1 = geo.bbox_of(points_local)
    return math.hypot(x1 - x0, y1 - y0) / 1000.0


def check_features(features, guard, frame, stage="clean"):
    """Clean features carry [lon, lat] `coords` or game-space `xy`."""
    problems = []
    for f in features:
        fid = f.get("id", "?")
        v = _tag_violation(f.get("tags", {}), guard)
        if v:
            problems.append("%s %s: forbidden tag %s" % (stage, fid, v))
        layer = f.get("layer", "")
        if layer not in guard["allowed_layers"]:
            problems.append("%s %s: layer '%s' is not an allowed map layer" % (stage, fid, layer))
        w = _layer_violation(layer, guard)
        if w:
            problems.append("%s %s: layer name contains '%s'" % (stage, fid, w))
        if "coords" in f:
            pts = [frame.to_local(lat, lon) for lon, lat in f["coords"]]
        elif "xy" in f:
            pts = [frame.unscale_local(x, y) for x, y in f["xy"]]
        else:
            pts = []
        ext = _extent_km(pts)
        if ext > guard["max_feature_extent_real_km"]:
            problems.append("%s %s: geometry spans %.1f km of real ground (limit %.1f km; national outlines are not allowed)" % (stage, fid, ext, guard["max_feature_extent_real_km"]))
    if problems:
        raise BoundaryGuardError("Boundary guard failed (%d):\n  %s" % (len(problems), "\n  ".join(problems[:50])))
    return True


GEOMETRY_KEYS = ("points", "outline", "spline", "xy", "polygon", "footprint")


def check_export_tree(obj, guard, frame, where, problems):
    """Walks an exported JSON document. Exported coordinates are Unreal centimetres relative to the city centre."""
    if isinstance(obj, dict):
        if "tags" in obj and isinstance(obj["tags"], dict):
            v = _tag_violation(obj["tags"], guard)
            if v:
                problems.append("%s: forbidden tag %s" % (where, v))
        for key in ("layer", "kind", "type"):
            if key in obj and isinstance(obj[key], str):
                w = _layer_violation(obj[key], guard)
                if w:
                    problems.append("%s: %s '%s' mentions '%s'" % (where, key, obj[key], w))
        for key, value in obj.items():
            w = _layer_violation(key, guard) if isinstance(key, str) else None
            if w:
                problems.append("%s: key '%s' mentions '%s'" % (where, key, w))
            if key in GEOMETRY_KEYS and isinstance(value, list) and value and isinstance(value[0], (list, tuple)):
                pts = []
                for p in value:
                    if len(p) >= 2 and all(isinstance(c, (int, float)) for c in p[:2]):
                        pts.append(frame.unscale_local(p[0] / 100.0, -p[1] / 100.0))
                ext = _extent_km(pts)
                if ext > guard["max_feature_extent_real_km"]:
                    problems.append("%s.%s: geometry spans %.1f km of real ground" % (where, key, ext))
            else:
                check_export_tree(value, guard, frame, "%s.%s" % (where, key), problems)
    elif isinstance(obj, list):
        for i, v in enumerate(obj):
            check_export_tree(v, guard, frame, "%s[%d]" % (where, i), problems)


def check_export_dir(export_dir, guard, frame):
    problems = []
    for root, _dirs, files in os.walk(export_dir):
        for name in sorted(files):
            rel = os.path.relpath(os.path.join(root, name), export_dir)
            w = _layer_violation(rel.replace("\\", "/"), guard)
            if w:
                problems.append("file %s mentions '%s'" % (rel, w))
            if name.endswith(".json"):
                with open(os.path.join(root, name), "r", encoding="utf-8") as f:
                    check_export_tree(json.load(f), guard, frame, rel, problems)
    if problems:
        raise BoundaryGuardError("Boundary guard failed (%d):\n  %s" % (len(problems), "\n  ".join(problems[:50])))
    return True


def run(ctx):
    check_export_dir(ctx.export_dir, ctx.config.guard, ctx.frame)
    return {"export": "clean"}
