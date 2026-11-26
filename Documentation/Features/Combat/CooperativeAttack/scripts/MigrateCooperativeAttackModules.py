"""Run migrate(dry_run=False) in Unreal Python after rebuilding and reopening the editor."""

import json
from datetime import datetime
from pathlib import Path
import shutil

import unreal


def migrate(dry_run=True):
    root = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    snapshot_path = root / "Documentation/Features/Combat/CooperativeAttack/scripts/CooperativeAttackModulesBeforeMerge.json"
    rows = json.loads(snapshot_path.read_text(encoding="utf-8"))
    if [row["burst_number"] for row in rows] != [1, 2, 3, 4]:
        raise RuntimeError("Expected the captured settings for Burst 1 through 4.")

    module = unreal.load_asset(rows[0]["module"])
    item = unreal.load_asset(rows[0]["item"])
    if not module or not item:
        raise RuntimeError("Cannot load the existing module and item to consolidate.")
    fragment = item.find_fragment_by_class(unreal.TerItemFragment_BurstSlotUpgradeModule)
    if not fragment or fragment.get_editor_property("module") != module:
        raise RuntimeError("The existing item no longer references the captured module.")

    patterns = []
    for row in rows:
        paths = [row["main_pattern"], *row["follow_up_patterns"]]
        loaded = [unreal.load_asset(path) if path else None for path in paths]
        if any(path and not asset for path, asset in zip(paths, loaded)):
            raise RuntimeError("Cannot load a captured cooperative attack pattern.")
        patterns.append(loaded)

    common_row = item.get_editor_property("common_data_row")
    table = common_row.get_editor_property("data_table")
    row_name = str(common_row.get_editor_property("row_name"))
    table_json = unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table)
    table_rows = json.loads(table_json)
    target_row = next(row for row in table_rows if row["Name"] == row_name)
    target_row["DisplayName"] = "버스트 협공 모듈"
    target_row["Description"] = "1~4버스트에 맞춰 협공합니다. 2버스트 후속타에는 내려찍기를 사용합니다."

    schema_ready = hasattr(unreal, "TerCooperativeAttackBurstPatterns")
    print("Consolidate into: " + module.get_path_name())
    print("Reuse item: " + item.get_path_name())
    print("Update common row: " + row_name)
    print("New C++ schema loaded: " + str(schema_ready))
    for row in rows:
        print("Burst {}: {} / follow-ups {}".format(
            row["burst_number"], row["main_pattern"], row["follow_up_patterns"]))
    if dry_run:
        return
    if not schema_ready:
        raise RuntimeError("Build the C++ changes and reopen the editor before applying.")
    if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world():
        raise RuntimeError("Stop PIE before applying the asset migration.")

    entries = []
    for loaded in patterns:
        entry = unreal.TerCooperativeAttackBurstPatterns()
        entry.set_editor_property("main_pattern", loaded[0])
        entry.set_editor_property("follow_up_patterns", loaded[1:])
        entries.append(entry)

    assets = [module, item, table]
    backup = root / "Saved/CooperativeAttackModuleMerge" / datetime.now().strftime("%Y%m%d_%H%M%S_%f")
    for asset in assets:
        package = asset.get_path_name().split(".")[0]
        if not package.startswith("/Game/"):
            raise RuntimeError("Migration targets must be project Content assets.")
        relative = Path("Content") / (package[len("/Game/"):] + ".uasset")
        destination = backup / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(root / relative, destination)

    with unreal.ScopedEditorTransaction("Consolidate cooperative attack modules"):
        module.modify()
        module.set_editor_property("burst_patterns", entries)
        table.modify()
        if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(
                table, json.dumps(table_rows, ensure_ascii=False)):
            raise RuntimeError("Cannot update the combined item's common row.")
        item.modify()
        for asset in assets:
            if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
                raise RuntimeError("Save failed; original files are in " + str(backup))

    actual = module.get_editor_property("burst_patterns")
    if len(actual) != 4:
        raise RuntimeError("The merged module must contain four Burst settings.")
    for entry, loaded in zip(actual, patterns):
        if (entry.get_editor_property("main_pattern") != loaded[0]
                or list(entry.get_editor_property("follow_up_patterns")) != loaded[1:]):
            raise RuntimeError("Merged settings do not match the captured patterns.")
    print("Merged four Burst settings and saved the module, item bundles, and common table.")
    print("Original asset files: " + str(backup))


if __name__ == "__main__":
    migrate()
