"""The boundary guard fails the run if a national or state boundary could be exported (CLAUDE.md)."""

import json
import os
import shutil
import tempfile
import unittest

from mappipeline import cli
from mappipeline.boundary_guard import BoundaryGuardError, check_export_dir, check_features
from mappipeline.config import Config
from mappipeline.scale import CityFrame


class TestBoundaryGuard(unittest.TestCase):
    def setUp(self):
        self.config = Config()
        self.guard = self.config.guard
        self.frame = CityFrame(self.config.city("mumbai"), self.config.pipeline)
        self.tmp = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def feature(self, tags, layer="landuse", coords=None):
        return {"id": "w1", "layer": layer, "geom": "line", "tags": tags, "coords": coords or [[72.83, 18.94], [72.831, 18.941]]}

    def test_ok_feature_passes(self):
        self.assertTrue(check_features([self.feature({"landuse": "residential"})], self.guard, self.frame))

    def test_admin_levels_2_and_4_fail(self):
        for level in ("2", "4"):
            with self.assertRaises(BoundaryGuardError):
                check_features([self.feature({"boundary": "administrative", "admin_level": level})], self.guard, self.frame)

    def test_other_boundaries_fail(self):
        for tags in ({"boundary": "disputed"}, {"border_type": "nation"}, {"place": "country"}, {"boundary": "maritime"}):
            with self.assertRaises(BoundaryGuardError):
                check_features([self.feature(tags)], self.guard, self.frame)

    def test_unknown_layer_fails(self):
        with self.assertRaises(BoundaryGuardError):
            check_features([self.feature({}, layer="country_outline")], self.guard, self.frame)

    def test_national_outline_geometry_fails(self):
        outline = [[68.1, 23.6], [77.0, 35.5], [97.4, 28.2], [80.3, 8.1], [68.1, 23.6]]
        with self.assertRaises(BoundaryGuardError):
            check_features([self.feature({"natural": "coastline"}, layer="coastline", coords=outline)], self.guard, self.frame)

    def write(self, rel, data):
        path = os.path.join(self.tmp, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as f:
            json.dump(data, f)

    def test_export_tree(self):
        self.write("tiles/T_0_0.json", {"tile": "T_0_0", "areas": [{"id": "a", "layer": "park", "polygon": [[0, 0], [1000, 0], [1000, -1000]]}]})
        self.assertTrue(check_export_dir(self.tmp, self.guard, self.frame))
        self.write("tiles/T_0_1.json", {"areas": [{"id": "b", "layer": "landuse", "tags": {"boundary": "administrative", "admin_level": "4"}}]})
        with self.assertRaises(BoundaryGuardError):
            check_export_dir(self.tmp, self.guard, self.frame)

    def test_export_file_name_and_extent(self):
        self.write("state_outline.json", {"x": 1})
        with self.assertRaises(BoundaryGuardError):
            check_export_dir(self.tmp, self.guard, self.frame)
        os.remove(os.path.join(self.tmp, "state_outline.json"))
        huge = [[0, 0], [5000000, 0], [5000000, -5000000]]  # 50 km of game space
        self.write("tiles/T_9_9.json", {"water": [{"kind": "ocean", "outline": huge}]})
        with self.assertRaises(BoundaryGuardError):
            check_export_dir(self.tmp, self.guard, self.frame)

    def test_cli_exit_code(self):
        self.write("export/tiles/T_0_0.json", {"areas": [{"tags": {"admin_level": "2"}}]})
        code = cli.main(["guard", "--region", "mumbai_slice", "--workspace", self.tmp, "--quiet"])
        self.assertEqual(code, cli.EXIT_GUARD)


if __name__ == "__main__":
    unittest.main()
