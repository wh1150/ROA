"""Create isolated visor paint assets, preserving the original face and mesh."""
import unreal
ROOT = '/Game/Ter/Character/Suget/Customization'

def create_assets():
    names = ['M_SugetVisorPaint', 'SM_SugetVisorPaintPreview', 'SKM_SugetBodyPaintPreview']
    assert not any(unreal.EditorAssetLibrary.does_asset_exist(ROOT+'/'+n) for n in names), 'Refusing to overwrite paint assets'
    material = unreal.EditorAssetLibrary.duplicate_asset('/Game/Ter/Character/Suget/Face/Scan/M_SugetScanFace', ROOT+'/'+names[0])
    visor = unreal.EditorAssetLibrary.duplicate_asset('/Game/Ter/Character/Suget/Skeleton/SugetBotVisor', ROOT+'/'+names[1])
    visor.set_editor_property('allow_cpu_access', True)
    body = unreal.EditorAssetLibrary.duplicate_asset('/Game/Ter/Character/Suget/Skeleton/SugetBotBody', ROOT+'/'+names[2])
    unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem).set_allow_cpu_access(body, True)
    lib = unreal.MaterialEditingLibrary
    sample = lib.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -500, 1700)
    sample.set_editor_property('parameter_name', 'PaintVisor')
    sample.set_editor_property('texture', unreal.load_asset(ROOT+'/T_SugetPaintEmpty'))
    sample.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    # Opaque paint replaces the glass base colour and extinguishes expression/scan emission.
    zero = lib.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -500, 2000)
    for index, prop in enumerate([unreal.MaterialProperty.MP_BASE_COLOR, unreal.MaterialProperty.MP_EMISSIVE_COLOR]):
        original = lib.get_material_property_input_node(material, prop)
        output = lib.get_material_property_input_node_output_name(material, prop)
        blend = lib.create_material_expression(material, unreal.MaterialExpressionLinearInterpolate, 0, 1700+index*300)
        assert lib.connect_material_expressions(original, output, blend, 'A')
        assert lib.connect_material_expressions(sample if index == 0 else zero, 'RGB' if index == 0 else '', blend, 'B')
        assert lib.connect_material_expressions(sample, 'A', blend, 'Alpha')
        assert lib.connect_material_property(blend, '', prop)
    lib.recompile_material(material)
    for name in names: assert unreal.EditorAssetLibrary.save_asset(ROOT+'/'+name)
    print('VISOR_PAINT_ASSETS_CREATED',names)

if __name__ == '__main__':
    create_assets()
