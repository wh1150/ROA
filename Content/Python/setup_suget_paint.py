"""Create isolated Suget paint assets; never modify the original mesh, materials, BP or map."""
import os
import struct
import zlib
import unreal

ROOT = '/Game/Ter/Character/Suget/Customization'


def create_assets():
    paths = [ROOT + '/' + name for name in (
        'SKM_SugetPaintPreview', 'M_SugetPaint', 'MI_SugetPaint', 'T_SugetPaintEmpty')]
    existing = [path for path in paths if unreal.EditorAssetLibrary.does_asset_exist(path)]
    if existing:
        raise RuntimeError('Refusing to overwrite existing paint assets: ' + ', '.join(existing))

    unreal.EditorAssetLibrary.make_directory(ROOT)
    mesh = unreal.EditorAssetLibrary.duplicate_asset('/Game/EmoRobot02/Meshes/SKM_EmoRobot02', paths[0])
    unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem).set_allow_cpu_access(mesh, True)
    material = unreal.EditorAssetLibrary.duplicate_asset('/Game/EmoRobot02/Materials/MM_EmoRobot02', paths[1])
    instance = unreal.EditorAssetLibrary.duplicate_asset('/Game/EmoRobot02/Materials/MI_EmoRobot02', paths[2])
    instance.set_editor_property('parent', material)

    # Transparent RGBA texture, generated without any third-party image dependency.
    png_path = os.path.join(unreal.Paths.project_saved_dir(), 'SugetPaintAudit', 'paint_empty.png')
    os.makedirs(os.path.dirname(png_path), exist_ok=True)

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)

    with open(png_path, 'wb') as file:
        file.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 2, 2, 8, 6, 0, 0, 0))
                   + chunk(b'IDAT', zlib.compress(b'\x00' * 18)) + chunk(b'IEND', b''))
    task = unreal.AssetImportTask()
    task.filename = png_path
    task.destination_path = ROOT
    task.destination_name = 'T_SugetPaintEmpty'
    task.automated = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    empty = unreal.load_asset(paths[3])
    empty.set_editor_property('srgb', True)
    empty.set_editor_property('compression_no_alpha', False)

    build_material(material, empty)
    for path in paths:
        unreal.EditorAssetLibrary.save_asset(path)
    print('SUGET_PAINT_ASSETS_CREATED', paths)


def build_material(material, empty):

    lib = unreal.MaterialEditingLibrary
    base = lib.get_material_property_input_node(material, unreal.MaterialProperty.MP_BASE_COLOR)
    base_output = lib.get_material_property_input_node_output_name(material, unreal.MaterialProperty.MP_BASE_COLOR)

    def node(cls, x, y):
        return lib.create_material_expression(material, cls, x, y)

    positive = node(unreal.MaterialExpressionTextureSampleParameter2D, -600, 400)
    negative = node(unreal.MaterialExpressionTextureSampleParameter2D, -600, 700)
    for sample, name in ((positive, 'PaintPositive'), (negative, 'PaintNegative')):
        sample.set_editor_property('parameter_name', name)
        sample.set_editor_property('texture', empty)
        sample.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    position = node(unreal.MaterialExpressionPreSkinnedPosition, -1200, 1000)
    interpolator = node(unreal.MaterialExpressionVertexInterpolator, -1100, 1000)
    mask = node(unreal.MaterialExpressionComponentMask, -1000, 1000)
    mask.set_editor_property('r', True)
    mask.set_editor_property('g', False)
    mask.set_editor_property('b', False)
    mask.set_editor_property('a', False)
    one = node(unreal.MaterialExpressionConstant, -1000, 1200)
    one.set_editor_property('r', 1.0)
    zero = node(unreal.MaterialExpressionConstant, -1000, 1350)
    select = node(unreal.MaterialExpressionIf, -800, 1000)
    assert lib.connect_material_expressions(position, '', interpolator, '')
    assert lib.connect_material_expressions(interpolator, '', mask, '')
    lib.connect_material_expressions(mask, '', select, 'A')
    lib.connect_material_expressions(zero, '', select, 'B')
    lib.connect_material_expressions(one, '', select, 'A > B')
    lib.connect_material_expressions(one, '', select, 'A == B')
    lib.connect_material_expressions(zero, '', select, 'A < B')
    select.set_editor_property('equals_threshold', 0.0)
    color = node(unreal.MaterialExpressionLinearInterpolate, -300, 500)
    alpha = node(unreal.MaterialExpressionLinearInterpolate, -300, 800)
    for output, blend in (('RGB', color), ('A', alpha)):
        lib.connect_material_expressions(negative, output, blend, 'A')
        lib.connect_material_expressions(positive, output, blend, 'B')
        lib.connect_material_expressions(select, '', blend, 'Alpha')
    overlay = node(unreal.MaterialExpressionLinearInterpolate, 0, 400)
    lib.connect_material_expressions(base, base_output, overlay, 'A')
    lib.connect_material_expressions(color, '', overlay, 'B')
    lib.connect_material_expressions(alpha, '', overlay, 'Alpha')
    lib.connect_material_property(overlay, '', unreal.MaterialProperty.MP_BASE_COLOR)
    lib.recompile_material(material)


if __name__ == '__main__':
    create_assets()
