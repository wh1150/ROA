"""Create or update the contour-only visor material, preserving a pre-update backup."""
from pathlib import Path
import unreal

folder = "/Game/Ter/Character/Suget/Face/Contour"
path = folder + "/M_SugetFaceContours"
assets = unreal.EditorAssetLibrary
editing = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
source = Path(unreal.Paths.project_dir()) / "Tools/SugetFace"
code = (source / "SugetFaceContour.hlsl").read_text("utf-8")
if assets.does_asset_exist(path):
    import shutil
    backup = Path(unreal.Paths.project_saved_dir()) / "SugetFace/BeforeContourOnly"
    backup.mkdir(parents=True, exist_ok=True)
    original = Path(unreal.Paths.project_dir()) / "Content/Ter/Character/Suget/Face/Contour"
    target = backup / "M_SugetFaceContours.uasset"
    if not target.exists(): shutil.copy2(original / target.name, target)
    material = unreal.load_asset(path)
    material.modify()
    keep = {"UV", "Aspect", "Center", "HalfSize", "Rotation", "Color", "Emission"}
    keep.update(f"Point{i}" for i in range(8))
    keep.update(f"Handle{i}" for i in range(8))
    for node in editing.get_material_expressions(material):
        if isinstance(node, unreal.MaterialExpressionCustom):
            node.set_editor_property("code", code)
            node.set_editor_property("inputs", [i for i in node.get_editor_property("inputs")
                if str(i.get_editor_property("input_name")) in keep])
        elif isinstance(node, unreal.MaterialExpressionScalarParameter):
            name = str(node.get_editor_property("parameter_name"))
            if name.startswith(("LeftEye", "RightEye")) and name[8 if name.startswith("RightEye") else 7:] not in keep:
                editing.delete_material_expression(material, node)
    editing.recompile_material(material)
    assert assets.save_loaded_asset(material, only_if_is_dirty=False)
    print("CONTOUR_ONLY_SURFACE_UPDATED", path)
    raise SystemExit(0)
material = tools.create_asset("M_SugetFaceContours", folder, unreal.Material,
                              unreal.MaterialFactoryNew())
material.set_editor_property("used_with_skeletal_mesh", True)


def parameter(name, value, x, y):
    vector = isinstance(value, tuple)
    cls = unreal.MaterialExpressionVectorParameter if vector else \
        unreal.MaterialExpressionScalarParameter
    node = editing.create_material_expression(material, cls, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", unreal.LinearColor(*value) if vector else value)
    return node, "RGBA" if vector else ""


uv = editing.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate,
                                        -1200, 0)
aspect = parameter("UVAspectRatio", 1., -1200, 100)
defaults = dict(Center=(.28125, .5, 0., 0.), HalfSize=(.09375, .125, 0., 0.),
                Rotation=0., Color=(.1, .8, 1., 1.), Emission=1.)
default_contour = unreal.new_object(unreal.TerSugetEyeContour)
for i, p in enumerate(default_contour.get_editor_property("points")):
    pos, inc, out = (p.get_editor_property(k) for k in ["position", "incoming", "outgoing"])
    defaults[f"Point{i}"] = (pos.x, pos.y, inc.x, inc.y)
    defaults[f"Handle{i}"] = (out.x, out.y, 0., 0.)
eyes = []
for index, prefix in enumerate(["LeftEye", "RightEye"]):
    shader = editing.create_material_expression(material, unreal.MaterialExpressionCustom,
                                               0, index * 600)
    shader.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    shader.set_editor_property("code", code)
    nodes = [("UV", uv, ""), ("Aspect", *aspect)]
    for i, (name, value) in enumerate(defaults.items()):
        if name == "Center" and index: value = (.71875, .5, 0., 0.)
        suffix = "CornerRadius" if name == "Radius" else name
        nodes.append((name, *parameter(prefix + suffix, value, -800, index * 2400 + i * 60)))
    inputs = []
    for name, _, _ in nodes:
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        inputs.append(item)
    shader.set_editor_property("inputs", inputs)
    for name, node, output in nodes:
        assert editing.connect_material_expressions(node, output, shader, name)
    eyes.append(shader)
add = editing.create_material_expression(material, unreal.MaterialExpressionAdd, 400, 0)
assert editing.connect_material_expressions(eyes[0], "", add, "A")
assert editing.connect_material_expressions(eyes[1], "", add, "B")
assert editing.connect_material_property(add, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
base = editing.create_material_expression(material, unreal.MaterialExpressionConstant3Vector,
                                          400, 200)
base.set_editor_property("constant", unreal.LinearColor(.008, .008, .014, 1.))
assert editing.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
editing.recompile_material(material)
assert assets.save_loaded_asset(material, only_if_is_dirty=False)
print("CONTOUR_SURFACE_CREATED", path)
