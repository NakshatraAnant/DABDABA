"""Extract stage: OSM data and elevation tiles for a region (docs/02_Technical_design.md, pipeline step 1).

Nothing is downloaded until a person runs this stage. Downloads are cached under Tools/MapPipeline/cache/ by URL hash,
so a re-run is offline. Sources (config/sources.json):

* OSM: an Overpass bbox query (OSM XML, read with the standard library), or a Geofabrik extract (.osm.pbf, needs
  pyosmium) with `--source geofabrik`.
* Elevation: Copernicus GLO-30 GeoTIFF when `rasterio` is installed, otherwise SRTM `.hgt` tiles from the Terrain
  Tiles open dataset (gzip, standard library).

`--osm FILE` and `--dem-dir DIR` use local files instead and skip downloading.
"""

import gzip
import hashlib
import os
import shutil
import time
import urllib.parse
import urllib.request

from . import dem as dem_mod
from .config import write_json

OVERPASS_KEYS = ["highway", "railway", "waterway", "natural", "landuse", "leisure", "building", "amenity", "water", "historic", "man_made", "parking"]


def overpass_query(bbox, timeout):
    b = "%f,%f,%f,%f" % (bbox["south"], bbox["west"], bbox["north"], bbox["east"])
    parts = []
    for k in OVERPASS_KEYS:
        parts.append('way["%s"](%s);' % (k, b))
        parts.append('relation["%s"](%s);' % (k, b))
    parts.append('node["highway"="traffic_signals"](%s);' % b)
    parts.append('node["natural"="tree"](%s);' % b)
    parts.append('node["amenity"](%s);' % b)
    parts.append('way["natural"="coastline"](%s);' % b)
    return "[out:xml][timeout:%d];(%s);(._;>;);out body;" % (timeout, "".join(parts))


def dem_plan(bbox, sources, have_rasterio):
    """[(tile name, url, local file name, needs_gunzip)] for every 1x1 degree tile touching the bbox."""
    plan = []
    prefer_cop = sources["dem"]["preferred"] == "copernicus_glo30" and have_rasterio
    for lat, lon in dem_mod.tiles_for_bbox(bbox):
        ns, ew = ("N" if lat >= 0 else "S"), ("E" if lon >= 0 else "W")
        if prefer_cop:
            c = sources["dem"]["copernicus_glo30"]
            name = c["name_template"].format(ns=ns, lat=abs(lat), ew=ew, lon=abs(lon))
            plan.append((name, c["url_template"].format(name=name), name + ".tif", False))
        else:
            s = sources["dem"]["srtm_hgt"]
            name = "%s%02d%s%03d" % (ns, abs(lat), ew, abs(lon))
            plan.append((name, s["url_template"].format(ns=ns, lat=abs(lat), ew=ew, lon=abs(lon)), name + ".hgt", True))
    return plan


def urllib_fetch(url, dest, data=None, user_agent="DabdabaMapPipeline/1"):
    req = urllib.request.Request(url, data=data, headers={"User-Agent": user_agent})
    tmp = dest + ".part"
    with urllib.request.urlopen(req, timeout=600) as resp, open(tmp, "wb") as out:
        shutil.copyfileobj(resp, out)
    os.replace(tmp, dest)


def cached(cache_dir, url, data, fetch, suffix, user_agent, log):
    os.makedirs(cache_dir, exist_ok=True)
    key = hashlib.sha256((url + "\n" + (data.decode("utf-8") if data else "")).encode("utf-8")).hexdigest()[:24]
    path = os.path.join(cache_dir, key + suffix)
    if os.path.exists(path) and os.path.getsize(path) > 0:
        log("cache hit %s" % os.path.basename(path))
        return path, True
    log("downloading %s" % url)
    fetch(url, path, data, user_agent)
    return path, False


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def have_rasterio():
    try:
        import rasterio  # noqa: F401  (optional accelerator)

        return True
    except ImportError:
        return False


def run(ctx):
    sources = ctx.config.sources
    fetch = ctx.options.get("fetcher") or urllib_fetch
    ua = sources["user_agent"]
    out_dir = ctx.path("extract")
    os.makedirs(out_dir, exist_ok=True)
    manifest = {"region": ctx.region["id"], "bbox": ctx.region["bbox"], "created_unix": int(time.time()), "osm": {}, "dem": []}

    if ctx.options.get("osm_file"):
        osm_file = os.path.abspath(ctx.options["osm_file"])
        manifest["osm"] = {"source": "local file", "path": osm_file}
    elif ctx.options.get("source") == "geofabrik":
        url = urllib.parse.urljoin(sources["osm"]["geofabrik_base"], ctx.region["geofabrik_extract"] + "-latest.osm.pbf")
        osm_file, hit = cached(os.path.join(ctx.cache_dir, "osm"), url, None, fetch, ".osm.pbf", ua, ctx.log)
        manifest["osm"] = {"source": "geofabrik", "url": url, "cache_hit": hit}
    else:
        query = overpass_query(ctx.region["bbox"], sources["osm"]["overpass_timeout_s"])
        data = urllib.parse.urlencode({"data": query}).encode("utf-8")
        osm_file, hit = cached(os.path.join(ctx.cache_dir, "osm"), sources["osm"]["overpass_url"], data, fetch, ".osm", ua, ctx.log)
        manifest["osm"] = {"source": "overpass", "url": sources["osm"]["overpass_url"], "query": query, "cache_hit": hit}
    manifest["osm_file"] = osm_file
    manifest["osm"]["sha256"] = sha256_file(osm_file)
    manifest["osm"]["licence"] = sources["osm"]["licence"]

    dem_dir = ctx.path("extract", "dem")
    os.makedirs(dem_dir, exist_ok=True)
    if ctx.options.get("dem_dir"):
        src = ctx.options["dem_dir"]
        for name in sorted(os.listdir(src)):
            if name.lower().endswith((".hgt", ".hgt.gz", ".tif", ".tiff")):
                shutil.copyfile(os.path.join(src, name), os.path.join(dem_dir, name))
                manifest["dem"].append({"tile": name, "source": "local file"})
    else:
        for name, url, local, gunzip in dem_plan(ctx.region["bbox"], sources, have_rasterio()):
            path, hit = cached(os.path.join(ctx.cache_dir, "dem"), url, None, fetch, ".gz" if gunzip else ".tif", ua, ctx.log)
            dest = os.path.join(dem_dir, local)
            if gunzip:
                with gzip.open(path, "rb") as fin, open(dest, "wb") as fout:
                    shutil.copyfileobj(fin, fout)
            else:
                shutil.copyfile(path, dest)
            manifest["dem"].append({"tile": name, "url": url, "cache_hit": hit, "sha256": sha256_file(dest)})
    manifest["dem_dir"] = dem_dir
    write_json(os.path.join(out_dir, "manifest.json"), manifest, indent=1)
    return {"osm": manifest["osm"]["source"], "dem_tiles": len(manifest["dem"])}
