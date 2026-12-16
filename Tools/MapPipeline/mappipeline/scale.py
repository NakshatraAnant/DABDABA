"""Scale stage: geographic coordinates to game metres.

Model (README "Projection and scale"):

1. Project with the national LCC (geo.LambertConformalConic) and take the offset from the city centre.
2. Divide by the projection's scale factor at the centre and rotate by the meridian convergence, so the local frame is
   true ground metres with +x = east and +y = true north at the city centre.
3. Apply a radial scale field around the centre. Inside `core_radius_m` the map is at 1 : city_ratio (1 : 2). Across
   `transition_m` the inverse scale eases from 1/city_ratio to 1/highway_ratio with a smoothstep, so both the
   position and the scale are continuous. Beyond it, highways and countryside run at 1 : highway_ratio (about 1 : 20).

g(r) is the game distance from the centre for a real distance r. It is the integral of the inverse scale, which has a
closed form, so forward and inverse mappings are exact and fast. Directions from the centre are kept, so every road
keeps its real bearing.

Each city map is its own World Partition world, so frames never need to agree with each other: intercity corridors
are built in their own frames from the same model.
"""

import math

from . import geo


class CityFrame:
    def __init__(self, city_cfg, pipeline_cfg):
        self.id = city_cfg["id"]
        self.lcc = geo.LambertConformalConic.from_config(pipeline_cfg["projection"])
        self.lat0, self.lon0 = city_cfg["centre"]
        self.cx, self.cy = self.lcc.forward(self.lat0, self.lon0)
        self.k = self.lcc.scale_factor(self.lat0)
        self.gamma = self.lcc.convergence(self.lon0)
        self._cos = math.cos(-self.gamma)
        self._sin = math.sin(-self.gamma)
        self.a = 1.0 / float(city_cfg["city_ratio"])
        self.b = 1.0 / float(pipeline_cfg["highway_ratio"])
        self.r_in = float(city_cfg["core_radius_m"])
        self.w = float(city_cfg["transition_m"])
        self.r_out = self.r_in + self.w
        self.g_in = self.a * self.r_in
        self.g_out = self.g_in + self.w * (self.a + self.b) / 2.0
        self.vertical_scale = float(city_cfg.get("vertical_scale", 1.0))
        self.seed = int(city_cfg.get("seed", 0))

    # Real ground metres around the centre --------------------------------------------------------------------------
    def to_local(self, lat, lon):
        x, y = self.lcc.forward(lat, lon)
        dx, dy = (x - self.cx) / self.k, (y - self.cy) / self.k
        return (dx * self._cos - dy * self._sin, dx * self._sin + dy * self._cos)

    def from_local(self, e, n):
        c, s = self._cos, -self._sin
        dx, dy = e * c - n * s, e * s + n * c
        return self.lcc.inverse(self.cx + dx * self.k, self.cy + dy * self.k)

    # Radial scale field ---------------------------------------------------------------------------------------------
    def inverse_scale(self, r):
        """Game metres per real metre at real distance r (1/2 in the core, 1/20 outside)."""
        if r <= self.r_in:
            return self.a
        if r >= self.r_out:
            return self.b
        t = (r - self.r_in) / self.w
        return self.a + (self.b - self.a) * (3 * t * t - 2 * t * t * t)

    def g(self, r):
        if r <= self.r_in:
            return self.a * r
        if r >= self.r_out:
            return self.g_out + self.b * (r - self.r_out)
        t = (r - self.r_in) / self.w
        return self.g_in + self.a * (r - self.r_in) + (self.b - self.a) * self.w * (t ** 3 - t ** 4 / 2.0)

    def g_inv(self, G):
        if G <= self.g_in:
            return G / self.a
        if G >= self.g_out:
            return self.r_out + (G - self.g_out) / self.b
        lo, hi = self.r_in, self.r_out
        r = self.r_in + (G - self.g_in) / ((self.a + self.b) / 2.0)
        for _ in range(60):  # Newton with a bisection safety net; g is strictly increasing
            r = min(max(r, lo), hi)
            f = self.g(r) - G
            if abs(f) < 1e-9:
                break
            if f > 0:
                hi = r
            else:
                lo = r
            r = r - f / self.inverse_scale(r)
            if not (lo < r < hi):
                r = (lo + hi) / 2.0
        return r

    def scale_local(self, e, n):
        r = math.hypot(e, n)
        if r < 1e-12:
            return (0.0, 0.0)
        if r <= self.r_in:
            return (e * self.a, n * self.a)
        f = self.g(r) / r
        return (e * f, n * f)

    def unscale_local(self, x, y):
        G = math.hypot(x, y)
        if G < 1e-12:
            return (0.0, 0.0)
        if G <= self.g_in:
            return (x / self.a, y / self.a)
        f = self.g_inv(G) / G
        return (x * f, y * f)

    # Full mapping ---------------------------------------------------------------------------------------------------
    def to_game(self, lat, lon):
        return self.scale_local(*self.to_local(lat, lon))

    def to_geo(self, x, y):
        return self.from_local(*self.unscale_local(x, y))

    def height_to_game(self, metres):
        return metres * self.vertical_scale


