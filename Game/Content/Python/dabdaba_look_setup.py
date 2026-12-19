"""Builds what the look needs from data/tables/look.json: the two parameter collections, the master materials, one material
instance per surface, the flood water, and the light actors of the open map. Run from Tools > Dabdaba > Build Look Assets.

Masters are rebuilt every time. Instances are made once and then belong to the artists: they are never overwritten.
"""

import os

import unreal

import dabdaba_editor_common as bc
import dabdaba_look_shaders as shaders

LOOK_DIR = "/Game/World/Look"
WEATHER_DIR = "/Game/World/Weather"
STEP = "look"
WEATHER_SCALARS = ("Rain", "Wetness", "Puddles", "FloodLevelM", "Haze", "TemperatureC")
LOOK_SCALARS = ("Night", "PuddleRipples", "RainStreaks", "WetPeople", "SkinShading", "Clearcoat", "VehicleDents", "WrinkleNormals")
LOOK_VECTORS = ("BakedLight", "Wind")

# Numbers an artist sets per surface: name -> value for a lightly worn surface.
SURFACE_SCALARS = {"RoughnessScale": 1.0, "Porosity": 0.5, "GrimeHeight": 120.0, "Grime": 0.5, "SunFade": 0.3, "Peel": 0.3, "SeaAir": 0.3}
BODY_SCALARS = {"BodyWet": 0.0, "BodySweat": 0.0, "SkinRoughness": 0.48, "SkinTan": 0.12, "SweatGloss": 0.28}


def look_table():
    return bc.read_json(os.path.join(bc.repo_root(), "data", "tables", "look.json"))


def tools():
    return unreal.AssetToolsHelpers.get_asset_tools()


def save(asset):
    unreal.EditorAssetLibrary.save_loaded_asset(asset)
    return asset


def collection(folder, name, scalars, vectors=()):
    """Parameters are added, never removed, so a collection an artist extended keeps its own."""
    path = "%s/%s" % (folder, name)
    asset = unreal.load_asset(path) if bc.asset_exists(path) else tools().create_asset(name, folder, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    for prop, cls, wanted in (("scalar_parameters", unreal.CollectionScalarParameter, scalars), ("vector_parameters", unreal.CollectionVectorParameter, vectors)):
        have = list(asset.get_editor_property(prop) or [])
        names = {str(p.get_editor_property("parameter_name")) for p in have}
        for missing in [w for w in wanted if w not in names]:
            parameter = cls()
            parameter.set_editor_property("parameter_name", missing)
            have.append(parameter)
        asset.set_editor_property(prop, have)
    return save(asset)


class Graph:
    """Small helper around MaterialEditingLibrary: every input of a custom node is one line."""

    def __init__(self, material, weather, look):
        self.material, self.weather, self.look = material, weather, look
        self.lib = unreal.MaterialEditingLibrary
        self.y = 0

    def node(self, cls, **props):
        self.y += 120
        expression = self.lib.create_material_expression(self.material, cls, -1400, self.y)
        for key, value in props.items():
            expression.set_editor_property(key, value)
        return expression

    def scalar(self, name, value):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=value)

    def vector(self, name, value):
        return self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(*value))

    def shared(self, asset, name):
        return self.node(unreal.MaterialExpressionCollectionParameter, collection=asset, parameter_name=name)

    def texture(self, name, path, sampler):
        return self.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name=name, texture=unreal.load_asset(path), sampler_type=sampler)

    def custom(self, label, code, inputs, output, extra=()):
        node = self.node(unreal.MaterialExpressionCustom, description=label, code=code, output_type=output)
        pins = []
        for name in inputs:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        node.set_editor_property("inputs", pins)
        outs = []
        for name, kind in extra:
            out = unreal.CustomOutput()
            out.set_editor_property("output_name", name)
            out.set_editor_property("output_type", kind)
            outs.append(out)
        node.set_editor_property("additional_outputs", outs)
        for name, (source, pin) in inputs.items():
            self.link(source, pin, node, name)
        return node

    def link(self, source, pin, target, name):
        if not self.lib.connect_material_expressions(source, pin, target, name):
            raise bc.ImportFailed("%s: cannot connect %s" % (self.material.get_name(), name))

    def out(self, source, pin, prop):
        if not self.lib.connect_material_property(source, pin, prop):
            raise bc.ImportFailed("%s: cannot connect %s" % (self.material.get_name(), prop))

    def by_quality(self, full, full_pin, simple, simple_pin):
        """The simple version on Standard (material quality Low), the full one everywhere else."""
        switch = self.node(unreal.MaterialExpressionQualitySwitch)
        self.link(full, full_pin, switch, "Default")
        self.link(simple, simple_pin, switch, "Low")
        return switch


