"""Geodesy and planar geometry used by every stage (standard library only, DECISIONS.md D-048).

National projection: Lambert Conformal Conic on WGS 84 with the parameters of EPSG:7755 ("WGS 84 / India NSF LCC"):
latitude of origin 24 N, central meridian 80 E, standard parallels 12.472955 N and 35.1728044444 N, false easting and
northing 4,000,000 m. It is conformal, so local shapes and angles are kept everywhere in India; the small scale error is
removed per city by dividing by the projection's scale factor at the city centre (see scale.py).
"""

import math

WGS84_A = 6378137.0
WGS84_F = 1.0 / 298.257223563
WGS84_E2 = WGS84_F * (2.0 - WGS84_F)
WGS84_E = math.sqrt(WGS84_E2)


class LambertConformalConic:
    """Ellipsoidal Lambert Conformal Conic, two standard parallels (Snyder, Map Projections: A Working Manual, 15)."""

    def __init__(self, lat0, lon0, lat1, lat2, false_easting=0.0, false_northing=0.0, a=WGS84_A, e=WGS84_E):
        self.a = a
        self.e = e
        self.lon0 = math.radians(lon0)
        self.x0 = false_easting
        self.y0 = false_northing
        phi1, phi2, phi0 = math.radians(lat1), math.radians(lat2), math.radians(lat0)
        m1, m2 = self._m(phi1), self._m(phi2)
        t1, t2, t0 = self._t(phi1), self._t(phi2), self._t(phi0)
        if abs(phi1 - phi2) < 1e-12:
            self.n = math.sin(phi1)
        else:
            self.n = (math.log(m1) - math.log(m2)) / (math.log(t1) - math.log(t2))
        self.F = m1 / (self.n * t1 ** self.n)
        self.rho0 = a * self.F * t0 ** self.n

    @classmethod
    def from_config(cls, cfg):
        return cls(cfg["lat0"], cfg["lon0"], cfg["lat1"], cfg["lat2"], cfg.get("false_easting", 0.0), cfg.get("false_northing", 0.0))

    def _m(self, phi):
        s = math.sin(phi)
        return math.cos(phi) / math.sqrt(1.0 - self.e * self.e * s * s)

    def _t(self, phi):
        s = math.sin(phi)
        return math.tan(math.pi / 4.0 - phi / 2.0) / ((1.0 - self.e * s) / (1.0 + self.e * s)) ** (self.e / 2.0)

    def forward(self, lat, lon):
        phi = math.radians(lat)
        rho = self.a * self.F * self._t(phi) ** self.n
        theta = self.n * (math.radians(lon) - self.lon0)
        return (self.x0 + rho * math.sin(theta), self.y0 + self.rho0 - rho * math.cos(theta))

    def inverse(self, x, y):
        dx = x - self.x0
        dy = self.rho0 - (y - self.y0)
        rho = math.copysign(math.hypot(dx, dy), self.n)
        if self.n < 0:
            dx, dy = -dx, -dy
        theta = math.atan2(dx, dy)
        t = (rho / (self.a * self.F)) ** (1.0 / self.n)
        phi = math.pi / 2.0 - 2.0 * math.atan(t)
        for _ in range(15):
            s = math.sin(phi)
            nxt = math.pi / 2.0 - 2.0 * math.atan(t * ((1.0 - self.e * s) / (1.0 + self.e * s)) ** (self.e / 2.0))
            if abs(nxt - phi) < 1e-13:
                phi = nxt
                break
            phi = nxt
        return (math.degrees(phi), math.degrees(theta / self.n + self.lon0))

    def scale_factor(self, lat):
        phi = math.radians(lat)
        rho = self.a * self.F * self._t(phi) ** self.n
        return rho * self.n / (self.a * self._m(phi))

    def convergence(self, lon):
        """Angle (radians) from true north to grid north at this longitude."""
        return self.n * (math.radians(lon) - self.lon0)


