"""Create the two-sided, depth-tested 3D scan ring in the Unreal editor."""
import unreal

PATH = "/Game/Ter/Companion/Scan/M_ScanOrbit"
if unreal.load_asset(PATH) is not None:
    raise RuntimeError("M_ScanOrbit already exists; update its expressions in place.")

material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
    "M_ScanOrbit", "/Game/Ter/Companion/Scan", unreal.Material, unreal.MaterialFactoryNew())
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property("two_sided", True)
material.set_editor_property("disable_depth_test", False)
material.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_AFTER_MOTION_BLUR)

lib = unreal.MaterialEditingLibrary
mask = lib.create_material_expression(material, unreal.MaterialExpressionCustom, 0, 0)
mask.set_editor_property("description", "Upright cylindrical band, horizontal borders and vertical ticks")
mask.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
mask.set_editor_property("code", r"""
float angle = UV.x * 6.2831853;
float aa = max(fwidth(UV.y), 0.003);
float upper = 1.0 - smoothstep(0.015, 0.015 + aa, abs(UV.y - 0.12));
float lower = 1.0 - smoothstep(0.015, 0.015 + aa, abs(UV.y - 0.88));
float gaps = smoothstep(0.025, 0.07, abs(sin(angle * 2.0 + 0.3)));
float ticks = pow(saturate(cos(angle * 64.0)), 24.0);
ticks *= smoothstep(0.25, 0.30, UV.y) * (1.0 - smoothstep(0.65, 0.70, UV.y));
float brightArc = smoothstep(0.70, 0.78, cos(angle + 0.3));
float fill = smoothstep(0.10, 0.14, UV.y) * (1.0 - smoothstep(0.86, 0.90, UV.y));
float mask = upper * (0.60 + brightArc * 0.35) + lower * gaps * 0.50 + ticks * 0.50 + fill * 0.08;
// Hide the cylinder's caps: only the upright wall carries the ribbon.
mask *= step(abs(Normal.z), 0.5);
float fade = smoothstep(0.0, 0.12, OrbitElapsed) * (1.0 - smoothstep(1.4, 2.4, OrbitElapsed));
// After-motion-blur translucency needs explicit scene-depth rejection for the rear arc.
return saturate(mask * fade) * step(OrbitDepth, VisibleDepth + 0.5);
""")

uv = lib.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -450, 0)
elapsed = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -450, 160)
elapsed.set_editor_property("parameter_name", "OrbitElapsed")
elapsed.set_editor_property("default_value", 0.0)
inputs = []
depth = lib.create_material_expression(material, unreal.MaterialExpressionSceneDepth, -450, 320)
pixel_depth = lib.create_material_expression(material, unreal.MaterialExpressionPixelDepth, -450, 480)
normal = lib.create_material_expression(material, unreal.MaterialExpressionPixelNormalWS, -450, 640)
for name in ("UV", "OrbitElapsed", "VisibleDepth", "OrbitDepth", "Normal"):
    entry = unreal.CustomInput()
    entry.set_editor_property("input_name", name)
    inputs.append(entry)
mask.set_editor_property("inputs", inputs)
assert lib.connect_material_expressions(uv, "", mask, "UV")
assert lib.connect_material_expressions(elapsed, "", mask, "OrbitElapsed")
assert lib.connect_material_expressions(depth, "", mask, "VisibleDepth")
assert lib.connect_material_expressions(pixel_depth, "", mask, "OrbitDepth")
assert lib.connect_material_expressions(normal, "", mask, "Normal")
assert lib.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY)

color = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, 0, -200)
color.set_editor_property("parameter_name", "OrbitColor")
color.set_editor_property("default_value", unreal.LinearColor(0.35, 0.85, 1.4, 1.0))
assert lib.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
errors = lib.recompile_material(material)
assert not errors, errors
assert unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
print("Saved", PATH)
