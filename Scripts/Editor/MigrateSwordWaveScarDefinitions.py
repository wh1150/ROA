"""Run migrate() for a dry run; after the native restart, migrate(apply=True) applies it."""
import datetime
import json
import os
import re
import shutil

import unreal


FIELDS = (
    "scar_material", "scar_width", "scar_length_scale", "scar_fade_delay",
    "scar_sample_distance", "scar_spawn_distance",
)
ROOT = "/Game/Ter/Player/Combat/SwordWave"


def legacy_values(defaults):
    # The old actor fields are intentionally private after the native migration.
    data = json.loads(unreal.CURemoteLibrary.describe_object(defaults.get_path_name()))
    if not data.get("success"):
        raise RuntimeError(f"Cannot inspect legacy defaults: {defaults.get_path_name()}")
    properties = data["properties"]
    values = {}
    for key in FIELDS:
        words = key.split("_")
        name = words[0] + "".join(word.title() for word in words[1:])
        value = properties[name]
        if key == "scar_material":
            if value in (None, "None"):
                value = None
            else:
                match = re.search(r"'([^']+)'", value)
                value = match.group(1) if match else value
        values[key] = value
    return values


def migrate(apply=False):
    parent = getattr(unreal, "TerSwordWaveScarDefinition", None)
    plan = []
    for form in ("Slash", "Thrust"):
        for size in ("Small", "Medium", "Large"):
            path = f"{ROOT}/BP_SwordWave_{form}_{size}"
            cls = unreal.EditorAssetLibrary.load_blueprint_class(path)
            if not cls:
                raise RuntimeError(f"Missing projectile: {path}")
            defaults = unreal.get_default_object(cls)
            if parent and defaults.get_editor_property("scar_class"):
                continue
            values = legacy_values(defaults)
            if not values["scar_material"]:
                continue
            scar_path = f"{ROOT}/Decals/BP_SwordWaveScar_{form}_{size}"
            if unreal.EditorAssetLibrary.does_asset_exist(scar_path):
                raise RuntimeError(f"Will not overwrite existing scar BP: {scar_path}")
            plan.append({"projectile": path, "scar": scar_path, "values": values})

    report = {"apply": apply, "native_class_available": parent is not None, "plan": plan}
    print(json.dumps(report, ensure_ascii=False, indent=2))
    if not apply:
        return report
    if not parent:
        raise RuntimeError("Rebuild the native code and restart the editor before applying.")
    if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world():
        raise RuntimeError("End PIE before migrating assets.")

    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    backup = os.path.join(unreal.Paths.convert_relative_path_to_full(
        unreal.Paths.project_saved_dir()), "Automation", "SwordWaveScarNotify", stamp)
    os.makedirs(backup, exist_ok=True)
    with open(os.path.join(backup, "plan.json"), "w", encoding="utf-8") as file:
        json.dump(report, file, ensure_ascii=False, indent=2)

    for row in plan:
        relative = row["projectile"].removeprefix("/Game/") + ".uasset"
        source = os.path.join(unreal.Paths.convert_relative_path_to_full(
            unreal.Paths.project_content_dir()), relative)
        shutil.copy2(source, os.path.join(backup, os.path.basename(source)))

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for row in plan:
        folder, name = row["scar"].rsplit("/", 1)
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", parent.static_class())
        scar = tools.create_asset(name, folder, unreal.Blueprint, factory)
        if not scar:
            raise RuntimeError(f"Could not create {row['scar']}")
        scar_cls = unreal.EditorAssetLibrary.load_blueprint_class(row["scar"])
        settings = unreal.get_default_object(scar_cls)
        settings.modify()
        for key, value in row["values"].items():
            if key == "scar_material":
                value = unreal.load_asset(value)
            settings.set_editor_property(key, value)
        if not unreal.EditorAssetLibrary.save_loaded_asset(scar, False):
            raise RuntimeError(f"Could not save {row['scar']}")

        projectile = unreal.load_asset(row["projectile"])
        projectile.modify()
        defaults = unreal.get_default_object(
            unreal.EditorAssetLibrary.load_blueprint_class(row["projectile"]))
        defaults.modify()
        defaults.set_editor_property("scar_class", scar_cls)
        cleared = json.loads(unreal.CURemoteLibrary.set_object_property_by_path(
            defaults.get_path_name(), "ScarMaterial", "None"))
        if not cleared.get("success"):
            raise RuntimeError(f"Could not clear migrated legacy material: {row['projectile']}")
        if not unreal.EditorAssetLibrary.save_loaded_asset(projectile, False):
            raise RuntimeError(f"Could not save {row['projectile']}")
        for key, expected in row["values"].items():
            actual = settings.get_editor_property(key)
            if key == "scar_material":
                actual = actual.get_path_name() if actual else None
            if actual != expected:
                raise RuntimeError(f"Scar setting mismatch: {row['scar']} {key}")
        if defaults.get_editor_property("scar_class") != scar_cls:
            raise RuntimeError(f"Scar class assignment failed: {row['projectile']}")
    return report


if __name__ == "__main__":
    migrate()
