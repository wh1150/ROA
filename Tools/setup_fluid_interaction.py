"""Run in Unreal Python after compiling TerGame; modifies only Ter's interaction assets.

py "C:/Users/samaj/RiderProjects/Ter/Tools/setup_fluid_interaction.py"
No world/actor references are retained by the Python session.
"""
import unreal
import json
from pathlib import Path
import shutil

ROOT = '/Game/Ter/VFX/FluidInteraction'
OLD_MATERIAL = '/Game/Ter/VFX/Boss_Crunch/Slam/Materials/M_TerSlamDensityInput'
REPORT = Path('C:/Users/samaj/RiderProjects/Ter/Saved/FluidInteractionSetup.json')

MASK_CODE = '''float2 worldXY = (UV - 0.5) * SimCenterSize.zw + SimCenterSize.xy;
float2 q = worldXY - SlamCenterRadius.xy;
float2 local = float2(q.x * ShapeTransform.x + q.y * ShapeTransform.y,
                    -q.x * ShapeTransform.y + q.y * ShapeTransform.x);
local /= max(abs(ShapeTransform.zw), float2(0.001, 0.001));
float radius = SlamCenterRadius.z;
if (radius <= 0.001) return 1.0;
float edge = max(SlamCenterRadius.w, 1.0);
float mask = 1.0 - smoothstep(max(radius-edge, 0.0), radius, length(local));
if (ShapeMode > 1.5) {
    float2 uv = local / (2.0 * radius) + 0.5;
    float feather = min(edge / (2.0 * radius), 0.06);
    mask = Texture2DSample(ShapeMask, ShapeMaskSampler, saturate(uv)).r * 0.4;
    mask += Texture2DSample(ShapeMask, ShapeMaskSampler, saturate(uv + float2(feather,0))).r * 0.15;
    mask += Texture2DSample(ShapeMask, ShapeMaskSampler, saturate(uv - float2(feather,0))).r * 0.15;
    mask += Texture2DSample(ShapeMask, ShapeMaskSampler, saturate(uv + float2(0,feather))).r * 0.15;
    mask += Texture2DSample(ShapeMask, ShapeMaskSampler, saturate(uv - float2(0,feather))).r * 0.15;
    mask *= (all(uv >= 0.0) && all(uv <= 1.0)) ? 1.0 : 0.0;
} else if (ShapeMode > 0.5) {
    mask *= smoothstep(0.0, edge, local.x);
}
return 1.0 - saturate(mask * Suppression);'''

