"""Stage runner: a Context carries the configuration, the region, its city frame and the workspace folder."""

import os
import time

from . import config as config_mod
from .scale import frame_for_region

STAGE_ORDER = [
    "extract",
    "clean",
    "scale",
    "tile",
    "terrain",
    "roads",
    "water",
    "buildings",
    "props",
    "navigation",
    "history",
    "export",
    "attribution",
]


class StageError(Exception):
    pass


class Context:
    def __init__(self, region_id, config=None, workspace=None, cache_dir=None, options=None, log=print):
        self.config = config or config_mod.Config()
        self.region = self.config.region(region_id)
        self.frame = frame_for_region(self.config, self.region)
        self.workspace = workspace or os.path.join(config_mod.PACKAGE_ROOT, "build", region_id)
        self.cache_dir = cache_dir or os.path.join(config_mod.PACKAGE_ROOT, "cache")
        self.options = options or {}
        self.log = log
        self._cache = {}

    def path(self, *parts):
        return os.path.join(self.workspace, *parts)

    def read(self, name):
        if name in self._cache:
            return self._cache[name]
        full = self.path(name)
        if not os.path.exists(full):
            raise StageError("%s is missing: run the stage that writes it first (order: %s)" % (full, ", ".join(STAGE_ORDER)))
        data = config_mod.load_json(full)
        self._cache[name] = data
        return data

    def write(self, name, data, indent=None):
        config_mod.write_json(self.path(name), data, indent=indent)
        self._cache[name] = data

    def exists(self, name):
        return name in self._cache or os.path.exists(self.path(name))

    @property
    def export_dir(self):
        return self.path("export")


def stage_module(name):
    from . import (
        attribution,
        boundary_guard,
        buildings,
        clean,
        export,
        extract,
        history_import,
        navigation,
        props,
        roads,
        scale,
        terrain,
        tile,
        water,
    )

    modules = {
        "extract": extract,
        "clean": clean,
        "scale": scale,
        "tile": tile,
        "terrain": terrain,
        "roads": roads,
        "water": water,
        "buildings": buildings,
        "props": props,
        "navigation": navigation,
        "history": history_import,
        "export": export,
        "attribution": attribution,
        "guard": boundary_guard,
    }
    if name not in modules:
        raise StageError("unknown stage '%s' (stages: %s, guard, all)" % (name, ", ".join(STAGE_ORDER)))
    return modules[name]


def run_stage(ctx, name):
    start = time.time()
    result = stage_module(name).run(ctx)
    ctx.log("[%s] %s done in %.1fs %s" % (ctx.region["id"], name, time.time() - start, result if result else ""))
    return result


def run_all(ctx, start_at=None, skip=()):
    results = {}
    started = start_at is None
    for name in STAGE_ORDER:
        if not started:
            started = name == start_at
            if not started:
                continue
        if name in skip:
            continue
        results[name] = run_stage(ctx, name)
    return results
