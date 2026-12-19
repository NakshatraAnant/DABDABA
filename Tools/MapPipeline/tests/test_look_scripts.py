"""Runs dabdaba_look_setup.py and the maths of dabdaba_look_export.py against a stand-in `unreal` module."""

import importlib
import os
import re
import struct
import sys
import unittest
import zlib
from unittest import mock

from mappipeline.config import REPO_ROOT, load_json
from tests.test_editor_scripts import SCRIPTS, FakeUnreal

LOOK = load_json(os.path.join(REPO_ROOT, "data", "tables", "look.json"))
HLSL_WORDS = set("""float float2 float3 struct return if else frac sin dot floor lerp length max min saturate abs smoothstep step clamp fmod normalize
    Colour Rough Metal Bump Ground Wall Up Low Wet Dab FDab Hash Noise Ring OutRoughness OutMetallic OutBump""".split())


def png(width, height, pixel):
    rows = b"".join(b"\x01" + bytes(v for x in range(width) for v in ((a - b) & 255 for a, b in zip(pixel(x, y), pixel(x - 1, y) if x else (0, 0, 0)))) for y in range(height))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b"")


class LookScripts(unittest.TestCase):
    def setUp(self):
        self.unreal = FakeUnreal()
        for name in ("DirectionalLight", "SkyLight", "SkyAtmosphere", "ExponentialHeightFog", "DabdabaTimeOfDayActor"):
            setattr(self.unreal, name, type(name, (), {}))
        self.sub = self.unreal.get_editor_subsystem.return_value
        self.sub.get_all_level_actors.return_value = []
        self.unreal.EditorAssetLibrary.does_asset_exist.return_value = False
        for p in (mock.patch.dict(sys.modules, {"unreal": self.unreal}), mock.patch.object(sys, "path", [SCRIPTS] + sys.path)):
            p.start()
            self.addCleanup(p.stop)
        self.addCleanup(lambda: [sys.modules.pop(m, None) for m in list(sys.modules) if m.startswith("dabdaba_")])

    def test_setup_builds_every_master_and_surface(self):
        bc = importlib.import_module("dabdaba_editor_common")
        module = importlib.import_module("dabdaba_look_setup")
        with mock.patch.object(bc, "repo_root", return_value=REPO_ROOT):
            module.main()
        made = [c.args[0] for c in self.unreal.AssetToolsHelpers.get_asset_tools().create_asset.call_args_list]
        for row in LOOK["materials"]:
            self.assertIn("M_" + row["id"].capitalize(), made)
            for surface in row["surfaces"]:
                self.assertIn("MI_" + surface, made)
        self.assertTrue({"MPC_Weather", "MPC_Look", "M_FloodWater"} <= set(made))
        self.assertEqual(self.sub.spawn_actor_from_class.call_count, 6)  # Sun, moon, sky, atmosphere, fog and the clock.

    def test_one_camera_for_each_shot_of_the_map(self):
        module = importlib.import_module("dabdaba_look_setup")
        bc = importlib.import_module("dabdaba_editor_common")
        kept = mock.MagicMock(tags=["LookShot.docks_dawn"])
        zone = mock.MagicMock(tags=["Zone.sea_face"])
        zone.get_actor_location.return_value = mock.MagicMock(x=10.0, y=20.0, z=30.0)
        self.sub.get_all_level_actors.return_value = [kept, zone]
        world = mock.MagicMock()
        world.get_outermost.return_value.get_name.return_value = "/Game/Maps/Mumbai/Mumbai_WP"
        with mock.patch.object(bc, "world", return_value=world), mock.patch.object(bc, "spawn") as spawn:
            module.bookmarks(LOOK)
        placed = {c.args[4]: c.args[1] for c in spawn.call_args_list}
        self.assertEqual(len(placed), 8)  # Nine shots are in the city, and one has its camera already.
        self.assertEqual(placed["LookShot.sea_face_sunset"], (10.0, 20.0, 190.0))

    def test_every_name_in_the_shaders_is_an_input(self):
        module = importlib.import_module("dabdaba_look_setup")
        used = []
        with mock.patch.object(module.Graph, "custom", autospec=True, side_effect=lambda g, label, code, inputs, output, extra=(): used.append((label, code, set(inputs))) or mock.MagicMock()):
            for row in LOOK["materials"]:
                module.master(row, mock.MagicMock(), mock.MagicMock())
            module.flood_water(mock.MagicMock(), mock.MagicMock())
        self.assertGreater(len(used), 2 * len(LOOK["materials"]))
        for label, code, inputs in used:
            names = set(re.findall(r"(?<![\w.])([A-Z]\w*)", code))
            declared = set(re.findall(r"\bfloat[23]? (\w+)", code)) | set(re.findall(r"\bfloat2 (\w+);? float2 (\w+)", code) and ["D"])
            self.assertEqual(names - inputs - declared - HLSL_WORDS, set(), label)
            self.assertEqual(code.count("{"), code.count("}"))
            self.assertEqual(code.count("("), code.count(")"))

    def test_collections_match_the_game(self):
        module = importlib.import_module("dabdaba_look_setup")
        with open(os.path.join(REPO_ROOT, "Game", "Source", "Dabdaba", "Look", "DabdabaLookSubsystem.cpp"), encoding="utf-8") as f:
            text = f.read()
        self.assertEqual(set(re.findall(r'SetScalarParameterValue\(TEXT\("(\w+)"', text)), set(module.LOOK_SCALARS))
        self.assertEqual(set(re.findall(r'SetVectorParameterValue\(TEXT\("(\w+)"', text)), set(module.LOOK_VECTORS))
        with open(os.path.join(REPO_ROOT, "Game", "Source", "Dabdaba", "World", "DabdabaWeatherSubsystem.cpp"), encoding="utf-8") as f:
            self.assertEqual(set(re.findall(r'SetScalarParameterValue\(TEXT\("(\w+)"', f.read())), set(module.WEATHER_SCALARS))

    def test_export_maths(self):
        module = importlib.import_module("dabdaba_look_export")
        picture = module.read_png(png(8, 4, lambda x, y: (100 + x, 128, 255 if x < 2 else 0)))
        pixels = module.sample(picture)
        self.assertEqual((len(pixels), pixels[0], pixels[7]), (32, (100, 128, 255), (107, 128, 0)))
        grey = [(128, 128, 128)] * 10
        values = module.material_values(grey, pixels, (1.0, 1.0, 1.0), 1.0)
        self.assertEqual(values["albedo_srgb"], [128, 128])
        self.assertAlmostEqual(values["roughness"][0], 0.502, places=3)
        self.assertEqual((values["metallic_share"], values["metallic_mixed_share"]), (0.25, 0.0))
        # A 2 m square that shows a 1024 texture once has 512 pixels a metre.
        square = [(((0, 0, 0), (200, 0, 0), (200, 200, 0)), ((0, 0), (1, 0), (1, 1)))]
        self.assertAlmostEqual(module.density(square, 1024, 1.0), 512.0, places=3)


if __name__ == "__main__":
    unittest.main()