def frame_for_region(config, region):
    return CityFrame(config.city(region["city"]), config.pipeline)


def project_ring(frame, ring_lonlat, nd=3):
    return [tuple(round(v, nd) for v in frame.to_game(lat, lon)) for lon, lat in ring_lonlat]


def region_game_bbox(frame, region, densify=16):
    """Game-space polygon of the region's lat/lon box (edges densified because the mapping can bend them)."""
    b = region["bbox"]
    corners = [(b["west"], b["south"]), (b["east"], b["south"]), (b["east"], b["north"]), (b["west"], b["north"])]
    ring = []
    for i in range(4):
        (x0, y0), (x1, y1) = corners[i], corners[(i + 1) % 4]
        for k in range(densify):
            t = k / float(densify)
            lon, lat = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
            ring.append(frame.to_game(lat, lon))
    return ring


def scale_feature(frame, feature):
    """Returns a copy of a clean feature with game-space coordinates in `xy` (lon/lat kept in `ll` for history)."""
    out = dict(feature)
    out["xy"] = [[round(c, 3) for c in frame.to_game(lat, lon)] for lon, lat in feature["coords"]]
    del out["coords"]
    if "holes" in out:
        out["holes_xy"] = [[[round(c, 3) for c in frame.to_game(lat, lon)] for lon, lat in h] for h in feature["holes"]]
        del out["holes"]
    return out


def run(ctx):
    """Scale stage: clean.json -> scaled.json."""
    clean = ctx.read("clean.json")
    frame = ctx.frame
    features = [scale_feature(frame, f) for f in clean["features"]]
    nodes = {}
    for nid, (lon, lat) in clean["road_graph"]["nodes"].items():
        x, y = frame.to_game(lat, lon)
        nodes[nid] = [round(x, 3), round(y, 3)]
    edges = []
    for e in clean["road_graph"]["edges"]:
        ee = dict(e)
        ee["xy"] = [[round(c, 3) for c in frame.to_game(lat, lon)] for lon, lat in e["coords"]]
        del ee["coords"]
        edges.append(ee)
    signals = [[round(c, 3) for c in frame.to_game(lat, lon)] for lon, lat in clean["road_graph"].get("signals", [])]
    bbox_ring = [[round(x, 3), round(y, 3)] for x, y in region_game_bbox(frame, ctx.region)]
    out = {
        "region": ctx.region["id"],
        "city": frame.id,
        "frame": frame_description(frame),
        "bbox_game": bbox_ring,
        "features": features,
        "road_graph": {"nodes": nodes, "edges": edges, "signals": signals},
    }
    ctx.write("scaled.json", out)
    return {"features": len(features), "road_edges": len(edges), "game_area_km2": round(abs(geo.signed_area(bbox_ring)) / 1e6, 4)}


def frame_description(frame):
    return {
        "city": frame.id,
        "centre_lat": frame.lat0,
        "centre_lon": frame.lon0,
        "lcc_scale_factor": frame.k,
        "convergence_deg": math.degrees(frame.gamma),
        "city_ratio": 1.0 / frame.a,
        "highway_ratio": 1.0 / frame.b,
        "core_radius_m": frame.r_in,
        "transition_m": frame.w,
        "vertical_scale": frame.vertical_scale,
        "axes": "x = east, y = true north at the centre, metres; Unreal: X = x*100, Y = -y*100 (cm)",
    }
