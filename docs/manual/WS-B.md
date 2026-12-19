# Manual steps: map pipeline and editor import

These need real map data, the Unreal Editor or a person's judgement. Do them in order.

## 1. Get the map data and build the slice

Needs Python 3.11 or later and an internet connection. Downloads the Mumbai slice from public OpenStreetMap and elevation servers; there is no cost or account.

```
cd Tools/MapPipeline
python -m mappipeline all --region mumbai_slice
```

Expect exit code 0 and 15 tiles. Then open `build/mumbai_slice/export/region_manifest.json` and read `clean_report`: roads, buildings and places of worship should all be above zero.

## 2. Import in the editor

1. Build the editor target.
2. Open the project and use **Tools > Dabdaba**, in this order: Create Dabdaba Maps, Import Mumbai Slice, Place Heritage Sites, Bake Content DataTables. Save before each one, since the scripts change the open level.
3. Read the Output Log (filter `Dabdaba`). Each step ends with a "finished" line. A warning lists art that has not been made yet and was skipped.

Without the editor window:

```
UnrealEditor-Cmd.exe <repo>\Game\Dabdaba.uproject -run=DabdabaImportMap -Region=mumbai_slice -unattended -nopause
```

`-Steps=maps,map,history,data` picks steps. If level tools refuse to run in a commandlet, run one script at a time in the full editor: `UnrealEditor.exe <repo>\Game\Dabdaba.uproject -ExecutePythonScript="<repo>\Game\Content\Python\dabdaba_map_import.py --region mumbai_slice"`.

Running a step again replaces only actors tagged `DabdabaGenerated.<step>`. Hand-placed actors stay.

## 3. Check in `Mumbai_WP`

- [ ] Roads and roofs are visible from above and walls from outside. If they are inside out, the triangle order in `BuildStaticMeshFromJson` is the wrong way round for this engine version.
- [ ] Walking works on roads and the landscape lines up with the road surface.
- [ ] The landscape is split into one streaming proxy per 256 m tile.
- [ ] The sea is on the west (Sea Face) and east (Harbour Docks) sides, at the right height, and covers no land.
- [ ] `Zone_*` volumes cover their whole zone, including the L-shaped Bazaar Lanes, and the player is detected inside them.
- [ ] Every place of worship is inside a `Safe_worship_*` volume or a heritage site with `bSafeZone`.
- [ ] Traffic drives on the left, turns through junctions smoothly and stops at red.
- [ ] No national or state boundary appears anywhere.

## 4. Generate PCG

The import creates a starting graph for each rule that has none, and places the volumes. Once the prop meshes exist, delete any graph the log says has no meshes and import again. Then select the `PCG_*` volumes and press Generate, and save. Check that no litter or clutter lands on roads or inside places of worship.

## 5. Art still to make

Paths the import expects are in `config/building_kits.json`, `config/props.json`, `config/materials.json`, `pcg_rules/*.json` and the `landmarks` list in `config/regions/mumbai_slice.json`. Landmarks must be original designs inspired by the area, with no real logos, crests or the State Emblem.

## 6. Checks by a person

- [ ] Confirm the exact location of H126 from a reliable source, then add it to `config/history_verifications.json`. Until then it has a plaque and no mission trigger.
- [ ] Read the text on the Quit India board at Terminus Square with the history reviewer.
- [ ] Trademark search for every name in `config/fictional_brands.json` before release.
- [ ] Publish the ODbL contact route in `export/attribution/DATA_REQUEST.md` with a real address, and show the map credit in the game's credits and on the map screen.
