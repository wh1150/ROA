"""Rebind the live bot and preserve retired assets under Legacy."""
from pathlib import Path
import shutil
import unreal

assets = unreal.EditorAssetLibrary
root = "/Game/Ter/Character/Suget/Face"
backup = Path(unreal.Paths.project_saved_dir()) / "SugetFace/BeforeContourOnly"
backup.mkdir(parents=True, exist_ok=True)
lib = unreal.load_asset(root + "/Contour/DA_SugetContourPoses")
material = unreal.load_asset(root + "/Contour/M_SugetFaceContours")
assert lib and material
bp_path = "/Game/Ter/Character/Suget/BP_SugetBot"
original = Path(unreal.Paths.project_dir()) / "Content/Ter/Character/Suget/BP_SugetBot.uasset"
if not (backup / original.name).exists(): shutil.copy2(original, backup / original.name)
bp = unreal.load_asset(bp_path)
subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)

def template():
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(bp):
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        if isinstance(obj, unreal.TerSugetFaceComponent): return obj
    raise RuntimeError("Face template missing")

with unreal.ScopedEditorTransaction("Use contour-only Suget face"):
    bp.modify()
    for name, value in [("face_material", material), ("pose_library", lib), ("preset_name", "Base")]:
        face = template()
        face.modify()
        face.set_editor_property(name, value)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert assets.save_loaded_asset(bp, only_if_is_dirty=False)
    editor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for actor in editor.get_all_level_actors():
        face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
        if face is None: continue
        actor.modify()
        face.modify()
        old_material = face.get_editor_property("face_material")
        if old_material and old_material.get_name() in ["M_SugetFaceProcedural", "M_SugetFaceShapes"]:
            face.set_editor_property("face_material", material)
        face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
        old_lib = face.get_editor_property("pose_library")
        if old_lib and old_lib.get_name() == "DA_SugetFacePoses":
            face.set_editor_property("pose_library", lib)
        face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
        if face.get_editor_property("pose_library") == lib:
            name = str(face.get_editor_property("preset_name"))
            if name == "Sad_Curve": name = "Sad"
            if name == "A_Basic": name = "Base"
            if name not in [str(k) for k in lib.get_editor_property("poses")] + [str(k) for k in lib.get_editor_property("expressions")]: name = "Base"
            face.set_editor_property("preset_name", name)
            print("LIVE_FACE", actor.get_name(), name)

# These retired assets remain recoverable; no original model or atlas backup is deleted.
for name in ["DA_SugetFacePoses", "M_SugetFaceProcedural", "M_SugetFaceShapes", "MF_SugetEyeShape", "MF_SugetEyeShapeP2"]:
    source, target = root + "/" + name, root + "/Legacy/" + name
    if assets.does_asset_exist(source) and not assets.does_asset_exist(target):
        assert assets.rename_asset(source, target), source
        print("RETIRED", target)
assert assets.save_loaded_asset(bp, only_if_is_dirty=False)
print("CONTOUR_ONLY_MIGRATION_DONE")
