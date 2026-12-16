"""Clean stage (docs/02_Technical_design.md, pipeline step 2).

Keeps roads, rail, water, coastline, parks, land use, buildings and a few points of interest; merges tiny roads; snaps
junctions; drops private and sensitive sites (military, prisons, police-sensitive and restricted government sites) and
every administrative boundary. Output coordinates stay [lon, lat]; distances are measured in true metres through the
city frame.
"""

import math
import os

from . import geo, osm

KEEP_TAG_PREFIXES = (
    "highway", "lanes", "oneway", "junction", "maxspeed", "sidewalk", "surface", "bridge", "tunnel", "layer",
    "parking", "railway", "waterway", "water", "natural", "landuse", "leisure", "building", "height", "min_height",
    "roof", "historic", "amenity", "religion", "denomination", "shop", "width", "access", "service", "crossing",
    "name", "tourism", "man_made",
)


def _match(tags, rule):
    v = tags.get(rule["key"])
    if v is None:
        return False
    values = rule.get("values", ["*"])
    if "*" not in values and v not in values:
        return False
    for k, allowed in rule.get("when", {}).items():
        w = tags.get(k)
        if w is None or ("*" not in allowed and w not in allowed):
            return False
    return True


def sensitive_reason(tags, layers):
    for rule in layers["drop_sensitive"]:
        if _match(tags, rule):
            return rule["reason"]
    return None


def is_always_dropped(tags, layers):
    return any(_match(tags, r) for r in layers["drop_always"])


def is_private(tags, layer, layers):
    return any(layer in r.get("applies_to", []) and _match(tags, r) for r in layers["drop_private"])


def road_class(tags, layers):
    hw = tags.get("highway")
    if hw is None:
        return None
    hw = layers["road_class_aliases"].get(hw, hw)
    return hw if hw in layers["road_classes"] else None


def _in(tags, spec):
    """spec: {key: [values]} or [values] for a single implied key."""
    for k, values in spec.items():
        v = tags.get(k)
        if v is not None and ("*" in values or v in values):
            return True
    return False


def classify_area(tags, layers):
    keep = layers["keep"]
    if tags.get("building") and tags.get("building") != "no":
        return "building"
    if _in(tags, keep["water_polygon"]):
        return "water"
    if _in(tags, keep["park"]):
        return "park"
    if tags.get("landuse") in keep["landuse"]:
        return "landuse"
    if tags.get("amenity") == "parking":
        return "parking"
    return None


def classify_line(tags, layers):
    keep = layers["keep"]
    if road_class(tags, layers):
        return "road"
    if tags.get("railway") in keep["railway"]:
        return "rail"
    if tags.get("natural") == "coastline":
        return "coastline"
    if tags.get("waterway") in keep["waterway_line"]:
        return "waterway"
    return None


def is_area_way(refs, tags):
    if len(refs) < 4 or refs[0] != refs[-1]:
        return False
    if tags.get("area") == "no":
        return False
    if tags.get("highway") and tags.get("area") != "yes":
        return False
    if tags.get("natural") == "coastline" or tags.get("barrier"):
        return False
    return True


def filter_tags(tags, layer, layers):
    out = {}
    strip = set(layers["strip_tags"])
    keep_name = layer in layers["keep_name_for"] or (layer == "building" and tags.get("amenity") == "place_of_worship")
    for k, v in tags.items():
        if k in strip:
            continue
        if k.startswith("name") and not keep_name:
            continue
        if k.startswith(KEEP_TAG_PREFIXES):
            out[k] = v
    return out


def parse_speed(v):
    if not v:
        return None
    v = v.strip().lower()
    try:
        if v.endswith("mph"):
            return round(float(v[:-3].strip()) * 1.609344)
        return round(float(v.split()[0]))
    except ValueError:
        return None


