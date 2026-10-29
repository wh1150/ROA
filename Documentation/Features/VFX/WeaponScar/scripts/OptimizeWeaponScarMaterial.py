"""Dry run by default. Use -ScarApply or -ScarVerify with the Python commandlet.

Only M_WeaponScarDecal is saved. Manual Age/ScarFade remain the default so
existing previews and callers work until the native component opts into time.
"""
import datetime
import json
import os
import shutil

import unreal


PATH = '/Game/Ter/Player/Combat/WeaponScar/M_WeaponScarDecal'
NEW_PARAMETERS = {
    'ScarUseWorldTime': 0.0, 'ScarStartTime': 0.0,
    'ScarEndTime': 0.0, 'ScarFadeDuration': 1.0,
}
PREFIX = 'Weapon scar world time: '


def scalar_nodes(material):
    return {str(node.get_editor_property('parameter_name')): node
            for node in unreal.MaterialEditingLibrary.get_material_expressions(material)
            if isinstance(node, unreal.MaterialExpressionScalarParameter)}


def input_source(material, node, pin):
    editing = unreal.MaterialEditingLibrary
    if not pin:
        return editing.get_inputs_for_material_expression(material, node)[0]
    return dict(zip(editing.get_material_expression_input_names(node),
                    editing.get_inputs_for_material_expression(material, node)))[pin]


def check_time_graph(material, age, fade):
    # Evaluate the actual saved nodes against the previous CPU equations.
    def evaluate(node, values, now):
        if isinstance(node, unreal.MaterialExpressionScalarParameter):
            return values.get(str(node.get_editor_property('parameter_name')),
                              node.get_editor_property('default_value'))
        if isinstance(node, unreal.MaterialExpressionTime):
            return now
        def read(pin):
            source = input_source(material, node, pin)
            return evaluate(source, values, now) if source else node.get_editor_property('const_' + pin.lower())
        if isinstance(node, unreal.MaterialExpressionSubtract):
            return read('A') - read('B')
        if isinstance(node, unreal.MaterialExpressionMax):
            return max(read('A'), read('B'))
        if isinstance(node, unreal.MaterialExpressionDivide):
            return read('A') / read('B')
        if isinstance(node, unreal.MaterialExpressionSaturate):
            return max(0.0, min(1.0, read('')))
        if isinstance(node, unreal.MaterialExpressionLinearInterpolate):
            return read('A') * (1.0 - read('Alpha')) + read('B') * read('Alpha')
        raise AssertionError(node.get_class().get_name())

    cases = 0
    for start in (0.0, 125.0, 3600.0):
        for last_offset in (0.0, 0.3, 2.5):
            for duration in (0.01, 0.25, 1.0):
                last = start + last_offset
                values = dict(ScarUseWorldTime=1.0, ScarStartTime=start,
                              ScarEndTime=last + 3.0, ScarFadeDuration=duration)
                # Repeated world time represents pause; small increments represent slow motion.
                for offset in (0.0, 0.1, 0.1, 0.101, 1.0, 2.5, 2.999, 3.0, 6.0):
                    now = start + offset
                    expected_fade = max(0.0, min(1.0, (3.0 - (now - last)) / duration))
                    assert abs(evaluate(age, values, now) - (now - start)) < 1e-7
                    assert abs(evaluate(fade, values, now) - expected_fade) < 1e-7
                    cases += 1
    manual = dict(ScarUseWorldTime=0.0, Age=1.25, ScarFade=0.4)
    assert evaluate(age, manual, 500.0) == 1.25
    assert evaluate(fade, manual, 500.0) == 0.4
    return cases + 1


