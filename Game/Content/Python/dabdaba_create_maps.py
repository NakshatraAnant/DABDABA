"""Creates the maps the game needs: the region's World Partition map with a data layer per zone, Frontend, Transition and
LagTest. Maps that exist are kept; only the region map's missing data layers are added. LagTest is rebuilt from its tags.
"""

import unreal

import dabdaba_editor_common as bc

FRONTEND = "/Game/Maps/Frontend/Frontend"
TRANSITION = "/Game/Maps/Frontend/Transition"
LAG_TEST = "/Game/Maps/Test/LagTest"
STEP = "maps"
CUBE = "/Engine/BasicShapes/Cube.Cube"


def ensure_level(path, partitioned):
    """Opens the map, creating it first if needed. Returns True when it is new."""
    if bc.asset_exists(path):
        bc.load_map(path)
        return False
    if not bc.levels().new_level(path, partitioned):
        raise bc.ImportFailed("could not create " + path)
    return True


def block(label, centre, size, yaw=0.0, tags=()):
    """A static box; centre and size in centimetres."""
    actor = bc.spawn(unreal.StaticMeshActor, centre, yaw, STEP, label, "Generated/Geometry", tags)
    actor.static_mesh_component.set_static_mesh(unreal.load_asset(CUBE))
    actor.set_actor_scale3d(unreal.Vector(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0))
    return actor


def lights():
    sun = bc.spawn(unreal.DirectionalLight, (0, 0, 2000), 0.0, STEP, "Sun", "Generated/Lighting")
    sun.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=-50.0, yaw=-35.0), False)
    component = sun.get_component_by_class(unreal.DirectionalLightComponent)
    component.set_mobility(unreal.ComponentMobility.MOVABLE)
    component.set_editor_property("atmosphere_sun_light", True)
    bc.spawn(unreal.SkyAtmosphere, (0, 0, 0), 0.0, STEP, "SkyAtmosphere", "Generated/Lighting")
    sky = bc.spawn(unreal.SkyLight, (0, 0, 2000), 0.0, STEP, "SkyLight", "Generated/Lighting")
    sky_component = sky.get_component_by_class(unreal.SkyLightComponent)
    sky_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    sky_component.set_editor_property("real_time_capture", True)
    bc.spawn(unreal.ExponentialHeightFog, (0, 0, 0), 0.0, STEP, "Fog", "Generated/Lighting")


def create_region_map(region):
    new = ensure_level(region["map"], True)
    names = sorted({"DL_" + "".join(p.capitalize() for p in z["id"].split("_")) for z in region["zones"]} | {"DL_Unzoned"})
    bc.zone_data_layers(names)
    if new:
        lights()
    bc.save_all()
    bc.log("%s ready with %d data layers" % (region["map"], len(names)))


def create_frontend():
    if ensure_level(FRONTEND, False):
        lights()
        block("Floor", (0, 0, -50), (2000, 2000, 100))
        bc.spawn(unreal.CameraActor, (-500, 0, 170), 0.0, STEP, "FrontendCamera", "Generated/Cameras", ("FrontendCamera",))
        bc.spawn(unreal.PlayerStart, (-500, 0, 100), 0.0, STEP, "PlayerStart", "Generated/Spawns")
    bc.save_all()


def create_transition():
    # Seamless travel loads this between two large maps, so it stays empty on purpose.
    ensure_level(TRANSITION, False)
    bc.save_all()


def create_lag_test():
    """Flat 400 m x 120 m ground with a two-lane loop, cones for a slalom, and tagged spawn points for the 150 ms test."""
    ensure_level(LAG_TEST, False)
    bc.clear_generated(STEP)
    lights()
    block("Ground", (0, 0, -50), (40000, 12000, 100))
    for side, y in (("South", 6000), ("North", -6000)):
        block("Wall_" + side, (0, y, 100), (40000, 50, 200))
    for side, x in (("East", 20000), ("West", -20000)):
        block("Wall_" + side, (x, 0, 100), (50, 12000, 200))
    for k in range(15):
        block("Cone_%02d" % k, (-14000 + k * 2000, 1500 if k % 2 else 2500, 50), (40, 40, 100), tags=("LagTestCone",))
    for k in range(4):
        bc.spawn(unreal.TargetPoint, (-17000, -3000 + k * 400, 50), 0.0, STEP, "VehicleSpawn_%d" % k, "Generated/Spawns", ("DabdabaVehicleSpawn",))
    for k in range(8):
        bc.spawn(unreal.TargetPoint, (-2000 + k * 600, -4000, 100), 90.0, STEP, "NpcSpawn_%d" % k, "Generated/Spawns", ("DabdabaNpcSpawn",))
    for k in range(4):
        bc.spawn(unreal.PlayerStart, (-18000, -3000 + k * 400, 100), 0.0, STEP, "PlayerStart_%d" % k, "Generated/Spawns")
    bc.save_all()


def main():
    args = bc.parse_args()
    create_frontend()
    create_transition()
    create_lag_test()
    create_region_map(bc.region_config(args.region))


if __name__ == "__main__":
    main()
