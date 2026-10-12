"""Create the small music-note sprite material; preserve existing assets and BPs."""
from pathlib import Path
import unreal

folder = "/Game/Ter/Character/Suget/Effects"
path = folder + "/M_SugetExcitedNote"
assets = unreal.EditorAssetLibrary
edit = unreal.MaterialEditingLibrary
assert not assets.does_asset_exist(path), "Inspect the existing music-note material before changing it"
assets.make_directory(folder)
mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
    "M_SugetExcitedNote", folder, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided", True)
mat.set_editor_property("disable_depth_test", False)
shader = edit.create_material_expression(mat, unreal.MaterialExpressionCustom)
shader.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
shader.set_editor_property("code", (Path(unreal.Paths.project_dir()) /
    "Tools/SugetFace/SugetExcitedNote.hlsl").read_text("utf-8"))
uv = edit.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate)
sources = [("UV", uv, "")]
for name, value in [("Variant", 0.), ("Opacity", 1.), ("Tilt", 0.), ("Color", (2.2, 1.4, .12, 1.))]:
    vector = isinstance(value, tuple)
    cls = unreal.MaterialExpressionVectorParameter if vector else unreal.MaterialExpressionScalarParameter
    p = edit.create_material_expression(mat, cls)
    p.set_editor_property("parameter_name", "Note" + name)
    p.set_editor_property("default_value", unreal.LinearColor(*value) if vector else value)
    sources.append((name, p, "RGB" if vector else ""))
inputs = []
for name, _, _ in sources:
    i = unreal.CustomInput()
    i.set_editor_property("input_name", name)
    inputs.append(i)
shader.set_editor_property("inputs", inputs)
for name, source, pin in sources:
    assert edit.connect_material_expressions(source, pin, shader, name)
for channels, prop in [("RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR),
                       ("A", unreal.MaterialProperty.MP_OPACITY)]:
    mask = edit.create_material_expression(mat, unreal.MaterialExpressionComponentMask)
    for channel in "rgba":
        mask.set_editor_property(channel, channel.upper() in channels)
    assert edit.connect_material_expressions(shader, "", mask, "")
    assert edit.connect_material_property(mask, "", prop)
edit.layout_material_expressions(mat)
edit.recompile_material(mat)
assert assets.save_loaded_asset(mat, only_if_is_dirty=False)
print("EXCITED_NOTE_MATERIAL_SAVED", path)
