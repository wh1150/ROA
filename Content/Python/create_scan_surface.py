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

// Inverse depth is linear across a projected plane. Its symmetric second difference
// rejects perspective gradients. Only substantial depth breaks produce outlines;
// normal changes alone must not draw creases across rocks and rough terrain.
float2 uv = GetDefaultSceneTextureUV(Parameters, 1);
float2 texel = GetSceneTextureBufferSize(1).zw;
float centerDepth = SceneTextureLookup(Parameters, uv, 1, false).r;
float centerInverseDepth = rcp(max(centerDepth, 1.0));
// Perspective width is measured in pixels; subpixel widths use fractional coverage.
float minOutlineWidth = max(OutlineMinThickness, 0.0);
float maxOutlineWidth = max(OutlineMaxThickness, minOutlineWidth);
float outlineWidth = clamp(max(OutlineReferenceThickness, 0.0) * max(OutlineReferenceDistance, 1.0)
    / max(centerDepth, 1.0), minOutlineWidth, maxOutlineWidth);
float outlineSampleRadius = max(outlineWidth, 1.0);
float edge = 0.0;
float2 axes[2] = {float2(1,0), float2(0,1)};
[unroll] for (int i = 0; i < 2; ++i)
{
    float2 plusUV = ClampSceneTextureUV(uv + axes[i] * texel * outlineSampleRadius, 1);
    float2 minusUV = ClampSceneTextureUV(uv - axes[i] * texel * outlineSampleRadius, 1);
    float plusInverseDepth = rcp(max(SceneTextureLookup(Parameters, plusUV, 1, false).r, 1.0));
    float minusInverseDepth = rcp(max(SceneTextureLookup(Parameters, minusUV, 1, false).r, 1.0));
    float depthEdge = abs(plusInverseDepth + minusInverseDepth - 2.0 * centerInverseDepth) / max(centerInverseDepth, 0.00000001);
    float depthBreak = depthEdge * centerDepth;
    float depthThreshold = max(max(OutlineMinDepthThreshold, 0.001), centerDepth * max(OutlineRelativeDepthThreshold, 0.0));
    edge = max(edge, smoothstep(depthThreshold, depthThreshold * 3.0, depthBreak));
}

edge *= saturate(outlineWidth);

// Display-space color keeps sunlit surfaces blue without exposure or bloom washing them out.
float luminance = dot(Scene, float3(0.2126, 0.7152, 0.0722));
// The outer wave becomes pale sky blue while its coverage fades with distance.
float3 surfaceColor = lerp(ScanColor, float3(0.68, 0.86, 0.96), 1.0 - distanceStrength);
float3 blueprint = surfaceColor * lerp(0.65, 1.1, saturate(luminance));
float3 result = lerp(Scene, blueprint, tintFade * saturate(TintStrength));
// Pale yellow structure edges are separate from the scan front and target outlines.
result = lerp(result, float3(0.97, 0.955, 0.76), saturate(edge * edgeFade * EdgeStrength * 2.0));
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

// Ten stationary surface intersections of a vertical cylinder, stamped as the scan expands.
// XY distance (not 3D distance) puts matching lines on floors, walls and ceilings at any height.
float cylinderDistance = length(Position.xy - StampOrigin.xy);
float stampIndex = floor(cylinderDistance / 500.0 + 0.5);
float stampRadius = stampIndex * 500.0;
float stampAge = ScanElapsed - stampRadius / speed;
float stampValid = step(1.0, stampIndex) * step(stampIndex, 10.0) * step(0.0, stampAge);
// Estimate pixel spacing on this surface's tangent plane, never across adjacent
// scene depths. Screen derivatives of scene positions create false lines at silhouettes.
float2 stampScreen = ViewportUVToScreenPos(BufferUVToViewportUV(uv));
float3 stampCenter = mul(float4(GetScreenPositionForProjectionType(stampScreen, centerDepth),
    centerDepth, 1.0), PrimaryView.ScreenToTranslatedWorld).xyz;
