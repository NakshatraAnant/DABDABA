"""Command line: python -m mappipeline <stage|all|guard|list> --region <id> [options]."""

import argparse
import sys

from .boundary_guard import BoundaryGuardError
from .config import ConfigError, Config
from .pipeline import STAGE_ORDER, Context, StageError, run_all, run_stage

EXIT_OK, EXIT_ERROR, EXIT_CONFIG, EXIT_GUARD = 0, 1, 2, 3


def build_parser():
    p = argparse.ArgumentParser(prog="python -m mappipeline", description="Dabdaba OSM + DEM map pipeline")
    p.add_argument("stage", help="one of: %s, guard, all, list" % ", ".join(STAGE_ORDER))
    p.add_argument("--region", default="mumbai_slice", help="region id from config/regions (default mumbai_slice)")
    p.add_argument("--workspace", help="output folder (default Tools/MapPipeline/build/<region>)")
    p.add_argument("--cache", help="download cache folder (default Tools/MapPipeline/cache)")
    p.add_argument("--osm", dest="osm_file", help="use this OSM XML or .osm.pbf instead of downloading")
    p.add_argument("--dem-dir", dest="dem_dir", help="use the .hgt/.tif tiles in this folder instead of downloading")
    p.add_argument("--source", choices=("overpass", "geofabrik"), default="overpass", help="OSM source for extract")
    p.add_argument("--from", dest="start_at", help="with 'all': start at this stage")
    p.add_argument("--skip", action="append", default=[], help="with 'all': skip a stage (repeatable)")
    p.add_argument("--terrain-resolution", type=int, help="override heightmap samples per tile (8..256)")
    p.add_argument("--quiet", action="store_true")
    return p


def main(argv=None):
    args = build_parser().parse_args(argv)
    log = (lambda *_: None) if args.quiet else (lambda m: print(m, flush=True))
    try:
        config = Config()
        if args.stage == "list":
            for rid, r in sorted(config.regions.items()):
                print("%-16s %-8s %s" % (rid, r.get("status", ""), r.get("name", "")))
            return EXIT_OK
        options = {"osm_file": args.osm_file, "dem_dir": args.dem_dir, "source": args.source, "terrain_resolution": args.terrain_resolution}
        ctx = Context(args.region, config, args.workspace, args.cache, {k: v for k, v in options.items() if v}, log)
        if args.stage == "all":
            run_all(ctx, args.start_at, set(args.skip))
        else:
            run_stage(ctx, args.stage)
        return EXIT_OK
    except BoundaryGuardError as e:
        print(str(e), file=sys.stderr)
        return EXIT_GUARD
    except ConfigError as e:
        print("Configuration error: %s" % e, file=sys.stderr)
        return EXIT_CONFIG
    except (StageError, FileNotFoundError, ValueError, RuntimeError) as e:
        print("Error: %s" % e, file=sys.stderr)
        return EXIT_ERROR
