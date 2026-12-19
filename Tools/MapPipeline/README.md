# Map pipeline

Turns OpenStreetMap and elevation data into 256 m map tiles that the Unreal editor scripts import, and places the history dataset on the map. The core needs only Python 3.11 or later, with no packages.

```
cd Tools/MapPipeline
python -m mappipeline list
python -m mappipeline all --region mumbai_slice
python -m mappipeline terrain --region mumbai_slice     # one stage
python -m mappipeline all --region mumbai_slice --osm my.osm --dem-dir my_dem   # local inputs, no network
```

Output goes to `build/<region>/`, downloads to `cache/`. Neither is committed. `extract` downloads from Overpass and the elevation host unless `--osm` and `--dem-dir` are given.

Exit codes: 0 success, 1 a stage failed, 2 bad configuration or arguments, 3 the boundary guard refused the data.

## Stages

| Stage | What it does |
| --- | --- |
| extract | Gets OSM data and elevation tiles, and records what was used |
| clean | Classifies features, drops sensitive, private and boundary data, strips brand and contact tags, repairs the road graph |
| scale | Projects to metres (EPSG:7755) and compresses: 1:2 in the city core, easing to 1:20 |
| tile | Cuts features into 256 m tiles and works out each tile's zones |
| terrain | Heightmaps per tile and for the region, with sea, lakes, rivers and road beds carved |
| roads | Road, kerb and marking meshes, junctions, signals |
| water | Sea, lake and river bodies |
| buildings | Extruded shells, building kit per zone, facade runs |
| props | Poles, wires, lamps, trees, stalls, fictional hoardings; clutter on walls and roofs by zone (`config/clutter.json`) |
| navigation | Lanes, turns, pavements, crossings, parking |
| history | Places `data/india_history_places.json` sites and heritage boards under the rules in `docs/05_History_and_heritage.md` |
| export | Tile manifests, region manifest and the runtime road graph (`export/roads/tile_<x>_<y>.json`, schema `dabdaba.roadgraph/1`) |
| attribution | Credits, licence text, strings and the ODbL derivative database |

`python -m mappipeline guard --region <region>` checks an export again for anything that could draw a national or state boundary. `export` always runs it.

Settings are in `config/`, PCG rules in `pcg_rules/`.

## Optional packages

Both are free, and are loaded only when used.

- `osmium` (pyosmium) reads `.osm.pbf` extracts from Geofabrik. Needed for the full city; the slice uses `.osm` XML.
- `rasterio` reads Copernicus GLO-30 GeoTIFF tiles. Without it the pipeline uses SRTM `.hgt` tiles.

## Licences of the data

- Map data: OpenStreetMap contributors, Open Database License (ODbL) 1.0. The game must show the credit, and the derived database must be offered to anyone who asks. The attribution stage writes both.
- Elevation: SRTM (NASA/USGS, public domain, from the AWS Terrain Tiles host), or Copernicus DEM GLO-30, which needs the Copernicus credit. The attribution stage credits whichever was used.

## Tests

`node Tools/TestRunners/run_python_tests.mjs Tools/MapPipeline` from the repository root. The tests use a made-up OSM file and elevation tile, and run the editor scripts against a stand-in `unreal` module.