def haversine_m(lat1, lon1, lat2, lon2):
    r = 6371008.8
    p1, p2 = math.radians(lat1), math.radians(lat2)
    dp, dl = p2 - p1, math.radians(lon2 - lon1)
    h = math.sin(dp / 2) ** 2 + math.cos(p1) * math.cos(p2) * math.sin(dl / 2) ** 2
    return 2 * r * math.asin(math.sqrt(h))


# ----------------------------------------------------------------------------------------------------------------------
# Planar geometry. Points are (x, y) tuples or 2-element lists.


def dist(a, b):
    return math.hypot(b[0] - a[0], b[1] - a[1])


def polyline_length(pts):
    return sum(dist(pts[i], pts[i + 1]) for i in range(len(pts) - 1))


def signed_area(ring):
    """Shoelace area; positive for counter-clockwise rings. The ring may or may not repeat its first point."""
    n = len(ring)
    if n < 3:
        return 0.0
    s = 0.0
    for i in range(n):
        x1, y1 = ring[i]
        x2, y2 = ring[(i + 1) % n]
        s += x1 * y2 - x2 * y1
    return s / 2.0


def open_ring(ring):
    """Drops the closing point of a closed ring."""
    if len(ring) > 1 and ring[0][0] == ring[-1][0] and ring[0][1] == ring[-1][1]:
        return list(ring[:-1])
    return list(ring)


def ensure_ccw(ring):
    ring = open_ring(ring)
    return ring if signed_area(ring) >= 0 else ring[::-1]


def centroid(ring):
    ring = open_ring(ring)
    a = signed_area(ring)
    if abs(a) < 1e-9:
        n = len(ring)
        return (sum(p[0] for p in ring) / n, sum(p[1] for p in ring) / n)
    cx = cy = 0.0
    n = len(ring)
    for i in range(n):
        x1, y1 = ring[i]
        x2, y2 = ring[(i + 1) % n]
        c = x1 * y2 - x2 * y1
        cx += (x1 + x2) * c
        cy += (y1 + y2) * c
    return (cx / (6 * a), cy / (6 * a))


def point_in_polygon(p, ring):
    x, y = p
    inside = False
    n = len(ring)
    j = n - 1
    for i in range(n):
        xi, yi = ring[i]
        xj, yj = ring[j]
        if (yi > y) != (yj > y):
            xc = xi + (y - yi) * (xj - xi) / (yj - yi)
            if x < xc:
                inside = not inside
        j = i
    return inside


def bbox_of(pts):
    xs = [p[0] for p in pts]
    ys = [p[1] for p in pts]
    return (min(xs), min(ys), max(xs), max(ys))


def point_segment_distance(p, a, b):
    ax, ay = a
    bx, by = b
    dx, dy = bx - ax, by - ay
    L2 = dx * dx + dy * dy
    if L2 == 0:
        return dist(p, a), 0.0
    t = max(0.0, min(1.0, ((p[0] - ax) * dx + (p[1] - ay) * dy) / L2))
    return math.hypot(p[0] - (ax + t * dx), p[1] - (ay + t * dy)), t


def douglas_peucker(pts, tol, keep=None):
    """Simplifies a polyline; indices in `keep` (e.g. junction nodes) are never removed."""
    if len(pts) <= 2:
        return list(pts)
    keep = keep or set()
    marked = [False] * len(pts)
    marked[0] = marked[-1] = True
    for k in keep:
        if 0 <= k < len(pts):
            marked[k] = True
    anchors = [i for i, m in enumerate(marked) if m]
    for s, e in zip(anchors, anchors[1:]):
        stack = [(s, e)]
        while stack:
            i0, i1 = stack.pop()
            best, idx = -1.0, -1
            for i in range(i0 + 1, i1):
                d, _ = point_segment_distance(pts[i], pts[i0], pts[i1])
                if d > best:
                    best, idx = d, i
            if idx >= 0 and best > tol:
                marked[idx] = True
                stack.append((i0, idx))
                stack.append((idx, i1))
    return [p for p, m in zip(pts, marked) if m]


