"""Create the isolated 8-point contour prototype; never overwrite existing assets."""
from pathlib import Path
import unreal

folder = "/Game/Ter/Character/Suget/Face/Contour"
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
editing = unreal.MaterialEditingLibrary
material_path = folder + "/M_SugetContourPreview"
contour_path = folder + "/DA_SugetEyeContour"
if assets.does_asset_exist(material_path) or assets.does_asset_exist(contour_path):
    raise RuntimeError("Contour prototype already exists; preserve it.")
assets.make_directory(folder)
factory = unreal.DataAssetFactory()
factory.set_editor_property("data_asset_class", unreal.TerSugetEyeContour)
contour = tools.create_asset("DA_SugetEyeContour", folder, unreal.TerSugetEyeContour, factory)
material = tools.create_asset("M_SugetContourPreview", folder, unreal.Material,
                              unreal.MaterialFactoryNew())
assert contour and material
material.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
shader = editing.create_material_expression(material, unreal.MaterialExpressionCustom, 0, 0)
shader.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
shader.set_editor_property("code", (Path(unreal.Paths.project_dir()) /
                                   "Tools/SugetFace/SugetEyeContour.hlsl").read_text("utf-8"))
nodes = []
uv = editing.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -400, 0)
nodes.append(("UV", uv, ""))
for i, point in enumerate(contour.get_editor_property("points")):
    position = point.get_editor_property("position")
    incoming = point.get_editor_property("incoming")
    outgoing = point.get_editor_property("outgoing")
    for name, value in [(f"Point{i}", (position.x, position.y, incoming.x, incoming.y)),
                        (f"Handle{i}", (outgoing.x, outgoing.y, 0, 0))]:
        node = editing.create_material_expression(material, unreal.MaterialExpressionVectorParameter,
                                                  -400, len(nodes) * 60)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", unreal.LinearColor(*value))
        nodes.append((name, node, "RGBA"))
inputs = []
for name, _, _ in nodes:
    custom_input = unreal.CustomInput()
    custom_input.set_editor_property("input_name", name)
    inputs.append(custom_input)
shader.set_editor_property("inputs", inputs)
for name, node, output in nodes:
    assert editing.connect_material_expressions(node, output, shader, name)
assert editing.connect_material_property(shader, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
editing.recompile_material(material)
contour.set_editor_property("preview_material", material)
assert assets.save_loaded_asset(material, only_if_is_dirty=False)
assert assets.save_loaded_asset(contour, only_if_is_dirty=False)
unreal.SystemLibrary.execute_console_command(None, "Ter.SugetContourEditor " + contour_path)
print("CONTOUR_PROTOTYPE_CREATED", contour_path)
