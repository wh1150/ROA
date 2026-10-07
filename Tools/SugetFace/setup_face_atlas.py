"""Create the atlas visor material without replacing existing face assets or BP settings."""
from pathlib import Path
import unreal

folder = "/Game/Ter/Character/Suget/Face/Atlas"
path = folder + "/M_SugetFaceAtlas"
assets = unreal.EditorAssetLibrary
editing = unreal.MaterialEditingLibrary
if assets.does_asset_exist(path):
    raise RuntimeError("Atlas material already exists; preserve it.")
assets.make_directory(folder)
material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
    "M_SugetFaceAtlas", folder, unreal.Material, unreal.MaterialFactoryNew())
material.set_editor_property("used_with_skeletal_mesh", True)
code = (Path(unreal.Paths.project_dir()) / "Tools/SugetFace/SugetFaceAtlas.hlsl").read_text("utf-8")


def parameter(name, value):
    vector = isinstance(value, tuple)
    cls = unreal.MaterialExpressionVectorParameter if vector else unreal.MaterialExpressionScalarParameter
    node = editing.create_material_expression(material, cls)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", unreal.LinearColor(*value) if vector else value)
    return node, "RGBA" if vector else ""


uv = editing.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate)
atlas = editing.create_material_expression(material, unreal.MaterialExpressionTextureObjectParameter)
atlas.set_editor_property("parameter_name", "FaceAtlas")
atlas.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
common = [("UV", uv, ""), ("Atlas", atlas, ""),
          ("Aspect", *parameter("UVAspectRatio", 1.)),
          ("Grid", *parameter("AtlasGrid", (4., 2., 0., 0.))),
          ("Texel", *parameter("AtlasTexel", (0., 0., 0., 0.))),
          ("ReferenceHalfSize", *parameter("AtlasReferenceHalfSize", (.09375, .125, 0., 0.))),
          ("AtlasVisible", *parameter("AtlasVisible", 0.))]
eyes = []
for index, prefix in enumerate(["LeftEye", "RightEye"]):
    shader = editing.create_material_expression(material, unreal.MaterialExpressionCustom)
    shader.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    shader.set_editor_property("code", code)
    side = editing.create_material_expression(material, unreal.MaterialExpressionConstant)
    side.set_editor_property("r", float(index))
    nodes = common + [("EyeSide", side, ""),
        ("Frame", *parameter(prefix + "AtlasFrame", 0.)),
        ("Center", *parameter(prefix + "Center", (.28125 if index == 0 else .71875, .5, 0., 0.))),
        ("HalfSize", *parameter(prefix + "HalfSize", (.09375, .125, 0., 0.))),
        ("Rotation", *parameter(prefix + "Rotation", 0.)),
        ("Color", *parameter(prefix + "Color", (.1, .8, 1., 1.))),
        ("Emission", *parameter(prefix + "Emission", 1.))]
    inputs = []
    for name, _, _ in nodes:
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        inputs.append(item)
    shader.set_editor_property("inputs", inputs)
    for name, node, output in nodes:
        assert editing.connect_material_expressions(node, output, shader, name)
    eyes.append(shader)
add = editing.create_material_expression(material, unreal.MaterialExpressionAdd)
assert editing.connect_material_expressions(eyes[0], "", add, "A")
assert editing.connect_material_expressions(eyes[1], "", add, "B")
assert editing.connect_material_property(add, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
base = editing.create_material_expression(material, unreal.MaterialExpressionConstant3Vector)
base.set_editor_property("constant", unreal.LinearColor(.008, .008, .014, 1.))
assert editing.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
editing.layout_material_expressions(material)
editing.recompile_material(material)
assert assets.save_loaded_asset(material, only_if_is_dirty=False)
print("FACE_ATLAS_CREATED", path)

# A separate sample library keeps the bot's existing contour library and BP unchanged.
texture = unreal.load_asset("/Game/Ter/Character/Suget/SugetBotGlassVisor")
assert isinstance(texture, unreal.Texture2D), "Assign/import the face atlas texture first."
factory = unreal.DataAssetFactory()
factory.set_editor_property("data_asset_class", unreal.TerSugetFaceLibrary)
library = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
    "DA_SugetAtlasPoses", folder, unreal.TerSugetFaceLibrary, factory)
assert library
library.set_editor_property("use_texture_atlas", True)
library.set_editor_property("atlas_texture", texture)
library.set_editor_property("atlas_material", material)
poses, expressions = {}, {}
for frame, name in enumerate(["Base", "Closed", "Smile", "Angry", "Sad", "Surprise", "Suspicious", "Transition"]):
    pose = unreal.TerSugetFacePreset()
    for side in ["left_eye", "right_eye"]:
        eye = pose.get_editor_property(side)
        eye.set_editor_property("atlas_frame", frame)
        pose.set_editor_property(side, eye)
    poses[name] = pose
    expression = unreal.TerSugetFaceExpression()
    expression.set_editor_property("final_pose", name)
    expression.set_editor_property("allow_auto_blink", False)
    expressions[name] = expression
library.set_editor_property("poses", poses)
library.set_editor_property("expressions", expressions)

factory = unreal.DataAssetFactory()
factory.set_editor_property("data_asset_class", unreal.TerSugetFaceAnimation)
loop = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
    "DA_SugetAtlasBaseLoop", folder, unreal.TerSugetFaceAnimation, factory)
loop.set_editor_property("library", library)
loop.set_editor_property("duration", 3.)
keys = []
for time, pose_name in [(0., "Base"), (2.7, "Closed"), (2.85, "Base"), (3., "Base")]:
    key = unreal.TerSugetFaceKey()
    key.set_editor_property("time", time)
    key.set_editor_property("pose_name", pose_name)
    key.set_editor_property("blend", unreal.TerSugetFaceBlend.HOLD)
    keys.append(key)
loop.set_editor_property("left_keys", keys)
loop.set_editor_property("right_keys", keys)
expressions["Base"].set_editor_property("loop_animation", loop)
library.set_editor_property("expressions", expressions)
for asset in [loop, library]:
    assert assets.save_loaded_asset(asset, only_if_is_dirty=False)
print("FACE_ATLAS_SAMPLE_CREATED", library.get_path_name())