def material(folder, name):
    path = "%s/%s" % (folder, name)
    if bc.asset_exists(path):
        asset = unreal.load_asset(path)
        unreal.MaterialEditingLibrary.delete_all_material_expressions(asset)
        return asset
    return tools().create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())


def master(row, weather, look):
    asset = material(LOOK_DIR + "/Masters", "M_" + row["id"].capitalize())
    layers = row["layers"]
    people = row["id"] in ("skin", "fabric")
    g = Graph(asset, weather, look)
    types = unreal.CustomMaterialOutputType
    sampler = unreal.MaterialSamplerType

    # Without textures the master shows a plain mid-range surface, so a level can be judged before its art exists.
    base = g.texture("BaseMap", "/Engine/EngineResources/WhiteSquareTexture", sampler.SAMPLERTYPE_COLOR)
    orm = g.texture("OrmMap", "/Engine/EngineResources/WhiteSquareTexture", sampler.SAMPLERTYPE_LINEAR_COLOR)
    normal = g.texture("NormalMap", "/Engine/EngineMaterials/DefaultNormal", sampler.SAMPLERTYPE_NORMAL)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    tiled = g.node(unreal.MaterialExpressionMultiply)
    g.link(uv, "", tiled, "A")
    g.link(g.scalar("Tiling", 1.0), "", tiled, "B")
    for sample in (base, orm, normal):
        g.link(tiled, "", sample, "UVs")

    linear = (sum(row["albedo_srgb"]) / 510.0) ** 2.2
    inputs = {
        "BaseMap": (base, "RGB"), "Orm": (orm, "RGB"), "Tint": (g.vector("Tint", (linear, linear, linear, 1.0)), ""),
        "WorldPos": (g.node(unreal.MaterialExpressionWorldPosition), ""), "WorldNormal": (g.node(unreal.MaterialExpressionVertexNormalWS), ""),
        "Wetness": (g.shared(weather, "Wetness"), ""),
    }
    for name in ("RoughnessScale", "Porosity"):
        value = {"RoughnessScale": sum(row["roughness"]) / 2.0, "Porosity": row["porosity"]}[name]
        inputs[name] = (g.scalar(name, value), "")
    simple = g.custom("Simple", shaders.SIMPLE, dict(inputs), types.CMOT_FLOAT3, OUTPUTS(types))

    bounds = g.node(unreal.MaterialExpressionObjectPositionWS)
    foot = g.node(unreal.MaterialExpressionComponentMask, r=False, g=False, b=True, a=False)
    g.link(bounds, "", foot, "")
    local = g.node(unreal.MaterialExpressionLocalPosition)
    inputs.update({"Rain": (g.shared(weather, "Rain"), ""), "Puddles": (g.shared(weather, "Puddles"), ""), "Time": (g.node(unreal.MaterialExpressionTime), ""),
                   "FootZ": (foot, ""), "LocalPos": (local, ""), "UnderColour": (g.vector("UnderColour", (0.45, 0.4, 0.33, 1.0)), ""),
                   "PuddleRipples": (g.shared(look, "PuddleRipples"), ""), "RainStreaks": (g.shared(look, "RainStreaks"), ""),
                   "SkinShading": (g.shared(look, "SkinShading"), ""), "VehicleDents": (g.shared(look, "VehicleDents"), ""),
                   "Wear": (g.node(unreal.MaterialExpressionVectorParameter, parameter_name="Wear", default_value=unreal.LinearColor(0, 0, 0, 0), use_custom_primitive_data=True, primitive_data_index=0), "RGBA")})
    for name in ("GrimeHeight", "Grime", "SunFade", "Peel", "SeaAir"):
        inputs[name] = (g.scalar(name, SURFACE_SCALARS[name]), "")
    if people:
        for name, value in BODY_SCALARS.items():
            inputs[name] = (g.scalar(name, value), "")
        inputs["BodyMask"] = (orm, "A")
    code = shaders.surface(layers + (["wet"] if row["id"] == "fabric" else []))
    full = g.custom("Surface", code, inputs, types.CMOT_FLOAT3, OUTPUTS(types))

    colour = g.by_quality(full, "return", simple, "return")
    if "stickers" in layers:
        colour = sticker(g, colour, sampler, types)
    g.out(colour, "", unreal.MaterialProperty.MP_BASE_COLOR)
    g.out(g.by_quality(full, "OutRoughness", simple, "OutRoughness"), "", unreal.MaterialProperty.MP_ROUGHNESS)
    g.out(g.by_quality(full, "OutMetallic", simple, "OutMetallic"), "", unreal.MaterialProperty.MP_METALLIC)
    bumped = g.node(unreal.MaterialExpressionAdd)
    g.link(normal, "RGB", bumped, "A")
    g.link(g.by_quality(full, "OutBump", simple, "OutBump"), "", bumped, "B")
    if row["id"] == "fabric":
        # Folds of the pose. A material curve named WrinkleAmount in the animation says how deep they are.
        folds = g.texture("WrinkleMap", "/Engine/EngineMaterials/DefaultNormal", sampler.SAMPLERTYPE_NORMAL)
        g.link(tiled, "", folds, "UVs")
        bumped = g.custom("Folds", "return Normal + float3(Folds.xy, 0.0) * Amount * WrinkleNormals;",
                          {"Normal": (bumped, ""), "Folds": (folds, "RGB"), "Amount": (g.scalar("WrinkleAmount", 0.0), ""), "WrinkleNormals": (g.shared(look, "WrinkleNormals"), "")}, types.CMOT_FLOAT3)
    g.out(bumped, "", unreal.MaterialProperty.MP_NORMAL)
    ambient(g, orm, look, colour, sampler)

    if "wind" in layers:
        free = g.node(unreal.MaterialExpressionVertexColor)
        sway = g.custom("Wind", shaders.WIND, {"WorldPos": inputs["WorldPos"], "Time": inputs["Time"], "Wind": (g.shared(look, "Wind"), ""), "Free": (free, "R")}, types.CMOT_FLOAT3)
        g.out(sway, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
        asset.set_editor_property("two_sided", True)
    if "clearcoat" in layers:
        asset.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_CLEAR_COAT)
        # 0 none, 1 half strength and cheap, 2 the real thing. Dust dulls it.
        coat = g.custom("Coat", "return saturate(Clearcoat * 0.5) * (1.0 - 0.8 * Wear.x);", {"Clearcoat": (g.shared(look, "Clearcoat"), ""), "Wear": inputs["Wear"]}, types.CMOT_FLOAT1)
        g.out(coat, "", unreal.MaterialProperty.MP_CUSTOM_DATA0)
        g.out(g.scalar("CoatRoughness", 0.06), "", unreal.MaterialProperty.MP_CUSTOM_DATA1)
    if row["id"] == "skin":
        asset.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SUBSURFACE_PROFILE)
        scatter = g.node(unreal.MaterialExpressionMultiply)
        g.link(g.vector("ScatterTint", (0.72, 0.32, 0.22, 1.0)), "", scatter, "A")
        g.link(g.shared(look, "SkinShading"), "", scatter, "B")
        g.out(scatter, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    if people or row["id"] == "paint":
        asset.set_editor_property("used_with_skeletal_mesh", True)
    if row["id"] != "skin":
        asset.set_editor_property("used_with_instanced_static_meshes", True)
    unreal.MaterialEditingLibrary.recompile_material(asset)
    return save(asset)


def OUTPUTS(types):
    return (("OutRoughness", types.CMOT_FLOAT1), ("OutMetallic", types.CMOT_FLOAT1), ("OutBump", types.CMOT_FLOAT3))


def sticker(g, colour, sampler, types):
    """One sticker from the atlas, on the second UV set. Custom primitive data 4 says which (UDabdabaVehicleLookComponent)."""
    cell = g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Sticker", default_value=0.0, use_custom_primitive_data=True, primitive_data_index=4)
    place = g.custom("StickerUV", shaders.STICKER, {"UV": (g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1), ""), "Cell": (cell, "")}, types.CMOT_FLOAT2)
    atlas = g.texture("StickerAtlas", "/Engine/EngineResources/Black", sampler.SAMPLERTYPE_COLOR)
    g.link(place, "", atlas, "UVs")
    shown = g.custom("StickerMask", "return Cell < 0.5 ? 0.0 : Alpha;", {"Cell": (cell, ""), "Alpha": (atlas, "A")}, types.CMOT_FLOAT1)
    mixed = g.node(unreal.MaterialExpressionLinearInterpolate)
    g.link(colour, "", mixed, "A")
    g.link(atlas, "RGB", mixed, "B")
    g.link(shown, "", mixed, "Alpha")
    return mixed


