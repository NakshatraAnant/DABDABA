"""Writes Content/World/Look/Export/look_export.json: what Tools/LookCheck/check_materials.mjs checks, here and in CI.
Run from Tools > Dabdaba > Export Look Data after changing materials or meshes, and commit the file.

Values come from the textures themselves: the 5th and 95th percentile of brightness and roughness times the instance's own
numbers, and how much of the surface is metal. Texel density comes from a sample of each mesh's triangles.
"""

import json
import math
import os
import struct
import tempfile
import zlib

import unreal

import dabdaba_editor_common as bc

CONTENT = "/Game/World"
SAMPLE_PIXELS = 20000
SAMPLE_TRIANGLES = 2000


# Plain maths, tested outside the editor by Tools/MapPipeline/tests/test_look_scripts.py.

def read_png(data):
    """Pixels of an 8 or 16 bit PNG as (width, height, channels, rows of bytes, bytes per value). Enough for Unreal's exporter."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    at, packed, header = 8, b"", None
    while at < len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + size]
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            packed += body
        at += 12 + size
    width, height, depth, colour, _, _, interlaced = header
    channels = {0: 1, 2: 3, 4: 2, 6: 4}.get(colour)
    if channels is None or depth not in (8, 16) or interlaced:
        raise ValueError("unsupported PNG")
    unit = depth // 8
    step, stride = channels * unit, width * channels * unit
    raw, rows, previous = zlib.decompress(packed), [], bytearray(stride)
    for y in range(height):
        method = raw[y * (stride + 1)]
        row = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            left = row[i - step] if i >= step else 0
            up = previous[i]
            corner = previous[i - step] if i >= step else 0
            if method == 1:
                row[i] = (row[i] + left) & 255
            elif method == 2:
                row[i] = (row[i] + up) & 255
            elif method == 3:
                row[i] = (row[i] + (left + up) // 2) & 255
            elif method == 4:
                p = left + up - corner
                near = min((abs(p - left), 0, left), (abs(p - up), 1, up), (abs(p - corner), 2, corner))
                row[i] = (row[i] + near[2]) & 255
        rows.append(bytes(row))
        previous = row
    return width, height, channels, rows, unit


def sample(png, count=SAMPLE_PIXELS):
    """About `count` pixels spread over the picture, each a tuple of 0..255 values."""
    width, height, channels, rows, unit = png
    every = max(1, int(math.sqrt(width * height / float(count))))
    out = []
    for y in range(0, height, every):
        for x in range(0, width, every):
            start = x * channels * unit
            pixel = tuple(rows[y][start + c * unit] for c in range(channels))
            out.append(pixel if channels >= 3 else (pixel[0],) * 3)
    return out


def percentile(values, share):
    ordered = sorted(values)
    return ordered[min(len(ordered) - 1, int(share * len(ordered)))]


def to_srgb(linear):
    linear = min(max(linear, 0.0), 1.0)
    return 255.0 * (12.92 * linear if linear <= 0.0031308 else 1.055 * linear ** (1 / 2.4) - 0.055)


def to_linear(srgb):
    v = srgb / 255.0
    return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4


def material_values(base, orm, tint, roughness_scale):
    """base and orm are sampled pixels; tint is linear."""
    bright = [to_srgb(0.2126 * to_linear(p[0]) * tint[0] + 0.7152 * to_linear(p[1]) * tint[1] + 0.0722 * to_linear(p[2]) * tint[2]) for p in base]
    rough = [min(1.0, p[1] / 255.0 * roughness_scale) for p in orm]
    metal = [p[2] / 255.0 for p in orm]
    return {
        "albedo_srgb": [int(round(percentile(bright, 0.05))), int(round(percentile(bright, 0.95)))],
        "roughness": [round(percentile(rough, 0.05), 3), round(percentile(rough, 0.95), 3)],
        "metallic_share": round(sum(m > 0.8 for m in metal) / float(len(metal)), 4),
        "metallic_mixed_share": round(sum(0.2 <= m <= 0.8 for m in metal) / float(len(metal)), 4),
    }


def density(triangles, texture_px, tiling):
    """Median pixels a metre. Each triangle is (three points in cm, three UVs)."""
    found = []
    for (a, b, c), (p, q, r) in triangles:
        u, v = [b[i] - a[i] for i in range(3)], [c[i] - a[i] for i in range(3)]
        cross = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        area = math.sqrt(sum(x * x for x in cross)) / 2.0
        uv = abs((q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0])) / 2.0
        if area > 1.0:
            found.append(math.sqrt(uv / area) * 100.0 * texture_px * tiling)
    return percentile(found, 0.5) if found else 0.0


# Editor side.

def pixels(texture, folder):
    path = os.path.join(folder, texture.get_name() + ".png")
    task = unreal.AssetExportTask()
    for key, value in (("object", texture), ("filename", path), ("automated", True), ("prompt", False), ("replace_identical", True), ("exporter", unreal.TextureExporterPNG())):
        task.set_editor_property(key, value)
    if not unreal.Exporter.run_asset_export_task(task):
        raise bc.ImportFailed("could not read the pixels of " + texture.get_path_name())
    with open(path, "rb") as f:
        return sample(read_png(f.read()))


def master_of(instance):
    name = instance.get_base_material().get_name()
    return name[2:].lower() if name.startswith("M_") else ""


def export_material(instance, folder):
    lib = unreal.MaterialEditingLibrary
    tint = lib.get_material_instance_vector_parameter_value(instance, "Tint")
    values = material_values(pixels(lib.get_material_instance_texture_parameter_value(instance, "BaseMap"), folder),
                             pixels(lib.get_material_instance_texture_parameter_value(instance, "OrmMap"), folder),
                             (tint.r, tint.g, tint.b), lib.get_material_instance_scalar_parameter_value(instance, "RoughnessScale"))
    return dict(values, asset=instance.get_path_name(), master=master_of(instance))


def mesh_triangles(mesh):
    description = mesh.get_static_mesh_description(0)
    total = description.get_triangle_count()
    out = []
    for index in range(0, total, max(1, total // SAMPLE_TRIANGLES)):
        triangle = unreal.TriangleID(index)
        if description.is_triangle_valid(triangle):
            corners = description.get_triangle_vertex_instances(triangle)
            points = [description.get_vertex_position(description.get_vertex_instance_vertex(c)) for c in corners]
            uvs = [description.get_vertex_instance_uv(c, 0) for c in corners]
            out.append(([(p.x, p.y, p.z) for p in points], [(t.x, t.y) for t in uvs]))
    return out


def export_mesh(mesh, caps):
    material = mesh.get_material(0)
    if not isinstance(material, unreal.MaterialInstanceConstant) or not master_of(material):
        return None  # The material check reports these.
    lib = unreal.MaterialEditingLibrary
    texture = lib.get_material_instance_texture_parameter_value(material, "BaseMap")
    tiling = lib.get_material_instance_scalar_parameter_value(material, "Tiling")
    size = max(texture.blueprint_get_size_x(), texture.blueprint_get_size_y())
    triangles = mesh_triangles(mesh)
    return {"asset": mesh.get_path_name(), "texel_density": {tier: round(density(triangles, min(size, cap), tiling), 1) for tier, cap in caps.items()}}


def main():
    caps = bc.read_json(os.path.join(bc.repo_root(), "data", "tables", "look.json"))["pbr"]["texture_cap_px"]
    materials, meshes = [], []
    with tempfile.TemporaryDirectory() as folder:
        for path in sorted(str(p) for p in unreal.EditorAssetLibrary.list_assets(CONTENT, True, False)):
            asset = unreal.load_asset(path)
            if isinstance(asset, unreal.MaterialInstanceConstant):
                # A surface that still shows the plain white square has no art to judge.
                base = unreal.MaterialEditingLibrary.get_material_instance_texture_parameter_value(asset, "BaseMap") if master_of(asset) else None
                if base is None and master_of(asset) == "":
                    materials.append({"asset": path, "master": "", "albedo_srgb": [0, 0], "roughness": [0, 0], "metallic_share": 0, "metallic_mixed_share": 0})
                elif base and str(base.get_path_name()).startswith("/Game/"):
                    materials.append(export_material(asset, folder))
            elif isinstance(asset, unreal.StaticMesh):
                found = export_mesh(asset, caps)
                if found:
                    meshes.append(found)
    target = os.path.join(bc.repo_root(), "Game", "Content", "World", "Look", "Export", "look_export.json")
    os.makedirs(os.path.dirname(target), exist_ok=True)
    with open(target, "w", encoding="utf-8", newline="\n") as f:
        json.dump({"materials": materials, "meshes": meshes}, f, indent=1, sort_keys=True)
        f.write("\n")
    bc.log("%d materials and %d meshes exported. Now run: node Tools/LookCheck/check_materials.mjs" % (len(materials), len(meshes)))


if __name__ == "__main__":
    main()
