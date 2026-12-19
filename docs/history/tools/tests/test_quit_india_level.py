"""Checks the Quit India placement plan against the mission data, and runs the editor script on a stand-in editor."""

import copy
import json
import math
import os
import sys
import types
import unittest
from unittest import mock

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", ".."))
sys.path[:0] = [os.path.join(ROOT, "Game", "Content", "Python"), os.path.join(ROOT, "Tools", "MapPipeline")]

import history_mission_quit_india as qi
from mappipeline import export, scale


def read(*parts):
    with open(os.path.join(ROOT, *parts), encoding="utf-8") as f:
        return json.load(f)


class FakeUnreal(types.ModuleType):
    def __init__(self):
        super().__init__("unreal")
        self.calls = mock.MagicMock()
        # isinstance() needs a real class.
        self.DirectionalLight = type("DirectionalLight", (), {})

    def __getattr__(self, name):
        if name.startswith("__"):
            raise AttributeError(name)
        return getattr(self.calls, name)


class QuitIndiaLevel(unittest.TestCase):
    def setUp(self):
        self.plan = read("docs", "history", "quit_india_level.json")
        self.region = read("docs", "history", "quit_india_region.json")
        self.mission = next(m for m in read("data", "tables", "history_missions.json")["missions"] if m["id"] == self.plan["mission_id"])
        config = read("Tools", "MapPipeline", "config", "pipeline.json")
        self.frame = scale.CityFrame(next(c for c in config["cities"] if c["id"] == self.region["city"]), config)

    def items(self):
        p = self.plan
        return p["points"] + [p["transmitter"]] + p["police_checks"] + p["vans"] + p["people"] + p["today"]["points"] + [p["today"]["heritage_site"], p["today"]["memorial"]]

    def test_plan_covers_the_mission(self):
        self.assertEqual(qi.check_plan(self.plan, self.mission), [])

    def test_missing_points_are_reported(self):
        plan = copy.deepcopy(self.plan)
        plan["points"] = [p for p in plan["points"] if p["id"] not in ("npc_madhav", "pt_station_2", "pt_part_coil")]
        plan["people"] = [g for g in plan["people"] if g["id"] != "courier"]
        text = " ".join(qi.check_plan(plan, self.mission))
        for part in ("npc_madhav", "pt_station_2", "item_radio_part", "nobody to escort", "cp4_new_station"):
            self.assertIn(part, text)

    def test_positions_match_the_pipeline_export(self):
        item = {"anchor": "maidan"}
        lat, lon = self.plan["anchors"]["maidan"]["at"]
        self.assertEqual(list(qi.location_cm(self.plan, self.frame, item)), export.ue_ring([self.frame.to_game(lat, lon)])[0])
        x, y = qi.location_cm(self.plan, self.frame, item)
        east_north = qi.location_cm(self.plan, self.frame, {"anchor": "maidan", "offset_m": [10, 20]})
        self.assertAlmostEqual(east_north[0] - x, 1000, delta=0.2)
        self.assertAlmostEqual(east_north[1] - y, -2000, delta=0.2)

    def test_everything_is_inside_the_region(self):
        b = self.region["bbox"]
        self.assertEqual(self.region["map"], self.plan["map"])
        self.assertEqual(self.region["id"], self.plan["region"])
        for item in self.items():
            x, y = qi.location_cm(self.plan, self.frame, item)
            lat, lon = self.frame.to_geo(x / 100.0, -y / 100.0)
            self.assertTrue(b["south"] < lat < b["north"] and b["west"] < lon < b["east"], item)

    def test_crowds_spread_out(self):
        at = qi.spread((0.0, 0.0), 40, 14)
        self.assertTrue(all(math.hypot(*p) <= 1400.1 for p in at))
        self.assertTrue(all(math.dist(a, b) > 100 for i, a in enumerate(at) for b in at[:i]))
        self.assertEqual(qi.spread((5.0, 6.0), 1, 0), [(5.0, 6.0)])

    def test_people_carry_protective_tags(self):
        people = qi.people_plan(self.plan, self.frame)
        self.assertEqual(sum("Dabdaba.History.Civilian" in p["tags"] for p in people), 62)
        self.assertEqual([p["label"] for p in people if "o10_escort_recording" in p["tags"]], ["courier_00"])
        self.assertFalse(any("Dabdaba.History.Enemy" in p["tags"] for p in people))

    def test_modern_actors_are_removed(self):
        rule = self.plan["remove_from_import"]
        self.assertTrue(qi.should_remove(["DabdabaProp", "Prop.bench"], rule))
        self.assertTrue(qi.should_remove(["X", "Brand.chai"], rule))
        self.assertFalse(qi.should_remove(["DabdabaSafeZone", "DabdabaSafeZoneWorship"], rule))

    def test_script_runs_end_to_end(self):
        unreal = FakeUnreal()
        unreal.Paths.convert_relative_path_to_full.return_value = os.path.join(ROOT, "Game")
        unreal.SystemLibrary.line_trace_single.return_value = None
        unreal.EditorAssetLibrary.does_asset_exist.side_effect = lambda path: path.startswith("/Game/Maps")
        unreal.load_class.side_effect = lambda _outer, path: path
        sub = unreal.get_editor_subsystem.return_value
        sub.get_all_level_actors.return_value = []
        unreal.WorldPartitionBlueprintLibrary.get_actor_descs.return_value = []
        with mock.patch.dict(sys.modules, {"unreal": unreal}):
            self.addCleanup(sys.modules.pop, "dabdaba_editor_common", None)
            import dabdaba_editor_common as bc
            with mock.patch.object(bc, "region_config", return_value=self.region):
                qi.main()
        spawned = [c.args[0] for c in sub.spawn_actor_from_class.call_args_list]
        points = len(self.plan["points"]) + len(self.plan["today"]["points"])
        self.assertEqual(spawned.count("/Script/Dabdaba.DabdabaHistoryMissionPoint"), points)
        self.assertEqual(spawned.count("/Script/Dabdaba.DabdabaHistoryDetectionVan"), 3)
        self.assertEqual(spawned.count("/Script/Dabdaba.DabdabaHistoryPoliceCheck"), 3)
        self.assertEqual(spawned.count("/Script/Dabdaba.DabdabaHeritageSite"), 1)
        self.assertEqual([c.args[0] for c in sub.load_level.call_args_list], [self.plan["map"], self.plan["today_map"]])


class MissionTemplate(unittest.TestCase):
    def test_template_has_every_field_of_a_real_mission(self):
        template = read("docs", "history", "mission_template.json")
        missions = read("data", "tables", "history_missions.json")["missions"]
        wanted = set(missions[0]) - {"mechanics"}
        self.assertEqual(wanted - set(template), set())
        self.assertEqual(template["status"], "outline")
        self.assertTrue(template["outcome_locked"])
        self.assertEqual([o.get("final", False) for o in template["objectives"]], [False, True])


if __name__ == "__main__":
    unittest.main()
