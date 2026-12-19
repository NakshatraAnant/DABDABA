"""Runs every stage on the fixture OSM file and synthetic DEM, then checks what each stage produced."""

import json
import os
import shutil
import tempfile
import unittest

from mappipeline import geo, png16
from mappipeline.pipeline import Context, run_all, run_stage
from tests.fixtures import test_config, write_hgt, write_osm


def load(path):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


_SHARED = {}


def tearDownModule():
    if "tmp" in _SHARED:
        shutil.rmtree(_SHARED["tmp"], ignore_errors=True)


class PipelineFixture(unittest.TestCase):
    """Runs the whole pipeline once per test module; every test class reads the same outputs."""

    @classmethod
    def setUpClass(cls):
        if _SHARED:
            for k, v in _SHARED.items():
                setattr(cls, k, v)
            return
        cls._build()
        for k in ("tmp", "config", "frame", "region", "osm", "dem_dir", "ctx", "results"):
            _SHARED[k] = getattr(cls, k)

    @classmethod
    def _build(cls):
        cls.tmp = tempfile.mkdtemp(prefix="mappipeline_")
        cls.config, cls.frame, cls.region = test_config()
        cls.osm = write_osm(os.path.join(cls.tmp, "fixture.osm"), cls.frame)
        cls.dem_dir = os.path.join(cls.tmp, "dem_src")
        write_hgt(cls.dem_dir)

        def no_network(*_args, **_kw):
            raise AssertionError("tests must not download anything")

        cls.ctx = Context("test_slice", cls.config, os.path.join(cls.tmp, "ws"), os.path.join(cls.tmp, "cache"),
                          {"osm_file": cls.osm, "dem_dir": cls.dem_dir, "fetcher": no_network}, log=lambda *_: None)
        cls.results = run_all(cls.ctx)

    def ws(self, *parts):
        return load(self.ctx.path(*parts))


class TestExtractAndClean(PipelineFixture):
    def test_extract_records_local_inputs(self):
        m = self.ws("extract", "manifest.json")
        self.assertEqual(m["osm"]["source"], "local file")
        self.assertEqual(len(m["dem"]), 1)
        self.assertTrue(os.path.exists(os.path.join(m["dem_dir"], "N18E072.hgt")))

    def test_clean_keeps_layers(self):
        clean = self.ws("clean.json")
        layers = {f["layer"] for f in clean["features"]}
        for layer in ("coastline", "rail", "water", "park", "building", "parking", "worship", "poi"):
            self.assertIn(layer, layers)

    def test_clean_drops_sensitive_and_private(self):
        dropped = self.ws("clean.json")["report"]["dropped"]
        self.assertGreaterEqual(dropped.get("military land", 0), 1)
        self.assertGreaterEqual(dropped.get("prison", 0) + dropped.get("prison or military building", 0), 1)
        self.assertGreaterEqual(dropped.get("police-sensitive facility", 0), 1)
        self.assertGreaterEqual(dropped.get("inside sensitive site", 0), 1)
        self.assertGreaterEqual(dropped.get("private road", 0), 1)
        self.assertGreaterEqual(dropped.get("tiny dead-end road", 0), 1)
        self.assertGreaterEqual(dropped.get("tiny building", 0), 1)
        self.assertGreaterEqual(dropped.get("division line", 0), 2)

    def test_no_boundaries_survive(self):
        for f in self.ws("clean.json")["features"]:
            self.assertNotIn("boundary", f["tags"])
            self.assertNotIn("admin_level", f["tags"])

    def test_brands_and_contact_tags_stripped(self):
        for f in self.ws("clean.json")["features"]:
            if f["tags"].get("shop") == "clothes":
                self.assertNotIn("brand", f["tags"])
                self.assertNotIn("name", f["tags"])
                self.assertNotIn("phone", f["tags"])
                break
        else:
            self.fail("retail building missing")

    def test_road_graph_merged_and_snapped(self):
        clean = self.ws("clean.json")
        report = clean["report"]
        self.assertGreaterEqual(report["merged_roads"], 1)
        self.assertGreaterEqual(report["snapped_junctions"], 1)
        names = [e["name"] for e in clean["road_graph"]["edges"] if e["class"] == "primary"]
        # Test Marg: two OSM ways merged, then split at its four junctions (0, 50 dead end gone, 100, 150 and -50 gone).
        self.assertTrue(all(n == "Test Marg" for n in names))
        self.assertFalse(any(e["class"] == "service" for e in clean["road_graph"]["edges"]))
        self.assertEqual(len(clean["road_graph"]["signals"]), 1)

    def test_oneway_lanes(self):
        edges = self.ws("clean.json")["road_graph"]["edges"]
        ow = [e for e in edges if e["oneway"]]
        self.assertEqual(len(ow), 1)
        self.assertEqual(ow[0]["lanes_backward"], 0)
        primary = [e for e in edges if e["class"] == "primary"]
        self.assertTrue(all(e["lanes_forward"] == 2 and e["lanes_backward"] == 2 for e in primary))

    def test_worship_found(self):
        worship = self.ws("clean.json")["worship"]
        self.assertTrue(any(w["religion"] == "hindu" for w in worship))