float3 stampCamera = PrimaryView.TranslatedWorldCameraOrigin;
float3 stampNormal = normalize(Normal);
float planeDistance = dot(stampCenter - stampCamera, stampNormal);
float2 radialDirection = (Position.xy - StampOrigin.xy) / max(cylinderDistance, 0.0001);
float2 stampPixelGradient = float2(0.0, 0.0);
float2 stampAxes[2] = {float2(1,0), float2(0,1)};
[unroll] for (int i = 0; i < 2; ++i)
{
    float2 neighborScreen = ViewportUVToScreenPos(BufferUVToViewportUV(uv + stampAxes[i] * texel));
    float3 neighborAtDepth = mul(float4(GetScreenPositionForProjectionType(neighborScreen, centerDepth),
        centerDepth, 1.0), PrimaryView.ScreenToTranslatedWorld).xyz;
    // Ortho rays have distinct origins; perspective rays share the camera origin.
    float3 rayOrigin = IsOrthoProjection() ? neighborAtDepth : stampCamera;
    float3 rayDirection = IsOrthoProjection() ? PrimaryView.ViewForward : neighborAtDepth - stampCamera;
    float denominator = dot(rayDirection, stampNormal);
    float safeDenominator = (denominator < 0.0 ? -1.0 : 1.0) * max(abs(denominator), 0.0001);
    float alongRay = (planeDistance - dot(rayOrigin - stampCamera, stampNormal)) / safeDenominator;
    float3 neighborOnPlane = rayOrigin + rayDirection * alongRay;
    stampPixelGradient[i] = dot(neighborOnPlane.xy - stampCenter.xy, radialDirection);
}
float stampGradient = length(stampPixelGradient);
float stampPixelDistance = abs(cylinderDistance - stampRadius) / max(stampGradient, 0.0001);
float stampLine = 1.0 - smoothstep(0.5, 1.0, stampPixelDistance);
// Each stamp ages independently: inner rings fade and disappear before the outer rings.
float stampFade = 1.0 - smoothstep(0.55, max(0.56, afterglow * 0.8 + 0.3), stampAge);
float stampMask = stampValid * stampLine * stampFade * (1.0 - playerPixel);
float3 scannedScene = lerp(Scene, result, distanceStrength);
float3 scannedWithStamps = lerp(scannedScene, float3(0.03, 0.42, 0.88), saturate(stampMask));
// Preserve visible orbit line pixels rather than repainting their emission blue.
float orbitPixel = step(254.5, CustomStencil) * step(CustomDepth, Depth + 0.5);
return lerp(scannedWithStamps, Scene, orbitPixel);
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
        ("CustomDepth", unreal.SceneTextureId.PPI_CUSTOM_DEPTH),
        ("CustomStencil", unreal.SceneTextureId.PPI_CUSTOM_STENCIL)):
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
        ("StampOrigin", (0, 0, 0)),
        ("ScanColor", (0.012, 0.28, 0.44)),
        ("EdgeColor", (0.60, 0.72, 0.80))):
    node = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -450, len(inputs) * 160)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", unreal.LinearColor(*color, 1.0))
    add_input(name, node)

outline_groups = {
    "OutlineMinDepthThreshold": ("01 외곽선 검출", 0),
    "OutlineRelativeDepthThreshold": ("01 외곽선 검출", 1),
    "OutlineReferenceDistance": ("02 외곽선 원근감", 0),
    "OutlineReferenceThickness": ("02 외곽선 원근감", 1),
    "OutlineMinThickness": ("02 외곽선 원근감", 2),
    "OutlineMaxThickness": ("02 외곽선 원근감", 3),
}

for name, value in (
        ("ScanElapsed", 0.0), ("ScanDuration", 2.0),
        ("ScanVisualRadius", 20000.0), ("ScanVisualFadeStartRadius", 10000.0),
        ("ScanAfterglow", 2.0), ("FrontWidth", 300.0), ("FrontStrength", 1.0),
        ("TintStrength", 1.0), ("EdgeStrength", 0.5),
        ("OutlineMinDepthThreshold", 40.0), ("OutlineRelativeDepthThreshold", 0.025),
        ("OutlineReferenceThickness", 1.5), ("OutlineReferenceDistance", 1000.0),
        ("OutlineMinThickness", 0.5), ("OutlineMaxThickness", 3.0)):
    node = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -450, len(inputs) * 160)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    if name in outline_groups:
        group, priority = outline_groups[name]
        node.set_editor_property("group", group)
        node.set_editor_property("sort_priority", priority)
        node.set_editor_property("slider_min", 0.0)
        node.set_editor_property("slider_max", 10000.0 if name in ("OutlineMinDepthThreshold", "OutlineReferenceDistance") else 10.0)
    add_input(name, node)

effect.set_editor_property("inputs", inputs)
for source, output, name in connections:
    assert lib.connect_material_expressions(source, output, effect, name), name
assert lib.connect_material_property(effect, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
lib.recompile_material(material)
assert unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
print("Saved", PATH, "with", len(inputs), "connected inputs")
