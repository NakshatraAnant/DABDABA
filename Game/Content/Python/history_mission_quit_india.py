"""Builds the Quit India mission level from the map pipeline's tiles and docs/history/quit_india_level.json.

Run after the region is exported and imported (docs/manual/WS-H.md):
    python -m mappipeline all --region quit_india_1942
    dabdaba_create_maps.py, dabdaba_map_import.py with --region quit_india_1942
    history_mission_quit_india.py

It removes modern street furniture from the import, places mission points, the transmitter, police checks, vans and
people, sets the history game mode, and builds the present-day ending level. Running it again replaces only what it
placed. The planning functions need no engine, so docs/history/tools/tests covers them.
"""

import math
import os

STEP = "quit_india"
CUBE = "/Engine/BasicShapes/Cube.Cube"
CYLINDER = "/Engine/BasicShapes/Cylinder.Cylinder"
ROLE_TAGS = {
    "Ally": ["Dabdaba.History.Ally"],
    "Escort": ["Dabdaba.History.Escort", "Dabdaba.History.Ally"],
    "Civilian": ["Dabdaba.History.Civilian"],
}
PERIOD_TAG = "Dabdaba.History.Period"
TODAY_TAG = "Dabdaba.History.Today"
GOLDEN_ANGLE = math.pi * (3.0 - math.sqrt(5.0))


# ---- Planning (no engine) ----------------------------------------------------------------------------------------

def location_cm(plan, frame, item):
    """Level position in Unreal centimetres: +X east, +Y south, as in the pipeline's export (export.ue_ring)."""
    lat, lon = plan["anchors"][item["anchor"]]["at"]
    x, y = frame.to_game(lat, lon)
    east, north = item.get("offset_m", (0.0, 0.0))
    return (round((x + east) * 100.0, 1), round(-(y + north) * 100.0, 1))


def spread(centre, count, radius_m):
    """Even, repeatable places for a crowd: a sunflower pattern, so no two people stand on the same spot."""
    out = []
    for k in range(count):
        r = radius_m * 100.0 * math.sqrt((k + 0.5) / count) if count > 1 else 0.0
        a = k * GOLDEN_ANGLE
        out.append((round(centre[0] + r * math.cos(a), 1), round(centre[1] + r * math.sin(a), 1)))
    return out


def should_remove(tags, rule):
    """Whether an imported actor is too modern for 1942."""
    return any(t in rule["tags"] or any(t.startswith(p) for p in rule["tag_prefixes"]) for t in tags)


def people_plan(plan, frame):
    """One entry per person: label, position, tags and blueprint."""
    out = []
    for group in plan["people"]:
        tags = ROLE_TAGS[group["role"]] + ([group["objective"]] if group.get("objective") else []) + [PERIOD_TAG]
        for k, at in enumerate(spread(location_cm(plan, frame, group), group["count"], group["spread_m"])):
            out.append({"label": "%s_%02d" % (group["id"], k), "at": at, "tags": tags, "blueprint": group["blueprint"]})
    return out


def check_plan(plan, mission):
    """Every problem that would leave players stuck: the plan must hold every point the mission data names."""
    problems = []
    if plan["mission_id"] != mission["id"]:
        problems.append("plan is for %s, not %s" % (plan["mission_id"], mission["id"]))
    for key, value in (("map", mission["level"]), ("today_map", mission["ending_level"])):
        if plan[key] != value:
            problems.append("%s is %s but the mission data says %s" % (key, plan[key], value))
    period = {p["id"]: p for p in plan["points"]}
    today = {p["id"]: p for p in plan["today"]["points"]}
    if len(period) != len(plan["points"]):
        problems.append("duplicate point id")
    for o in mission["objectives"]:
        points = today if o.get("final") else period
        if o["target_kind"] == "location" or o["kind"] in ("speak", "escort"):
            if o["target"] not in points:
                problems.append("%s: no point %s" % (o["id"], o["target"]))
        if o["kind"] == "gather":
            have = sum(1 for p in plan["points"] if p.get("item") == o["target"])
            if have < o["count"]:
                problems.append("%s: needs %d of %s, plan has %d" % (o["id"], o["count"], o["target"], have))
        if o["kind"] == "escort" and not any(g.get("objective") == o["id"] for g in plan["people"]):
            problems.append("%s: nobody to escort" % o["id"])
    for c in mission["checkpoints"]:
        if c["spawn"] not in period:
            problems.append("checkpoint %s: no point %s" % (c["id"], c["spawn"]))
    if len(plan["vans"]) < mission["mechanics"]["direction_finding"]["van_count"]:
        problems.append("fewer vans than the mission data asks for")
    return problems