def road_attrs(tags, cls, layers):
    spec = layers["road_classes"][cls]
    oneway_tag = tags.get("oneway", "")
    reverse = oneway_tag == "-1"
    oneway = oneway_tag in ("yes", "1", "true", "-1") or tags.get("junction") in ("roundabout", "circular") or cls == "motorway"
    if oneway_tag == "no":
        oneway = False
    default_lanes = spec["lanes"]

    def to_int(x):
        try:
            return max(0, int(float(x)))
        except (TypeError, ValueError):
            return None

    total = to_int(tags.get("lanes"))
    fwd = to_int(tags.get("lanes:forward"))
    bwd = to_int(tags.get("lanes:backward"))
    if spec.get("pedestrian_only"):
        fwd, bwd = 0, 0
    elif oneway:
        fwd, bwd = (total or fwd or default_lanes or 1), 0
    else:
        if fwd is None and bwd is None:
            if total:
                fwd = (total + 1) // 2
                bwd = max(total - fwd, 1)
            else:
                fwd = bwd = max(default_lanes, 1)
        else:
            fwd = fwd if fwd is not None else max((total or 2) - (bwd or 1), 1)
            bwd = bwd if bwd is not None else max((total or 2) - fwd, 1)
    sidewalk = tags.get("sidewalk")
    if sidewalk not in ("both", "left", "right", "no", "none", "separate"):
        sidewalk = "both" if spec["sidewalk"] else "no"
    if sidewalk in ("none", "separate"):
        sidewalk = "no"
    try:
        layer = int(tags.get("layer", "0"))
    except ValueError:
        layer = 0
    parking = tags.get("parking:lane:both") or tags.get("parking:both") or tags.get("parking:lane:right") or tags.get("parking:right")
    return {
        "class": cls,
        "lanes_forward": fwd,
        "lanes_backward": bwd,
        "oneway": bool(oneway),
        "reverse": reverse,
        "maxspeed_kmh": parse_speed(tags.get("maxspeed")),
        "sidewalk": sidewalk,
        "bridge": tags.get("bridge", "no") not in ("no", ""),
        "tunnel": tags.get("tunnel", "no") not in ("no", ""),
        "layer": layer,
        "roundabout": tags.get("junction") in ("roundabout", "circular"),
        "name": tags.get("name", ""),
        "parking": parking or "",
        "pedestrian_only": bool(spec.get("pedestrian_only")),
    }


MERGE_KEYS = ("class", "lanes_forward", "lanes_backward", "oneway", "sidewalk", "bridge", "tunnel", "layer", "name", "roundabout", "parking", "maxspeed_kmh")


class _UnionFind:
    def __init__(self):
        self.p = {}

    def find(self, a):
        self.p.setdefault(a, a)
        while self.p[a] != a:
            self.p[a] = self.p[self.p[a]]
            a = self.p[a]
        return a

    def union(self, a, b):
        ra, rb = self.find(a), self.find(b)
        if ra != rb:
            if rb < ra:
                ra, rb = rb, ra
            self.p[rb] = ra


