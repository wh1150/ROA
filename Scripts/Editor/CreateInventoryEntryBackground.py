"""Editor-only authoring for the inventory world-surface cross-grid transition."""
from pathlib import Path
import unreal

ROOT = '/Game/Ter/UI/Style/Materials'
MP = ROOT + '/M_PP_InventoryEntry'
IP = ROOT + '/Instances/Inventory/MI_PP_InventoryEntry'
E = unreal.MaterialEditingLibrary
A = unreal.EditorAssetLibrary


def create():
    material = unreal.load_asset(MP)
    if material:
        # Only migrate this tool's unshipped first draft. Do not rebuild designer-edited graphs.
        nodes = [x for x in unreal.ObjectIterator(unreal.MaterialExpression) if x.get_outer() == material]
        custom_nodes = [x for x in nodes if isinstance(x, unreal.MaterialExpressionCustom)]
        assert len(custom_nodes) == 1 and str(custom_nodes[0].get_editor_property('description')) in [
            'Camera-centered desaturation followed by inventory pixel fill',
            'World-surface inventory dots following camera-centered desaturation',
            'World-surface inventory cross grid following camera-centered desaturation'], 'Unexpected material graph'
        for node in nodes:
            E.delete_material_expression(material, node)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            'M_PP_InventoryEntry', ROOT, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property('material_domain', unreal.MaterialDomain.MD_POST_PROCESS)
    material.set_editor_property('blendable_location', unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    material.set_editor_property('blendable_priority', 100)
    code = E.create_material_expression(material, unreal.MaterialExpressionCustom)
    code.set_editor_property('description', 'World-space spherical inventory wave and cross grid')
    code.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    code.set_editor_property('code', Path(__file__).with_name('InventoryEntryBackground.ush').read_text())
    defaults = {
        'EntryStartTime': 0.0, 'IsExiting': 0.0, 'ExitStartTime': 0.0, 'ExitStartAge': 0.0,
        'DesaturationDuration': 0.45, 'PixelFillDelay': 0.12,
        'PixelFillDuration': 0.45, 'GridSpacingWorld': 100.0, 'GridScatter': 0.08,
        'CrossArmLengthWorld': 6.0, 'CrossLineWidthWorld': 0.8,
        'WaveRadiusWorld': 10000.0, 'WaveSoftnessWorld': 200.0, 'DesaturationStrength': 1.0,
        'SkyFadeDuration': 0.25, 'SkyFadeSoftness': 0.6,
        'GridOpacity': 0.6, 'WorldBrightness': 0.6,
        'ScanlineSpacingPixels': 4.0, 'ScanlineThicknessPixels': 1.0, 'ScanlineOpacity': 0.15,
    }
    vectors = {'WaveOriginWorld': (0, 0, 0, 0), 'GridColor': (0.3, 0.38, 0.45, 1),
        'ScanlineColor': (0.03, 0.05, 0.07, 1)}
    names = ['UV', 'Time', 'SceneColor', 'Stencil', 'CustomDepth', 'SceneDepth',
        'WorldNormal', 'SurfacePosition', 'BodyStencil']
    names += list(defaults) + list(vectors)
    inputs = []
    for name in names:
        item = unreal.CustomInput()
        item.set_editor_property('input_name', name)
        inputs.append(item)
    code.set_editor_property('inputs', inputs)

    def connect(source, output, target, pin):
        assert E.connect_material_expressions(source, output, target, pin), pin

    screen = E.create_material_expression(material, unreal.MaterialExpressionScreenPosition)
    connect(screen, 'ViewportUV', code, 'UV')
    clock = E.create_material_expression(material, unreal.MaterialExpressionTime)
    clock.set_editor_property('ignore_pause', False)
    connect(clock, '', code, 'Time')
    for name, texture_id in [('SceneColor', unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0),
        ('Stencil', unreal.SceneTextureId.PPI_CUSTOM_STENCIL),
        ('CustomDepth', unreal.SceneTextureId.PPI_CUSTOM_DEPTH), ('SceneDepth', unreal.SceneTextureId.PPI_SCENE_DEPTH),
        ('WorldNormal', unreal.SceneTextureId.PPI_WORLD_NORMAL)]:
        texture = E.create_material_expression(material, unreal.MaterialExpressionSceneTexture)
        texture.set_editor_property('scene_texture_id', texture_id)
        connect(texture, 'Color', code, name)
    world = E.create_material_expression(material, unreal.MaterialExpressionWorldPosition)
    connect(world, 'XYZ', code, 'SurfacePosition')
    params = {}
    defaults['BodyStencil'] = 0.0
    for name, value in defaults.items():
        node = E.create_material_expression(material, unreal.MaterialExpressionScalarParameter)
        node.set_editor_property('parameter_name', name)
        node.set_editor_property('default_value', value)
        node.set_editor_property('group', 'Inventory Entry Scanlines' if name.startswith('Scanline') else 'Inventory Entry')
        connect(node, '', code, name)
        params[name] = node
    for name, value in vectors.items():
        node = E.create_material_expression(material, unreal.MaterialExpressionVectorParameter)
        node.set_editor_property('parameter_name', name)
        node.set_editor_property('default_value', unreal.LinearColor(*value))
        node.set_editor_property('group', 'Inventory Entry Scanlines' if name.startswith('Scanline') else 'Inventory Entry')
        connect(node, 'RGBA', code, name)
    assert E.connect_material_property(code, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    E.layout_material_expressions(material)
    E.recompile_material(material)
    instance = unreal.load_asset(IP)
    if not instance:
        instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            'MI_PP_InventoryEntry', ROOT+'/Instances/Inventory', unreal.MaterialInstanceConstant,
            unreal.MaterialInstanceConstantFactoryNew())
    E.set_material_instance_parent(instance, material)
    A.save_loaded_asset(material)
    A.save_loaded_asset(instance)
    print('INVENTORY_ENTRY_MATERIAL_CREATED')


if __name__ == '__main__':
    create()