# ---- Editor ------------------------------------------------------------------------------------------------------

class Builder:
    def __init__(self, unreal, bc, plan, frame):
        self.unreal, self.bc, self.plan, self.frame = unreal, bc, plan, frame
        self.missing = {}

    def ground(self, at):
        unreal, bc = self.unreal, self.bc
        hit = unreal.SystemLibrary.line_trace_single(bc.world(), bc.vec((at[0], at[1], 50000)), bc.vec((at[0], at[1], -50000)),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
        return hit.to_tuple()[4].z if hit else 0.0

    def native(self, name):
        cls = self.unreal.load_class(None, "/Script/Dabdaba." + name)
        if not cls:
            raise self.bc.ImportFailed(name + " not found: build the Dabdaba module first")
        return cls

    def place(self, cls, item, label, folder, tags, height_cm=0.0):
        at = location_cm(self.plan, self.frame, item)
        return self.bc.spawn(cls, (at[0], at[1], self.ground(at) + height_cm), item.get("yaw", 0.0), STEP, label, "QuitIndia/" + folder, tags)

    def points(self, items, tag):
        cls = self.native("DabdabaHistoryMissionPoint")
        for p in items:
            actor = self.place(cls, p, p["id"], "Points", [tag], 100.0)
            actor.set_editor_property("PointId", self.unreal.Name(p["id"]))
            actor.set_editor_property("Kind", getattr(self.unreal.DabdabaHistoryPointKind, p["kind"]))
            actor.set_editor_property("ItemId", self.unreal.Name(p.get("item", "None")))
            actor.set_editor_property("Radius", p["radius_m"] * 100.0)
            if p.get("item"):
                self.box(p, p["id"] + "_mesh", (0.3, 0.2, 0.2), tag).attach_to_actor(
                    actor, "", self.unreal.AttachmentRule.KEEP_WORLD, self.unreal.AttachmentRule.KEEP_WORLD, self.unreal.AttachmentRule.KEEP_WORLD, False)

    def box(self, item, label, size_m, tag, shape=CUBE):
        """A plain shape that marks where the art goes."""
        actor = self.place(self.unreal.StaticMeshActor, item, label, "Blockout", [tag], size_m[2] * 50.0)
        actor.static_mesh_component.set_mobility(self.unreal.ComponentMobility.MOVABLE)
        actor.static_mesh_component.set_static_mesh(self.unreal.load_asset(shape))
        actor.set_actor_scale3d(self.unreal.Vector(*size_m))
        return actor

    def machine(self, cls_name, item, label, folder, size_m):
        actor = self.place(self.native(cls_name), item, label, folder, [PERIOD_TAG], size_m[2] * 50.0)
        component = actor.get_component_by_class(self.unreal.StaticMeshComponent)
        component.set_static_mesh(self.unreal.load_asset(CUBE))
        component.set_world_scale3d(self.unreal.Vector(*size_m))

    def people(self):
        for person in people_plan(self.plan, self.frame):
            cls = self.unreal.EditorAssetLibrary.load_blueprint_class(person["blueprint"]) if self.bc.asset_exists(person["blueprint"]) else None
            if not cls:
                self.missing[person["blueprint"]] = self.missing.get(person["blueprint"], 0) + 1
                continue
            at = person["at"]
            self.bc.spawn(cls, (at[0], at[1], self.ground(at) + 100.0), 0.0, STEP, person["label"], "QuitIndia/People", person["tags"])

    def game_mode(self):
        cls = self.unreal.load_class(None, self.plan["game_mode"])
        self.bc.world().get_world_settings().set_editor_property("default_game_mode", cls)

    def light(self):
        sun = self.plan["sun"]
        for actor in self.bc.actors().get_all_level_actors():
            if isinstance(actor, self.unreal.DirectionalLight):
                actor.set_actor_rotation(self.unreal.Rotator(roll=0.0, pitch=sun["pitch"], yaw=sun["yaw"]), False)
                actor.get_component_by_class(self.unreal.DirectionalLightComponent).set_editor_property("intensity", sun["intensity"])

    def remove_modern(self):
        rule = self.plan["remove_from_import"]
        old = [a for a in self.bc.actors().get_all_level_actors() if should_remove([str(t) for t in a.tags], rule)]
        if old:
            self.bc.actors().destroy_actors(old)
        return len(old)

    def build_period(self):
        bc, plan = self.bc, self.plan
        bc.load_map(plan["map"])
        bc.load_partition_actors()
        bc.clear_generated(STEP)
        removed = self.remove_modern()
        self.points(plan["points"], PERIOD_TAG)
        self.machine("DabdabaHistoryTransmitter", plan["transmitter"], "Transmitter", "Radio", (0.6, 0.4, 0.4))
        for van in plan["vans"]:
            self.machine("DabdabaHistoryDetectionVan", van, van["id"], "Vans", (4.5, 1.9, 2.2))
        for check in plan["police_checks"]:
            self.place(self.native("DabdabaHistoryPoliceCheck"), check, check["id"], "Police", [PERIOD_TAG])
        self.people()
        self.light()
        self.game_mode()
        # Ground heights for the ending are read here, where the terrain is.
        today = plan["today"]
        heights = {id(i): self.ground(location_cm(plan, self.frame, i)) for i in today["points"] + [today["heritage_site"], today["memorial"]]}
        bc.save_all()
        return removed, heights

    def build_today(self, heights):
        bc, unreal, today = self.bc, self.unreal, self.plan["today"]
        path = self.plan["today_map"]
        if bc.asset_exists(path):
            bc.load_map(path)
        elif not bc.levels().new_level(path, False):
            raise bc.ImportFailed("could not create " + path)
        bc.clear_generated(STEP)
        # The ending level has no ground of its own: it is streamed over the period map.
        self.ground = lambda at: next((z for i, z in by_place if i == at), 0.0)
        items = today["points"] + [today["heritage_site"], today["memorial"]]
        by_place = [(location_cm(self.plan, self.frame, i), heights[id(i)]) for i in items]
        self.points(today["points"], TODAY_TAG)
        site = self.place(self.native("DabdabaHeritageSite"), today["heritage_site"], "Heritage_" + self.plan["place_id"], "Today", [TODAY_TAG])
        site.set_editor_property("PlaceId", unreal.Name(self.plan["place_id"]))
        site.set_editor_property("TriggerRadius", today["heritage_site"]["radius_m"] * 100.0)
        memorial = today["memorial"]
        if bc.asset_exists(memorial["mesh"]):
            actor = self.place(unreal.StaticMeshActor, memorial, "Memorial", "Today", [TODAY_TAG])
            actor.static_mesh_component.set_static_mesh(unreal.load_asset(memorial["mesh"]))
        else:
            self.missing[memorial["mesh"]] = 1
            self.box(memorial, "Memorial_blockout", (memorial["width_m"], memorial["width_m"], memorial["height_m"]), TODAY_TAG, CYLINDER)
        bc.save_all()


def main():
    import sys

    import unreal

    import dabdaba_editor_common as bc

    root = bc.repo_root()
    pipeline = os.path.join(root, "Tools", "MapPipeline")
    if pipeline not in sys.path:
        sys.path.append(pipeline)
    from mappipeline import scale

    plan = bc.read_json(os.path.join(root, "docs", "history", "quit_india_level.json"))
    missions = bc.read_json(os.path.join(root, "data", "tables", "history_missions.json"))["missions"]
    mission = next(m for m in missions if m["id"] == plan["mission_id"])
    problems = check_plan(plan, mission)
    if problems:
        raise bc.ImportFailed("; ".join(problems))
    config = bc.read_json(os.path.join(pipeline, "config", "pipeline.json"))
    city = next(c for c in config["cities"] if c["id"] == bc.region_config(plan["region"])["city"])

    builder = Builder(unreal, bc, plan, scale.CityFrame(city, config))
    removed, heights = builder.build_period()
    builder.build_today(heights)
    if builder.missing:
        bc.warn("art not made yet: " + ", ".join("%s (x%d)" % kv for kv in sorted(builder.missing.items())))
    bc.log("Quit India level ready (%d modern actors removed)" % removed)


if __name__ == "__main__":
    main()
