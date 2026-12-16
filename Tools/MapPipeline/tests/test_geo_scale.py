"""Projection, scale field, slice area and tile indexing."""

import math
import unittest

from mappipeline import geo
from mappipeline.config import Config
from mappipeline.scale import CityFrame, region_game_bbox
from mappipeline.tile import parse_tile_id, tile_id, tile_index, tile_rect, tiles_for_bbox


class TestProjection(unittest.TestCase):
    def setUp(self):
        self.cfg = Config()
        self.lcc = geo.LambertConformalConic.from_config(self.cfg.pipeline["projection"])

    def test_round_trip_across_india(self):
        for lat, lon in ((8.08, 77.55), (18.94, 72.83), (28.61, 77.21), (34.15, 77.58), (27.1, 93.6), (11.62, 92.72)):
            x, y = self.lcc.forward(lat, lon)
            la, lo = self.lcc.inverse(x, y)
            self.assertAlmostEqual(la, lat, places=8)
            self.assertAlmostEqual(lo, lon, places=8)

    def test_origin_and_false_offsets(self):
        x, y = self.lcc.forward(24.0, 80.0)
        self.assertAlmostEqual(x, 4000000.0, places=3)
        self.assertAlmostEqual(y, 4000000.0, places=3)

    def test_standard_parallels_have_unit_scale(self):
        self.assertAlmostEqual(self.lcc.scale_factor(12.472955), 1.0, places=9)
        self.assertAlmostEqual(self.lcc.scale_factor(35.1728044444), 1.0, places=9)
        self.assertLess(self.lcc.scale_factor(24.0), 1.0)

    def test_local_frame_is_true_metres_and_north_up(self):
        frame = CityFrame(self.cfg.city("mumbai"), self.cfg.pipeline)
        lat0, lon0 = frame.lat0, frame.lon0
        e, n = frame.to_local(lat0 + 0.01, lon0)
        self.assertAlmostEqual(e, 0.0, delta=0.05)  # due north stays on the y axis after convergence correction
        self.assertAlmostEqual(n, 1106.91, delta=0.5)  # WGS 84 meridian arc at 18.9 N: 110,691 m per degree
        e, n = frame.to_local(lat0, lon0 + 0.01)
        self.assertAlmostEqual(e, 1053.29, delta=0.5)  # parallel arc: 105,329 m per degree


class TestScaleField(unittest.TestCase):
    def setUp(self):
        cfg = Config()
        self.frame = CityFrame(cfg.city("mumbai"), cfg.pipeline)

    def test_city_core_is_one_to_two(self):
        f = self.frame
        self.assertAlmostEqual(f.g(1000.0), 500.0, places=9)
        self.assertAlmostEqual(f.g(f.r_in), f.r_in / 2.0, places=6)

    def test_highways_are_one_to_twenty(self):
        f = self.frame
        self.assertAlmostEqual(f.g(f.r_out + 20000.0) - f.g(f.r_out), 1000.0, places=6)

    def test_continuity_and_monotonic(self):
        f = self.frame
        prev = -1.0
        r = 0.0
        while r < f.r_out + 50000.0:
            g = f.g(r)
            self.assertGreater(g, prev)
            prev = g
            r += 137.0
        for edge in (f.r_in, f.r_out):
            eps = 1e-3
            self.assertAlmostEqual(f.g(edge - eps), f.g(edge + eps), places=2)
            # derivative (inverse scale) is continuous too
            self.assertAlmostEqual(f.inverse_scale(edge - eps), f.inverse_scale(edge + eps), places=6)
            num = (f.g(edge + 1.0) - f.g(edge - 1.0)) / 2.0
            self.assertAlmostEqual(num, f.inverse_scale(edge), places=4)

    def test_inverse(self):
        f = self.frame
        for r in (0.0, 10.0, 35999.0, 36001.0, 45000.0, 59999.0, 60000.0, 120000.0):
            self.assertAlmostEqual(f.g_inv(f.g(r)), r, delta=1e-5)

    def test_full_round_trip(self):
        f = self.frame
        for lat, lon in ((18.94, 72.83), (19.2, 72.97), (19.5, 73.2), (18.52, 73.85)):
            x, y = f.to_game(lat, lon)
            la, lo = f.to_geo(x, y)
            self.assertAlmostEqual(la, lat, places=7)
            self.assertAlmostEqual(lo, lon, places=7)

    def test_bearings_kept(self):
        f = self.frame
        e, n = f.to_local(19.5, 73.2)
        x, y = f.to_game(19.5, 73.2)
        self.assertAlmostEqual(math.atan2(n, e), math.atan2(y, x), places=9)


