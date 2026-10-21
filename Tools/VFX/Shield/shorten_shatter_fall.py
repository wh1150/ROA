"""Shorten the one-shot shield shatter without accelerating its gravity clock."""
import unreal


def run():
    root = '/Game/Ter/VFX/Combat/Shield/ShatteredTest/'
    edit = unreal.MaterialEditingLibrary
    material = unreal.load_asset(root + 'M_TerShield_ShatterTest')
    instance = unreal.load_asset(root + 'MI_TerShield_ShatterTest')
    assert material and instance
    nodes = list(edit.get_material_expressions(material))
    clock = next(n for n in nodes if n.get_editor_property('desc') ==
                 'Niagara particle clock for shield events')
    duration = next(n for n in nodes if n.get_editor_property('desc') == 'Event duration from MI')
    scope = next(n for n in nodes if n.get_editor_property('desc') ==
                 'Visibility only: original hit shape remains untouched')
    inputs = list(clock.get_editor_property('inputs'))
    if not any(str(p.get_editor_property('input_name')) == 'Duration' for p in inputs):
        pin = unreal.CustomInput()
        pin.set_editor_property('input_name', 'Duration')
        inputs.append(pin)
        clock.set_editor_property('inputs', inputs)
    assert edit.connect_material_expressions(duration, '', clock, 'Duration')
    # Niagara index 1 R remains a normalized descending 2-to-0 curve.
    clock.set_editor_property('code', 'return max(0,1-CurveClock*.5)*Duration;')
    code = scope.get_editor_property('code')
    code = code.replace('(1-smoothstep(.55,.98,t))', '(1-smoothstep(.45,.90,t))')
    scope.set_editor_property('code', code)
    edit.set_material_instance_scalar_parameter_value(instance, 'BreakDuration', 1.1)
    edit.recompile_material(material)
    edit.update_material_instance(instance)
    for asset in (material, instance):
        assert unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False)
    print('Saved shatter: 1.1s lifetime contract, real-time fragment motion, fade .495s to .99s.')
