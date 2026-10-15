"""Create inventory silhouette/leader material. Run once in the Ter editor."""
import unreal

DIRECTORY = "/Game/Ter/UI/FrontEnd/Inventory/Materials/Elly"
NAME = "M_InventoryBodyLeaders"
if unreal.load_asset(f"{DIRECTORY}/{NAME}"):
    raise RuntimeError("Material already exists; do not overwrite authored settings.")

material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
    NAME, DIRECTORY, unreal.Material, unreal.MaterialFactoryNew())
material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
material.set_editor_property(
    "blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
material.set_editor_property("is_blendable", False)
lib = unreal.MaterialEditingLibrary
root = lib.create_material_expression(material, unreal.MaterialExpressionCustom, 0, 0)
root.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
root.set_editor_property("code", r"""
struct LeaderMath
{
    float SegmentDistance(float2 p, float2 a, float2 b)
    {
        float2 ab = b-a;
        float t = saturate(dot(p-a,ab)/max(dot(ab,ab),0.0001));
        return length(p-a-ab*t);
    }
};
LeaderMath math;
float2 uv = GetDefaultSceneTextureUV(Parameters,25);
float body = 1-step(0.5,abs(SceneTextureLookup(uv,25,false).r-TargetStencil));
float edge = 0;
float2 stepUV = View.BufferSizeAndInvSize.zw * max(OutlineWidth,0);
float2 offsets[4] = {
    float2(stepUV.x,0),float2(-stepUV.x,0),float2(0,stepUV.y),float2(0,-stepUV.y)};
for (int i=0;i<4;++i)
{
    float neighbor = 1-step(0.5,abs(SceneTextureLookup(uv+offsets[i],25,false).r-TargetStencil));
    edge = max(edge,abs(body-neighbor));
}
float4 lines[16] = {L0,L1,L2,L3,L4,L5,L6,L7,L8,L9,L10,L11,L12,L13,L14,L15};
float4 elbows[16] = {E0,E1,E2,E3,E4,E5,E6,E7,E8,E9,E10,E11,E12,E13,E14,E15};
float2 size = View.ViewSizeAndInvSize.xy;
float2 pixel = GetViewportUV(Parameters)*size;
float lineMask = 0;
for (int index=0;index<min((int)Count,16);++index)
{
    float2 a = lines[index].xy*size;
    float2 b = elbows[index].xy*size;
    float2 c = lines[index].zw*size;
    float distance = min(math.SegmentDistance(pixel,a,b),math.SegmentDistance(pixel,b,c));
    lineMask = max(lineMask,1-smoothstep(max(LineWidth*0.5-0.5,0),LineWidth*0.5+0.5,distance));
}
// The socket-to-silhouette section is virtual: only pixels outside the body show the line.
lineMask *= (1-body)*step(0.001,LineWidth);
float3 outlined = lerp(Scene.rgb,OutlineTint.rgb,saturate(edge*OutlineTint.a));
return lerp(outlined,LineTint.rgb,saturate(lineMask*LineTint.a));
""")

scalar_specs = [
    ("TargetStencil", "BodyStencil", 1.0),
    ("OutlineWidth", "OutlineThickness", 1.5),
    ("LineWidth", "LeaderThickness", 1.5),
    ("Count", "LeaderCount", 0.0)]
vector_specs = [
    ("OutlineTint", "OutlineColor", unreal.LinearColor(0.25, 0.8, 1, 1)),
    ("LineTint", "LeaderColor", unreal.LinearColor(0.25, 0.8, 1, 1))]
for index in range(16):
    vector_specs.extend([
        (f"L{index}", f"Leader{index}", unreal.LinearColor(0, 0, 0, 0)),
        (f"E{index}", f"Elbow{index}", unreal.LinearColor(0, 0, 0, 0))])
inputs = []
for name in ["Scene", "Stencil"] + [s[0] for s in scalar_specs + vector_specs]:
    entry = unreal.CustomInput()
    entry.set_editor_property("input_name", name)
    inputs.append(entry)
root.set_editor_property("inputs", inputs)
for index, (name, scene_id) in enumerate([
        ("Scene", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0),
        ("Stencil", unreal.SceneTextureId.PPI_CUSTOM_STENCIL)]):
    node = lib.create_material_expression(
        material, unreal.MaterialExpressionSceneTexture, -400, index*150)
    node.set_editor_property("scene_texture_id", scene_id)
    assert lib.connect_material_expressions(node, "Color", root, name)
for index, (name, parameter, default) in enumerate(scalar_specs):
    node = lib.create_material_expression(
        material, unreal.MaterialExpressionScalarParameter, -650, 300+index*150)
    node.set_editor_property("parameter_name", parameter)
    node.set_editor_property("default_value", default)
    assert lib.connect_material_expressions(node, "", root, name)
for index, (name, parameter, default) in enumerate(vector_specs):
    node = lib.create_material_expression(
        material, unreal.MaterialExpressionVectorParameter, -900, index*150)
    node.set_editor_property("parameter_name", parameter)
    node.set_editor_property("default_value", default)
    assert lib.connect_material_expressions(node, "RGBA", root, name)
assert lib.connect_material_property(root, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
lib.recompile_material(material)
assert unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
print("Saved", material.get_path_name())