def ambient(g, orm, look, colour, sampler):
    """Baked ambient occlusion on the second UV set (option a), and light baked at four hours, one per channel (option b)."""
    second = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    baked = g.texture("BakedAoMap", "/Engine/EngineResources/WhiteSquareTexture", sampler.SAMPLERTYPE_LINEAR_COLOR)
    g.link(second, "", baked, "UVs")
    occlusion = g.node(unreal.MaterialExpressionMultiply)
    g.link(orm, "R", occlusion, "A")
    g.link(baked, "R", occlusion, "B")
    g.out(occlusion, "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    keys = g.texture("BakedKeysMap", "/Engine/EngineResources/Black", sampler.SAMPLERTYPE_LINEAR_COLOR)
    g.link(second, "", keys, "UVs")
    light = g.custom("BakedLight", "return Colour * dot(Keys, Share) * Strength;",
                     {"Colour": (colour, ""), "Keys": (keys, "RGBA"), "Share": (g.shared(look, "BakedLight"), ""), "Strength": (g.scalar("BakedStrength", 4.0), "")},
                     unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    switch = g.node(unreal.MaterialExpressionStaticSwitchParameter, parameter_name="UseBakedKeys", default_value=False)
    g.link(light, "", switch, "True")
    g.link(g.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(0, 0, 0, 1)), "", switch, "False")
    g.out(switch, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def surfaces(row, parent):
    made = 0
    for surface in row["surfaces"]:
        name, folder = "MI_" + surface, LOOK_DIR + "/Surfaces"
        if bc.asset_exists("%s/%s" % (folder, name)):
            continue
        instance = tools().create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        unreal.MaterialEditingLibrary.set_material_instance_parent(instance, parent)
        save(instance)
        made += 1
    return made


def flood_water(weather, look):
    asset = material(WEATHER_DIR, "M_FloodWater")
    asset.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    asset.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    g = Graph(asset, weather, look)
    types = unreal.CustomMaterialOutputType
    g.out(g.vector("MuddyColour", (0.11, 0.09, 0.06, 1.0)), "", unreal.MaterialProperty.MP_BASE_COLOR)
    g.out(g.scalar("Roughness", 0.06), "", unreal.MaterialProperty.MP_ROUGHNESS)
    fade = g.node(unreal.MaterialExpressionDepthFade, opacity_default=0.88, fade_distance_default=25.0)
    g.out(fade, "", unreal.MaterialProperty.MP_OPACITY)
    code = shaders.NOISE + """
float2 P = WorldPos.xy * 0.01;
float2 Wave = float2(Dab.Noise(P * 1.2 + Time * 0.3), Dab.Noise(P * 1.2 - Time * 0.25 + 9.0)) - 0.5;
float2 Rings = PuddleRipples * Rain * (Dab.Ring(P * 3.0, Time * 1.3) + Dab.Ring(P * 4.1 + 5.0, Time * 1.1));
return normalize(float3(Wave * 0.12 + Rings * 0.3, 1.0));
"""
    waves = g.custom("Waves", code, {"WorldPos": (g.node(unreal.MaterialExpressionWorldPosition), ""), "Time": (g.node(unreal.MaterialExpressionTime), ""),
                                     "Rain": (g.shared(weather, "Rain"), ""), "PuddleRipples": (g.shared(look, "PuddleRipples"), "")}, types.CMOT_FLOAT3)
    g.out(waves, "", unreal.MaterialProperty.MP_NORMAL)
    unreal.MaterialEditingLibrary.recompile_material(asset)
    return save(asset)


def lighting():
    """Sun, moon, sky, fog and the actor that moves them, for the open map. Lights an artist placed are kept and used."""
    everything = bc.actors().get_all_level_actors()

    def one(cls, label, at=(0, 0, 2000), tag=None):
        for actor in everything:
            if isinstance(actor, cls) and (tag is None or tag in [str(t) for t in actor.tags]):
                return actor
        return bc.spawn(cls, at, 0.0, STEP, label, "Generated/Lighting", (tag,) if tag else ())

    moon = one(unreal.DirectionalLight, "Moon", tag="DabdabaMoon")
    sun = next((a for a in everything if isinstance(a, unreal.DirectionalLight) and a != moon), None) or bc.spawn(unreal.DirectionalLight, (0, 0, 2000), 0.0, STEP, "Sun", "Generated/Lighting")
    for light, index in ((sun, 0), (moon, 1)):
        component = light.get_component_by_class(unreal.DirectionalLightComponent)
        component.set_mobility(unreal.ComponentMobility.MOVABLE)
        component.set_editor_property("atmosphere_sun_light", True)
        component.set_editor_property("atmosphere_sun_light_index", index)
    one(unreal.SkyAtmosphere, "SkyAtmosphere", (0, 0, 0))
    sky = one(unreal.SkyLight, "SkyLight")
    component = sky.get_component_by_class(unreal.SkyLightComponent)
    component.set_mobility(unreal.ComponentMobility.MOVABLE)
    # The game captures the sky again now and then; capturing it every frame is too much for a phone.
    component.set_editor_property("real_time_capture", False)
    fog = one(unreal.ExponentialHeightFog, "Fog", (0, 0, 0))
    clock = one(unreal.DabdabaTimeOfDayActor, "TimeOfDay", (0, 0, 0)).get_component_by_class(unreal.DabdabaTimeOfDayComponent)
    for name, actor in (("sun", sun), ("moon", moon), ("sky_light", sky), ("fog", fog)):
        clock.set_editor_property(name, actor)


def bookmarks(table):
    """A camera at eye level for every photo-match shot of the open map. Cameras that exist are left where they are."""
    here = str(bc.world().get_outermost().get_name())
    tagged = {str(t): a for a in bc.actors().get_all_level_actors() for t in a.tags}
    made = 0
    for shot in table["bookmarks"]:
        tag = "LookShot." + shot["id"]
        if shot["map"] != here or tag in tagged:
            continue
        at = tagged["Zone." + shot["zone"]].get_actor_location() if "Zone." + shot["zone"] in tagged else None
        camera = bc.spawn(unreal.CameraActor, (at.x, at.y, at.z + 160.0) if at else (0, 0, 160), 0.0, STEP, tag, "Look/Photo match", (tag,))
        camera.camera_component.set_editor_property("field_of_view", table["camera"]["field_of_view"])
        camera.camera_component.set_editor_property("constrain_aspect_ratio", False)
        # The tool must find it before the streets around it are loaded.
        camera.set_editor_property("is_spatially_loaded", False)
        made += 1
    if made:
        bc.warn("%d photo-match cameras placed. Move each to match its photo (docs/manual/M14_photo_match.md)" % made)


def main():
    table = look_table()
    weather = collection(WEATHER_DIR, "MPC_Weather", WEATHER_SCALARS)
    look = collection(LOOK_DIR, "MPC_Look", LOOK_SCALARS, LOOK_VECTORS)
    made = sum(surfaces(row, master(row, weather, look)) for row in table["materials"])
    flood_water(weather, look)
    lighting()
    bookmarks(table)
    bc.save_all()
    bc.log("%d master materials built, %d new surfaces, lights ready" % (len(table["materials"]), made))


if __name__ == "__main__":
    main()
