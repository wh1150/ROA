"""Create the editable, normalized dodge strength curve without replacing designer edits."""
from pathlib import Path
import unreal


root = "/Game/Ter/Camera/Player"
name = "Curv_Cam_JustDodgeStrength"
path = root + "/" + name
if unreal.EditorAssetLibrary.does_asset_exist(path):
    raise RuntimeError(path + " already exists; preserve the tuned curve")

factory = unreal.CSVImportFactory()
settings = unreal.CSVImportSettings()
settings.set_editor_property("import_type", unreal.CSVImportType.ECSV_CURVE_FLOAT)
factory.set_editor_property("automated_import_settings", settings)
task = unreal.AssetImportTask()
task.set_editor_property("filename", str(Path(__file__).with_name("JustDodgeStrength.csv")))
task.set_editor_property("destination_path", root)
task.set_editor_property("destination_name", name)
task.set_editor_property("automated", True)
task.set_editor_property("save", True)
task.set_editor_property("factory", factory)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
curve = unreal.load_asset(path)
assert isinstance(curve, unreal.CurveFloat), task.get_editor_property("imported_object_paths")
assert abs(curve.get_float_value(0.0)) < 0.0001
assert abs(curve.get_float_value(1.0)) < 0.0001
print("JUST_DODGE_CURVE_CREATED", curve.get_path_name())