def clip_segment_rect(a, b, rect):
    """Liang-Barsky. Returns the clipped (a, b) or None."""
    x0, y0, x1, y1 = rect
    dx, dy = b[0] - a[0], b[1] - a[1]
    t0, t1 = 0.0, 1.0
    for p, q in ((-dx, a[0] - x0), (dx, x1 - a[0]), (-dy, a[1] - y0), (dy, y1 - a[1])):
        if p == 0:
            if q < 0:
                return None
        else:
            r = q / p
            if p < 0:
                if r > t1:
                    return None
                t0 = max(t0, r)
            else:
                if r < t0:
                    return None
                t1 = min(t1, r)
    return ((a[0] + t0 * dx, a[1] + t0 * dy), (a[0] + t1 * dx, a[1] + t1 * dy))


def clip_polyline_rect(pts, rect):
    """Clips a polyline to a rectangle; returns a list of polylines (pieces inside)."""
    pieces = []
    cur = []
    for i in range(len(pts) - 1):
        c = clip_segment_rect(pts[i], pts[i + 1], rect)
        if c is None:
            if len(cur) >= 2:
                pieces.append(cur)
            cur = []
            continue
        a, b = c
        if cur and dist(cur[-1], a) < 1e-9:
            cur.append(b)
        else:
            if len(cur) >= 2:
                pieces.append(cur)
            cur = [a, b]
        if dist(b, pts[i + 1]) > 1e-9:  # left the rectangle
            if len(cur) >= 2:
                pieces.append(cur)
            cur = []
    if len(cur) >= 2:
        pieces.append(cur)
    return [p for p in pieces if polyline_length(p) > 1e-6]


def clip_polygon_rect(ring, rect):
    """Sutherland-Hodgman against an axis-aligned rectangle (the clip window is convex, the subject may be concave)."""
    x0, y0, x1, y1 = rect
    out = open_ring(ring)
    edges = (
        (lambda p: p[0] >= x0, lambda a, b: _ix(a, b, x=x0)),
        (lambda p: p[0] <= x1, lambda a, b: _ix(a, b, x=x1)),
        (lambda p: p[1] >= y0, lambda a, b: _ix(a, b, y=y0)),
        (lambda p: p[1] <= y1, lambda a, b: _ix(a, b, y=y1)),
    )
    for inside, inter in edges:
        if not out:
            break
        src, out = out, []
        prev = src[-1]
        for cur in src:
            if inside(cur):
                if not inside(prev):
                    out.append(inter(prev, cur))
                out.append(cur)
            elif inside(prev):
                out.append(inter(prev, cur))
            prev = cur
    return out if len(out) >= 3 and abs(signed_area(out)) > 1e-6 else []


def _ix(a, b, x=None, y=None):
    if x is not None:
        t = (x - a[0]) / (b[0] - a[0])
        return (x, a[1] + t * (b[1] - a[1]))
    t = (y - a[1]) / (b[1] - a[1])
    return (a[0] + t * (b[0] - a[0]), y)


def segments_intersect(p1, p2, p3, p4):
    def orient(a, b, c):
        v = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        return 0 if abs(v) < 1e-12 else (1 if v > 0 else -1)

    o1, o2, o3, o4 = orient(p1, p2, p3), orient(p1, p2, p4), orient(p3, p4, p1), orient(p3, p4, p2)
    return o1 != o2 and o3 != o4 and 0 not in (o1, o2, o3, o4)


def is_simple_polygon(ring):
    ring = open_ring(ring)
    n = len(ring)
    if n < 3:
        return False
    for i in range(n):
        a1, a2 = ring[i], ring[(i + 1) % n]
        for j in range(i + 2, n):
            if i == 0 and j == n - 1:
                continue
            if segments_intersect(a1, a2, ring[j], ring[(j + 1) % n]):
                return False
    return True


