# Manual steps: make it look real

These need the Unreal Editor, artists or phones. Do them in order. The game runs without the art: anything missing is skipped, and the log says so.

Every number is in `data/tables/look.json`. After a change, run `node Tools/DataBuild/build.mjs`.

## 1. Build and test

1. Build the editor, then run the tests.

```
UnrealEditor-Cmd.exe <repo>\Game\Dabdaba.uproject -ExecCmds="Automation RunTests Dabdaba.Look; Quit" -unattended -nullrhi
```

2. Open `Mumbai_WP` and choose **Tools > Dabdaba > Build Look Assets**. It makes:
   - the parameter collections `/Game/World/Look/MPC_Look` and `/Game/World/Weather/MPC_Weather`
   - nine master materials in `/Game/World/Look/Masters`
   - one material instance per surface in `/Game/World/Look/Surfaces`
   - the flood water material
   - the sun, moon, sky, fog and time-of-day actor of the open map
3. Open each master and fix any shader error. The shader code is in `Game/Content/Python/dabdaba_look_shaders.py`; change it there, not in the material, because the script rebuilds the masters. It never overwrites the surface instances.
4. Run the same menu entry in each history map, so each has its own lights.

Check in play: `Dabdaba.Look 18.2 2` shows a February sunset, `Dabdaba.Look 16 7 0.9` a July downpour, `Dabdaba.Look era flagship_01_kalinga` the Kalinga light, and `Dabdaba.Look off` returns to the live time and weather.

## 2. Surfaces

For each `MI_` instance, set these and leave the rest alone unless it looks wrong:

| Parameter | What to put there |
| --- | --- |
| `BaseMap` | Colour only, no shadows or light in it |
| `OrmMap` | Red is occlusion, green roughness, blue metal. Alpha on skin is the area that tans: forearms, neck and face |
| `NormalMap` | Normal map |
| `BakedAoMap` | Occlusion baked for the building, on the second UV set |
| `Tint` | White once there is a colour map. Until then it is a plain mid-tone |
| `RoughnessScale` | 1 once there is a roughness map |
| `GrimeHeight` | How high dirt climbs from the foot of the wall, in centimetres |

On skin, a green value of 0.5 in `OrmMap` means the roughness of the skin tone; lighter is drier.

Cloth that moves in the wind needs red vertex colour: 0 where it is tied, 1 at the free end.

**Surfaces of a chapter:** give a wall, floor or rock actor in a history map the tag `Surface.wall`, `Surface.ground` or `Surface.stone`. The chapter puts its own surface on it.

## 3. Colour grades (LUTs)

Make one 256 x 16 LUT for each of the 7 presets and 13 eras. The names are in `look.json` under `lut`, for example `/Game/World/Look/LUT/LUT_noon`. Keep them gentle: the numbers in the table already do most of the work. Start from a neutral LUT and match a real phone photo of the same hour.

An artist who wants more for a chapter than the table allows makes a data asset of class **Dabdaba Era Look** at `/Game/World/Look/Eras/DA_<era id>`. It replaces the table row.

## 4. Choose the lighting method

Two methods are built. The dynamic one is the provisional choice (D-831). Measure both on one phone of each tier, at the Bazaar Lanes stall and the Terminus Square junction.

| Method | How to turn it on |
| --- | --- |
| A. Moving sun and sky, sky captured again now and then, baked occlusion | `dabdaba.Look.GlobalLight 0` (the default) |
| B. Light baked at dawn, noon, dusk and night, and blended | Below, then `dabdaba.Look.GlobalLight 1` |

For B, in a copy of one street block: bake the lightmass light four times, with `Dabdaba.Look 6.8`, `12.5`, `18.3` and `22` as the time. Pack the brightness of the four results into the red, green, blue and alpha of one texture. Assign it as `BakedKeysMap` and switch on `UseBakedKeys` on that block's instances.

Run each for 10 minutes and compare with `Tools/Perf`: frame time, memory, download size and battery. Write the result into D-831 in `DECISIONS.md`. Choose A unless it misses 30 fps on Standard.

## 5. Rain and water

