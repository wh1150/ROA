"""Read-only checks for persisted BP resource defaults and grouped Experience preloads."""
import json
from pathlib import Path
import runpy

import unreal

root = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
migration = runpy.run_path(str(root / 'Content/Python/migrate_suget_assets_to_bp.py'), run_name='suget_migration')
snapshot = json.loads(migration['SNAPSHOT'].read_text(encoding='utf-8'))
path_of = migration['asset_path']
default = migration['default']
native = unreal.get_default_object(unreal.load_class(None, '/Script/TerGame.TerSuget'))
assert not native.get_editor_property('SugetMesh').get_skeletal_mesh_asset()
assert not native.get_editor_property('PlaceholderMesh').get_editor_property('StaticMesh')
assert not native.get_editor_property('StatePresentations')
for prop in migration['ACTOR_ASSETS']:
    assert native.get_editor_property(prop) is None, prop
native_components = {
    '/Script/TerGame.TerScanComponent': (*migration['SCAN_ASSETS'], 'OrbitBandMesh', 'HologramPanelMesh', 'MarkerWidgetClass'),
    '/Script/TerGame.TerSugetPaintComponent': tuple(migration['PRIVATE_DEFAULTS']['PaintComponent']),
    '/Script/TerGame.TerSugetStateTreeComponent': ('BehaviorDefinition',),
    '/Script/TerGame.TerSugetPingWidget': ('CommandWheelGradientBlurMaterial',),
    '/Script/TerGame.TerScanMarkerWidget': ('OutlineMaterial', 'MarkerFont'),
    '/Script/TerGame.TerPlayerController': ('SugetPingWidgetClass',),
    '/Script/TerSugetCustomization.TerSugetPaintWidget': ('PreviewMesh', 'PreviewVisorMesh'),
    '/Script/TerSugetCustomization.TerSugetCustomizationComponent': ('PaintWidgetClass',),
}
for class_path, props in native_components.items():
    cdo = unreal.get_default_object(unreal.load_class(None, class_path))
    for prop in props:
        assert cdo.get_editor_property(prop) is None, (class_path, prop)
results = {'actors': {}, 'experiences': {}, 'native_defaults_empty': True}
for path, entry in snapshot['actors'].items():
    actor = default(path)
    for prop, expected in entry['assets'].items():
        assert path_of(actor.get_editor_property(prop)) == expected, (path, prop)
    actual = {k.name: v.export_text() for k, v in actor.get_editor_property('StatePresentations').items()}
    assert actual == entry['presentations'], path
    assert path_of(actor.get_editor_property('SugetMesh').get_skeletal_mesh_asset()) == entry['mesh'], path
    assert path_of(actor.get_editor_property('PlaceholderMesh').get_editor_property('StaticMesh')) == entry['placeholder'], path
    for name, props in entry['components'].items():
        for prop, expected in props.items():
            assert path_of(actor.get_editor_property(name).get_editor_property(prop)) == expected, (path, name, prop)
    assert migration['checks'](actor) == entry['checks'], 'Tuning changed: ' + path
    assert path_of(actor.get_editor_property('ScanComponent').get_editor_property('MarkerWidgetClass')) == '/Game/Ter/UI/Scan/WBP_SugetScanMarker.WBP_SugetScanMarker_C'
    results['actors'][path] = 'assets, presentations, mesh, collision and transform match snapshot'
for path, (_, props) in migration['WIDGETS'].items():
    cdo = default(path)
    for prop, expected in props.items():
        assert path_of(cdo.get_editor_property(prop)) == expected, (path, prop)
for path in snapshot['controllers']:
    assert path_of(default(path).get_editor_property('SugetPingWidgetClass')) == '/Game/Ter/UI/Companion/WBP_SugetPing.WBP_SugetPing_C'
assert path_of(default('/TerSugetCustomization/BP_SugetCustomizationComponent').get_editor_property('PaintWidgetClass')) == '/TerSugetCustomization/UI/WBP_SugetPaint.WBP_SugetPaint_C'
feature = unreal.load_asset('/TerSugetCustomization/TerSugetCustomization')
assert any('/TerSugetCustomization/BP_SugetCustomizationComponent.BP_SugetCustomizationComponent_C' in row.export_text()
           for action in feature.get_editor_property('Actions') if action.get_class().get_name() == 'GameFeatureAction_AddComponents'
           for row in action.get_editor_property('ComponentList'))
for report_name in ('SugetExperiencePreload.json', 'SugetExperiencePreload-B_PrototypeExperience.json'):
    report = json.loads((root / 'Saved' / report_name).read_text(encoding='utf-8'))
    actions = [a for a in default(report['experience']).get_editor_property('Actions')
               if a.get_class().get_name() == 'TerGameFeatureAction_PreloadSugetAssets']
    assert len(actions) == 1, report['experience']
    groups = {group: sorted(path_of(a) for a in actions[0].get_editor_property(group)) for group in report['groups']}
    assert groups == report['groups'], report['experience']
    paths = [path for group in groups.values() for path in group]
    assert sorted(paths) == report['assets'] and len(paths) == len(set(paths)), report['experience']
    assert not any(path.startswith('/TerSugetCustomization/') for path in paths), 'Project asset references optional plugin content'
    results['experiences'][report['experience']] = {group: len(paths) for group, paths in groups.items()}
(root / 'Saved/SugetBPAssetVerification.json').write_text(json.dumps(results, indent=2), encoding='utf-8')
print('SUGET_BP_ASSETS_VERIFIED', results)
