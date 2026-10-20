"""Remove constant wire visibility and restore authored hit mask/opacity semantics."""
import unreal

E = unreal.MaterialEditingLibrary
m = unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reference')
mi = unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')

def node(name):
    result = unreal.find_object(None, m.get_path_name() + ':' + name)
    assert result, name
    return result

def described(desc, cls=unreal.MaterialExpressionCustom):
    return next((x for x in unreal.ObjectIterator(cls)
                 if x.get_outer() == m and x.get_editor_property('desc') == desc), None)

def scalar(name):
    return next(x for x in unreal.ObjectIterator(unreal.MaterialExpressionScalarParameter)
                if x.get_outer() == m and str(x.get_editor_property('parameter_name')) == name)

# Restore the source TX_D_01 gradient, rather than a constant minimum on every seam.
line_floor = described('Authored gradient line remains faintly visible during hit')
assert E.connect_material_expressions(node('MaterialExpressionTextureSampleParameter2D_2'),
                                      'R', node('MaterialExpressionMultiply_8'), 'B')
opacity_floor = described('Readability of original mesh seams on localized hit')
if opacity_floor:
    input_names = list(E.get_material_expression_input_names(opacity_floor))
    input_nodes = list(E.get_inputs_for_material_expression(m, opacity_floor))
    original_opacity = input_nodes[input_names.index('Original')]
    assert original_opacity
    assert E.connect_material_property(original_opacity, '', unreal.MaterialProperty.MP_OPACITY)
for obsolete in (line_floor, opacity_floor):
    if obsolete:
        E.delete_material_expression(m, obsolete)
for name in ('Hit_LineBaseGlow', 'Hit_LineOpacity'):
    parameter = next((x for x in unreal.ObjectIterator(unreal.MaterialExpressionScalarParameter)
                      if x.get_outer() == m and str(x.get_editor_property('parameter_name')) == name), None)
    if parameter:
        E.delete_material_expression(m, parameter)

# Original Color_HitLine uses R: white faces AND red bevel, not black gaps.
# UV3.y preserves authored R even when Niagara replaces VertexColor with ParticleColor.
line_hit = described('Original line hit branch: mesh gap times authored hit deformation',
                     unreal.MaterialExpressionMultiply) or described(
                         'Original Color_HitLine: authored vertex R times hit deformation',
                         unreal.MaterialExpressionMultiply)
assert E.connect_material_expressions(node('MaterialExpressionCustom_5'), '', line_hit, 'A')
line_hit.set_editor_property('desc', 'Original Color_HitLine: authored vertex R times hit deformation')
assert E.connect_material_expressions(node('MaterialExpressionMultiply_15'), '',
                                      node('MaterialExpressionAdd_12'), 'B')

# Keep the source cosine deformation. Match its advancing crest to the original
# Clamp/Subtract/Power boundary sweep so the green reaction sits just beyond red.
phase = node('MaterialExpressionCustom_2')
phase.set_editor_property('code',
    'float t=saturate(Age/Duration); '
    'float sweep=smoothstep(0,TravelEnd,t); '
    'float front=saturate((1-lerp(HitStart,HitEnd,sweep))*.5); '
    'return (front+.065)/1.25;')
inputs = list(phase.get_editor_property('inputs'))
for name in ('HitStart', 'HitEnd', 'TravelEnd'):
    if any(str(x.get_editor_property('input_name')) == name for x in inputs):
        continue
    entry = unreal.CustomInput()
    entry.set_editor_property('input_name', name)
    inputs.append(entry)
phase.set_editor_property('inputs', inputs)
for name, parameter in [('HitStart', 'Hit_FlowStart'), ('HitEnd', 'Hit_FlowEnd'),
                        ('TravelEnd', 'Hit_FlowTravelEnd')]:
    assert E.connect_material_expressions(scalar(parameter), '', phase, name)

E.recompile_material(m)
for name, value in {'SurfaceOpacity': .25, 'Hit_Alpha': .5,
                    'ShieldAge': .2, 'ShieldMode': 0}.items():
    E.set_material_instance_scalar_parameter_value(mi, name, value)
for name, rgb in {'Color_Line': (0, 8, 2), 'Color_HitLine': (.15, 5, .65),
                  'Color_Hit': (18, .5, .2), 'Color_Shield': (.12, .25, .4)}.items():
    E.set_material_instance_vector_parameter_value(mi, name, unreal.LinearColor(*rgb, 1))

E.recompile_material(m)
E.update_material_instance(mi)
for asset in (m, mi):
    assert unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False)
print('Restored texture-driven gaps, authored R hit coverage and source hit opacity. '
      'Green cosine crest synchronized just outside red authored boundary. Originals untouched.')
