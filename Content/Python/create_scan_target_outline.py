"""Create the local scan target stencil outline. Run in the Unreal editor once."""
import unreal

PATH = "/Game/Ter/Companion/Scan/M_ScanTargetOutline"
if unreal.load_asset(PATH) is not None:
    raise RuntimeError("M_ScanTargetOutline already exists; update its expressions in place.")

material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
    "M_ScanTargetOutline", "/Game/Ter/Companion/Scan", unreal.Material, unreal.MaterialFactoryNew())
material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
material.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
# Different outline styles must render separately instead of averaging their stencil IDs.
material.set_editor_property("is_blendable", False)
lib = unreal.MaterialEditingLibrary
root = lib.create_material_expression(material, unreal.MaterialExpressionCustom, 0, 0)
root.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
root.set_editor_property("code", r"""
float2 uv = GetDefaultSceneTextureUV(Parameters, 25);
float2 texel = View.BufferSizeAndInvSize.zw * max(Thickness, 0.0);
float center = 1.0 - step(0.5, abs(SceneTextureLookup(uv, 25, false).r - TargetStencil));
float edge = 0.0;
float2 offsets[4] = {float2(texel.x,0),float2(-texel.x,0),float2(0,texel.y),float2(0,-texel.y)};
for (int i=0;i<4;++i)
{
    float neighbor = 1.0 - step(0.5, abs(SceneTextureLookup(uv+offsets[i],25,false).r-TargetStencil));
    edge = max(edge, abs(center-neighbor));
}
return lerp(Scene, Color.rgb, saturate(edge * Opacity * Alpha));
""")
inputs = []
for name in ("Scene", "Stencil", "Opacity", "TargetStencil", "Thickness", "Color", "Alpha"):
    entry = unreal.CustomInput()
    entry.set_editor_property("input_name", name)
    inputs.append(entry)
root.set_editor_property("inputs", inputs)
scene = lib.create_material_expression(material, unreal.MaterialExpressionSceneTexture, -400, 0)
scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
stencil = lib.create_material_expression(material, unreal.MaterialExpressionSceneTexture, -400, 150)
stencil.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_CUSTOM_STENCIL)
opacity = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -400, 300)
opacity.set_editor_property("parameter_name", "ScanOpacity")
opacity.set_editor_property("default_value", 1.0)
assert lib.connect_material_expressions(scene, "Color", root, "Scene")
assert lib.connect_material_expressions(stencil, "Color", root, "Stencil")
assert lib.connect_material_expressions(opacity, "", root, "Opacity")
for index, (name, parameter, default) in enumerate((
    ("TargetStencil", "OutlineStencil", 254.0),
    ("Thickness", "OutlineThickness", 1.5),
    ("Alpha", "OutlineAlpha", 1.0))):
    node = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -650, 450 + index * 150)
    node.set_editor_property("parameter_name", parameter)
    node.set_editor_property("default_value", default)
    assert lib.connect_material_expressions(node, "", root, name)
color = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -650, 900)
color.set_editor_property("parameter_name", "OutlineColor")
color.set_editor_property("default_value", unreal.LinearColor(0.25, 0.8, 1.0, 1.0))
assert lib.connect_material_expressions(color, "", root, "Color")
assert lib.connect_material_property(root, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
errors = lib.recompile_material(material)
assert not errors, errors
assert unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
print("Saved", PATH)
