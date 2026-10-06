"""Unreal Editor Python: add eye atlas controls to the current visor material."""
import unreal

ASSET_FOLDER = "/Game/Ter/Character/Suget"

material = unreal.load_asset(ASSET_FOLDER + "/M_SugetBotVisor")
texture = unreal.load_asset(ASSET_FOLDER + "/SugetBotGlassVisor")
if not material or not texture:
    raise RuntimeError("Current visor material or atlas was not found.")
if unreal.MaterialEditingLibrary.get_scalar_parameter_names(material):
    raise RuntimeError("Visor already has controls. Inspect it before adding duplicate nodes.")

# Close the material editor before editing the asset; its preview graph is a separate copy.
unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).close_all_editors_for_asset(material)
texture.set_editor_property("srgb", False)
texture.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
texture.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
if not unreal.EditorAssetLibrary.save_loaded_asset(texture, only_if_is_dirty=False):
    raise RuntimeError("Atlas save failed; stop PIE before running this script.")

library = unreal.MaterialEditingLibrary


def node(node_class, x, y):
    return library.create_material_expression(material, node_class, x, y)


def scalar(name, value, x, y):
    result = node(unreal.MaterialExpressionScalarParameter, x, y)
    result.set_editor_property("parameter_name", name)
    result.set_editor_property("default_value", value)
    return result


atlas = node(unreal.MaterialExpressionTextureObjectParameter, -800, 0)
atlas.set_editor_property("parameter_name", "EyeAtlas")
atlas.set_editor_property("texture", texture)
uv = node(unreal.MaterialExpressionTextureCoordinate, -800, 150)
index = scalar("EyeIndex", 0.0, -800, 300)
blink = scalar("BlinkAmount", 0.0, -800, 450)
mask = node(unreal.MaterialExpressionCustom, -400, 0)
mask.set_editor_property("description", "4x2 eye atlas; independent of mouth")
mask.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
inputs = []
for name in ["Atlas", "UV", "Index", "Blink"]:
    entry = unreal.CustomInput()
    entry.set_editor_property("input_name", name)
    inputs.append(entry)
mask.set_editor_property("inputs", inputs)
mask.set_editor_property("code", """
float frame = clamp(floor(Index + 0.5), 0.0, 7.0);
float2 tileUV = clamp(UV, 0.002, 0.998);
float2 eyeUV = (tileUV + float2(fmod(frame, 4.0), floor(frame / 4.0))) / float2(4, 2);
float2 closedUV = (tileUV + float2(1, 0)) / float2(4, 2);
float eyes = Texture2DSample(Atlas, AtlasSampler, eyeUV).r;
float closedEyes = Texture2DSample(Atlas, AtlasSampler, closedUV).r;
return lerp(eyes, closedEyes, saturate(Blink));
""")
for source, pin in [(atlas, "Atlas"), (uv, "UV"), (index, "Index"), (blink, "Blink")]:
    library.connect_material_expressions(source, "", mask, pin)
color = node(unreal.MaterialExpressionVectorParameter, -400, 300)
color.set_editor_property("parameter_name", "EyeColor")
color.set_editor_property("default_value", unreal.LinearColor(0.1, 0.8, 1.0, 1.0))
power = scalar("EyeEmission", 3.0, -400, 450)
colored = node(unreal.MaterialExpressionMultiply, -100, 0)
emission = node(unreal.MaterialExpressionMultiply, 100, 0)
library.connect_material_expressions(mask, "", colored, "A")
library.connect_material_expressions(color, "", colored, "B")
library.connect_material_expressions(colored, "", emission, "A")
library.connect_material_expressions(power, "", emission, "B")
library.connect_material_property(emission, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
library.recompile_material(material)
if not unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False):
    raise RuntimeError("Visor save failed; stop PIE before running this script.")
unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([material])
print("Suget eye material saved:", material.get_path_name())
print("Parameters:", library.get_scalar_parameter_names(material))