class TestLaunchSlice(unittest.TestCase):
    def test_slice_is_three_km2_real_and_075_game(self):
        cfg = Config()
        region = cfg.region("mumbai_slice")
        frame = CityFrame(cfg.city("mumbai"), cfg.pipeline)
        ring = region_game_bbox(frame, region)
        game_km2 = abs(geo.signed_area(ring)) / 1e6
        self.assertAlmostEqual(game_km2, 0.75, delta=0.75 * 0.02)
        b = region["bbox"]
        real = [frame.to_local(lat, lon) for lon, lat in ((b["west"], b["south"]), (b["east"], b["south"]), (b["east"], b["north"]), (b["west"], b["north"]))]
        self.assertAlmostEqual(abs(geo.signed_area(real)) / 1e6, 3.0, delta=3.0 * 0.02)
        self.assertEqual(region["expected_game_area_km2"], 0.75)

    def test_terminus_inside_terminus_zone(self):
        from mappipeline.tile import zone_at, zone_polygons

        cfg = Config()
        region = cfg.region("mumbai_slice")
        frame = CityFrame(cfg.city("mumbai"), cfg.pipeline)
        zones = zone_polygons(frame, region)
        self.assertEqual(zone_at(frame.to_game(18.9400, 72.8355), zones), "terminus_square")
        # zones tile the slice without overlap: total zone area = slice area
        total = sum(abs(geo.signed_area(r)) for _, r in zones)
        self.assertAlmostEqual(total / abs(geo.signed_area(region_game_bbox(frame, region))), 1.0, delta=0.01)

    def test_launch_tiles(self):
        cfg = Config()
        region = cfg.region("mumbai_slice")
        frame = CityFrame(cfg.city("mumbai"), cfg.pipeline)
        tiles = tiles_for_bbox(region_game_bbox(frame, region), 256.0)
        self.assertEqual(len(tiles), 15)  # 1250 m x 600 m game -> 5 x 3 tiles of 256 m
        self.assertEqual(len({t["id"] for t in tiles}), 15)
        self.assertEqual(sorted({t["grid_y"] for t in tiles}), [0, 1, 2])
        self.assertEqual(sorted({t["ix"] for t in tiles}), [0, 1, 2, 3, 4])
        self.assertEqual(sorted({t["iy"] for t in tiles}), [0, 1, 2])


class TestTileIndex(unittest.TestCase):
    def test_index_and_ids(self):
        self.assertEqual(tile_index(0.0, 0.0, 256.0), (0, 0))
        self.assertEqual(tile_index(255.999, 255.999, 256.0), (0, 0))
        self.assertEqual(tile_index(256.0, -0.001, 256.0), (1, -1))
        self.assertEqual(tile_index(-256.0, -256.001, 256.0), (-1, -2))
        self.assertEqual(tile_id(-1, 2), "T_-1_2")
        self.assertEqual(parse_tile_id("T_-1_2"), (-1, 2))
        self.assertEqual(tile_rect(-1, 2, 256.0), (-256.0, 512.0, 0.0, 768.0))


class TestGeometry(unittest.TestCase):
    def test_clip_polyline(self):
        pieces = geo.clip_polyline_rect([(-10, 5), (20, 5), (20, 30), (5, 30), (5, 5)], (0, 0, 10, 10))
        self.assertEqual(len(pieces), 2)
        self.assertAlmostEqual(geo.polyline_length(pieces[0]), 10.0)

    def test_clip_polygon(self):
        out = geo.clip_polygon_rect([(-5, -5), (5, -5), (5, 5), (-5, 5)], (0, 0, 10, 10))
        self.assertAlmostEqual(abs(geo.signed_area(out)), 25.0)

    def test_triangulate_concave_area(self):
        ring = [(0, 0), (10, 0), (10, 10), (5, 4), (0, 10)]
        poly, tris = geo.triangulate(ring)
        area = sum(abs(geo.signed_area([poly[a], poly[b], poly[c]])) for a, b, c in tris)
        self.assertAlmostEqual(area, abs(geo.signed_area(ring)))

    def test_bridge_holes_area(self):
        outer = [(0, 0), (10, 0), (10, 10), (0, 10)]
        hole = [(3, 3), (7, 3), (7, 7), (3, 7)]
        merged = geo.bridge_holes(outer, [hole])
        poly, tris = geo.triangulate(merged)
        area = sum(abs(geo.signed_area([poly[a], poly[b], poly[c]])) for a, b, c in tris)
        self.assertAlmostEqual(area, 100.0 - 16.0, places=6)

    def test_simple_polygon_and_hull(self):
        self.assertTrue(geo.is_simple_polygon([(0, 0), (4, 0), (4, 4), (0, 4)]))
        self.assertFalse(geo.is_simple_polygon([(0, 0), (4, 4), (4, 0), (0, 4)]))
        self.assertEqual(len(geo.convex_hull([(0, 0), (4, 0), (4, 4), (0, 4), (2, 2)])), 4)

    def test_offset_and_resample(self):
        off = geo.offset_polyline([(0, 0), (10, 0)], 2.0)
        self.assertEqual(off, [(0, 2.0), (10, 2.0)])
        pts = geo.resample([(0, 0), (10, 0)], 2.5)
        self.assertEqual(len(pts), 5)
        self.assertAlmostEqual(geo.polyline_length(geo.trim_polyline([(0, 0), (10, 0), (10, 10)], 2, 3)), 15.0)

    def test_douglas_peucker_keeps_marked(self):
        pts = [(0, 0), (1, 0.01), (2, 0), (3, 0.01), (4, 0)]
        self.assertEqual(len(geo.douglas_peucker(pts, 0.1)), 2)
        self.assertEqual(len(geo.douglas_peucker(pts, 0.1, {2})), 3)


if __name__ == "__main__":
    unittest.main()
