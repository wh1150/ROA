"""Add a hard horizontal FillRatio cut without changing the existing tile appearance."""
import unreal

MATERIAL_PATH = '/Game/Ter/UI/Style/Materials/M_TileBlock'
material = unreal.load_asset(MATERIAL_PATH)
if not material:
    raise RuntimeError('M_TileBlock is missing')

editing = unreal.MaterialEditingLibrary
if 'FillRatio' not in [str(name) for name in editing.get_scalar_parameter_names(material)]:
    alpha_source = editing.get_material_property_input_node(
        material, unreal.MaterialProperty.MP_OPACITY)
    if not isinstance(alpha_source, unreal.MaterialExpressionTextureSample):
        raise RuntimeError('Expected the existing texture alpha on Opacity; inspect before editing')

    fill = editing.create_material_expression(
        material, unreal.MaterialExpressionScalarParameter, -880, 1120)
    fill.set_editor_property('parameter_name', 'FillRatio')
    fill.set_editor_property('default_value', 1.0)
    fill.set_editor_property('group', 'Armor Gauge')
    fill.set_editor_property('desc', 'Remaining portion: 1=full, 0=hidden. Hard cut from the right.')
    uv = editing.create_material_expression(
        material, unreal.MaterialExpressionTextureCoordinate, -880, 1280)
    channel = editing.create_material_expression(
        material, unreal.MaterialExpressionComponentMask, -640, 1280)
    channel.set_editor_property('r', True)
    channel.set_editor_property('g', False)
    channel.set_editor_property('b', False)
    channel.set_editor_property('a', False)
    saturated = editing.create_material_expression(
        material, unreal.MaterialExpressionSaturate, -640, 1120)
    one = editing.create_material_expression(
        material, unreal.MaterialExpressionConstant, -640, 1440)
    one.set_editor_property('r', 1.0)
    zero = editing.create_material_expression(
        material, unreal.MaterialExpressionConstant, -640, 1520)
    zero.set_editor_property('r', 0.0)
    cut = editing.create_material_expression(
        material, unreal.MaterialExpressionIf, -360, 1200)
    cut.set_editor_property('equals_threshold', 0.0)
    cut.set_editor_property('desc', 'UV.x < FillRatio: visible. No opacity gradient.')
    alpha = editing.create_material_expression(
        material, unreal.MaterialExpressionMultiply, -80, 640)

    connections = [
        (uv, '', channel, ''), (channel, '', cut, 'A'),
        (fill, '', saturated, ''), (saturated, '', cut, 'B'),
        (one, '', cut, 'A < B'), (zero, '', cut, 'A == B'),
        (zero, '', cut, 'A > B'),
        (alpha_source, 'A', alpha, 'A'), (cut, '', alpha, 'B')]
    for source, output_pin, target, input_pin in connections:
        if not editing.connect_material_expressions(source, output_pin, target, input_pin):
            raise RuntimeError('Failed material connection: ' + input_pin)
    if not editing.connect_material_property(alpha, '', unreal.MaterialProperty.MP_OPACITY):
        raise RuntimeError('Failed final Opacity connection')
    editing.recompile_material(material)

print('ARMOR_GAUGE_MATERIAL', editing.get_scalar_parameter_names(material))
