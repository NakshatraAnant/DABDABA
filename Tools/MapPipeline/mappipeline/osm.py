"""OpenStreetMap readers. OSM XML is read with the standard library; `.osm.pbf` needs the optional `osmium` package
(pyosmium), imported only when such a file is given (DECISIONS.md D-048)."""

import xml.etree.ElementTree as ET


class OsmData:
    def __init__(self):
        self.nodes = {}  # id -> (lat, lon, tags)
        self.ways = {}  # id -> (node ids, tags)
        self.relations = {}  # id -> (members [(type, ref, role)], tags)
        self.meta = {}

    def way_coords(self, way_id):
        """[(lon, lat)] of a way, skipping nodes missing from the extract."""
        refs, _ = self.ways[way_id]
        out = []
        for r in refs:
            n = self.nodes.get(r)
            if n is not None:
                out.append((n[1], n[0]))
        return out


def read(path, bbox=None):
    if path.endswith(".pbf"):
        return read_pbf(path, bbox)
    return read_xml(path)


def read_xml(path_or_file):
    data = OsmData()
    current = None
    for event, elem in ET.iterparse(path_or_file, events=("start", "end")):
        tag = elem.tag
        if event == "start":
            if tag in ("node", "way", "relation"):
                current = {"kind": tag, "attrib": dict(elem.attrib), "tags": {}, "refs": [], "members": []}
            elif tag == "bounds":
                data.meta["bounds"] = {k: float(v) for k, v in elem.attrib.items() if k in ("minlat", "minlon", "maxlat", "maxlon")}
            elif tag == "osm":
                data.meta["generator"] = elem.attrib.get("generator", "")
                data.meta["timestamp"] = elem.attrib.get("timestamp", "")
            continue
        if current is not None:
            if tag == "tag":
                current["tags"][elem.attrib["k"]] = elem.attrib.get("v", "")
            elif tag == "nd":
                current["refs"].append("n" + elem.attrib["ref"])
            elif tag == "member":
                prefix = {"node": "n", "way": "w", "relation": "r"}[elem.attrib["type"]]
                current["members"].append((elem.attrib["type"], prefix + elem.attrib["ref"], elem.attrib.get("role", "")))
            elif tag == current["kind"]:
                a = current["attrib"]
                if a.get("action") == "delete" or a.get("visible") == "false":
                    current = None
                    elem.clear()
                    continue
                if tag == "node":
                    data.nodes["n" + a["id"]] = (float(a["lat"]), float(a["lon"]), current["tags"])
                elif tag == "way":
                    data.ways["w" + a["id"]] = (current["refs"], current["tags"])
                else:
                    data.relations["r" + a["id"]] = (current["members"], current["tags"])
                current = None
        if tag in ("node", "way", "relation"):
            elem.clear()
    return data


def read_pbf(path, bbox=None):
    """Fast path for Geofabrik extracts. Keeps only elements inside the bbox (plus the nodes of ways that touch it)."""
    try:
        import osmium  # optional accelerator
    except ImportError as exc:
        raise RuntimeError("Reading .osm.pbf needs pyosmium: pip install osmium (or give an OSM XML file from Overpass)") from exc

    data = OsmData()

    def inside(lat, lon):
        return bbox is None or (bbox["south"] <= lat <= bbox["north"] and bbox["west"] <= lon <= bbox["east"])

    class Handler(osmium.SimpleHandler):
        def __init__(self):
            super().__init__()

        def node(self, n):
            if n.location.valid():
                data.nodes["n%d" % n.id] = (n.location.lat, n.location.lon, {t.k: t.v for t in n.tags})

        def way(self, w):
            data.ways["w%d" % w.id] = (["n%d" % nd.ref for nd in w.nodes], {t.k: t.v for t in w.tags})

        def relation(self, r):
            members = [({"n": "node", "w": "way", "r": "relation"}[m.type], "%s%d" % (m.type, m.ref), m.role) for m in r.members]
            data.relations["r%d" % r.id] = (members, {t.k: t.v for t in r.tags})

    Handler().apply_file(path, locations=False)
    if bbox is not None:
        keep_ways = {}
        for wid, (refs, tags) in data.ways.items():
            if any(r in data.nodes and inside(data.nodes[r][0], data.nodes[r][1]) for r in refs):
                keep_ways[wid] = (refs, tags)
        used = {r for refs, _ in keep_ways.values() for r in refs}
        data.nodes = {nid: n for nid, n in data.nodes.items() if nid in used or inside(n[0], n[1])}
        data.ways = keep_ways
        data.relations = {
            rid: rel for rid, rel in data.relations.items() if any(m[1] in keep_ways or m[1] in data.nodes for m in rel[0])
        }
    return data


def assemble_rings(osm, way_ids):
    """Joins member ways of a multipolygon into closed rings of (lon, lat). Open leftovers are dropped."""
    segments = [osm.way_coords(w) for w in way_ids if w in osm.ways]
    segments = [s for s in segments if len(s) >= 2]
    rings = []
    while segments:
        ring = list(segments.pop(0))
        changed = True
        while ring[0] != ring[-1] and changed:
            changed = False
            for i, seg in enumerate(segments):
                if seg[0] == ring[-1]:
                    ring.extend(seg[1:])
                elif seg[-1] == ring[-1]:
                    ring.extend(reversed(seg[:-1]))
                elif seg[-1] == ring[0]:
                    ring = list(seg[:-1]) + ring
                elif seg[0] == ring[0]:
                    ring = list(reversed(seg[1:])) + ring
                else:
                    continue
                segments.pop(i)
                changed = True
                break
        if len(ring) >= 4 and ring[0] == ring[-1]:
            rings.append(ring)
    return rings
