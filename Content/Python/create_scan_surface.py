"""Run in the Unreal editor to create the companion's local scan post-process material."""
import unreal

PATH = "/Game/Ter/Companion/Scan/M_ScanSurface"
material = unreal.load_asset(PATH)
if material is None:
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_ScanSurface", "/Game/Ter/Companion/Scan", unreal.Material, unreal.MaterialFactoryNew())
else:
    raise RuntimeError("M_ScanSurface already exists; update its connected expressions in place.")

material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
material.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)

lib = unreal.MaterialEditingLibrary
effect = lib.create_material_expression(material, unreal.MaterialExpressionCustom, 0, 0)
effect.set_editor_property("description", "Expanding surface scan and fading blueprint edges")
effect.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
effect.set_editor_property("code", r"""
float distanceToOrigin = distance(Position, ScanOrigin);
float speed = max(ScanVisualRadius / max(ScanDuration, 0.1), 1.0);
float age = ScanElapsed - distanceToOrigin / speed;
float reached = step(0.0, age) * step(distanceToOrigin, ScanVisualRadius);
float fadeStart = min(ScanVisualFadeStartRadius, ScanVisualRadius - 1.0);
float distanceStrength = 1.0 - smoothstep(fadeStart, ScanVisualRadius, distanceToOrigin);
float afterglow = max(ScanAfterglow, 0.1);
float tintFade = reached * (1.0 - smoothstep(0.08, afterglow * 0.85, age));
float edgeFade = reached * (1.0 - smoothstep(0.12, afterglow, age));
float front = 1.0 - smoothstep(0.0, max(FrontWidth, 1.0), abs(distanceToOrigin - ScanElapsed * speed));
front *= step(distanceToOrigin, ScanVisualRadius) * smoothstep(0.0, 0.04, ScanElapsed);
front *= 1.0 - smoothstep(ScanDuration - 0.08, ScanDuration + 0.08, ScanElapsed);

// Depth and normal differences reveal silhouettes AND internal surface creases.
float2 uv = GetDefaultSceneTextureUV(Parameters, 1);
float2 texel = GetSceneTextureBufferSize(1).zw;
float edge = 0.0;
float2 offsets[4] = {float2(1,0), float2(-1,0), float2(0,1), float2(0,-1)};
[unroll] for (int i = 0; i < 4; ++i)
{
    float2 sampleUV = ClampSceneTextureUV(uv + offsets[i] * texel, 1);
    float neighborDepth = SceneTextureLookup(Parameters, sampleUV, 1, false).r;
    float3 neighborNormal = SceneTextureLookup(Parameters, sampleUV, 8, false).rgb;
    float depthEdge = abs(neighborDepth - Depth) / max(Depth, 1.0);
    float normalEdge = length(neighborNormal - Normal);
    edge = max(edge, max(smoothstep(0.002, 0.015, depthEdge), smoothstep(0.15, 0.55, normalEdge)));
}

// Display-space color keeps sunlit surfaces blue without exposure or bloom washing them out.
float luminance = dot(Scene, float3(0.2126, 0.7152, 0.0722));
// The outer wave becomes pale sky blue while its coverage fades with distance.
float3 surfaceColor = lerp(ScanColor, float3(0.68, 0.86, 0.96), 1.0 - distanceStrength);
float3 blueprint = surfaceColor * lerp(0.65, 1.1, saturate(luminance));
float3 result = lerp(Scene, blueprint, tintFade * saturate(TintStrength));
result += EdgeColor * edge * edgeFade * EdgeStrength;
float frontCore = 1.0 - smoothstep(0.0, max(FrontWidth * 0.2, 1.0), abs(distanceToOrigin - ScanElapsed * speed));
float3 frontColor = lerp(EdgeColor, float3(0.88, 0.95, 0.97), frontCore * 0.45);
result = lerp(result, frontColor, saturate(front * FrontStrength));
float sourceFlash = smoothstep(0.0, 0.03, ScanElapsed) * (1.0 - smoothstep(0.03, 0.22, ScanElapsed));
sourceFlash *= 1.0 - smoothstep(30.0, 80.0, distanceToOrigin);
result = lerp(result, EdgeColor, sourceFlash * 0.65);
// The player's armor keeps its lighting instead of becoming a bright wireframe silhouette.
float playerPixel = step(abs(CustomDepth - Depth), max(0.5, Depth * 0.00005));
playerPixel *= step(1.0, CustomDepth) * step(distance(Position, PlayerOrigin), 250.0);
float3 scannedPlayer = Scene * (1.0 - tintFade * 0.75) + ScanColor * tintFade * 0.08;
result = lerp(result, scannedPlayer, playerPixel);
return lerp(Scene, result, distanceStrength);
""")

inputs = []
connections = []


def add_input(name, expression, output=""):
    custom_input = unreal.CustomInput()
    custom_input.set_editor_property("input_name", name)
    inputs.append(custom_input)
    connections.append((expression, output, name))


for name, texture_id in (
        ("Scene", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0),
        ("Depth", unreal.SceneTextureId.PPI_SCENE_DEPTH),
        ("Normal", unreal.SceneTextureId.PPI_WORLD_NORMAL),
        ("CustomDepth", unreal.SceneTextureId.PPI_CUSTOM_DEPTH)):
    node = lib.create_material_expression(material, unreal.MaterialExpressionSceneTexture, -700, len(inputs) * 160)
    node.set_editor_property("scene_texture_id", texture_id)
    mask = lib.create_material_expression(material, unreal.MaterialExpressionComponentMask, -450, len(inputs) * 160)
    mask.set_editor_property("r", True)
    mask.set_editor_property("g", name in ("Scene", "Normal"))
    mask.set_editor_property("b", name in ("Scene", "Normal"))
    mask.set_editor_property("a", False)
    assert lib.connect_material_expressions(node, "Color", mask, "")
    add_input(name, mask)

position = lib.create_material_expression(material, unreal.MaterialExpressionWorldPosition, -450, 480)
add_input("Position", position)

for name, color in (
        ("ScanOrigin", (0, 0, 0)),
        ("PlayerOrigin", (0, 0, 0)),
        ("ScanColor", (0.012, 0.28, 0.44)),
        ("EdgeColor", (0.60, 0.72, 0.80))):
    node = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -450, len(inputs) * 160)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", unreal.LinearColor(*color, 1.0))
    add_input(name, node)

for name, value in (
        ("ScanElapsed", 0.0), ("ScanDuration", 5.333333),
        ("ScanVisualRadius", 20000.0), ("ScanVisualFadeStartRadius", 10000.0),
        ("ScanAfterglow", 1.65), ("FrontWidth", 300.0), ("FrontStrength", 1.0),
        ("TintStrength", 1.0), ("EdgeStrength", 0.5)):
    node = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -450, len(inputs) * 160)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    add_input(name, node)

effect.set_editor_property("inputs", inputs)
for source, output, name in connections:
    assert lib.connect_material_expressions(source, output, effect, name), name
assert lib.connect_material_property(effect, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
lib.recompile_material(material)
assert unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
print("Saved", PATH, "with", len(inputs), "connected inputs")
