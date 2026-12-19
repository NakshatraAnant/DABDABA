"""Helpers shared by the editor import scripts. Run inside the Unreal Editor (Tools > Dabdaba, or -run=DabdabaImportMap)."""

import argparse
import json
import math
import os
import sys

import unreal

GENERATED_TAG = "DabdabaGenerated"
ZONE_LAYER_DIR = "/Game/Maps/Mumbai/DataLayers"


class ImportFailed(RuntimeError):
    """Raised when a step cannot finish; the commandlet turns it into exit code 1."""


def parse_args(argv=None):
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument("--region", default="mumbai_slice")
    parser.add_argument("--headless", action="store_true")
    args, _ = parser.parse_known_args(sys.argv[1:] if argv is None else argv)
    return args


def log(message):
    unreal.log("Dabdaba: " + message)


def warn(message):
    unreal.log_warning("Dabdaba: " + message)


def repo_root():
    project = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
    return os.path.normpath(os.path.join(project, ".."))


def read_json(path):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def region_config(region):
    path = os.path.join(repo_root(), "Tools", "MapPipeline", "config", "regions", region + ".json")
    if not os.path.exists(path):
        raise ImportFailed("unknown region '%s' (%s)" % (region, path))
    return read_json(path)


def export_dir(region):
    path = unreal.DabdabaEditorLibrary.get_pipeline_export_dir(region)
    if not os.path.exists(os.path.join(path, "region_manifest.json")):
        raise ImportFailed("no export in %s. Run: python -m mappipeline all --region %s" % (path, region))
    return path


def asset_exists(path):
    return bool(path) and unreal.EditorAssetLibrary.does_asset_exist(path)


def levels():
    return unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)


def actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def save_all():
    if not unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True):
        raise ImportFailed("could not save every changed package (is a file read-only or open elsewhere?)")


def load_map(path):
    if not asset_exists(path):
        raise ImportFailed("%s does not exist. Run dabdaba_create_maps.py first." % path)
    if not levels().load_level(path):
        raise ImportFailed("could not load " + path)


def load_partition_actors():
    """A World Partition map opens with its actors unloaded; load them so earlier imports can be found and replaced."""
    library = unreal.WorldPartitionBlueprintLibrary
    result = library.get_actor_descs()
    descs = result[-1] if isinstance(result, tuple) else result
    guids = [d.guid for d in (descs or [])]
    if guids:
        library.load_actors(guids)


def step_tag(step):
    return GENERATED_TAG + "." + step


def clear_generated(step):
    """Removes what an earlier run of this step placed. Actors placed by hand carry no tag and are never touched."""
    tag = step_tag(step)
    old = [a for a in actors().get_all_level_actors() if tag in [str(t) for t in a.tags]]
    if old:
        actors().destroy_actors(old)
    return len(old)


def vec(p):
    return unreal.Vector(float(p[0]), float(p[1]), float(p[2]) if len(p) > 2 else 0.0)


def yaw(degrees):
    return unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(degrees))


def mark(actor, step, label, folder, tags=(), layer=None):
    """Label, folder, generated tag and zone data layer for an actor a script placed."""
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    actor.set_editor_property("tags", [unreal.Name(t) for t in [step_tag(step)] + list(tags)])
    if layer:
        unreal.get_editor_subsystem(unreal.DataLayerEditorSubsystem).add_actor_to_data_layer(actor, layer)
    return actor


def spawn(cls, location, rotation, step, label, folder, tags=(), layer=None):
    actor = actors().spawn_actor_from_class(cls, vec(location), yaw(rotation))
    if not actor:
        raise ImportFailed("could not spawn " + label)
    return mark(actor, step, label, folder, tags, layer)


def zone_data_layers(names):
    """Finds or creates one data layer per zone. They are Editor layers: zones are for authoring, and World Partition
    streams by distance, so no zone can be left switched off in the running game."""
    subsystem = unreal.get_editor_subsystem(unreal.DataLayerEditorSubsystem)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    existing = {}
    for instance in subsystem.get_all_data_layers():
        asset = instance.get_asset()
        if asset:
            existing[str(asset.get_name())] = instance
    out = {}
    for name in names:
        if name in existing:
            out[name] = existing[name]
            continue
        path = "%s/%s" % (ZONE_LAYER_DIR, name)
        asset = unreal.load_asset(path) if asset_exists(path) else tools.create_asset(name, ZONE_LAYER_DIR, unreal.DataLayerAsset, unreal.DataLayerFactory())
        asset.set_editor_property("data_layer_type", unreal.DataLayerType.EDITOR)
        params = unreal.DataLayerCreationParameters()
        params.set_editor_property("data_layer_asset", asset)
        instance = subsystem.create_data_layer_instance(params)
        if not instance:
            raise ImportFailed("could not create data layer " + name)
        out[name] = instance
    return out


# Plain maths, tested outside the editor by Tools/MapPipeline/tests/test_editor_scripts.py.

def facade_modules(run, module_width_cm):
    """Positions along one facade run: yields (column, floor, (x, y, z))."""
    a = math.radians(run["yaw_deg"])
    step = module_width_cm * run["module_scale_x"]
    for column in range(run["modules"]):
        d = (column + 0.5) * step
        for floor in range(int(run["floors"])):
            yield column, floor, (run["start_cm"][0] + math.cos(a) * d, run["start_cm"][1] + math.sin(a) * d,
                                  run["start_cm"][2] + floor * run["level_height_cm"])


def wire_segments(start, end, sag_cm, pieces=4):
    """Straight pieces approximating a hanging wire: yields (middle, yaw, pitch, length) per piece."""
    def point(t):
        x, y, z = (start[i] + (end[i] - start[i]) * t for i in range(3))
        return x, y, z - 4.0 * sag_cm * t * (1.0 - t)
    points = [point(k / float(pieces)) for k in range(pieces + 1)]
    for p, q in zip(points, points[1:]):
        dx, dy, dz = (q[i] - p[i] for i in range(3))
        flat = math.hypot(dx, dy)
        length = math.hypot(flat, dz)
        if length > 1e-3:
            yield ([(p[i] + q[i]) / 2.0 for i in range(3)], math.degrees(math.atan2(dy, dx)), math.degrees(math.atan2(dz, flat)), length)


def bounds_2d(points):
    xs, ys = [p[0] for p in points], [p[1] for p in points]
    return min(xs), min(ys), max(xs), max(ys)