def convex_hull(pts):
    pts = sorted(set((p[0], p[1]) for p in pts))
    if len(pts) <= 2:
        return pts

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])

    lower, upper = [], []
    for p in pts:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
            lower.pop()
        lower.append(p)
    for p in reversed(pts):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
            upper.pop()
        upper.append(p)
    return lower[:-1] + upper[:-1]


def triangulate(ring):
    """Ear clipping for a simple polygon. Returns index triples into the counter-clockwise version of `ring`."""
    poly = [tuple(p) for p in ensure_ccw(ring)]
    n = len(poly)
    if n < 3:
        return poly, []
    idx = list(range(n))
    tris = []

    def is_convex(a, b, c):
        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) > 1e-12

    def inside_tri(p, a, b, c):
        d1 = (p[0] - b[0]) * (a[1] - b[1]) - (a[0] - b[0]) * (p[1] - b[1])
        d2 = (p[0] - c[0]) * (b[1] - c[1]) - (b[0] - c[0]) * (p[1] - c[1])
        d3 = (p[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (p[1] - a[1])
        neg = d1 < 0 or d2 < 0 or d3 < 0
        pos = d1 > 0 or d2 > 0 or d3 > 0
        return not (neg and pos)

    guard = 0
    while len(idx) > 3 and guard < n * n:
        guard += 1
        clipped = False
        m = len(idx)
        for k in range(m):
            i0, i1, i2 = idx[(k - 1) % m], idx[k], idx[(k + 1) % m]
            a, b, c = poly[i0], poly[i1], poly[i2]
            if not is_convex(a, b, c):
                continue
            if any(inside_tri(poly[j], a, b, c) for j in idx if j not in (i0, i1, i2) and poly[j] not in (a, b, c)):
                continue
            tris.append((i0, i1, i2))
            idx.pop(k)
            clipped = True
            break
        if not clipped:
            break  # degenerate remainder (collinear points): fan the rest below
    if len(idx) >= 3:
        for k in range(1, len(idx) - 1):
            tris.append((idx[0], idx[k], idx[k + 1]))
    return poly, tris


def bridge_holes(outer, holes):
    """Merges holes into the outer ring through bridge edges so ear clipping can triangulate a polygon with courtyards.

    Outer is made counter-clockwise and holes clockwise. Each hole (rightmost first) is joined from its rightmost vertex
    to the nearest outer vertex whose connecting segment crosses no edge of the polygon.
    """
    ring = [tuple(p) for p in ensure_ccw(outer)]
    hole_rings = []
    for h in holes:
        h = [tuple(p) for p in open_ring(h)]
        if len(h) >= 3:
            hole_rings.append(h if signed_area(h) < 0 else h[::-1])
    hole_rings.sort(key=lambda h: -max(p[0] for p in h))
    for h in hole_rings:
        hi = max(range(len(h)), key=lambda k: (h[k][0], h[k][1]))
        hp = h[hi]
        edges = []
        for r in [ring] + hole_rings:
            for k in range(len(r)):
                edges.append((r[k], r[(k + 1) % len(r)]))
        best = None
        for oi, op in enumerate(ring):
            d = dist(hp, op)
            if best is not None and d >= best[0]:
                continue
            blocked = False
            for a, b in edges:
                if a in (hp, op) or b in (hp, op):
                    continue
                if segments_intersect(hp, op, a, b):
                    blocked = True
                    break
            if not blocked:
                best = (d, oi)
        if best is None:
            continue
        oi = best[1]
        loop = h[hi:] + h[:hi] + [hp]
        ring = ring[:oi + 1] + loop + [ring[oi]] + ring[oi + 1:]
    return ring


def offset_polyline(pts, offset, miter_limit=3.0):
    """Offsets a polyline to the left (positive) or right (negative) with mitred joins."""
    n = len(pts)
    if n < 2:
        return list(pts)
    normals = []
    for i in range(n - 1):
        dx, dy = pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1]
        L = math.hypot(dx, dy) or 1.0
        normals.append((-dy / L, dx / L))
    out = []
    for i in range(n):
        if i == 0:
            nx, ny = normals[0]
            out.append((pts[0][0] + nx * offset, pts[0][1] + ny * offset))
        elif i == n - 1:
            nx, ny = normals[-1]
            out.append((pts[-1][0] + nx * offset, pts[-1][1] + ny * offset))
        else:
            n1, n2 = normals[i - 1], normals[i]
            mx, my = n1[0] + n2[0], n1[1] + n2[1]
            ml = math.hypot(mx, my)
            if ml < 1e-9:
                mx, my, scale = n1[0], n1[1], 1.0
            else:
                mx, my = mx / ml, my / ml
                cosh = mx * n1[0] + my * n1[1]
                scale = min(1.0 / max(cosh, 1e-9), miter_limit)
            out.append((pts[i][0] + mx * offset * scale, pts[i][1] + my * offset * scale))
    return out


def resample(pts, spacing, start_offset=0.0):
    """Points every `spacing` along a polyline with the local direction (x, y, yaw_degrees)."""
    out = []
    if len(pts) < 2 or spacing <= 0:
        return out
    pos = start_offset
    acc = 0.0
    for i in range(len(pts) - 1):
        a, b = pts[i], pts[i + 1]
        L = dist(a, b)
        if L == 0:
            continue
        yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
        while pos <= acc + L + 1e-9:
            t = (pos - acc) / L
            out.append((a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]), yaw))
            pos += spacing
        acc += L
    return out


