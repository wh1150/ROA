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
material.set_editor_property("allow_translucent_custom_depth_writes", True)
material.set_editor_property("opacity_mask_clip_value", 0.001)
material.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)

lib = unreal.MaterialEditingLibrary
mask = lib.create_material_expression(material, unreal.MaterialExpressionCustom, 0, 0)
mask.set_editor_property("description", "Precision hologram: asymmetric arc modules, calibrated ticks and telemetry clusters")
mask.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
mask.set_editor_property("code", r"""
// Evaluate derivatives before periodic wrapping to avoid wide seam artifacts.
float2 aa = max(float2(fwidth(UV.x), fwidth(UV.y)) * 0.65, float2(0.00015, 0.001));
struct FOrbitGlyphs
{
    float Box(float2 p, float2 halfSize, float2 pixelAA)
    {
        float2 coverage = 1.0 - smoothstep(halfSize - pixelAA, halfSize + pixelAA, abs(p));
        return coverage.x * coverage.y;
    }
};
FOrbitGlyphs glyph;

// Four unequal modules: long primary arcs, a short inset rail, and a calibrated ruler.
float moduleIndex = floor(frac(UV.x) * 4.0);
float moduleX = frac(UV.x * 4.0);
float2 mainAA = float2(aa.x * 4.0, aa.y);
float arcLength = moduleIndex < 0.5 ? 0.68 : (moduleIndex < 1.5 ? 0.42 : (moduleIndex < 2.5 ? 0.76 : 0.54));
float arcStart = 0.08;
float arcEnd = arcStart + arcLength;
float arcMid = (arcStart + arcEnd) * 0.5;
float primary = glyph.Box(float2(moduleX + (UV.y - 0.30) * 0.12 - arcMid, UV.y - 0.30),
    float2(arcLength * 0.5, 0.042), mainAA);
// Cut an inset slot into the long arc rather than filling the entire ribbon.
float inset = glyph.Box(float2(moduleX - (arcEnd - 0.085), UV.y - 0.30), float2(0.042, 0.014), mainAA);
primary *= 1.0 - inset;
float upperRail = glyph.Box(float2(moduleX - (arcStart + 0.15), UV.y - 0.13), float2(0.15, 0.010), mainAA);
float lowerRail = glyph.Box(float2(moduleX - (arcMid + 0.035), UV.y - 0.85),
    float2(max(arcLength * 0.5 - 0.04, 0.01), 0.012), mainAA);
float endBracket = glyph.Box(float2(moduleX - (arcEnd + 0.035), UV.y - 0.72), float2(0.0045, 0.14), mainAA);
float bracketCap = glyph.Box(float2(moduleX - (arcEnd + 0.012), UV.y - 0.58), float2(0.025, 0.012), mainAA);
float rulerCell = frac(UV.x * 96.0);
float rulerIndex = floor(frac(UV.x) * 96.0);
float majorTick = 1.0 - step(0.5, fmod(rulerIndex, 6.0));
float tickHeight = lerp(0.048, 0.11, majorTick);
float ruler = glyph.Box(float2(rulerCell - 0.5, UV.y - (0.73 - tickHeight)),
    float2(lerp(0.045, 0.07, majorTick), tickHeight), float2(aa.x * 96.0, aa.y));
float rulerGate = glyph.Box(float2(moduleX - arcMid, 0.0), float2(arcLength * 0.5 - 0.02, 1.0), mainAA);
float mainMask = max(primary, max(upperRail * 0.75, lowerRail * 0.85));
mainMask = max(mainMask, max(ruler * rulerGate * lerp(0.65, 1.0, majorTick), max(endBracket, bracketCap)));

// Eight sparse telemetry clusters, not a continuous fence of identical boxes.
float groupX = frac(UV.x * 8.0);
float groupIndex = floor(frac(UV.x) * 8.0);
float2 dataAA = float2(aa.x * 8.0, aa.y);
float diamondDistance = abs(groupX - 0.12) / 0.038 + abs(UV.y - 0.46) / 0.14;
float diamondAA = dataAA.x / 0.038 + dataAA.y / 0.14;
float diamond = 1.0 - smoothstep(0.15, 0.15 + diamondAA, abs(diamondDistance - 1.0));
float signalRail = glyph.Box(float2(groupX - 0.39, UV.y - 0.47), float2(0.17, 0.014), dataAA);
float signalBreak = glyph.Box(float2(groupX - 0.40, UV.y - 0.47), float2(0.018, 0.1), dataAA);
signalRail *= 1.0 - signalBreak;
float dataCell = frac(groupX * 12.0);
float dataIndex = floor(groupX * 12.0);
float activeCell = step(3.0, dataIndex) * step(dataIndex, 6.0);
float bitHeight = lerp(0.025, 0.060, step(0.5, fmod(dataIndex + groupIndex, 3.0)));
float bits = glyph.Box(float2(dataCell - 0.5, UV.y - 0.76), float2(0.11, bitHeight),
    float2(aa.x * 96.0, aa.y)) * activeCell;
float beacon = glyph.Box(float2(groupX - 0.65, UV.y - 0.47), float2(0.012, 0.045), dataAA);
float terminal = glyph.Box(float2(groupX - 0.74, UV.y - 0.47), float2(0.004, 0.10), dataAA);
float dataMask = max(diamond, max(signalRail * 0.80, max(bits * 0.75, max(beacon, terminal))));
float solidLine = 1.0 - smoothstep(0.025 - aa.y, 0.025 + aa.y, abs(UV.y - 0.5));
// Preserve the existing parameter: 0 = main, 1 = solid, 2 = data.
float mask = SolidBand > 1.5 ? dataMask : (SolidBand > 0.5 ? solidLine : mainMask);
// Hide the cylinder's caps: only the upright wall carries the ribbon.
mask *= step(abs(Normal.z), 0.5);
float fade = 1.0 - smoothstep(1.4, 2.4, OrbitElapsed);
// Reject rear arcs hidden by opaque geometry as well as the normal translucent depth test.
return saturate(mask) * fade * step(OrbitDepth, VisibleDepth + 0.5);
""")

