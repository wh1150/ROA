"""Replace intact shield MID time updates with the existing Niagara clock contract.

NativeHit and Restore write a stock descending FloatFromCurve, scaled by two,
to DynamicMaterialParameters index 1 A. This is a normalized 2-to-0 range, not
seconds: their particle lifetimes are .65 and 1.1 seconds respectively.
Impact phase is 1 - Clock/2; restoration age is that phase times event duration.
Other dynamic channels and presentation nodes remain untouched. A negative
default keeps the scalar controls usable in the material instance preview.
"""
import unreal


def run():
    edit = unreal.MaterialEditingLibrary
    material = unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield')
    assert material
    expressions = list(edit.get_material_expressions(material))
    parameters = {str(n.get_editor_property('parameter_name')): n for n in expressions
                  if isinstance(n, unreal.MaterialExpressionScalarParameter)}
    dynamic = next(n for n in expressions if isinstance(n, unreal.MaterialExpressionDynamicParameter)
                   and n.get_editor_property('parameter_index') == 1)
    names = list(dynamic.get_editor_property('param_names'))
    names[3] = 'EventClock'
    defaults = dynamic.get_editor_property('default_value')
    defaults.a = -1.0
    dynamic.set_editor_properties({'param_names': names, 'default_value': defaults})
    duration = parameters.get('ShieldEventDuration') or edit.create_material_expression(material, unreal.MaterialExpressionScalarParameter)
    duration.set_editor_properties({'parameter_name': 'ShieldEventDuration', 'default_value': .65,
                                    'group': 'Shield events',
                                    'desc': 'Runtime duration supplied once when the shield event starts'})

    def adapter(label, code, inputs):
        node = next((n for n in expressions if n.get_editor_property('desc') == label), None)
        if not node:
            node = edit.create_material_expression(material, unreal.MaterialExpressionCustom)
        node.set_editor_properties({'desc': label, 'code': code,
                                   'output_type': unreal.CustomMaterialOutputType.CMOT_FLOAT1})
        pins = []
        for name in inputs:
            pin = unreal.CustomInput()
            pin.set_editor_property('input_name', name)
            pins.append(pin)
        node.set_editor_property('inputs', pins)
        for name, (source, output) in inputs.items():
            outputs = ('EventClock', 'UnusedA', 'A') if source == dynamic else (output,)
            assert any(edit.connect_material_expressions(source, out, node, name) for out in outputs), name
        return node

    phase = adapter('Niagara event clock: hit phase',
                    'return Clock<0 ? Start : Start+max(0,1-Clock*.5);',
                    {'Clock': (dynamic, 'A'), 'Start': (parameters['Hit_Time'], ''),
                     'Duration': (duration, '')})
    age = adapter('Niagara event clock: restore age',
                  'return Clock<0 ? PreviewAge : max(0,1-Clock*.5)*Duration;',
                  {'Clock': (dynamic, 'A'), 'PreviewAge': (parameters['ShieldAge'], ''),
                   'Duration': (duration, '')})
    # Consumer index 67 / A was inspected through material.read_graph before this edit.
    hit_consumer = expressions[67]
    assert isinstance(hit_consumer, unreal.MaterialExpressionMultiply)
    assert edit.connect_material_expressions(phase, '', hit_consumer, 'A')
    scope = next(n for n in expressions if n.get_editor_property('desc') ==
                 'Shield event visibility: local impact or full restoration')
    assert edit.connect_material_expressions(age, '', scope, 'Age')
    edit.recompile_material(material)
    assert unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
    print('Saved Niagara clock adapters; original scalar controls remain as MI preview defaults.')
