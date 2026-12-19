"""Imports a map pipeline export into the region's World Partition map: landscape, roads, buildings, water, props, PCG
volumes, landmarks, zone and safe-zone volumes, attribution strings and the runtime road graph.

Running it again replaces everything it placed before (actors tagged DabdabaGenerated.map) and nothing else. Art that does
not exist yet is skipped and listed in one warning; the extruded building shells and roads always import.
"""

import os
import shutil
import sys

import unreal

import dabdaba_editor_common as bc

STEP = "map"
GENERATED = "/Game/Maps/Mumbai/Generated"
CYLINDER = "/Engine/BasicShapes/Cylinder.Cylinder"
SAFE_KINDS = {"spawn_station": "SPAWN_STATION", "hospital": "HOSPITAL", "place_of_worship": "PLACE_OF_WORSHIP", "job_centre": "JOB_CENTRE"}


class Importer:
    def __init__(self, folder, manifest):
        self.folder = folder
        self.manifest = manifest
        self.world = bc.world()
        self.layers = bc.zone_data_layers(manifest["data_layers"])
        self.missing = {}
        self.lib = unreal.DabdabaEditorLibrary

    def path(self, *parts):
        return os.path.join(self.folder, *parts)

    def has_art(self, path):
        if path and (path.startswith("/Engine/") or bc.asset_exists(path)):
            return True
        self.missing[path or "(no path)"] = self.missing.get(path or "(no path)", 0) + 1
        return False

    # Terrain and water

    def landscape(self):
        actor, error = self.lib.import_landscape_from_terrain_json(self.world, self.path(*self.manifest["terrain"].split("/")),
                                                                   self.manifest["materials"]["landscape"])
        if not actor:
            raise bc.ImportFailed("landscape: " + error)
        actor.set_editor_property("tags", [unreal.Name(bc.step_tag(STEP)), unreal.Name("DabdabaLandscape")])

    def water_body(self, cls, body, points, closed, layer):
        z = points[0][2]
        actor = bc.spawn(cls, (points[0][0], points[0][1], z), 0.0, STEP, "Water_" + body["id"], "Generated/Water", ("DabdabaWater",), layer)
        spline = actor.get_component_by_class(unreal.WaterSplineComponent)
        spline.clear_spline_points(False)
        for p in points:
            spline.add_spline_point(bc.vec(p), unreal.SplineCoordinateSpace.WORLD, False)
        for k in range(len(points)):
            spline.set_spline_point_type(k, unreal.SplinePointType.LINEAR if closed else unreal.SplinePointType.CURVE, False)
        spline.set_closed_loop(closed, False)
        spline.update_spline()
        component = actor.get_component_by_class(unreal.WaterBodyComponent)
        # The terrain stage has already carved beds into the heightmap.
        component.set_editor_property("affects_landscape", False)

    def water(self, body, layer=None):
        if body["kind"] == "river":
            self.water_body(unreal.WaterBodyRiver, body, body["spline"], False, layer)
        else:
            # The sea is a closed outline around water. WaterBodyOcean expects the shore around land, so the sea is a lake body.
            self.water_body(unreal.WaterBodyLake, body, body["outline"], True, layer)

    def water_zone(self):
        x0, y0, x1, y1 = bc.bounds_2d(self.manifest["bbox_cm"])
        zone = bc.spawn(unreal.WaterZone, ((x0 + x1) / 2, (y0 + y1) / 2, 0), 0.0, STEP, "WaterZone", "Generated/Water")
        zone.set_zone_extent(unreal.Vector2D(x1 - x0 + 50000.0, y1 - y0 + 50000.0))

    # Tiles

    def tile_mesh(self, tile, kind, tag, layer):
        rel = tile["meshes"].get(kind)
        if not rel:
            return
        asset = "%s/Meshes/SM_%s_%s" % (GENERATED, tile["tile"].replace("-", "m"), kind.capitalize())
        mesh, error = self.lib.build_static_mesh_from_json(self.path(*rel.split("/")), asset, self.manifest["materials"]["sections"],
                                                           self.manifest["materials"]["fallback"])
        if not mesh:
            raise bc.ImportFailed("%s %s: %s" % (tile["tile"], kind, error))
        # Vertices are already in world space, so the actor sits at the origin.
        actor = bc.spawn(unreal.StaticMeshActor, (0, 0, 0), 0.0, STEP, "%s_%s" % (tile["tile"], kind), "Generated/" + kind.capitalize(), (tag,), layer)
        actor.static_mesh_component.set_static_mesh(mesh)

    def instances(self, label, mesh, transforms, folder, tags, layer):
        if not transforms:
            return
        actor, error = self.lib.spawn_instanced_mesh_actor(self.world, label, mesh, transforms, folder)
        if not actor:
            raise bc.ImportFailed("%s: %s" % (label, error))
        bc.mark(actor, STEP, label, folder, tags, layer)

    def facades(self, tile, layer):
        by_mesh = {}
        for building in tile["buildings"]:
            kit = self.manifest["kits"][building["kit"]]
            width = kit["module_width_m"] * 100.0
            for run in building["runs"]:
                for column, floor, at in bc.facade_modules(run, width):
                    part = "ground" if floor == 0 else ("corner" if run["corner"] and column == 0 and kit.get("corner") else "upper")
                    by_mesh.setdefault(kit[part], []).append(
                        unreal.Transform(location=bc.vec(at), rotation=bc.yaw(run["yaw_deg"]), scale=unreal.Vector(run["module_scale_x"], 1.0, 1.0)))
        for mesh, transforms in sorted(by_mesh.items()):
            if self.has_art(mesh):
                self.instances("%s_%s" % (tile["tile"], mesh.rsplit("/", 1)[-1]), mesh, transforms, "Generated/Facades", ("DabdabaBuilding",), layer)

    def props(self, tile, layer):
        by_mesh = {}
        for item in tile["props"]:
            by_mesh.setdefault((item["type"], item["mesh"], item.get("brand_id") or item.get("sign_id", ""), item.get("detail", 0)), []).append(
                unreal.Transform(location=bc.vec(item["location_cm"]), rotation=bc.yaw(item["yaw_deg"]), scale=unreal.Vector(1, 1, 1)))
        for (kind, mesh, brand, detail), transforms in sorted(by_mesh.items(), key=lambda kv: kv[0]):
            if self.has_art(mesh):
                # Hoardings and signboards are grouped by what they say, so the material can be set once on the actor.
                # UDabdabaLookSubsystem hides Clutter.2 and Clutter.3 on weaker phones.
                tags = ["DabdabaProp", "Prop." + kind] + (["Brand." + brand] if brand else []) + (["Clutter.%d" % detail] if detail else [])
                self.instances("_".join(p for p in (tile["tile"], kind, brand) if p), mesh, transforms, "Generated/Props", tags, layer)
        wires = {}
        for wire in tile["wires"]:
            for middle, yaw, pitch, length in bc.wire_segments(wire["from_cm"], wire["to_cm"], wire["sag_cm"]):
                # The engine cylinder is 100 cm along Z; pitch it onto the wire direction. Wires are 3 cm thick to survive 720p.
                rotation = unreal.Rotator(roll=0.0, pitch=pitch - 90.0, yaw=yaw)
                wires.setdefault(wire.get("detail", 0), []).append(unreal.Transform(location=bc.vec(middle), rotation=rotation, scale=unreal.Vector(0.03, 0.03, length / 100.0)))
        for detail, pieces in sorted(wires.items()):
            tags = ["DabdabaProp", "Prop.wire"] + (["Clutter.%d" % detail] if detail else [])
            self.instances("%s_wires%s" % (tile["tile"], detail or ""), CYLINDER, pieces, "Generated/Props", tags, layer)

    def pcg(self, tile, graphs, layer):
        for v in tile["pcg_volumes"]:
            actor = bc.spawn(unreal.PCGVolume, v["center_cm"], 0.0, STEP, "PCG_%s_%s" % (v["rule"], tile["tile"]), "Generated/PCG", ("DabdabaPCG", "Clutter.%d" % v["detail"]), layer)
            # A new volume's brush is a 200 cm cube.
            actor.set_actor_scale3d(unreal.Vector(*(e / 100.0 for e in v["extent_cm"])))
            component = actor.get_component_by_class(unreal.PCGComponent)
            component.set_editor_property("seed", v["seed"])
            component.set_graph(graphs[v["rule"]])

    # Region-wide content

    def pcg_graph(self, rule):
        """Landscape sampler -> random yaw and scale -> minus tagged actors -> weighted mesh spawner, saved as the rule's asset."""
        folder, name = rule["asset"].rsplit("/", 1)
        if bc.asset_exists(rule["asset"]):
            return unreal.load_asset(rule["asset"])  # Designers may have tuned it: never overwrite.
        graph = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.PCGGraph, unreal.PCGGraphFactory())

        def node(cls):
            return graph.add_node_of_type(cls)

        land, _ = node(unreal.PCGGetLandscapeSettings)
        sampler, settings = node(unreal.PCGSurfaceSamplerSettings)
        settings.set_editor_property("points_per_squared_meter", rule["points_per_m2"])
        extent = rule["point_extents_m"] * 100.0
        settings.set_editor_property("point_extents", unreal.Vector(extent, extent, extent))
        settings.set_editor_property("seed", rule["seed_offset"])
        transform, settings = node(unreal.PCGTransformPointsSettings)
        low = min(s["scale"][0] for s in rule["spawn"])
        high = max(s["scale"][1] for s in rule["spawn"])
        settings.set_editor_property("scale_min", unreal.Vector(low, low, low))
        settings.set_editor_property("scale_max", unreal.Vector(high, high, high))
        settings.set_editor_property("uniform_scale", True)
        if any(s["random_yaw"] for s in rule["spawn"]):
            settings.set_editor_property("rotation_min", bc.yaw(0.0))
            settings.set_editor_property("rotation_max", bc.yaw(360.0))
        difference, _ = node(unreal.PCGDifferenceSettings)
        spawner, settings = node(unreal.PCGStaticMeshSpawnerSettings)
        settings.set_mesh_selector_type(unreal.PCGMeshSelectorWeighted)
        entries = []
        for item in rule["spawn"]:
            if self.has_art(item["mesh"]):
                entry = unreal.PCGMeshSelectorWeightedEntry()
                descriptor = entry.get_editor_property("descriptor")
                descriptor.set_editor_property("static_mesh", unreal.load_asset(item["mesh"]))
                entry.set_editor_property("descriptor", descriptor)
                entry.set_editor_property("weight", item["weight"])
                entries.append(entry)
        settings.get_editor_property("mesh_selector_parameters").set_editor_property("mesh_entries", entries)

        graph.add_edge(land, "Out", sampler, "Surface")
        graph.add_edge(sampler, "Out", transform, "In")
        graph.add_edge(transform, "Out", difference, "Source")
        for tag in rule["exclude_actor_tags"]:
            blockers, settings = node(unreal.PCGDataFromActorSettings)
            selector = settings.get_editor_property("actor_selector")
            selector.set_editor_property("actor_filter", unreal.PCGActorFilter.ALL_WORLD_ACTORS)
            selector.set_editor_property("actor_selection", unreal.PCGActorSelection.BY_TAG)
            selector.set_editor_property("actor_selection_tag", tag)
            selector.set_editor_property("select_multiple", True)
            settings.set_editor_property("actor_selector", selector)
            graph.add_edge(blockers, "Out", difference, "Differences")
        graph.add_edge(difference, "Out", spawner, "In")
        unreal.EditorAssetLibrary.save_loaded_asset(graph)
        if not entries:
            bc.warn("%s has no meshes yet: delete it and import again once its props exist" % rule["asset"])
        return graph

    def landmarks(self):
        for lm in self.manifest["landmarks"]:
            if not self.has_art(lm["asset"]):
                continue
            actor = actors_spawn_asset(lm["asset"], lm["location_cm"], lm["yaw_deg"])
            bc.mark(actor, STEP, lm["id"], "Generated/Landmarks", ("DabdabaBuilding", "Landmark." + lm["id"]), self.layers.get(layer_of(self.manifest, lm["zone"])))

    def prism(self, cls, polygon, label, folder, tags, height=(-5000.0, 30000.0)):
        geo = pipeline_geo()
        ring = [tuple(p) for p in geo.ensure_ccw([tuple(p) for p in polygon])]
        triangles = [i for t in geo.triangulate(ring) for i in t]
        actor, error = self.lib.spawn_prism_volume(self.world, cls, [unreal.Vector2D(x, y) for x, y in ring], triangles, height[0], height[1], label)
        if not actor:
            raise bc.ImportFailed("%s: %s" % (label, error))
        return bc.mark(actor, STEP, label, folder, tags)

    def zones(self):
        cls = unreal.load_class(None, "/Script/Dabdaba.DabdabaZoneVolume")
        for z in self.manifest["zones"]:
            actor = self.prism(cls, z["polygon"], "Zone_" + z["id"], "Generated/Zones", ("DabdabaZone", "Zone." + z["id"]))
            actor.set_editor_property("Zone", getattr(unreal.DabdabaZone, z["id"].upper()))
        for t in self.manifest["turf_blocks"]:
            self.prism(unreal.TriggerVolume, t["polygon"], "Turf_" + t["id"], "Generated/Turf", ("DabdabaTurfBlock", "Turf." + t["id"]))

    def safe_zones(self):
        cls = unreal.load_class(None, "/Script/Dabdaba.DabdabaSafeZoneVolume")
        for s in self.manifest["safe_zones"]:
            if s["source"] == "history dataset":
                continue  # DabdabaHeritageSite makes its own safe zone.
            tags = ["DabdabaSafeZone", "SafeZone." + s["id"]]
            if s["kind"] == "place_of_worship":
                tags.append("DabdabaSafeZoneWorship")
            box = None
            if "polygon" in s:
                x0, y0, x1, y1 = bc.bounds_2d(s["polygon"])
                if s["kind"] == "place_of_worship":  # At least the compound radius, whichever is larger.
                    cx, cy, r = s["center_cm"][0], s["center_cm"][1], s["radius_cm"]
                    x0, y0, x1, y1 = min(x0, cx - r), min(y0, cy - r), max(x1, cx + r), max(y1, cy + r)
                box = unreal.Vector((x1 - x0) / 2, (y1 - y0) / 2, 10000.0)
                centre = ((x0 + x1) / 2, (y0 + y1) / 2, 0.0)
            else:
                centre = (s["center_cm"][0], s["center_cm"][1], 0.0)
            actor = bc.spawn(cls, centre, 0.0, STEP, "Safe_" + s["id"], "Generated/SafeZones", tags)
            actor.set_editor_property("Kind", getattr(unreal.DabdabaSafeZoneKind, SAFE_KINDS[s["kind"]]))
            actor.set_editor_property("bUseSphere", box is None)
            if box is None:
                actor.get_component_by_class(unreal.SphereComponent).set_sphere_radius(float(s["radius_cm"]))
            else:
                actor.get_component_by_class(unreal.BoxComponent).set_box_extent(box)
            if s["kind"] == "spawn_station":
                z = self.ground(centre)
                for k in range(4):
                    bc.spawn(unreal.PlayerStart, (centre[0] + (k % 2) * 300, centre[1] + (k // 2) * 300, z + 100), 0.0, STEP,
                             "PlayerStart_%d" % k, "Generated/Spawns")

    def ground(self, at):
        hit = unreal.SystemLibrary.line_trace_single(self.world, bc.vec((at[0], at[1], 50000)), bc.vec((at[0], at[1], -50000)),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
        return hit.to_tuple()[4].z if hit else 0.0

    def attribution(self):
        csv = self.path("attribution", "attribution_strings.csv")
        result = self.lib.import_string_table_csv("/Game/UI/Strings/ST_MapAttribution", csv)
        if result is None or result is False:
            raise bc.ImportFailed("the OpenStreetMap credit strings did not import from " + csv)

    def road_graph(self):
        target = os.path.join(bc.repo_root(), "Game", "Content", "Data", "Roads", self.manifest["map"].rsplit("/", 1)[-1])
        os.makedirs(target, exist_ok=True)
        wanted = {os.path.basename(n) for n in self.manifest["road_graph"]}
        for name in os.listdir(target):
            if name.startswith("tile_") and name.endswith(".json") and name not in wanted:
                os.remove(os.path.join(target, name))
        for rel in self.manifest["road_graph"]:
            shutil.copyfile(self.path(*rel.split("/")), os.path.join(target, os.path.basename(rel)))

    def run(self):
        self.landscape()
        self.water_zone()
        for body in self.manifest["ocean"]:
            self.water(body)
        graphs = {r["id"]: self.pcg_graph(r) for r in self.manifest["pcg_rules"]}
        with unreal.ScopedSlowTask(len(self.manifest["tiles"]), "Importing map tiles") as progress:
            for entry in self.manifest["tiles"]:
                progress.enter_progress_frame(1, entry["id"])
                tile = bc.read_json(self.path(*entry["file"].split("/")))
                layer = self.layers.get(tile["data_layer"])
                self.tile_mesh(tile, "roads", "DabdabaRoad", layer)
                self.tile_mesh(tile, "buildings", "DabdabaBuilding", layer)
                for body in tile["water"]:
                    self.water(body, layer)
                self.facades(tile, layer)
                self.props(tile, layer)
                self.pcg(tile, graphs, layer)
        self.landmarks()
        self.zones()
        self.safe_zones()
        self.attribution()
        self.road_graph()


def actors_spawn_asset(path, location, yaw):
    actor = bc.actors().spawn_actor_from_object(unreal.load_asset(path), bc.vec(location), bc.yaw(yaw))
    if not actor:
        raise bc.ImportFailed("could not spawn " + path)
    return actor


def layer_of(manifest, zone):
    return next((z["data_layer"] for z in manifest["zones"] if z["id"] == zone), "DL_Unzoned")


def pipeline_geo():
    folder = os.path.join(bc.repo_root(), "Tools", "MapPipeline")
    if folder not in sys.path:
        sys.path.append(folder)
    from mappipeline import geo
    return geo


def main():
    args = bc.parse_args()
    folder = bc.export_dir(args.region)
    manifest = bc.read_json(os.path.join(folder, "region_manifest.json"))
    bc.load_map(manifest["map"])
    bc.load_partition_actors()
    removed = bc.clear_generated(STEP)
    importer = Importer(folder, manifest)
    importer.run()
    bc.save_all()
    if importer.missing:
        bc.warn("art not made yet, skipped: " + ", ".join("%s (x%d)" % kv for kv in sorted(importer.missing.items())))
    bc.log("imported %d tiles into %s (%d old actors replaced)" % (len(manifest["tiles"]), manifest["map"], removed))


if __name__ == "__main__":
    main()
