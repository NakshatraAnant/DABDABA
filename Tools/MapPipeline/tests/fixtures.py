"""Small synthetic inputs for the stage tests: an OSM XML file and an SRTM .hgt tile written by the tests themselves.

All geometry is laid out in metres around the Mumbai city centre and converted to lon/lat with the pipeline's own city
frame, so the expectations below are easy to read. Nothing here touches the network.
"""

import os
import struct
from array import array
from xml.sax.saxutils import quoteattr

from mappipeline.config import Config
from mappipeline.scale import CityFrame

HALF_E, HALF_N = 300.0, 200.0  # test region: 600 m x 400 m of real ground


def test_config():
    base = Config()
    frame = CityFrame(base.city("mumbai"), base.pipeline)

    def ll(e, n):
        lat, lon = frame.from_local(e, n)
        return [round(lon, 7), round(lat, 7)]

    def rect(e0, n0, e1, n1):
        return [ll(e0, n0), ll(e1, n0), ll(e1, n1), ll(e0, n1)]

    sw, ne = ll(-HALF_E, -HALF_N), ll(HALF_E, HALF_N)
    region = {
        "id": "test_slice", "name": "Test slice", "city": "mumbai", "status": "built", "map": "/Game/Maps/Test/TestSlice",
        "kit_region": "mumbai", "geofabrik_extract": "asia/india/western-zone",
        "bbox": {"south": sw[1], "west": sw[0], "north": ne[1], "east": ne[0]},
        "terrain": {"resolution": 32, "sea_floor_m": -4.0, "water_depth_m": 1.5, "road_flatten_margin_m": 2.0},
        "zones": [
            {"id": "sea_face", "polygon": rect(-HALF_E, -HALF_N, -100, HALF_N)},
            {"id": "bazaar_lanes", "polygon": rect(-100, -HALF_N, HALF_E, HALF_N)},
        ],
        "turf_blocks": [{"id": "turf_test_1", "zone": "bazaar_lanes", "polygon": rect(0, 20, 100, 120)}],
        "safe_zones": [{"id": "safe_test_job", "kind": "job_centre", "zone": "bazaar_lanes", "centre": ll(200, 150), "radius_m": 20.0}],
        "landmarks": [{"id": "lm_test", "name": "Test landmark", "zone": "bazaar_lanes", "centre": ll(210, 60), "footprint_m": [40.0, 40.0], "yaw_deg": 0.0, "asset": "/Game/Test/BP_Landmark"}],
        "heritage_boards": [],
    }
    zones_table = base.zones_table
    return Config(overrides={"regions": [region] + list(base.regions.values()), "zones_table": zones_table}), frame, region


class OsmWriter:
    def __init__(self, frame):
        self.frame = frame
        self.nodes = []
        self.ways = []
        self.relations = []
        self.next_id = 1000
        self.cache = {}

    def node(self, e, n, tags=None, share=True):
        key = (round(e, 3), round(n, 3))
        if share and not tags and key in self.cache:
            return self.cache[key]
        self.next_id += 1
        lat, lon = self.frame.from_local(e, n)
        self.nodes.append((self.next_id, lat, lon, tags or {}))
        if share and not tags:
            self.cache[key] = self.next_id
        return self.next_id

    def way(self, pts, tags, closed=False):
        ids = [p if isinstance(p, int) else self.node(*p) for p in pts]
        if closed:
            ids.append(ids[0])
        self.next_id += 1
        self.ways.append((self.next_id, ids, tags))
        return self.next_id

    def area(self, e0, n0, e1, n1, tags):
        return self.way([(e0, n0), (e1, n0), (e1, n1), (e0, n1)], tags, closed=True)

    def relation(self, members, tags):
        self.next_id += 1
        self.relations.append((self.next_id, members, tags))
        return self.next_id

    def xml(self):
        out = ['<?xml version="1.0" encoding="UTF-8"?>', '<osm version="0.6" generator="dabdaba-tests" timestamp="2026-12-01T00:00:00Z">']

        def tags_xml(tags):
            return "".join('<tag k=%s v=%s/>' % (quoteattr(k), quoteattr(v)) for k, v in sorted(tags.items()))

        for nid, lat, lon, tags in self.nodes:
            out.append('<node id="%d" lat="%.8f" lon="%.8f">%s</node>' % (nid, lat, lon, tags_xml(tags)))
        for wid, ids, tags in self.ways:
            out.append('<way id="%d">%s%s</way>' % (wid, "".join('<nd ref="%d"/>' % i for i in ids), tags_xml(tags)))
        for rid, members, tags in self.relations:
            mem = "".join('<member type="%s" ref="%d" role="%s"/>' % (t, r, role) for t, r, role in members)
            out.append('<relation id="%d">%s%s</relation>' % (rid, mem, tags_xml(tags)))
        out.append("</osm>")
        return "\n".join(out)


