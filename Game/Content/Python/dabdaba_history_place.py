"""Places heritage sites and boards from the history importer (tile manifests, key "history") in the region's map."""

import os

import unreal

import dabdaba_editor_common as bc

STEP = "history"
SITE_CLASS = "/Script/Dabdaba.DabdabaHeritageSite"


def place(site, cls, layer):
    tags = ["DabdabaHeritage", "Heritage." + site["kind"]]
    if site["needs_verification"]:
        tags.append("NeedsVerification")
    actor = bc.spawn(cls, site["location_cm"], site["yaw_deg"], STEP, "Heritage_%s_%s" % (site["place_id"], site["kind"]), "Generated/History", tags, layer)
    actor.set_editor_property("PlaceId", unreal.Name(site["place_id"]))
    # The importer leaves mission_id empty unless the dataset row may be played; a High sensitivity row never has one.
    actor.set_editor_property("MissionId", unreal.Name(site["mission_id"] or "None"))
    actor.set_editor_property("bSafeZone", bool(site["safe_zone"]))
    actor.set_editor_property("bPlaceOfWorship", bool(site["safe_zone"]))
    radius_m = max(site["trigger_radius_m"], site["safe_radius_m"])
    if radius_m > 0:
        actor.set_editor_property("TriggerRadius", float(radius_m * 100.0))


def main():
    args = bc.parse_args()
    folder = bc.export_dir(args.region)
    manifest = bc.read_json(os.path.join(folder, "region_manifest.json"))
    cls = unreal.load_class(None, SITE_CLASS)
    if not cls:
        raise bc.ImportFailed(SITE_CLASS + " not found: build the Dabdaba module first")
    bc.load_map(manifest["map"])
    bc.load_partition_actors()
    bc.clear_generated(STEP)
    layers = bc.zone_data_layers(manifest["data_layers"])
    count = 0
    for tile in manifest["tiles"]:
        for site in bc.read_json(os.path.join(folder, tile["file"]))["history"]:
            place(site, cls, layers.get(tile["data_layer"]))
            count += 1
    bc.save_all()
    bc.log("placed %d heritage sites in %s" % (count, manifest["map"]))


if __name__ == "__main__":
    main()