class TestScaleAndTile(PipelineFixture):
    def test_scale_halves_distances(self):
        scaled = self.ws("scaled.json")
        area = abs(geo.signed_area(scaled["bbox_game"]))
        self.assertAlmostEqual(area, (2 * 300 * 2 * 200) / 4.0, delta=600 * 400 / 4.0 * 0.01)

    def test_tiles(self):
        tiles = self.ws("tiles.json")["tiles"]
        self.assertEqual(sorted(t["id"] for t in tiles), ["T_-1_-1", "T_-1_0", "T_0_-1", "T_0_0"])
        nw = [t for t in tiles if t["grid_x"] == 0 and t["grid_y"] == 0][0]
        self.assertEqual(nw["id"], "T_-1_0")
        for t in tiles:
            self.assertAlmostEqual(sum(t["zones"].values()), 1.0, places=2)


class TestTerrain(PipelineFixture):
    def test_heightmaps_written(self):
        meta = self.ws("export", "terrain", "terrain.json")
        self.assertEqual(meta["resolution"], 32)
        self.assertEqual(len(meta["tiles"]), 4)
        folder = self.ctx.path("export", "terrain")
        for t in meta["tiles"]:
            with open(os.path.join(folder, t["png"]), "rb") as f:
                w, h, vals = png16.decode_png16(f.read())
            self.assertEqual((w, h), (32, 32))
            with open(os.path.join(folder, t["r16"]), "rb") as f:
                self.assertEqual(png16.decode_r16(f.read()), vals)
        rh = meta["region_heightmap"]
        self.assertEqual((rh["width"], rh["height"]), (2 * 31 + 1, 2 * 31 + 1))

    def test_shared_edges_match(self):
        meta = self.ws("export", "terrain", "terrain.json")
        folder = self.ctx.path("export", "terrain")
        tiles = {}
        for t in meta["tiles"]:
            with open(os.path.join(folder, t["png"]), "rb") as f:
                tiles[(t["grid_x"], t["grid_y"])] = png16.decode_png16(f.read())[2]
        n = 32
        left, right = tiles[(0, 0)], tiles[(1, 0)]
        for j in range(n):
            self.assertEqual(left[j * n + n - 1], right[j * n])

    def test_sea_is_carved_and_land_rises(self):
        from mappipeline.terrain import Heightfield

        hf = Heightfield.load(self.ctx)
        self.assertLess(hf.sample(-145.0, 50.0), -1.0)  # 290 m real west of centre, off the road: sea
        land_w, land_e = hf.sample(-60.0, -60.0), hf.sample(140.0, -60.0)
        self.assertGreater(land_e, land_w)  # ground rises to the east (vertical scale 0.5)


