"""Runs the Unreal editor scripts against a stand-in `unreal` module and a real export of the fixture.

This proves the scripts read the manifest fields the pipeline writes and issue the expected calls. It cannot prove that the
Unreal API behaves as assumed; docs/manual/WS-B.md lists what to check in the editor.
"""

import importlib
import os
import sys
import types
import unittest
from unittest import mock

from mappipeline.config import REPO_ROOT
from tests.test_stages import PipelineFixture

SCRIPTS = os.path.join(REPO_ROOT, "Game", "Content", "Python")


class FakeUnreal(types.ModuleType):
    def __init__(self):
        super().__init__("unreal")
        self.calls = mock.MagicMock()

    def __getattr__(self, name):
        if name.startswith("__"):
            raise AttributeError(name)
        return getattr(self.calls, name)


class EditorScripts(PipelineFixture):
    def setUp(self):
        self.unreal = FakeUnreal()
        lib = self.unreal.DabdabaEditorLibrary
        lib.get_pipeline_export_dir.return_value = self.ctx.export_dir
        for name in ("import_landscape_from_terrain_json", "build_static_mesh_from_json", "spawn_instanced_mesh_actor", "spawn_prism_volume"):
            getattr(lib, name).return_value = (mock.MagicMock(), "")
        self.unreal.PCGGraph.side_effect = None
        self.unreal.AssetToolsHelpers.get_asset_tools().create_asset.return_value.add_node_of_type.return_value = (mock.MagicMock(), mock.MagicMock())
        self.unreal.SystemLibrary.line_trace_single.return_value = None
        # Spawned actors are told apart by class; get_editor_subsystem returns one shared mock.
        self.sub = self.unreal.get_editor_subsystem.return_value
        self.sub.get_all_data_layers.return_value = []
        patches = [mock.patch.dict(sys.modules, {"unreal": self.unreal}), mock.patch.object(sys, "path", [SCRIPTS] + sys.path),
                   mock.patch.object(sys, "argv", ["script.py", "--region", "mumbai_slice"])]
        for p in patches:
            p.start()
            self.addCleanup(p.stop)
        self.addCleanup(lambda: [sys.modules.pop(m, None) for m in list(sys.modules) if m.startswith("dabdaba_")])

    def load(self, name):
        return importlib.import_module(name)

    def spawned(self, cls):
        return sum(1 for c in self.sub.spawn_actor_from_class.call_args_list if c.args[0] is cls)

    def test_facade_and_wire_maths(self):
        bc = self.load("dabdaba_editor_common")
        run = {"start_cm": [0, 0, 100], "yaw_deg": 90.0, "modules": 2, "module_scale_x": 1.5, "floors": 2, "level_height_cm": 300}
        got = [(c, f, tuple(round(v, 3) for v in p)) for c, f, p in bc.facade_modules(run, 400.0)]
        self.assertEqual(got[0], (0, 0, (0.0, 300.0, 100.0)))
        self.assertEqual(got[-1], (1, 1, (0.0, 900.0, 400.0)))
        pieces = list(bc.wire_segments([0, 0, 800], [1000, 0, 800], 60.0))
        self.assertEqual(len(pieces), 4)
        self.assertAlmostEqual(sum(p[3] for p in pieces), 1000.0, delta=20.0)
        self.assertLess(pieces[0][2], 0.0)  # starts by sagging down

    def test_map_import_reads_the_export(self):
        module = self.load("dabdaba_map_import")
        manifest = self.ws("export/region_manifest.json")
        root = os.path.join(self.tmp, "repo")
        bc = self.load("dabdaba_editor_common")
        geo = importlib.import_module("mappipeline.geo")
        with mock.patch.object(bc, "repo_root", return_value=root), mock.patch.object(module, "pipeline_geo", return_value=geo):
            module.main()
        copied = os.listdir(os.path.join(root, "Game", "Content", "Data", "Roads", "TestSlice"))
        self.assertEqual(sorted(copied), sorted(os.path.basename(n) for n in manifest["road_graph"]))
        self.assertEqual(self.unreal.DabdabaEditorLibrary.spawn_prism_volume.call_count, len(manifest["zones"]) + len(manifest["turf_blocks"]))
        self.assertGreater(self.unreal.DabdabaEditorLibrary.build_static_mesh_from_json.call_count, 1)
        self.assertGreater(self.spawned(self.unreal.PCGVolume), 0)
        self.assertEqual(self.spawned(self.unreal.WaterBodyLake) >= len(manifest["ocean"]), True)

    def test_create_maps(self):
        self.unreal.EditorAssetLibrary.does_asset_exist.return_value = False
        bc = self.load("dabdaba_editor_common")
        module = self.load("dabdaba_create_maps")
        with mock.patch.object(bc, "repo_root", return_value=REPO_ROOT):
            module.main()
        made = {c.args[0]: c.args[1] for c in self.sub.new_level.call_args_list}
        self.assertEqual(made, {"/Game/Maps/Frontend/Frontend": False, "/Game/Maps/Frontend/Transition": False,
                                "/Game/Maps/Test/LagTest": False, "/Game/Maps/Mumbai/Mumbai_WP": True})
        self.assertEqual(self.sub.create_data_layer_instance.call_count, 7)

    def test_history_sites_set_the_contract_properties(self):
        from mappipeline.config import Config
        from mappipeline.history_import import import_history, load_rows
        module = self.load("dabdaba_history_place")
        sites = import_history(Config(), load_rows())["regions"]["mumbai_slice"]
        self.assertTrue(sites)
        for site in sites:
            module.place(site, self.unreal.SiteClass, None)
        actor = self.sub.spawn_actor_from_class.return_value
        names = [c.args[0] for c in actor.set_editor_property.call_args_list]
        for prop in ("PlaceId", "MissionId", "bSafeZone"):
            self.assertEqual(names.count(prop), len(sites))
        module.main()  # the fixture export has no sites: the step still runs and saves

    def test_import_data_reports_row_mismatch(self):
        bc = self.load("dabdaba_editor_common")
        module = self.load("dabdaba_import_data")
        info = mock.MagicMock()
        info.get_editor_property.side_effect = {"table_id": "Zones", "file_name": "Zones.json", "row_struct_path": "/Script/Dabdaba.DabdabaZoneRow"}.get
        self.unreal.DabdabaEditorLibrary.get_content_table_registrations.return_value = [info]
        rows = self.unreal.DataTableFunctionLibrary.get_data_table_row_names
        with mock.patch.object(bc, "repo_root", return_value=REPO_ROOT):
            rows.return_value = ["z"] * 6
            module.main()
            rows.return_value = []
            with self.assertRaises(bc.ImportFailed):
                module.main()


if __name__ == "__main__":
    unittest.main()
