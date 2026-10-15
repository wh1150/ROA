"""Connect an editable slow-tail recovery curve to the existing saved slam test actor."""
import json
from pathlib import Path
import unreal

ROOT = '/Game/Ter/VFX/FluidInteraction'
PROJECT = Path('C:/Users/samaj/RiderProjects/Ter')

def tune_recovery():
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    curve_path = ROOT + '/CF_FluidRecoverySlowTail'
    curve = unreal.load_asset(curve_path)
    if not curve:
        csv = PROJECT / 'Saved/CF_FluidRecoverySlowTail.csv'
        # 0 = no recovery, 1 = fully recovered. Radius = maximum * (1 - value).
        csv.write_text(''.join(f'{i/20:.2f},{1-(1-i/20)**2:.6f}\n' for i in range(21)), encoding='utf-8')
        settings = unreal.CSVImportSettings()
        settings.set_editor_property('import_type', unreal.CSVImportType.ECSV_CURVE_FLOAT)
        factory = unreal.CSVImportFactory()
        factory.set_editor_property('automated_import_settings', settings)
        task = unreal.AssetImportTask()
        task.set_editor_property('filename', str(csv))
        task.set_editor_property('destination_path', ROOT)
        task.set_editor_property('destination_name', 'CF_FluidRecoverySlowTail')
        task.set_editor_property('factory', factory)
        task.set_editor_property('automated', True)
        task.set_editor_property('save', True)
        tools.import_asset_tasks([task])
        curve = unreal.load_asset(curve_path)
        assert isinstance(curve, unreal.CurveFloat), 'Recovery curve import failed'
    values = [curve.get_float_value(i/20) for i in range(21)]
    assert abs(values[0]) < .0001 and abs(values[-1]-1) < .0001
    assert all(a <= b for a,b in zip(values, values[1:])), 'Recovery curve must not reopen the hole'
    assert values[-1] - values[15] < (values[5] - values[0]) * .25, 'Recovery tail is not slower'

    world = unreal.load_asset('/Game/Ter/VFX/Test/L_VFXTest')
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.TerFluidSlamTestActor)
    actor = next(a for a in actors if a.get_name() == 'BP_TerBossSlamFluidTest_C_0')
    old_profile = actor.get_editor_property('interaction_profile')
    profile_path = ROOT + '/DA_FluidSlamSlowRecovery'
    profile = unreal.load_asset(profile_path)
    if not profile:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property('data_asset_class', unreal.TerFluidInteractionProfile)
        profile = tools.create_asset('DA_FluidSlamSlowRecovery', ROOT, unreal.TerFluidInteractionProfile, factory)
        if old_profile:
            for name in ['shape', 'interaction_mesh', 'local_offset', 'radius', 'edge_width',
                         'expansion_time', 'hold_time', 'recovery_time', 'expansion_curve',
                         'flow', 'push_speed', 'recovery_speed', 'source_suppression']:
                profile.set_editor_property(name, old_profile.get_editor_property(name))
        else:
            for dest, source in [('radius','max_radius'), ('edge_width','edge_width'),
                                 ('expansion_time','expansion_time'), ('hold_time','hold_time'),
                                 ('recovery_time','recovery_time'), ('push_speed','push_speed'),
                                 ('recovery_speed','recovery_speed')]:
                profile.set_editor_property(dest, actor.get_editor_property(source))
        profile.set_editor_property('recovery_curve', curve)
        if profile.get_editor_property('shape') == unreal.TerFluidShape.MESH_FOOTPRINT:
            assert profile.bake_mesh_footprint()
        assert unreal.EditorAssetLibrary.save_loaded_asset(profile)
    actor.set_editor_property('interaction_profile', profile)
    assert unreal.EditorAssetLibrary.save_loaded_asset(world, only_if_is_dirty=False)
    report = {'curve': curve.get_path_name(), 'profile': profile.get_path_name(),
              'actor': actor.get_path_name(), 'previous_profile': old_profile.get_path_name() if old_profile else None,
              'radius': profile.get_editor_property('radius'), 'recovery_time': profile.get_editor_property('recovery_time'),
              'samples': values}
    (PROJECT / 'Saved/FluidRecoveryTuning.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    print(json.dumps(report))

tune_recovery()