def optimize(apply=False, verify=False):
    editing = unreal.MaterialEditingLibrary
    if apply:
        editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
        assert not editor or editor.get_game_world() is None, 'Stop PIE before editing the scar material'
        assert all(package.get_name() != PATH for package in
                   unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()), 'Target has unsaved edits'
    material = unreal.load_asset(PATH)
    assert material, PATH
    nodes = scalar_nodes(material)
    age_target = unreal.find_object(material, 'MaterialExpressionStaticSwitchParameter_1')
    fade_target = unreal.find_object(material, 'MaterialExpressionMultiply_0')
    assert age_target and fade_target
    roots = {prop: editing.get_material_property_input_node(material, prop)
             for prop in (unreal.MaterialProperty.MP_OPACITY,
                          unreal.MaterialProperty.MP_EMISSIVE_COLOR,
                          unreal.MaterialProperty.MP_NORMAL)}
    old_defaults = {name: node.get_editor_property('default_value')
                    for name, node in nodes.items() if name not in NEW_PARAMETERS}
    references = unreal.AssetRegistryHelpers.get_asset_registry().get_referencers(
        PATH, unreal.AssetRegistryDependencyOptions())
    report = {'material': PATH, 'references': [str(ref) for ref in references],
              'old_defaults': old_defaults, 'saved': False,
              'shader_validation': 'Graph/equation checks only; rendered appearance not verified'}
    present = NEW_PARAMETERS.keys() & nodes.keys()
    assert not present or present == NEW_PARAMETERS.keys(), 'Partial world-time graph; inspect before editing'

    if not present:
        assert not verify, 'World-time graph is missing'
        assert input_source(material, age_target, 'False') == nodes['Age']
        assert input_source(material, fade_target, 'B') == nodes['ScarFade']
        report['planned_parameters'] = NEW_PARAMETERS
        if not apply:
            return report

        project = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
        source = os.path.join(project, 'Content/Ter/Player/Combat/WeaponScar/M_WeaponScarDecal.uasset')
        backup_dir = os.path.join(project, 'Saved/CodexBackups/WeaponScarOptimization',
                                  datetime.datetime.now().strftime('%Y%m%d_%H%M%S'))
        os.makedirs(backup_dir, exist_ok=True)
        shutil.copy2(source, backup_dir)
        report['backup'] = backup_dir

        def expression(kind, label, x, y):
            node = editing.create_material_expression(material, kind, x, y)
            node.set_editor_property('desc', PREFIX + label)
            return node

        for index, (name, default) in enumerate(NEW_PARAMETERS.items()):
            node = expression(unreal.MaterialExpressionScalarParameter, name, -3900, 3400 + index * 180)
            node.set_editor_property('parameter_name', name)
            node.set_editor_property('default_value', default)
            node.set_editor_property('group', 'Runtime Time')
            nodes[name] = node
        clock = expression(unreal.MaterialExpressionTime, 'game clock', -3900, 3200)
        clock.set_editor_property('ignore_pause', False)
        clock.set_editor_property('override_period', False)
        elapsed = expression(unreal.MaterialExpressionSubtract, 'elapsed', -3600, 3200)
        positive = expression(unreal.MaterialExpressionMax, 'nonnegative age', -3400, 3200)
        positive.set_editor_property('const_b', 0.0)
        age = expression(unreal.MaterialExpressionLinearInterpolate, 'age', -3100, 3200)
        remaining = expression(unreal.MaterialExpressionSubtract, 'remaining', -3600, 3700)
        fade_ratio = expression(unreal.MaterialExpressionDivide, 'fade ratio', -3400, 3700)
        fade_clamp = expression(unreal.MaterialExpressionSaturate, 'fade clamp', -3200, 3700)
        fade = expression(unreal.MaterialExpressionLinearInterpolate, 'fade', -2900, 3700)

        links = [
            (clock, elapsed, 'A'), (nodes['ScarStartTime'], elapsed, 'B'),
            (elapsed, positive, 'A'),
            (nodes['Age'], age, 'A'), (positive, age, 'B'),
            (nodes['ScarUseWorldTime'], age, 'Alpha'),
            (nodes['ScarEndTime'], remaining, 'A'), (clock, remaining, 'B'),
            (remaining, fade_ratio, 'A'), (nodes['ScarFadeDuration'], fade_ratio, 'B'),
            (fade_ratio, fade_clamp, ''),
            (nodes['ScarFade'], fade, 'A'), (fade_clamp, fade, 'B'),
            (nodes['ScarUseWorldTime'], fade, 'Alpha'),
            (age, age_target, 'False'), (fade, fade_target, 'B'),
        ]
        for source_node, target_node, pin in links:
            assert editing.connect_material_expressions(source_node, '', target_node, pin), pin

    all_nodes = editing.get_material_expressions(material)
    authored = {node.get_editor_property('desc')[len(PREFIX):]: node for node in all_nodes
                if node.get_editor_property('desc').startswith(PREFIX)}
    nodes = scalar_nodes(material)
    assert input_source(material, age_target, 'False') == authored['age']
    assert input_source(material, fade_target, 'B') == authored['fade']
    assert input_source(material, authored['age'], 'A') == nodes['Age']
    assert input_source(material, authored['fade'], 'A') == nodes['ScarFade']
    assert input_source(material, authored['elapsed'], 'A') == authored['game clock']
    assert input_source(material, authored['elapsed'], 'B') == nodes['ScarStartTime']
    assert input_source(material, authored['remaining'], 'A') == nodes['ScarEndTime']
    assert input_source(material, authored['remaining'], 'B') == authored['game clock']
    assert not authored['game clock'].get_editor_property('ignore_pause')
    assert not authored['game clock'].get_editor_property('override_period')
    for name, default in NEW_PARAMETERS.items():
        assert nodes[name].get_editor_property('default_value') == default
    assert old_defaults == {name: nodes[name].get_editor_property('default_value') for name in old_defaults}
    assert all(editing.get_material_property_input_node(material, prop) == node for prop, node in roots.items())
    report.update({'verified': True, 'manual_time_default': True,
                   'expression_count': len(all_nodes), 'old_defaults_preserved': True,
                   'time_equation_cases': check_time_graph(material, authored['age'], authored['fade'])})
    if apply:
        assert unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
        report['saved'] = True
    return report


if __name__ == '__main__':
    command = unreal.SystemLibrary.get_command_line()
    result = optimize(apply='-ScarApply' in command, verify='-ScarVerify' in command)
    destination = unreal.Paths.project_saved_dir() + 'Automation/WeaponScarOptimization'
    os.makedirs(destination, exist_ok=True)
    mode = 'verify' if '-ScarVerify' in command else 'apply' if '-ScarApply' in command else 'plan'
    with open(os.path.join(destination, mode + '.json'), 'w', encoding='utf-8') as stream:
        json.dump(result, stream, ensure_ascii=False, indent=2)
    print('SCAR_MATERIAL_OPTIMIZATION ' + json.dumps(result))
