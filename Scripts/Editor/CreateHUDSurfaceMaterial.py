"""Create missing HUD materials and upgrade shared AA code; preserve instance overrides."""
from pathlib import Path
import unreal

ROOT = "/Game/Ter/UI/Hud/Material"
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EDIT = unreal.MaterialEditingLibrary

material = unreal.load_asset(ROOT + "/M_HUDSurface")
if material is None:
    material = TOOLS.create_asset("M_HUDSurface", ROOT, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ALPHA_COMPOSITE)

    texture = EDIT.create_material_expression(material, unreal.MaterialExpressionTextureObjectParameter)
    texture.set_editor_property("parameter_name", "Texture")
    texture.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
    uv = EDIT.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate)
    custom = EDIT.create_material_expression(material, unreal.MaterialExpressionCustom)
    custom.set_editor_property("description", "Sharp HUD over blurred duplicate, pixel-sized RGB split")
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    names = ["Texture", "UV", "BlurRadius", "BlurOpacity", "BlurOffsetX", "BlurOffsetY",
             "ChromaticPixels", "SharpOpacity", "AntiAliasingStrength"]
    inputs = []
    for name in names:
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        inputs.append(item)
    custom.set_editor_property("inputs", inputs)
    custom.set_editor_property("code", Path(__file__).with_name("HUDSurface.hlsl").read_text())
    assert EDIT.connect_material_expressions(texture, "", custom, "Texture")
    assert EDIT.connect_material_expressions(uv, "", custom, "UV")
    defaults = {"BlurRadius": 3.0, "BlurOpacity": 0.12, "BlurOffsetX": 1.5,
                "BlurOffsetY": 2.0, "ChromaticPixels": 0.65, "SharpOpacity": 1.0,
                "AntiAliasingStrength": 0.5}
    for name, value in defaults.items():
        node = EDIT.create_material_expression(material, unreal.MaterialExpressionScalarParameter)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", value)
        node.set_editor_property("group", "HUD Surface")
        assert EDIT.connect_material_expressions(node, "", custom, name)
    rgb = EDIT.create_material_expression(material, unreal.MaterialExpressionComponentMask)
    rgb.set_editor_property("r", True)
    rgb.set_editor_property("g", True)
    rgb.set_editor_property("b", True)
    alpha = EDIT.create_material_expression(material, unreal.MaterialExpressionComponentMask)
    alpha.set_editor_property("r", False)
    alpha.set_editor_property("g", False)
    alpha.set_editor_property("b", False)
    alpha.set_editor_property("a", True)
    assert EDIT.connect_material_expressions(custom, "", rgb, "")
    assert EDIT.connect_material_expressions(custom, "", alpha, "")
    assert EDIT.connect_material_property(rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    assert EDIT.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    EDIT.layout_material_expressions(material)
    EDIT.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)

for name, overrides in {
    "MI_HUDSurface": {},
    "MI_TargetHUDSurface": {},
    "MI_ArmorHUDSurface": {},
    "MI_HUDSurfaceSharp": {"BlurOpacity": 0.0},
    "MI_HUDSurfaceBlur": {"SharpOpacity": 0.0, "BlurOpacity": 1.0,
                          "BlurOffsetX": 0.0, "BlurOffsetY": 0.0, "ChromaticPixels": 0.0},
}.items():
    instance = unreal.load_asset(ROOT + "/" + name)
    if instance is not None:
        continue
    instance = TOOLS.create_asset(name, ROOT, unreal.MaterialInstanceConstant,
                                  unreal.MaterialInstanceConstantFactoryNew())
    EDIT.set_material_instance_parent(instance, material)
    for parameter, value in overrides.items():
        EDIT.set_material_instance_scalar_parameter_value(instance, parameter, value)
    unreal.EditorAssetLibrary.save_loaded_asset(instance)
    print("Created", instance.get_path_name())

# Upgrade the shared graph without replacing existing parameters or instance overrides.
expressions = EDIT.get_material_expressions(material)
customs = [node for node in expressions if isinstance(node, unreal.MaterialExpressionCustom)]
assert len(customs) == 1, "Expected the single HUD Surface Custom node"
custom = customs[0]
inputs = list(custom.get_editor_property("inputs"))
if not any(str(item.get_editor_property("input_name")) == "AntiAliasingStrength" for item in inputs):
    item = unreal.CustomInput()
    item.set_editor_property("input_name", "AntiAliasingStrength")
    inputs.append(item)
    custom.set_editor_property("inputs", inputs)
parameters = [node for node in expressions
              if isinstance(node, unreal.MaterialExpressionScalarParameter)
              and str(node.get_editor_property("parameter_name")) == "AntiAliasingStrength"]
assert len(parameters) <= 1, "Duplicate AA strength parameters"
parameter = parameters[0] if parameters else EDIT.create_material_expression(
    material, unreal.MaterialExpressionScalarParameter)
parameter.set_editor_property("parameter_name", "AntiAliasingStrength")
if not parameters:
    parameter.set_editor_property("default_value", 0.5)
parameter.set_editor_property("group", "HUD Surface")
assert EDIT.connect_material_expressions(parameter, "", custom, "AntiAliasingStrength")
custom.set_editor_property("code", Path(__file__).with_name("HUDSurface.hlsl").read_text())
custom.set_editor_property("description", "HUD blur, chromatic split and alpha-aware FXAA")
EDIT.layout_material_expressions(material)
EDIT.recompile_material(material)
unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
print("Updated HUD Surface AA", material.get_path_name())
