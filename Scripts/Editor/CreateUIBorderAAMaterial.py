"""Create reusable AA Border material and instance without overwriting existing assets."""
import unreal

ROOT = "/Game/Ter/UI/Style/Materials"
EDIT = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
material = unreal.load_asset(ROOT + "/M_UI_Border_AA")

if material is None:
    material = TOOLS.create_asset("M_UI_Border_AA", ROOT, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    uv = EDIT.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate)
    custom = EDIT.create_material_expression(material, unreal.MaterialExpressionCustom)
    custom.set_editor_property("description", "Pixel-sized rectangle outline with transparent AA margin")
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    inputs = []
    for name in ["UV", "BorderColor", "FillColor", "ThicknessPixels", "InsetPixels", "AAWidth"]:
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        inputs.append(item)
    custom.set_editor_property("inputs", inputs)
    custom.set_editor_property("code", r"""
// UV derivatives measure the actual capture pixels, including rotation and nonuniform scale.
float2 Size = 1.0 / max(float2(length(float2(ddx(UV.x), ddy(UV.x))),
    length(float2(ddx(UV.y), ddy(UV.y)))), 0.00001);
// AA width affects coverage only; it must not change the rectangle geometry.
float2 Inset = min(max(InsetPixels, 0.0), Size * 0.125);
float2 HalfSize = max(Size * 0.5 - Inset, 0.0);
float2 P = (UV - 0.5) * Size;
float2 Footprint = max((abs(ddx(UV)) + abs(ddy(UV))) * Size * max(AAWidth, 0.01), 0.0001);
float2 PixelMin = P - Footprint * 0.5;
float2 PixelMax = P + Footprint * 0.5;
// Integrate a box footprint instead of blurring signed distance; straight sides stay straight.
float2 OuterCoverage = saturate((min(PixelMax, HalfSize) - max(PixelMin, -HalfSize)) / Footprint);
float2 InnerSize = max(HalfSize - max(ThicknessPixels, 0.0), 0.0);
float2 InnerCoverage = saturate((min(PixelMax, InnerSize) - max(PixelMin, -InnerSize)) / Footprint);
float Outer = OuterCoverage.x * OuterCoverage.y;
float Inner = InnerCoverage.x * InnerCoverage.y;
float BorderAlpha = max(Outer - Inner, 0.0) * saturate(BorderColor.a);
float FillAlpha = Inner * saturate(FillColor.a);
float Alpha = BorderAlpha + FillAlpha;
// Return straight color for Translucent blending; UMG brush tint is applied by Slate.
float3 Color = (BorderColor.rgb * BorderAlpha + FillColor.rgb * FillAlpha) / max(Alpha, 0.00001);
return float4(Color, saturate(Alpha));
""")
    assert EDIT.connect_material_expressions(uv, "", custom, "UV")
    for name, value in {"ThicknessPixels": 2.0, "InsetPixels": 1.5, "AAWidth": 1.0}.items():
        node = EDIT.create_material_expression(material, unreal.MaterialExpressionScalarParameter)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", value)
        node.set_editor_property("group", "Border")
        assert EDIT.connect_material_expressions(node, "", custom, name)
    for name, value in {"BorderColor": unreal.LinearColor(1, 1, 1, 1),
                        "FillColor": unreal.LinearColor(1, 1, 1, 0)}.items():
        node = EDIT.create_material_expression(material, unreal.MaterialExpressionVectorParameter)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", value)
        node.set_editor_property("group", "Border")
        # RGBA output preserves the independent border and fill opacity parameters.
        assert EDIT.connect_material_expressions(node, "RGBA", custom, name)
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
    assert unreal.EditorAssetLibrary.save_loaded_asset(material), "Stop PIE before saving material"

INSTANCE_ROOT = ROOT + "/Instances/Common"
instance = unreal.load_asset(INSTANCE_ROOT + "/MI_UI_Border_AA")
if instance is None:
    instance = TOOLS.create_asset("MI_UI_Border_AA", INSTANCE_ROOT, unreal.MaterialInstanceConstant,
                                  unreal.MaterialInstanceConstantFactoryNew())
    EDIT.set_material_instance_parent(instance, material)
    assert unreal.EditorAssetLibrary.save_loaded_asset(instance), "Stop PIE before saving instance"
print("AA Border ready:", material.get_path_name(), instance.get_path_name())