class TestRoadsWaterBuildings(PipelineFixture):
    def test_junction_signalised_from_osm(self):
        roads = self.ws("roads.json")
        centre = [j for j in roads["junctions"] if abs(j["xy"][0]) < 1 and abs(j["xy"][1]) < 1]
        self.assertEqual(len(centre), 1)
        j = centre[0]
        self.assertEqual(j["kind"], "cross")
        self.assertTrue(j["signalised"])
        self.assertEqual(j["signal_source"], "osm")
        self.assertEqual(len(j["phases"]), 2)
        self.assertEqual(len([s for s in roads["signals"] if s["junction"] == j["id"]]), 4)

    def test_road_meshes_and_speed_limits(self):
        roads = self.ws("roads.json")
        self.assertTrue(roads["mesh_files"])
        mesh = load(os.path.join(self.ctx.export_dir, roads["mesh_files"]["T_0_0"]))
        mats = {s["material"] for s in mesh["sections"]}
        self.assertTrue({"road_asphalt", "road_sidewalk", "road_marking_white", "road_kerb"} <= mats)
        for s in mesh["sections"]:
            self.assertEqual(len(s["positions"]), len(s["normals"]))
            self.assertEqual(len(s["positions"]) // 3, len(s["uvs"]) // 2)
            self.assertEqual(len(s["triangles"]) % 3, 0)
            self.assertLess(max(s["triangles"]), len(s["positions"]) // 3)
        for e in roads["edges"]:
            if e["zone"] == "bazaar_lanes" and e["class"] == "primary":
                self.assertLessEqual(e["speed_limit_kmh"], 20)  # zone limit from data/tables/zones.json

    def test_oneway_decal(self):
        roads = self.ws("roads.json")
        self.assertTrue(any(d["kind"] == "oneway_arrow" for d in roads["decals"]))

    def test_water(self):
        water = self.ws("water.json")
        kinds = [b["kind"] for b in water["bodies"]]
        self.assertEqual(kinds.count("ocean"), 1)
        self.assertEqual(kinds.count("lake"), 1)
        ocean = [b for b in water["bodies"] if b["kind"] == "ocean"][0]
        xs = [p[0] / 100.0 for p in ocean["outline"]]
        self.assertLess(max(xs), -125.0)  # only the strip west of the coast (-130 m game)

    def test_buildings(self):
        data = self.ws("buildings.json")
        b = data["buildings"]
        self.assertEqual(data["report"]["suppressed_by_landmark"], 1)
        chawl = [x for x in b if x["levels"] == 4 and x["height_source"] == "levels"]
        self.assertTrue(chawl)
        tall = [x for x in b if x["height_source"] == "height"]
        self.assertEqual(tall[0]["height_m"], 12.0)
        temple = [x for x in b if x["worship"]]
        self.assertEqual(len(temple), 1)
        self.assertEqual(temple[0]["kit"], "worship")
        self.assertTrue(temple[0]["indestructible"])
        retail = [x for x in b if x["kit"] == "market" and x["kit_reason"] == "tag"]
        self.assertTrue(retail)
        for x in b:
            self.assertTrue(x["runs"])
            self.assertGreater(x["top_z_cm"], x["base_z_cm"])
            self.assertLessEqual(x["area_m2"], 40 * 40 / 4.0 + 1)

    def test_courtyard_roof_has_hole(self):
        data = self.ws("buildings.json")
        court = [x for x in data["buildings"] if x["levels"] == 3 and x["height_source"] == "levels"]
        self.assertEqual(len(court), 1)
        tid = court[0]["tile"]
        mesh = load(os.path.join(self.ctx.export_dir, data["mesh_files"][tid]))
        roof = [s for s in mesh["sections"] if s["material"] == "bld_roof"][0]
        # roof triangles never cover the courtyard centre (-10, -30) game metres
        pos = roof["positions"]
        tris = roof["triangles"]
        p = (-1000.0, 3000.0)  # Unreal cm: X = east, Y = south
        inside = 0
        for k in range(0, len(tris), 3):
            a, b2, c = [(pos[i * 3], pos[i * 3 + 1]) for i in tris[k:k + 3]]
            if geo.point_in_polygon(p, [a, b2, c]):
                inside += 1
        self.assertEqual(inside, 0)


class TestPropsNavigationExport(PipelineFixture):
    def test_props_present_and_fictional(self):
        props = self.ws("props.json")
        types = {it["type"] for lst in props["items"].values() for it in lst}
        self.assertIn("signal", types)
        self.assertIn("pole", types)
        self.assertIn("tree", types)
        brands = {b["id"] for b in self.config.brands["brands"]}
        for lst in props["items"].values():
            for it in lst:
                if it["type"] == "hoarding":
                    self.assertIn(it["brand_id"], brands)

    def test_props_deterministic(self):
        from mappipeline import props
        from mappipeline.terrain import Heightfield

        scaled, roads = self.ws("scaled.json"), self.ws("roads.json")
        bld = self.ws("buildings.json")["buildings"]
        hf = Heightfield.load(self.ctx)
        a = props.place(self.ctx, scaled, roads, bld, hf)
        b = props.place(self.ctx, scaled, roads, bld, hf)
        self.assertEqual(json.dumps(a, sort_keys=True), json.dumps(b, sort_keys=True))

    def test_no_props_inside_buildings_or_worship(self):
        props = self.ws("props.json")
        temple = [x for x in self.ws("buildings.json")["buildings"] if x["worship"]][0]
        ring = [tuple(p) for p in temple["footprint"]]
        for lst in props["items"].values():
            for it in lst:
                if it["type"] in ("stall", "pole", "lamp", "bench"):
                    self.assertFalse(geo.point_in_polygon(tuple(it["location_cm"][:2]), ring))

    def test_clutter_follows_the_zones(self):
        props = self.ws("props.json")
        buildings = {b["id"]: b for b in self.ws("buildings.json")["buildings"]}
        items = [it for lst in props["items"].values() for it in lst if "detail" in it]
        self.assertTrue({"water_tank", "signboard"} <= {it["type"] for it in items})
        signs = {s["id"] for s in self.config.clutter["signs"]}
        for it in items:
            self.assertIn(it["detail"], (1, 2, 3))
            if "building" in it:
                b = buildings[it["building"]]
                self.assertFalse(b["worship"])
                self.assertGreater(self.config.clutter["zones"][b["zone"]][it["type"]], 0.0)
            if it["type"] in ("signboard", "laundry"):  # They hang outside their own wall.
                self.assertFalse(geo.point_in_polygon(tuple(it["location_cm"][:2]), [tuple(p) for p in b["footprint"]]))
            if it["type"] == "signboard":
                self.assertIn(it["sign_id"], signs)

    def test_every_zone_has_clutter_for_each_tier(self):
        from mappipeline.export import load_pcg_rules

        rules = load_pcg_rules()
        for zone in self.config.clutter["zones"]:
            own = [r for r in rules if zone in r["zones"]]
            self.assertTrue(own, zone)
        self.assertEqual({r["detail"] for r in rules}, {1, 2, 3})
        self.assertEqual(len({r["seed_offset"] for r in rules}), len(rules))

    def test_navigation(self):
        nav = self.ws("navigation.json")
        self.assertTrue(nav["lanes"])
        self.assertTrue(nav["connectors"])
        kinds = {c["turn"] for c in nav["connectors"]}
        self.assertTrue({"left", "right", "straight"} <= kinds)
        # Signalised connectors know their phase.
        self.assertTrue(any(c["phase"] >= 0 for c in nav["connectors"]))
        pk = {p["kind"] for p in nav["ped_paths"]}
        self.assertTrue({"sidewalk", "crossing", "footway"} <= pk)
        parking = {p["kind"] for p in nav["parking"]}
        self.assertIn("perpendicular", parking)
        self.assertIn("parallel", parking)
        # one-way lanes never get a reverse lane
        ow = [l for l in nav["lanes"] if l["dir"] == "backward" and l["edge"] in self._oneway_edges()]
        self.assertEqual(ow, [])

    def _oneway_edges(self):
        return {e["id"] for e in self.ws("scaled.json")["road_graph"]["edges"] if e["oneway"]}

    def test_export_manifests(self):
        region = self.ws("export", "region_manifest.json")
        self.assertEqual(len(region["tiles"]), 4)
        self.assertIn("DL_SeaFace", region["data_layers"])
        self.assertTrue(any(z["kind"] == "place_of_worship" for z in region["safe_zones"]))
        self.assertTrue(any(z["kind"] == "job_centre" for z in region["safe_zones"]))
        self.assertEqual(region["landmarks"][0]["id"], "lm_test")
        for t in region["tiles"]:
            m = load(os.path.join(self.ctx.export_dir, t["file"]))
            self.assertEqual(m["tile"], t["id"])
            self.assertTrue(m["pcg_volumes"])
            self.assertTrue(m["terrain"]["png"].startswith("heightmap_x"))

    def test_attribution(self):
        folder = self.ctx.path("export", "attribution")
        credits = load(os.path.join(folder, "credits.json"))
        self.assertIn("ODbL", credits["map_data"]["attribution_short"])
        with open(os.path.join(folder, "attribution_strings.csv"), encoding="utf-8") as f:
            text = f.read()
        self.assertIn("Map.Attribution.Short", text)
        self.assertIn("OpenStreetMap", text)
        self.assertTrue(os.path.exists(os.path.join(folder, "DATA_REQUEST.md")))
        self.assertTrue(os.path.exists(self.ctx.path("odbl", "test_slice_derivative_database.zip")))

    def test_guard_stage_passes(self):
        self.assertEqual(run_stage(self.ctx, "guard"), {"export": "clean"})


if __name__ == "__main__":
    unittest.main()
