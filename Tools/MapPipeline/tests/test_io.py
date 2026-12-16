"""PNG/RAW heightmap encoding, .hgt reading and the deterministic RNG."""

import os
import shutil
import tempfile
import unittest

from mappipeline import dem, png16, rng
from mappipeline.terrain import choose_z_scale, encode_heights
from tests.fixtures import hgt_elevation, write_hgt


class TestPng16(unittest.TestCase):
    def test_round_trip(self):
        vals = [(i * 2654435761) & 0xFFFF for i in range(17 * 9)]
        data = png16.encode_png16(17, 9, vals)
        self.assertEqual(data[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(png16.decode_png16(data), (17, 9, vals))
        self.assertEqual(png16.decode_r16(png16.encode_r16(vals)), vals)
        self.assertEqual(png16.encode_r16([1])[:2], b"\x01\x00")  # little-endian for Unreal RAW

    def test_bad_size(self):
        with self.assertRaises(ValueError):
            png16.encode_png16(2, 2, [1, 2, 3])

    def test_height_encoding(self):
        z = choose_z_scale([[0.0, 120.0, -4.0]])
        self.assertEqual(z, 100.0)
        enc = encode_heights([0.0, 1.0, -4.0], 100.0)
        self.assertEqual(enc[0], 32768)
        self.assertEqual(enc[1], 32768 + 128)
        self.assertEqual(enc[2], 32768 - 512)
        self.assertGreater(choose_z_scale([[400.0]]), 100.0)


class TestHgt(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp()
        cls.path = write_hgt(cls.tmp)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def test_name_and_sampling(self):
        self.assertEqual(dem.hgt_name(18.94, 72.83), "N18E072")
        self.assertEqual(dem.hgt_name(-0.5, -1.2), "S01W002")
        t = dem.HgtTile(self.path)
        self.assertEqual((t.lat0, t.lon0, t.size), (18, 72, 1201))
        self.assertAlmostEqual(t.sample(18.94, 72.9), hgt_elevation(72.9), delta=0.6)
        d = dem.Dem(self.tmp)
        self.assertIsNone(d.sample(20.5, 72.9))

    def test_void_is_skipped(self):
        t = dem.HgtTile(self.path)
        lat = 19.0 - 6.0 / 1200.0  # inside the void rows, void columns 10..19
        lon = 72.0 + 15.0 / 1200.0
        self.assertIsNone(t.sample(lat, lon))
        lon_edge = 72.0 + 9.5 / 1200.0
        self.assertIsNotNone(t.sample(lat, lon_edge))

    def test_tiles_for_bbox(self):
        self.assertEqual(dem.tiles_for_bbox({"south": 18.9, "west": 72.8, "north": 19.1, "east": 73.1}),
                         [(18, 72), (18, 73), (19, 72), (19, 73)])


class TestRng(unittest.TestCase):
    def test_known_values(self):
        # Fixed reference values: the game ports this generator to C++ for per-tile traffic seeds.
        self.assertEqual(rng.fnv1a64(""), 0xCBF29CE484222325)
        self.assertEqual(rng.fnv1a64("a"), 0xAF63DC4C8601EC8C)
        r = rng.SplitMix64(0)
        self.assertEqual(r.next_u64(), 0xE220A8397B1DCDAF)

    def test_deterministic_and_ranges(self):
        a, b = rng.SplitMix64(rng.tile_seed(1001, "T_0_0")), rng.SplitMix64(rng.tile_seed(1001, "T_0_0"))
        self.assertEqual([a.random() for _ in range(50)], [b.random() for _ in range(50)])
        c = rng.SplitMix64(7)
        for _ in range(200):
            v = c.randint(-1, 1)
            self.assertIn(v, (-1, 0, 1))
            self.assertTrue(0.0 <= c.random() < 1.0)
        self.assertNotEqual(rng.tile_seed(1001, "T_0_0"), rng.tile_seed(1001, "T_0_1"))
        self.assertEqual(c.weighted({"only": 1.0}), "only")


if __name__ == "__main__":
    unittest.main()
