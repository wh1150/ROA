"""Hit-only face transparency and Niagara-driven contact expansion.

Preserves the authored shader, palette, restoration and signed displacement.
Requires NativeHit DynamicMaterialParameters Index1.G FloatFromCurve003;
Index1.B is the face multiplier (0 transparent, 1 previous appearance).
"""
import json
import unreal

E = unreal.MaterialEditingLibrary
A = unreal.EditorAssetLibrary
ROOT = '/Game/Ter/VFX/Combat/Shield/'


def apply():
    material = unreal.load_asset(ROOT + 'Materials/M_TerShield')
    system = unreal.load_asset(ROOT + 'NS_TerShield_NativeHit')

    def find(desc):
        return next((x for x in unreal.ObjectIterator(unreal.MaterialExpression)
                     if x.get_outer() == material and x.get_editor_property('desc') == desc), None)

    def named(name):
        x = unreal.find_object(None, material.get_path_name() + ':' + name)
        assert x, name
        return x

    def wire(source, target, pin, output=''):
        assert E.connect_material_expressions(source, output, target, pin), (target, pin, output)

    def custom(desc, code, inputs):
        x = find(desc)
        if not x:
            x = E.create_material_expression(material, unreal.MaterialExpressionCustom)
        entries = []
        for name in inputs:
            entry = unreal.CustomInput()
            entry.set_editor_property('input_name', name)
            entries.append(entry)
        x.set_editor_properties({'desc': desc, 'code': code, 'inputs': entries,
                                 'output_type': unreal.CustomMaterialOutputType.CMOT_FLOAT1})
        for name, source in inputs.items():
            src, output = source if isinstance(source, tuple) else (source, '')
            wire(src, x, name, output)
        return x

    def multiply(desc, a, b):
        x = find(desc)
        if not x:
            x = E.create_material_expression(material, unreal.MaterialExpressionMultiply)
            x.set_editor_property('desc', desc)
        wire(a, x, 'A')
        wire(b, x, 'B')
        return x

    dp = next((x for x in unreal.ObjectIterator(unreal.MaterialExpressionDynamicParameter)
               if x.get_outer() == material and x.get_editor_property('parameter_index') == 1), None)
    if not dp:
        dp = E.create_material_expression(material, unreal.MaterialExpressionDynamicParameter)
        dp.set_editor_properties({'desc': 'Hit spread and face opacity from Niagara index 1',
                                 'parameter_index': 1})
    # G and B were unused by the source graph; leave R available for restore.
    dp.set_editor_properties({'param_names': ['RestoreProgress', 'HitSpread', 'HitFaceOpacity', 'UnusedA'],
                             'default_value': unreal.LinearColor(1.06, 1, 1, 0)})
    mode = find('ShieldMode')
    scope = find('Shield event visibility: local impact or full restoration')
    spread = custom('Hit-only expansion from Niagara Index1.G',
                    'return Mode<.5 ? max(.05,Spread) : 1;',
                    {'Mode': mode, 'Spread': (dp, 'G')})
    face = custom('Hit-only face transparency from Niagara Index1.B',
                  'return Mode<.5 ? lerp(1,saturate(Opacity),saturate(Face)) : 1;',
                  {'Mode': mode, 'Opacity': (dp, 'B'),
                   'Face': (named('MaterialExpressionVertexColor_1'), 'R')})
    face_scope = multiply('Hit face scope; seams retain authored brightness', scope, face)
    for label in ('Emissive', 'Opacity'):
        wire(face_scope, find('Local visibility: ' + label), 'B')
    # Keep WPO's original signed field/envelope. Reduce face refraction too.
    refraction_scope = multiply('Hit face refraction envelope',
                               find('Shield invisible surface: include particle fade'), face)
    wire(refraction_scope, find('Shield invisible surface: Refraction'), 'Alpha')
    patch = find('Local patch scales with authored shield radius')
    custom('Local patch scales with authored shield radius',
           'return Patch*max(30,Radius)/130*Spread;',
           {'Patch': find('Hit_VisibilityRadius'), 'Radius': find('ShieldRadius'), 'Spread': spread})
    native_radius = multiply('Native hit radius follows Niagara spread',
                             named('MaterialExpressionScalarParameter_3'), spread)
    wire(native_radius, named('MaterialExpressionSphereMask_0'), 'Radius')

    curves = {}
    for x in unreal.ObjectIterator():
        try:
            if (unreal.Object.get_class(x).get_name() == 'NiagaraDataInterfaceCurve'
                    and x.get_path_name().startswith(system.get_path_name() + ':')
                    and x.get_outer().get_class().get_name() == 'NiagaraNodeInput'):
                curves[x.get_name()] = x
        except (TypeError, AttributeError):
            continue
    assert 'FloatFromCurve003_FloatCurve' in curves, list(curves)
    spread_keys = [(0, .7), (.3, 1), (.8, 1.5), (1, 1.65)]
    curve = curves['FloatFromCurve003_FloatCurve'].get_editor_property('curve')
    keys = []
    for time, value in spread_keys:
        key = unreal.RichCurveKey()
        key.set_editor_properties({'time': time, 'value': value,
                                  'interp_mode': unreal.RichCurveInterpMode.RCIM_LINEAR})
        keys.append(key)
    curve.set_editor_property('keys', keys)
    curves['FloatFromCurve003_FloatCurve'].set_editor_property('curve', curve)
    E.recompile_material(material)
    for asset in (material, system):
        assert A.save_loaded_asset(asset, only_if_is_dirty=False)
    print(json.dumps({'spread_curve': spread_keys, 'face_multiplier_niagara': .3,
                      'existing_alpha_curve': str(curves['FloatFromCurve001_FloatCurve'].get_editor_property('curve').get_editor_property('keys')),
                      'MI_values_untouched': True, 'restore_and_break_assets_untouched': True}))


if __name__ == '__main__':
    apply()
