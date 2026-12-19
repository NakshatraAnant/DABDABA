"""Triangle mesh builder for road, sidewalk, marking and building massing meshes.

Meshes are written in Unreal space: centimetres, X = east, Y = south (-north), Z = up, relative to the city centre.
Every vertex carries a normal; the editor's mesh builder (UDabdabaEditorLibrary::BuildStaticMeshFromJson) orients each
triangle to its vertex normals, so winding here only has to be consistent within a triangle.
"""

import math

from . import geo


def to_ue(x, y, z):
    return (round(x * 100.0, 1), round(-y * 100.0, 1), round(z * 100.0, 1))


class MeshBuilder:
    def __init__(self):
        self.sections = {}

    def _section(self, material):
        if material not in self.sections:
            self.sections[material] = {"material": material, "positions": [], "normals": [], "uvs": [], "triangles": []}
        return self.sections[material]

    def add_vertex(self, material, p, n, uv):
        s = self._section(material)
        idx = len(s["positions"]) // 3
        s["positions"].extend(to_ue(*p))
        L = math.sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) or 1.0
        s["normals"].extend((round(n[0] / L, 4), round(-n[1] / L, 4), round(n[2] / L, 4)))
        s["uvs"].extend((round(uv[0], 4), round(uv[1], 4)))
        return idx

    def add_triangle(self, material, a, b, c):
        self._section(material)["triangles"].extend((a, b, c))

    def quad(self, material, p0, p1, p2, p3, normal, uvs):
        i0 = self.add_vertex(material, p0, normal, uvs[0])
        i1 = self.add_vertex(material, p1, normal, uvs[1])
        i2 = self.add_vertex(material, p2, normal, uvs[2])
        i3 = self.add_vertex(material, p3, normal, uvs[3])
        self.add_triangle(material, i0, i1, i2)
        self.add_triangle(material, i0, i2, i3)

    def ribbon(self, material, pts, zs, left, right, z_offset=0.0, uv_scale=1.0, v_span=None):
        """A flat strip along a polyline from `right` (negative = right side) to `left` offsets, in game metres."""
        if len(pts) < 2:
            return
        lp = geo.offset_polyline(pts, left)
        rp = geo.offset_polyline(pts, right)
        acc = 0.0
        width = left - right
        prev = None
        for i in range(len(pts)):
            if i > 0:
                acc += geo.dist(pts[i - 1], pts[i])
            z = zs[i] + z_offset
            u = acc / uv_scale
            il = self.add_vertex(material, (lp[i][0], lp[i][1], z), (0, 0, 1), (u, (v_span or width) / uv_scale))
            ir = self.add_vertex(material, (rp[i][0], rp[i][1], z), (0, 0, 1), (u, 0.0))
            if prev is not None:
                pl, pr = prev
                self.add_triangle(material, pr, ir, il)
                self.add_triangle(material, pr, il, pl)
            prev = (il, ir)

    def kerb(self, material, pts, zs, offset, height, outward_sign):
        """Vertical kerb face along an offset line, facing away from the road."""
        line = geo.offset_polyline(pts, offset)
        acc = 0.0
        for i in range(len(line) - 1):
            a, b = line[i], line[i + 1]
            d = geo.dist(a, b)
            if d < 1e-6:
                continue
            nx, ny = (-(b[1] - a[1]) / d * outward_sign, (b[0] - a[0]) / d * outward_sign)
            self.quad(material, (a[0], a[1], zs[i]), (b[0], b[1], zs[i + 1]), (b[0], b[1], zs[i + 1] + height), (a[0], a[1], zs[i] + height),
                      (nx, ny, 0), ((acc, 0), (acc + d, 0), (acc + d, height), (acc, height)))
            acc += d

    def polygon(self, material, ring, z, normal=(0, 0, 1), uv_scale=1.0):
        poly, tris = geo.triangulate(ring)
        base = []
        for x, y in poly:
            base.append(self.add_vertex(material, (x, y, z), normal, (x / uv_scale, y / uv_scale)))
        for a, b, c in tris:
            if normal[2] >= 0:
                self.add_triangle(material, base[a], base[b], base[c])
            else:
                self.add_triangle(material, base[a], base[c], base[b])

    def extrude(self, wall_material, roof_material, ring, base_z, top_z, uv_scale=3.0, holes=()):
        outer = geo.ensure_ccw(ring)
        hole_rings = [h[::-1] if geo.signed_area(h) > 0 else h for h in (geo.open_ring(x) for x in holes) if len(h) >= 3]
        for r in [outer] + hole_rings:
            self._walls(wall_material, r, base_z, top_z, uv_scale)
        roof = geo.bridge_holes(outer, hole_rings) if hole_rings else outer
        self.polygon(roof_material, roof, top_z, (0, 0, 1), uv_scale)

    def _walls(self, wall_material, ring, base_z, top_z, uv_scale):
        """Walls along a ring; the outward normal is to the right of each edge (CCW outer rings, CW courtyard rings)."""
        n = len(ring)
        acc = 0.0
        for i in range(n):
            a, b = ring[i], ring[(i + 1) % n]
            d = geo.dist(a, b)
            if d < 1e-6:
                continue
            nx, ny = (b[1] - a[1]) / d, -(b[0] - a[0]) / d
            h = top_z - base_z
            self.quad(wall_material, (a[0], a[1], base_z), (b[0], b[1], base_z), (b[0], b[1], top_z), (a[0], a[1], top_z), (nx, ny, 0),
                      ((acc / uv_scale, 0), ((acc + d) / uv_scale, 0), ((acc + d) / uv_scale, h / uv_scale), (acc / uv_scale, h / uv_scale)))
            acc += d

    def is_empty(self):
        return not any(s["triangles"] for s in self.sections.values())

    def to_json(self):
        return {"units": "cm", "axes": "X east, Y south, Z up", "sections": [s for _, s in sorted(self.sections.items()) if s["triangles"]]}

    def triangle_count(self):
        return sum(len(s["triangles"]) // 3 for s in self.sections.values())