def write_osm(path, frame):
    w = OsmWriter(frame)
    # Coastline along the west edge, flowing south (land on the left = east).
    w.way([(-260, 400), (-262, 0), (-260, -400)], {"natural": "coastline"})
    # Primary road, split at (-100, 0) into two identical ways that the clean stage merges.
    w.way([(-280, 0), (-200, 0), (-100, 0)], {"highway": "primary", "name": "Test Marg", "lanes": "4"})
    w.way([(-100, 0), (-50, 0), (0, 0), (50, 0), (100, 0), (150, 0), (280, 0)], {"highway": "primary", "name": "Test Marg", "lanes": "4"})
    # Secondary road crossing at (0, 0), with a tagged traffic signal 3 m north of the junction.
    sig = w.node(0, 3, {"highway": "traffic_signals"}, share=False)
    w.way([(0, -190), (0, -60), (0, 0), sig, (0, 60), (0, 190)], {"highway": "secondary", "name": "Signal Road"})
    # Two residential pieces whose ends are 2.2 m apart: snapped into one junction, then merged.
    w.way([(100.5, 1.0), (100.5, 100)], {"highway": "residential"})
    w.way([(99.5, -1.0), (99.5, -100)], {"highway": "residential"})
    # Tiny dead end (8 m) and a private driveway: both dropped.
    w.way([(50, 0), (50, 8)], {"highway": "service"})
    w.way([(-50, 0), (-50, 40)], {"highway": "service", "access": "private"})
    # One-way street.
    w.way([(150, 120), (150, 0)], {"highway": "residential", "oneway": "yes"})
    # Footway and rail.
    w.way([(-150, 50), (-150, 150)], {"highway": "footway"})
    w.way([(-280, -180), (280, -180)], {"railway": "rail", "name": "Test Line"})
    # Water, park, parking.
    w.area(60, 60, 120, 120, {"natural": "water", "name": "Test Talao"})
    w.area(-200, 40, -120, 120, {"leisure": "park", "name": "Test Maidan"})
    w.area(-100, 60, -70, 90, {"amenity": "parking"})
    # Buildings.
    w.area(20, 20, 45, 40, {"building": "apartments", "building:levels": "4"})
    w.area(-90, 10, -60, 30, {"building": "retail", "shop": "clothes", "brand": "RealBrandCo", "name": "Real Shop Name", "phone": "+91 99999 99999"})
    w.area(60, -40, 80, -20, {"building": "yes", "height": "12 m"})
    w.area(10, -10, 11.5, -8.5, {"building": "shed"})  # 2.25 m2: too small
    outer = w.way([(-40, -80), (0, -80), (0, -40), (-40, -40)], {}, closed=True)
    inner = w.way([(-30, -70), (-10, -70), (-10, -50), (-30, -50)], {}, closed=True)
    w.relation([("way", outer, "outer"), ("way", inner, "inner")], {"type": "multipolygon", "building": "apartments", "building:levels": "3"})
    w.area(120, -60, 140, -40, {"building": "temple", "amenity": "place_of_worship", "religion": "hindu", "name": "Test Mandir"})
    w.area(200, 40, 220, 80, {"building": "yes", "building:levels": "6"})  # under the landmark slot: suppressed
    # Sensitive sites: all dropped, with what lies inside.
    w.area(170, -170, 270, -60, {"landuse": "military"})
    w.area(190, -120, 210, -100, {"building": "yes"})
    w.area(-240, -150, -200, -110, {"amenity": "prison", "building": "prison"})
    w.area(-190, -60, -170, -40, {"building": "yes", "police": "barracks"})
    # Administrative boundaries: never kept.
    b1 = w.way([(-280, 190), (280, 190)], {"boundary": "administrative", "admin_level": "4"})
    w.relation([("way", b1, "outer")], {"type": "boundary", "boundary": "administrative", "admin_level": "4", "name": "Test State"})
    w.way([(-280, -195), (280, -195)], {"boundary": "administrative", "admin_level": "2"})
    # Trees.
    w.node(-160, 80, {"natural": "tree"}, share=False)
    w.node(-130, 100, {"natural": "tree"}, share=False)
    with open(path, "w", encoding="utf-8") as f:
        f.write(w.xml())
    return path


def hgt_elevation(lon):
    """Ground rising gently to the east, 0 m at the coast longitude band."""
    return max(0.0, min(200.0, (lon - 72.8180) * 2000.0))


def write_hgt(folder, size=1201):
    """N18E072.hgt at 3 arc-seconds. Elevation depends on longitude only, with a void patch to test void handling."""
    os.makedirs(folder, exist_ok=True)
    row = array("h", (int(round(hgt_elevation(72.0 + c / (size - 1.0)))) for c in range(size)))
    void_row = array("h", row)
    for c in range(10, 20):
        void_row[c] = -32768
    data = array("h")
    for r in range(size):
        data.extend(void_row if 5 <= r < 8 else row)
    if struct.pack("=h", 1) == b"\x01\x00":
        data.byteswap()
    path = os.path.join(folder, "N18E072.hgt")
    with open(path, "wb") as f:
        f.write(data.tobytes())
    return path