1. Make the Niagara system `/Game/World/Weather/NS_Rain`, GPU sprites in a 20 m box around the component. It moves with the camera. It needs these user parameters:

| Parameter | Type | Meaning |
| --- | --- | --- |
| `Rain` | float | 0 to 1, how hard it rains |
| `Scale` | float | 0.25 to 1, share of the particles for this phone |
| `Splash` | float | 0 or 1, splashes where drops land |
| `Wind` | vector | Centimetres a second, tilts the rain |

2. Check the flood: `Dabdaba.Look 16 7 0.9` in Bazaar Lanes. The water must stand at the level where vehicles stall, and not show inside raised shops. Set **Flood Datum** for the zone if it is off.
3. Walk under a roof: the rain around the camera must stop.

## 6. Street clutter

1. Build the map pipeline again and import it. New in the export: water tanks, tarpaulins, wall signboards, laundry, sacks and extra cables.
2. The PCG graphs the import made before have the old settings. Delete `/Game/PCG/Rules` and import again, unless a designer changed them by hand.
3. The meshes to make are in `Tools/MapPipeline/config/clutter.json` and `pcg_rules`. Signboard actors carry the tag `Brand.<sign id>`: set a painted material with that sign's text. Ask a Hindi, Marathi and Urdu reader to check the ten texts, and check that no real shop has the name.
4. Look at each zone on all three tiers. Standard shows level 1 only. If a zone looks empty there, move an item to level 1 rather than raising densities.

## 7. People

1. **MetaHumans:** export each with LODs 0 to 3 at least. The tier picks the lowest one used: players 2, 1 and 0 and crowds 3, 2 and 1, for Standard, High and Ultra.
2. **Skin:** use `M_Skin` for face and body, with one subsurface profile. The 12 skin tones set their own colour, roughness and scatter. Judge all of them in noon sun, under a sodium lamp and in shade.
3. **Wet clothes and sweat:** stand in the rain, then run at midday in May. Cloth darkens over a minute or two and dries over several.
4. **Wrinkles (Ultra only):** give each garment a `WrinkleMap`, and add a material curve named `WrinkleAmount` to the animations: 0 at rest, 1 where the elbow or knee bends most.
5. **Near crowd:** create an **Animation Sharing Setup** asset with state processor **Dabdaba Shared Pose Processor** and the states Idle, Walk and Hurry, 3 to 6 variations each. Set it as **Shared Animation** on `DA_TrafficVisuals`.
6. **Far crowd:** fill **Far Walker Meshes** on the same asset with 6 to 10 people of under 800 triangles, whose walk is baked into a vertex animation texture. Their forward is +X.
7. **Cards:** set **Crowd Card** to a two-triangle card 1.7 m high facing +X, with an atlas of at least 16 people photographed from your own characters. Pick the cell from the per-instance random value.

## 8. Vehicles

1. Use `M_Paint` for the body. The game sends dirt, mud, dents, fade and sticker as custom primitive data 0 to 4; nothing to set by hand.
2. Paint one sticker atlas of 4 x 4 cells as `StickerAtlas`, in the order the names first appear in `vehicle_dress`. Give the sticker area its own place on the second UV set. Every sticker is our own drawing.
3. Model the accessories as `/Game/World/Vehicles/Accessories/SM_garland`, `SM_lemon_chilli` and `SM_fringe`.
4. Add the sockets `DashFront`, `BumperFront` and `RoofFront` to the vehicle skeletons.

## 9. The material check

Choose **Tools > Dabdaba > Export Look Data** and commit the file it writes. Then run this; CI runs it too.

```powershell
node Tools/LookCheck/check_materials.mjs
```

It lists colour, roughness and metal values that are not physical, and meshes with too many or too few pixels a metre. Fix the texture, not the limit.

## 10. On phones

1. Standard, High and Ultra each need 30 fps in Bazaar Lanes at 18:30, dry and with `Dabdaba.Look 18.5 7 0.9`.
2. Walk from dawn to night with the clock running fast. The light must never jump.
3. Compare two phones side by side: same rain, same wind, same lamps, same wear on the same auto.