def build_material(path):
    material = unreal.load_asset(path)
    if not material:
        directory, name = path.rsplit('/', 1)
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, directory, unreal.Material, unreal.MaterialFactoryNew())
    edit = unreal.MaterialEditingLibrary
    edit.delete_all_material_expressions(material)
    material.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    def node(cls, name, y, default=None):
        n = edit.create_material_expression(material, cls, -650, y)
        if name:
            n.set_editor_property('parameter_name', name)
        if default is not None:
            n.set_editor_property('default_value', default)
        return n
    source = node(unreal.MaterialExpressionTextureSampleParameter2D, 'DensitySource', -200)
    source.set_editor_property('texture', unreal.load_asset('/Game/FluidNinjaLive/Textures/T_Crumple_MultiLevel_Inv'))
    uv = node(unreal.MaterialExpressionTextureCoordinate, None, 0)
    sim = node(unreal.MaterialExpressionVectorParameter, 'SimCenterSize', 150, unreal.LinearColor(0,0,3200,3200))
    center = node(unreal.MaterialExpressionVectorParameter, 'SlamCenterRadius', 300, unreal.LinearColor(0,0,400,80))
    transform = node(unreal.MaterialExpressionVectorParameter, 'ShapeTransform', 450, unreal.LinearColor(1,0,1,1))
    strength = node(unreal.MaterialExpressionScalarParameter, 'Suppression', 600, 0)
    mode = node(unreal.MaterialExpressionScalarParameter, 'ShapeMode', 750, 0)
    shape = node(unreal.MaterialExpressionTextureObjectParameter, 'ShapeMask', 900)
    shape.set_editor_property('texture', unreal.load_asset('/Engine/EngineResources/WhiteSquareTexture'))
    mask = edit.create_material_expression(material, unreal.MaterialExpressionCustom, -200, 100)
    mask.set_editor_property('code', MASK_CODE)
    mask.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    inputs = []
    connections = [('UV',uv,''), ('SimCenterSize',sim,'RGBA'), ('SlamCenterRadius',center,'RGBA'),
                   ('ShapeTransform',transform,'RGBA'), ('Suppression',strength,''), ('ShapeMode',mode,''), ('ShapeMask',shape,'')]
    for name, _, _ in connections:
        item = unreal.CustomInput()
        item.set_editor_property('input_name', name)
        inputs.append(item)
    mask.set_editor_property('inputs', inputs)
    for name, n, output in connections:
        assert edit.connect_material_expressions(n, output, mask, name)
    multiply = edit.create_material_expression(material, unreal.MaterialExpressionMultiply, 100, -100)
    assert edit.connect_material_expressions(source, 'RGB', multiply, 'A')
    assert edit.connect_material_expressions(mask, '', multiply, 'B')
    assert edit.connect_material_property(multiply, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    edit.recompile_material(material)
    assert unreal.EditorAssetLibrary.save_loaded_asset(material)
    return material

def create_profile(name, shape, flow, radius, mesh=None):
    path = ROOT + '/' + name
    profile = unreal.load_asset(path)
    if not profile:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property('data_asset_class', unreal.TerFluidInteractionProfile)
        profile = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, ROOT, unreal.TerFluidInteractionProfile, factory)
        profile.set_editor_property('shape', shape)
        profile.set_editor_property('flow', flow)
        profile.set_editor_property('radius', radius)
        if mesh:
            profile.set_editor_property('interaction_mesh', unreal.load_asset(mesh))
            assert profile.bake_mesh_footprint(), 'Mesh footprint baking failed'
        assert unreal.EditorAssetLibrary.save_loaded_asset(profile)
    return profile

def setup():
    backup = Path('C:/Users/samaj/RiderProjects/Ter/Saved/VFXBackups/FluidInteraction_20261011')
    backup.mkdir(parents=True, exist_ok=True)
    old_file = Path('C:/Users/samaj/RiderProjects/Ter/Content/Ter/VFX/Boss_Crunch/Slam/Materials/M_TerSlamDensityInput.uasset')
    if old_file.exists() and not (backup / old_file.name).exists():
        shutil.copy2(old_file, backup / old_file.name)
    material = build_material(ROOT + '/M_TerFluidSourceMask')
    # Existing placed test actors may have a material override; upgrade that Ter-only material too.
    build_material(OLD_MATERIAL)
    slam = create_profile('DA_FluidSlam', unreal.TerFluidShape.CIRCLE, unreal.TerFluidFlow.RADIAL, 400)
    create_profile('DA_FluidSwordArc', unreal.TerFluidShape.SEMICIRCLE, unreal.TerFluidFlow.FORWARD, 300)
    mesh = create_profile('DA_FluidMeshExample', unreal.TerFluidShape.MESH_FOOTPRINT, unreal.TerFluidFlow.RADIAL, 400,
                          '/Game/FluidNinjaLive/Meshes/Primitives/SM_FountainHemiSphere1')
    report = {'material': material.get_path_name(), 'slam': slam.get_path_name(), 'mesh_footprint': mesh.get_editor_property('mesh_footprint').get_path_name()}
    for path in ['/Game/Ter/VFX/Test/BP_TerBossSlamFluidTest', '/Game/Ter/VFX/Boss_Crunch/Slam/BP_TerBossSlamFluidTest']:
        bp = unreal.load_asset(path)
        if bp:
            cdo = unreal.get_default_object(bp.generated_class())
            cdo.set_editor_property('density_input_material', material)
            # Existing radius/timing overrides remain in control until a profile is explicitly selected.
            unreal.BlueprintEditorLibrary.compile_blueprint(bp)
            assert unreal.EditorAssetLibrary.save_loaded_asset(bp)
            report[path] = 'compiled and saved'
    REPORT.write_text(json.dumps(report, indent=2), encoding='utf-8')
    unreal.log('Fluid interaction setup complete: ' + str(report))

setup()
