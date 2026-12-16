"""Extract (without network), the CLI, and the zones table against the region config."""

import json
import os
import shutil
import tempfile
import unittest
import urllib.parse

from mappipeline import cli, extract
from mappipeline.config import REPO_ROOT, Config
from mappipeline.pipeline import Context


class TestExtract(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.calls = []

        def fake_fetch(url, dest, data=None, user_agent=""):
            self.calls.append((url, data))
            if url.endswith(".gz"):
                import gzip

                with gzip.open(dest, "wb") as f:
                    f.write(b"\x00\x01" * (1201 * 1201))
            else:
                with open(dest, "w", encoding="utf-8") as f:
                    f.write('<?xml version="1.0"?><osm version="0.6"></osm>')

        self.fetch = fake_fetch

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def ctx(self):
        return Context("mumbai_slice", Config(), os.path.join(self.tmp, "ws"), os.path.join(self.tmp, "cache"), {"fetcher": self.fetch}, log=lambda *_: None)

    def test_download_plan_and_cache(self):
        res = extract.run(self.ctx())
        self.assertEqual(res["dem_tiles"], 1)
        urls = [u for u, _ in self.calls]
        self.assertIn("https://overpass-api.de/api/interpreter", urls)
        self.assertTrue(any(u.endswith("/skadi/N18/N18E072.hgt.gz") for u in urls))
        query = urllib.parse.parse_qs(self.calls[0][1].decode("utf-8"))["data"][0]
        self.assertIn("18.935580,72.822632,18.946420,72.846368", query)
        n = len(self.calls)
        extract.run(self.ctx())
        self.assertEqual(len(self.calls), n)  # second run served from the cache
        with open(os.path.join(self.tmp, "ws", "extract", "manifest.json"), encoding="utf-8") as f:
            m = json.load(f)
        self.assertTrue(m["osm"]["cache_hit"])
        self.assertEqual(len(m["osm"]["sha256"]), 64)
        self.assertTrue(os.path.exists(os.path.join(m["dem_dir"], "N18E072.hgt")))

    def test_copernicus_names(self):
        plan = extract.dem_plan({"south": 18.9, "west": 72.8, "north": 18.95, "east": 72.85}, Config().sources, True)
        self.assertEqual(plan[0][0], "Copernicus_DSM_COG_10_N18_00_E072_00_DEM")
        self.assertTrue(plan[0][1].startswith("https://copernicus-dem-30m.s3.amazonaws.com/"))

    def test_geofabrik_url(self):
        ctx = self.ctx()
        ctx.options["source"] = "geofabrik"
        extract.run(ctx)
        self.assertTrue(any(u == "https://download.geofabrik.de/asia/india/western-zone-latest.osm.pbf" for u, _ in self.calls))


class TestCli(unittest.TestCase):
    def test_list_and_errors(self):
        self.assertEqual(cli.main(["list"]), cli.EXIT_OK)
        self.assertEqual(cli.main(["scale", "--region", "nowhere", "--quiet"]), cli.EXIT_CONFIG)
        tmp = tempfile.mkdtemp()
        try:
            self.assertEqual(cli.main(["scale", "--region", "mumbai_slice", "--workspace", tmp, "--quiet"]), cli.EXIT_ERROR)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)


class TestZonesTable(unittest.TestCase):
    def test_zones_match_region_config(self):
        with open(os.path.join(REPO_ROOT, "data", "tables", "zones.json"), encoding="utf-8") as f:
            table = json.load(f)
        region = Config().region("mumbai_slice")
        self.assertEqual({z["id"] for z in table["zones"]}, {z["id"] for z in region["zones"]})
        self.assertEqual({t["id"]: t["zone"] for t in table["turf_blocks"]}, {t["id"]: t["zone"] for t in region["turf_blocks"]})
        launch = {z["id"]: z["turf_blocks_launch"] for z in table["zones"]}
        self.assertEqual(launch, {"terminus_square": 0, "bazaar_lanes": 3, "chawl_blocks": 1, "sea_face": 1, "harbour_docks": 1, "business_strip": 0})
        self.assertEqual(sum(launch.values()), 6)  # D-028
        self.assertEqual(len(region["landmarks"]), 3)
        self.assertTrue(all(s["kind"] in ("spawn_station", "hospital", "job_centre", "place_of_worship") for s in region["safe_zones"]))


if __name__ == "__main__":
    unittest.main()