uv = lib.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -450, 0)
elapsed = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -450, 160)
elapsed.set_editor_property("parameter_name", "OrbitElapsed")
elapsed.set_editor_property("default_value", 0.0)
solid = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -450, 800)
solid.set_editor_property("parameter_name", "SolidBand")
solid.set_editor_property("default_value", 0.0)
inputs = []
depth = lib.create_material_expression(material, unreal.MaterialExpressionSceneDepth, -450, 320)
pixel_depth = lib.create_material_expression(material, unreal.MaterialExpressionPixelDepth, -450, 480)
normal = lib.create_material_expression(material, unreal.MaterialExpressionPixelNormalWS, -450, 640)
for name in ("UV", "OrbitElapsed", "VisibleDepth", "OrbitDepth", "Normal", "SolidBand"):
    entry = unreal.CustomInput()
    entry.set_editor_property("input_name", name)
    inputs.append(entry)
mask.set_editor_property("inputs", inputs)
assert lib.connect_material_expressions(uv, "", mask, "UV")
assert lib.connect_material_expressions(elapsed, "", mask, "OrbitElapsed")
assert lib.connect_material_expressions(depth, "", mask, "VisibleDepth")
assert lib.connect_material_expressions(pixel_depth, "", mask, "OrbitDepth")
assert lib.connect_material_expressions(normal, "", mask, "Normal")
assert lib.connect_material_expressions(solid, "", mask, "SolidBand")
assert lib.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY)

color = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, 0, -200)
color.set_editor_property("parameter_name", "OrbitColor")
color.set_editor_property("default_value", unreal.LinearColor(2.2, 2.8, 3.4, 1.0))
assert lib.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
errors = lib.recompile_material(material)
assert not errors, errors
assert unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
print("Saved", PATH)