def build_road_graph(data, layers, frame, report, sensitive_areas):
    """Splits road ways at shared nodes, snaps junctions, merges degree-2 chains and removes tiny dead ends."""
    params = layers["clean"]
    road_ways = []
    for wid, (refs, tags) in data.ways.items():
        if is_always_dropped(tags, layers):
            continue
        cls = road_class(tags, layers)
        if not cls:
            continue
        reason = sensitive_reason(tags, layers)
        if reason:
            report["dropped"][reason] = report["dropped"].get(reason, 0) + 1
            continue
        if is_private(tags, "road", layers):
            report["dropped"]["private road"] = report["dropped"].get("private road", 0) + 1
            continue
        refs = [r for r in refs if r in data.nodes]
        if len(refs) < 2:
            continue
        attrs = road_attrs(tags, cls, layers)
        if attrs.pop("reverse"):
            refs = list(reversed(refs))
        # Minor roads inside a sensitive area (a military campus, a prison) go with it; public through roads stay.
        if layers["road_classes"][cls]["rank"] > 5 and sensitive_areas:
            mid = data.nodes[refs[len(refs) // 2]]
            p = frame.to_local(mid[0], mid[1])
            if any(geo.point_in_polygon(p, ring) for ring in sensitive_areas):
                report["dropped"]["road inside sensitive site"] = report["dropped"].get("road inside sensitive site", 0) + 1
                continue
        road_ways.append((wid, refs, attrs))

    use = {}
    for _, refs, _ in road_ways:
        for i, r in enumerate(refs):
            use[r] = use.get(r, 0) + (2 if i in (0, len(refs) - 1) else 1)
    vertex = {r for r, c in use.items() if c >= 2}

    local = {}

    def loc(nid):
        if nid not in local:
            lat, lon, _ = data.nodes[nid]
            local[nid] = frame.to_local(lat, lon)
        return local[nid]

    # Snap graph vertices closer than the snap radius (OSM often has two junction nodes a metre apart).
    uf = _UnionFind()
    grid = geo.GridIndex(params["snap_radius_m"] * 2)
    for v in sorted(vertex):
        x, y = loc(v)
        for qx, qy, other in grid.query(x, y, params["snap_radius_m"]):
            if math.hypot(qx - x, qy - y) <= params["snap_radius_m"]:
                uf.union(v, other)
        grid.insert_point(x, y, v)
    clusters = {}
    for v in vertex:
        clusters.setdefault(uf.find(v), []).append(v)
    snapped = {}
    node_xy = {}
    for root, members in clusters.items():
        pts = [loc(m) for m in members]
        cx = sum(p[0] for p in pts) / len(pts)
        cy = sum(p[1] for p in pts) / len(pts)
        node_xy[root] = (cx, cy)
        for m in members:
            snapped[m] = root
        if len(members) > 1:
            report["snapped_junctions"] += 1

    edges = []
    for wid, refs, attrs in road_ways:
        start = 0
        for i in range(1, len(refs)):
            if refs[i] in vertex or i == len(refs) - 1:
                seg = refs[start:i + 1]
                a, b = snapped[seg[0]], snapped[seg[-1]]
                pts = [node_xy[a]] + [loc(n) for n in seg[1:-1]] + [node_xy[b]]
                if a != b or len(seg) > 2:
                    edges.append({"from": a, "to": b, "pts": pts, "attrs": dict(attrs), "osm": [wid]})
                start = i
    edges = [e for e in edges if geo.polyline_length(e["pts"]) > 0.05]

    edges = _merge_chains(edges, report)
    edges = _drop_tiny_dead_ends(edges, params["min_dead_end_m"], report)
    for e in edges:
        keep = set()
        e["pts"] = geo.douglas_peucker(e["pts"], params["simplify_tolerance_m"], keep)

    signals = []
    for nid, (lat, lon, tags) in data.nodes.items():
        if tags.get("highway") == "traffic_signals":
            signals.append(frame.to_local(lat, lon))
    return edges, node_xy, signals


def _degree(edges):
    deg = {}
    for e in edges:
        deg[e["from"]] = deg.get(e["from"], 0) + 1
        deg[e["to"]] = deg.get(e["to"], 0) + 1
    return deg


def _merge_chains(edges, report):
    changed = True
    while changed:
        changed = False
        deg = _degree(edges)
        incident = {}
        for idx, e in enumerate(edges):
            incident.setdefault(e["from"], []).append(idx)
            incident.setdefault(e["to"], []).append(idx)
        for node, idxs in incident.items():
            if deg[node] != 2 or len(idxs) != 2 or idxs[0] == idxs[1]:
                continue
            e1, e2 = edges[idxs[0]], edges[idxs[1]]
            if any(e1["attrs"][k] != e2["attrs"][k] for k in MERGE_KEYS):
                continue
            # Orient so e1 ends at node and e2 starts at node; one-ways must keep their direction.
            if e1["to"] != node:
                if e1["attrs"]["oneway"]:
                    if e2["to"] == node:
                        e1, e2 = e2, e1
                    else:
                        continue
                else:
                    e1 = _reverse(e1)
            if e2["from"] != node:
                if e2["attrs"]["oneway"]:
                    continue
                e2 = _reverse(e2)
            if e1["from"] == e2["to"] and e1["from"] == node:
                continue
            merged = {"from": e1["from"], "to": e2["to"], "pts": e1["pts"] + e2["pts"][1:], "attrs": e1["attrs"], "osm": e1["osm"] + e2["osm"]}
            keep = [e for k, e in enumerate(edges) if k not in idxs]
            keep.append(merged)
            edges = keep
            report["merged_roads"] += 1
            changed = True
            break
    return edges


def _reverse(e):
    a = dict(e["attrs"])
    a["lanes_forward"], a["lanes_backward"] = a["lanes_backward"], a["lanes_forward"]
    return {"from": e["to"], "to": e["from"], "pts": list(reversed(e["pts"])), "attrs": a, "osm": e["osm"]}


def _drop_tiny_dead_ends(edges, min_len, report):
    while True:
        deg = _degree(edges)
        drop = [i for i, e in enumerate(edges)
                if (deg[e["from"]] == 1 or deg[e["to"]] == 1) and geo.polyline_length(e["pts"]) < min_len]
        if not drop:
            return edges
        report["dropped"]["tiny dead-end road"] = report["dropped"].get("tiny dead-end road", 0) + len(drop)
        edges = [e for i, e in enumerate(edges) if i not in set(drop)]


def _clip_rect_local(frame, bbox, margin_m):
    corners = [frame.to_local(bbox["south"], bbox["west"]), frame.to_local(bbox["north"], bbox["east"]),
               frame.to_local(bbox["south"], bbox["east"]), frame.to_local(bbox["north"], bbox["west"])]
    xs = [c[0] for c in corners]
    ys = [c[1] for c in corners]
    return (min(xs) - margin_m, min(ys) - margin_m, max(xs) + margin_m, max(ys) + margin_m)


def clean_osm(data, layers, frame, region, margin_m=64.0):
    report = {"kept": {}, "dropped": {}, "merged_roads": 0, "snapped_junctions": 0}
    rect = _clip_rect_local(frame, region["bbox"], margin_m)

    def to_ll(pts):
        out = []
        for x, y in pts:
            lat, lon = frame.from_local(x, y)
            out.append([round(lon, 7), round(lat, 7)])
        return out

    def local_ring(coords):
        return [frame.to_local(lat, lon) for lon, lat in coords]

    def drop(reason):
        report["dropped"][reason] = report["dropped"].get(reason, 0) + 1

    # Sensitive areas first: whatever sits inside them goes too.
    sensitive_areas = []
    for wid, (refs, tags) in data.ways.items():
        if sensitive_reason(tags, layers) and is_area_way(refs, tags):
            sensitive_areas.append(local_ring(data.way_coords(wid)))
    for rid, (members, tags) in data.relations.items():
        if tags.get("type") in ("multipolygon", None) and sensitive_reason(tags, layers):
            for ring in osm.assemble_rings(data, [m[1] for m in members if m[0] == "way" and m[2] in ("outer", "")]):
                sensitive_areas.append(local_ring(ring))

    def in_sensitive(ring_local):
        if not sensitive_areas:
            return False
        c = geo.centroid(ring_local)
        return any(geo.point_in_polygon(c, s) for s in sensitive_areas)

    features = []
    worship = []

    def add_area(fid, layer, rings_ll, tags, holes_ll=()):
        if is_always_dropped(tags, layers):
            drop("division line")
            return
        reason = sensitive_reason(tags, layers)
        if reason:
            drop(reason)
            return
        if is_private(tags, layer, layers):
            drop("private " + layer)
            return
        for ring in rings_ll:
            loc_ring = geo.open_ring(local_ring(ring))
            if len(loc_ring) < 3:
                continue
            if in_sensitive(loc_ring):
                drop("inside sensitive site")
                continue
            clipped = geo.clip_polygon_rect(loc_ring, rect)
            if not clipped:
                continue
            area = abs(geo.signed_area(clipped))
            if layer == "building" and area < layers["clean"]["min_building_area_m2"]:
                drop("tiny building")
                continue
            if layer == "water" and area < layers["clean"]["min_water_area_m2"]:
                drop("tiny water")
                continue
            holes = []
            for h in holes_ll:
                hl = geo.clip_polygon_rect(geo.open_ring(local_ring(h)), rect)
                if hl and geo.point_in_polygon(geo.centroid(hl), clipped):
                    holes.append(to_ll(hl))
            f = {"id": fid, "layer": layer, "geom": "polygon", "coords": to_ll(clipped), "tags": filter_tags(tags, layer, layers)}
            if holes:
                f["holes"] = holes
            features.append(f)
            report["kept"][layer] = report["kept"].get(layer, 0) + 1
            if tags.get("amenity") == "place_of_worship":
                c = geo.centroid(clipped)
                lat, lon = frame.from_local(*c)
                worship.append({"id": fid, "name": tags.get("name", ""), "religion": tags.get("religion", ""),
                                "coords": [[round(lon, 7), round(lat, 7)]], "polygon": f["coords"]})
                features.append({"id": fid + "_worship", "layer": "worship", "geom": "point", "coords": [[round(lon, 7), round(lat, 7)]],
                                 "tags": filter_tags(tags, "worship", layers)})
                report["kept"]["worship"] = report["kept"].get("worship", 0) + 1

    def add_line(fid, layer, coords_ll, tags):
        if is_always_dropped(tags, layers):
            drop("division line")
            return
        reason = sensitive_reason(tags, layers)
        if reason:
            drop(reason)
            return
        pts = local_ring(coords_ll)
        for k, piece in enumerate(geo.clip_polyline_rect(pts, rect)):
            piece = geo.douglas_peucker(piece, layers["clean"]["simplify_tolerance_m"])
            features.append({"id": fid if k == 0 else "%s_%d" % (fid, k), "layer": layer, "geom": "line", "coords": to_ll(piece), "tags": filter_tags(tags, layer, layers)})
            report["kept"][layer] = report["kept"].get(layer, 0) + 1

    member_ways = set()
    for rid, (members, tags) in data.relations.items():
        rtype = tags.get("type")
        if rtype == "boundary" or is_always_dropped(tags, layers):
            drop("division line")
            continue
        if rtype != "multipolygon":
            continue
        layer = classify_area(tags, layers)
        if not layer:
            continue
        outer = [m[1] for m in members if m[0] == "way" and m[2] in ("outer", "")]
        inner = [m[1] for m in members if m[0] == "way" and m[2] == "inner"]
        member_ways.update(outer + inner)
        add_area(rid, layer, osm.assemble_rings(data, outer), tags, osm.assemble_rings(data, inner))

    for wid, (refs, tags) in data.ways.items():
        if not tags:
            continue
        if is_area_way(refs, tags):
            layer = classify_area(tags, layers)
            if layer:
                add_area(wid, layer, [data.way_coords(wid)], tags)
                continue
            if wid in member_ways:
                continue
            reason = sensitive_reason(tags, layers)
            if reason:
                drop(reason)
                continue
        layer = classify_line(tags, layers)
        if layer == "road":
            continue  # handled by the road graph
        if layer:
            add_line(wid, layer, data.way_coords(wid), tags)
        elif is_always_dropped(tags, layers):
            drop("division line")

    keep_poi = layers["keep"]["poi"]
    for nid, (lat, lon, tags) in data.nodes.items():
        if not tags or not _in(tags, keep_poi):
            continue
        if is_always_dropped(tags, layers):
            drop("division line")
            continue
        reason = sensitive_reason(tags, layers)
        if reason:
            drop(reason)
            continue
        p = frame.to_local(lat, lon)
        if not (rect[0] <= p[0] <= rect[2] and rect[1] <= p[1] <= rect[3]):
            continue
        if any(geo.point_in_polygon(p, s) for s in sensitive_areas):
            drop("inside sensitive site")
            continue
        layer = "worship" if tags.get("amenity") == "place_of_worship" else "poi"
        f = {"id": nid, "layer": layer, "geom": "point", "coords": [[round(lon, 7), round(lat, 7)]], "tags": filter_tags(tags, "worship" if layer == "worship" else "poi", layers)}
        features.append(f)
        report["kept"][layer] = report["kept"].get(layer, 0) + 1
        if layer == "worship":
            worship.append({"id": nid, "name": tags.get("name", ""), "religion": tags.get("religion", ""), "coords": f["coords"]})

    edges, node_xy, signals = build_road_graph(data, layers, frame, report, sensitive_areas)
    graph_nodes = {}
    graph_edges = []
    boundary_nodes = set()
    n_counter = [0]

    def new_node(pt):
        n_counter[0] += 1
        nid = "b%d" % n_counter[0]
        lat, lon = frame.from_local(*pt)
        graph_nodes[nid] = [round(lon, 7), round(lat, 7)]
        boundary_nodes.add(nid)
        return nid

    for k, e in enumerate(sorted(edges, key=lambda e: (e["osm"][0], e["from"], e["to"]))):
        pieces = geo.clip_polyline_rect(e["pts"], rect)
        for j, piece in enumerate(pieces):
            a = e["from"] if geo.dist(piece[0], e["pts"][0]) < 1e-6 else new_node(piece[0])
            b = e["to"] if geo.dist(piece[-1], e["pts"][-1]) < 1e-6 else new_node(piece[-1])
            for nid in (a, b):
                if nid not in graph_nodes:
                    lat, lon = frame.from_local(*node_xy[nid])
                    graph_nodes[nid] = [round(lon, 7), round(lat, 7)]
            graph_edges.append({"id": "e%d" % (len(graph_edges) + 1), "from": a, "to": b, "coords": to_ll(piece), "osm": e["osm"], **e["attrs"]})
    report["kept"]["road"] = len(graph_edges)
    sig_ll = []
    for p in signals:
        if rect[0] <= p[0] <= rect[2] and rect[1] <= p[1] <= rect[3]:
            lat, lon = frame.from_local(*p)
            sig_ll.append([round(lon, 7), round(lat, 7)])

    features.sort(key=lambda f: (f["layer"], f["id"]))
    return {
        "region": region["id"],
        "features": features,
        "worship": sorted(worship, key=lambda w: w["id"]),
        "road_graph": {"nodes": graph_nodes, "edges": graph_edges, "signals": sig_ll, "boundary_nodes": sorted(boundary_nodes)},
        "report": report,
    }


def source_path(ctx):
    if ctx.options.get("osm_file"):
        return ctx.options["osm_file"]
    manifest = ctx.path("extract", "manifest.json")
    if os.path.exists(manifest):
        from .config import load_json

        return load_json(manifest)["osm_file"]
    raise FileNotFoundError("no OSM input: run 'extract' or pass --osm FILE")


def run(ctx):
    data = osm.read(source_path(ctx), ctx.region["bbox"])
    # Keep data out to the edge of the outermost tiles (up to one tile beyond the bbox) so terrain and water reach it.
    margin = ctx.config.tile_size / ctx.frame.a + 64.0
    out = clean_osm(data, ctx.config.layers, ctx.frame, ctx.region, margin)
    out["source"] = {"file": os.path.basename(source_path(ctx)), "osm_timestamp": data.meta.get("timestamp", "")}
    from . import boundary_guard

    boundary_guard.check_features(out["features"], ctx.config.guard, ctx.frame, stage="clean")
    ctx.write("clean.json", out)
    return {"features": len(out["features"]), "roads": len(out["road_graph"]["edges"]), "dropped": out["report"]["dropped"]}
