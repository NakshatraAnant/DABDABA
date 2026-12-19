"""Bakes Content/Data/Generated/*.json into /Game/Data/DT_<TableId> for designers (docs/dev/CONTRACTS.md, section 2).

The game reads the JSON at start-up, so these assets are for browsing; edit data/tables and bake again, never the asset.
"""

import os

import unreal

import dabdaba_editor_common as bc

ASSET_DIR = "/Game/Data"


def bake(info, generated):
    table_id = str(info.get_editor_property("table_id"))
    source = os.path.join(generated, os.path.basename(str(info.get_editor_property("file_name"))))
    if not source.endswith(".json"):
        source += ".json"
    if not os.path.exists(source):
        return "%s: %s is missing (run Scripts/build_data)" % (table_id, source)
    struct = unreal.load_object(None, str(info.get_editor_property("row_struct_path")))
    if not struct:
        return "%s: row struct not found" % table_id
    name = "DT_" + table_id
    path = "%s/%s" % (ASSET_DIR, name)
    if bc.asset_exists(path):
        table = unreal.load_asset(path)
    else:
        factory = unreal.DataTableFactory()
        factory.set_editor_property("struct", struct)
        table = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, ASSET_DIR, unreal.DataTable, factory)
    if not table:
        return "%s: could not create %s" % (table_id, path)
    if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_file(table, source, struct):
        return "%s: import failed" % table_id
    rows = len(unreal.DataTableFunctionLibrary.get_data_table_row_names(table))
    expected = len(bc.read_json(source))
    if rows != expected:
        return "%s: %d rows imported, %d in the source" % (table_id, rows, expected)
    unreal.EditorAssetLibrary.save_loaded_asset(table)
    return ""


def main():
    generated = os.path.join(bc.repo_root(), "Game", "Content", "Data", "Generated")
    tables = unreal.DabdabaEditorLibrary.get_content_table_registrations()
    if not tables:
        raise bc.ImportFailed("no content tables are registered")
    errors = [e for e in (bake(info, generated) for info in tables) if e]
    if errors:
        raise bc.ImportFailed("; ".join(errors))
    bc.log("baked %d tables into %s" % (len(tables), ASSET_DIR))


if __name__ == "__main__":
    main()