def point_along(pts, distance_from_start):
    acc = 0.0
    for i in range(len(pts) - 1):
        L = dist(pts[i], pts[i + 1])
        if acc + L >= distance_from_start and L > 0:
            t = (distance_from_start - acc) / L
            return (pts[i][0] + t * (pts[i + 1][0] - pts[i][0]), pts[i][1] + t * (pts[i + 1][1] - pts[i][1]))
        acc += L
    return tuple(pts[-1])


def trim_polyline(pts, start, end):
    """Sub-polyline between distances `start` and `total - end` from the first point."""
    total = polyline_length(pts)
    s, e = start, total - end
    if e - s <= 1e-6:
        return []
    out = [point_along(pts, s)]
    acc = 0.0
    for i in range(len(pts) - 1):
        L = dist(pts[i], pts[i + 1])
        acc += L
        if s < acc < e:
            out.append(tuple(pts[i + 1]))
    out.append(point_along(pts, e))
    return out


class GridIndex:
    """Uniform grid for neighbour queries (points or boxes)."""

    def __init__(self, cell):
        self.cell = float(cell)
        self.cells = {}

    def _key(self, x, y):
        return (int(math.floor(x / self.cell)), int(math.floor(y / self.cell)))

    def insert_point(self, x, y, item):
        self.cells.setdefault(self._key(x, y), []).append((x, y, item))

    def insert_box(self, box, item):
        box = tuple(box)
        kx0, ky0 = self._key(box[0], box[1])
        kx1, ky1 = self._key(box[2], box[3])
        for kx in range(kx0, kx1 + 1):
            for ky in range(ky0, ky1 + 1):
                self.cells.setdefault((kx, ky), []).append((box, None, item))

    def query(self, x, y, radius):
        kx0, ky0 = self._key(x - radius, y - radius)
        kx1, ky1 = self._key(x + radius, y + radius)
        seen = set()
        for kx in range(kx0, kx1 + 1):
            for ky in range(ky0, ky1 + 1):
                for entry in self.cells.get((kx, ky), ()):
                    if entry[1] is None:  # a box is stored in every cell it touches: report it once
                        key = id(entry[0])
                        if key in seen:
                            continue
                        seen.add(key)
                    yield entry
