"""The runtime road graph must load in FDabdabaRoadGraphJson: same-file references, metres, Unreal tile numbers."""

import os

from mappipeline import geo, roadgraph
from tests.test_stages import PipelineFixture, load


class TestRoadGraph(PipelineFixture):
    def docs(self):
        folder = os.path.join(self.ctx.export_dir, "roads")
        return {n: load(os.path.join(folder, n)) for n in sorted(os.listdir(folder))}

    def test_split_by_tile(self):
        pieces = roadgraph.split_by_tile([[250.0, -10.0, 0.0], [262.0, -10.0, 12.0]], 256.0)
        self.assertEqual([k for k, _ in pieces], [(0, -1), (1, -1)])
        self.assertAlmostEqual(pieces[0][1][-1][0], 256.0)
        self.assertAlmostEqual(pieces[0][1][-1][2], 6.0)

    def test_files_match_reader(self):
        docs = self.docs()
        self.assertTrue(docs)
        size = self.config.tile_size
        signals = 0
        for name, d in docs.items():
            self.assertEqual(d["schema"], "dabdaba.roadgraph/1")
            self.assertEqual(name, "tile_%d_%d.json" % (d["tile"]["x"], d["tile"]["y"]))
            ids = {s["id"] for s in d["signals"]}
            signals += len(ids)
            self.assertEqual(len({l["id"] for l in d["lanes"]}), len(d["lanes"]))
            for l in d["lanes"]:
                self.assertGreaterEqual(len(l["points"]), 2)
                if "signal_id" in l:
                    self.assertIn(l["signal_id"], ids)
                if ">" not in l["id"]:
                    x, y = (sum(p[i] for p in l["points"][:2]) / 2.0 for i in (0, 1))
                    self.assertEqual(roadgraph.runtime_tile(x, y, size), (d["tile"]["x"], d["tile"]["y"]), l["id"])
            for p in d["footpaths"]:
                self.assertTrue("signal_id" not in p or p["signal_id"] in ids)
        self.assertGreater(signals, 0)

    def test_every_turn_is_reachable_in_its_tile(self):
        for d in self.docs().values():
            ids = {l["id"] for l in d["lanes"]}
            for l in d["lanes"]:
                if l.get("signal_id"):
                    self.assertTrue(set(l["next"]) & ids, l["id"])

    def test_lane_length_is_kept(self):
        nav = self.ws("navigation.json")
        want = sum(geo.polyline_length([p[:2] for p in l["points"]]) for l in nav["lanes"]) / 100.0
        got = sum(geo.polyline_length([p[:2] for p in l["points"]]) for d in self.docs().values() for l in d["lanes"] if ">" not in l["id"])
        self.assertAlmostEqual(got / want, 1.0, places=2)
