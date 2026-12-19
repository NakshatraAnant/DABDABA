"""Attribution stage: ODbL attribution text, credits, the string-table rows for the map screen, and the package that
answers an ODbL data request (docs/02_Technical_design.md: "If a recipient asks, we must also supply the OSM data and any
derivative database we used").
"""

import csv
import io
import os
import time
import zipfile

from .config import PIPELINE_VERSION, write_json

SHORT = "Map data © OpenStreetMap contributors, ODbL"
ODBL_URL = "https://opendatacommons.org/licenses/odbl/1-0/"
OSM_COPYRIGHT_URL = "https://www.openstreetmap.org/copyright"

DATA_REQUEST = """# OpenStreetMap data requests (ODbL 1.0, section 4.6)

The game is a Produced Work made from OpenStreetMap data. Anyone who receives the game may ask for the OpenStreetMap
data and the Derivative Database used to make it. We must answer every such request.

## How to answer a request

1. Log the request (date, requester, contact, which city or version) in the support tracker under "ODbL request".
2. Find the game version they have; each release records the map pipeline version and the extract date in
   `region_manifest.json` (fields `pipeline_version`, `source.osm_timestamp`).
3. Rebuild or fetch the package for each region in that release:
   `python -m mappipeline attribution --region <region_id>` writes
   `Tools/MapPipeline/build/<region_id>/odbl/<region_id>_derivative_database.zip`.
   The package holds the cleaned OpenStreetMap database we used (clean.json), the extract manifest with the source URL,
   query and checksum, and the ODbL licence notice.
4. Send the package (or a download link) within 30 days, free of charge, under the ODbL 1.0. Never add restrictions.
5. Keep the packages of every shipped release for as long as that release can be downloaded, plus three years.

## Notes

* Only OpenStreetMap-derived data is covered. Our own art, code and the history dataset are not.
* Elevation data is not OSM data; its own licence terms are in the credits.
"""


def credits(ctx):
    src = ctx.config.sources
    manifest_path = ctx.path("extract", "manifest.json")
    extract = {}
    if os.path.exists(manifest_path):
        from .config import load_json

        extract = load_json(manifest_path)
    clean_source = ctx.read("clean.json").get("source", {}) if ctx.exists("clean.json") else {}
    return {
        "region": ctx.region["id"],
        "pipeline_version": PIPELINE_VERSION,
        "generated_unix": int(time.time()),
        "map_data": {
            "name": "OpenStreetMap",
            "licence": "Open Database License (ODbL) 1.0",
            "licence_url": ODBL_URL,
            "copyright_url": OSM_COPYRIGHT_URL,
            "attribution_short": SHORT,
            "attribution_long": src["osm"]["attribution"],
            "extract": extract.get("osm", {}),
            "osm_timestamp": clean_source.get("osm_timestamp", ""),
        },
        "elevation": [
            {"name": "Copernicus DEM GLO-30", "licence": src["dem"]["copernicus_glo30"]["licence"], "attribution": src["dem"]["copernicus_glo30"]["attribution"]},
            {"name": "SRTM (Terrain Tiles)", "licence": src["dem"]["srtm_hgt"]["licence"], "attribution": src["dem"]["srtm_hgt"]["attribution"]},
        ],
        "dem_tiles": extract.get("dem", []),
        "where_shown": ["Phone > Map app footer (Map mockup)", "Pause menu > Credits", "Store listing credits"],
    }


def attribution_text(c):
    lines = [
        "MAP DATA",
        c["map_data"]["attribution_long"],
        "Licence: %s (%s)" % (c["map_data"]["licence"], c["map_data"]["licence_url"]),
        "Copyright and details: %s" % c["map_data"]["copyright_url"],
        "",
        "ELEVATION DATA",
    ]
    for e in c["elevation"]:
        lines.append("%s: %s" % (e["name"], e["attribution"]))
    lines += ["", "To request the OpenStreetMap data and derivative database used in this game, contact support (ODbL 4.6)."]
    return "\n".join(lines) + "\n"


def string_rows(c):
    """Rows for an Unreal String Table (Key, SourceString). Translations live in the localisation pipeline."""
    return [
        ("Map.Attribution.Short", c["map_data"]["attribution_short"]),
        ("Map.Attribution.Long", c["map_data"]["attribution_long"]),
        ("Credits.Elevation.Copernicus", c["elevation"][0]["attribution"]),
        ("Credits.Elevation.Srtm", c["elevation"][1]["attribution"]),
        ("Credits.Map.DataRequest", "You can ask us for the OpenStreetMap data used in this game. Contact support and we will send it under the ODbL."),
    ]


def write_csv(path, rows):
    buf = io.StringIO()
    w = csv.writer(buf, lineterminator="\n")
    w.writerow(("Key", "SourceString"))
    for r in rows:
        w.writerow(r)
    with open(path, "w", encoding="utf-8", newline="") as f:
        f.write(buf.getvalue())


def package_derivative(ctx, credit):
    out_dir = ctx.path("odbl")
    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, "%s_derivative_database.zip" % ctx.region["id"])
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.write(ctx.path("clean.json"), "clean.json")
        if os.path.exists(ctx.path("extract", "manifest.json")):
            z.write(ctx.path("extract", "manifest.json"), "extract_manifest.json")
        z.writestr("LICENCE.txt", "This database is made available under the Open Database License: %s.\n"
                                  "It contains information from OpenStreetMap, which is made available here under the Open Database License (ODbL).\n"
                                  "%s\n" % (ODBL_URL, credit["map_data"]["attribution_long"]))
        z.writestr("README.txt", "Cleaned OpenStreetMap data for region %s, produced by the Dabdaba map pipeline %s.\n"
                                 "clean.json holds features (roads graph, buildings, water, parks, land use) in WGS 84 lon/lat.\n" % (ctx.region["id"], PIPELINE_VERSION))
    return path


def run(ctx):
    c = credits(ctx)
    adir = ctx.path("export", "attribution")
    os.makedirs(adir, exist_ok=True)
    write_json(os.path.join(adir, "credits.json"), c, indent=1)
    with open(os.path.join(adir, "ATTRIBUTION.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write(attribution_text(c))
    with open(os.path.join(adir, "DATA_REQUEST.md"), "w", encoding="utf-8", newline="\n") as f:
        f.write(DATA_REQUEST)
    write_csv(os.path.join(adir, "attribution_strings.csv"), string_rows(c))
    pkg = package_derivative(ctx, c) if ctx.exists("clean.json") else ""
    return {"credits": "export/attribution/credits.json", "odbl_package": os.path.relpath(pkg, ctx.workspace) if pkg else ""}
