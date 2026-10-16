"""Capture old defaults before a native rebuild, then --apply to move them into BPs.

No build or Blueprint compilation is requested by this script. Applying requires
the updated native properties and empty native asset defaults to be loaded.
"""
import argparse
import json
from pathlib import Path
import re
import runpy
import shutil
import sys

import unreal

PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
SNAPSHOT = PROJECT / 'Content/Python/SugetAssetDefaults.json'
BACKUP = PROJECT / 'Saved/SugetBPAssetMigration'
WIDGETS = {
    '/Game/Ter/UI/Companion/WBP_SugetPing': (
        '/Script/TerGame.TerSugetPingWidget',
        {'CommandWheelGradientBlurMaterial': '/Game/Ter/UI/Materials/M_SugetWheelGradientBlur.M_SugetWheelGradientBlur'}),
    '/Game/Ter/UI/Scan/WBP_SugetScanMarker': (
        '/Script/TerGame.TerScanMarkerWidget',
        {'OutlineMaterial': '/Game/Ter/Companion/Scan/M_ScanTargetOutline.M_ScanTargetOutline',
         'MarkerFont': '/Game/Ter/UI/Fonts/FNT_Presentation.FNT_Presentation'}),
    '/TerSugetCustomization/UI/WBP_SugetPaint': (
        '/Script/TerSugetCustomization.TerSugetPaintWidget',
        {'PreviewMesh': '/TerSugetCustomization/Preview/SKM_SugetBodyPaintPreview.SKM_SugetBodyPaintPreview',
         'PreviewVisorMesh': '/TerSugetCustomization/Preview/SM_SugetVisorPaintPreview.SM_SugetVisorPaintPreview'}),
}
# Historical defaults for previously private, non-editable native properties.
# Exported component deltas take precedence if an existing BP serialized a change.
PRIVATE_DEFAULTS = {
    'ScanComponent': {
        'OrbitBandMesh': '/Engine/BasicShapes/Cylinder.Cylinder',
        'HologramPanelMesh': '/Engine/BasicShapes/Plane.Plane'},
    'PaintComponent': {
        'PaintMaterial': '/Game/Ter/Character/Suget/Customization/MI_SugetPaint.MI_SugetPaint',
        'VisorMaterial': '/Game/Ter/Character/Suget/Customization/M_SugetVisorPaint.M_SugetVisorPaint',
        'OriginalVisorMaterial': '/Game/Ter/Character/Suget/Face/Scan/M_SugetScanFace.M_SugetScanFace'},
}
ACTOR_ASSETS = ('Decals', 'ExcitedNoteMaterial', 'HitRightAnimation', 'HitLeftAnimation',
                'HitFrontAnimation', 'IdleBumpAnimation', 'IdleBumpBounceAnimation')
SCAN_ASSETS = ('ScanSurfaceMaterial', 'ScanOrbitMaterial', 'ScanAmbientMaterial', 'ScanFacePanelMaterial')


def default(path):
    return unreal.get_default_object(unreal.load_asset(path).generated_class())


def asset_path(asset):
    return asset.get_path_name() if asset else None


def derived_bps(name):
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    classes = registry.get_derived_class_names([unreal.TopLevelAssetPath('/Script/TerGame', name)], set())
    return sorted({str(c.package_name) for c in classes if str(c.package_name).startswith('/Game/')})


def export(obj, name):
    BACKUP.mkdir(parents=True, exist_ok=True)
    task = unreal.AssetExportTask()
    task.object = obj
    task.filename = str(BACKUP / (name + '.t3d'))
    task.exporter = unreal.ObjectExporterT3D()
    task.automated = True
    task.prompt = False
    assert unreal.Exporter.run_asset_export_task(task), name
    return Path(task.filename).read_text(encoding='utf-8-sig')


def checks(actor):
    collision = actor.get_editor_property('CollisionComponent')
    return {'radius': collision.get_editor_property('SphereRadius'),
            'scale': collision.get_editor_property('RelativeScale3D').export_text(),
            'mesh_transform': actor.get_editor_property('SugetMesh').get_relative_transform().export_text()}


def capture():
    if SNAPSHOT.exists():
        raise RuntimeError('Snapshot already exists; refusing to overwrite pre-migration defaults.')
    native = unreal.get_default_object(unreal.load_class(None, '/Script/TerGame.TerSuget'))
    if not native.get_editor_property('StatePresentations'):
        raise RuntimeError('Old native defaults are no longer available; use the existing snapshot.')
    data = {'actors': {}, 'controllers': derived_bps('TerPlayerController'), 'instances': []}
    for path in derived_bps('TerSuget'):
        actor = default(path)
        export(actor, Path(path).name)
        entry = {'assets': {p: asset_path(actor.get_editor_property(p)) for p in ACTOR_ASSETS},
                 'presentations': {k.name: v.export_text() for k, v in actor.get_editor_property('StatePresentations').items()},
                 'mesh': asset_path(actor.get_editor_property('SugetMesh').get_skeletal_mesh_asset()),
                 'placeholder': asset_path(actor.get_editor_property('PlaceholderMesh').get_editor_property('StaticMesh')),
                 'checks': checks(actor), 'components': {}}
        for component_name, fallbacks in PRIVATE_DEFAULTS.items():
            component = actor.get_editor_property(component_name)
            text = export(component, Path(path).name + '-' + component_name)
            props = {}
            for prop, fallback in fallbacks.items():
                match = re.search(r'^\s*' + prop + r'=(.+)$', text, re.MULTILINE)
                if match:
                    paths = re.findall(r'/[^\s\'\"]+', match.group(1))
                    fallback = paths[0] if paths else None
                props[prop] = fallback
            if component_name == 'ScanComponent':
                props.update({p: asset_path(component.get_editor_property(p)) for p in SCAN_ASSETS})
            entry['components'][component_name] = props
        behavior = actor.get_editor_property('BehaviorStateTree')
        entry['components']['BehaviorStateTree'] = {
            'BehaviorDefinition': asset_path(behavior.get_editor_property('BehaviorDefinition'))}
        data['actors'][path] = entry
    for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        if actor.get_class().get_path_name().split('.')[0] in data['actors']:
            data['instances'].append({'path': actor.get_path_name(), 'checks': checks(actor)})
    if not data['actors'] or not data['controllers']:
        raise RuntimeError('Could not discover Suget/controller BPs; no snapshot saved.')
    SNAPSHOT.write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding='utf-8')
    print('SUGET_BP_DEFAULTS_CAPTURED', list(data['actors']), data['controllers'])


def backup(path):
    relative = path.removeprefix('/Game/') if path.startswith('/Game/') else path.removeprefix('/TerSugetCustomization/')
    base = PROJECT / 'Content' if path.startswith('/Game/') else PROJECT / 'Plugins/GameFeatures/TerSugetCustomization/Content'
    source = base / (relative + '.uasset')
    target = BACKUP / (relative.replace('/', '_') + '.uasset')
    target.parent.mkdir(parents=True, exist_ok=True)
    if source.exists() and not target.exists():
        shutil.copy2(source, target)


def save(path):
    assert unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False), path


def make_bp(path, parent, widget=False):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        bp = unreal.load_asset(path)
        if parent not in unreal.EditorAssetLibrary.get_tag_values(path).get('ParentClass', ''):
            raise RuntimeError('Unexpected BP parent: ' + path)
        backup(path)
        return bp
    factory = unreal.WidgetBlueprintFactory() if widget else unreal.BlueprintFactory()
    factory.set_editor_property('ParentClass', unreal.load_class(None, parent))
    bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        Path(path).name, str(Path(path).parent).replace('\\', '/'),
        unreal.WidgetBlueprint if widget else unreal.Blueprint, factory)
    assert bp, path
    return bp


def apply():
    data = json.loads(SNAPSHOT.read_text(encoding='utf-8'))
    native = unreal.get_default_object(unreal.load_class(None, '/Script/TerGame.TerSuget'))
    # Do not save BP values while they still match old native defaults: delta
    # serialization could omit them and lose them on the next native rebuild.
    if native.get_editor_property('SugetMesh').get_skeletal_mesh_asset() or native.get_editor_property('StatePresentations'):
        raise RuntimeError('Updated native code must be built and loaded before applying the BP migration.')
    for path in data['controllers']:
        default(path).get_editor_property('SugetPingWidgetClass')
    for path in data['actors']:
        default(path).get_editor_property('ScanComponent').get_editor_property('MarkerWidgetClass')
    classes = {}
    for path, (parent, assets) in WIDGETS.items():
        bp = make_bp(path, parent, widget=True)
        cdo = unreal.get_default_object(bp.generated_class())
        for prop, target in assets.items():
            asset = unreal.load_asset(target)
            assert asset, target
            cdo.set_editor_property(prop, asset)
        save(path)
        classes[path] = bp.generated_class()
    for path, entry in data['actors'].items():
        backup(path)
        actor = default(path)
        for prop, target in entry['assets'].items():
            actor.set_editor_property(prop, unreal.load_asset(target) if target else None)
        presentations = {}
        for state, text in entry['presentations'].items():
            value = unreal.TerSugetPresentation()
            value.import_text(text)
            presentations[getattr(unreal.TerSugetPresentationState, state)] = value
        actor.set_editor_property('StatePresentations', presentations)
        actor.get_editor_property('SugetMesh').set_skeletal_mesh_asset(unreal.load_asset(entry['mesh']) if entry['mesh'] else None)
        actor.get_editor_property('PlaceholderMesh').set_static_mesh(unreal.load_asset(entry['placeholder']) if entry['placeholder'] else None)
        for name, assets in entry['components'].items():
            component = actor.get_editor_property(name)
            for prop, target in assets.items():
                component.set_editor_property(prop, unreal.load_asset(target) if target else None)
        actor.get_editor_property('ScanComponent').set_editor_property(
            'MarkerWidgetClass', classes['/Game/Ter/UI/Scan/WBP_SugetScanMarker'])
        assert checks(actor) == entry['checks'], 'Tuning changed: ' + path
        save(path)
    for path in data['controllers']:
        backup(path)
        default(path).set_editor_property('SugetPingWidgetClass', classes['/Game/Ter/UI/Companion/WBP_SugetPing'])
        save(path)
    component_path = '/TerSugetCustomization/BP_SugetCustomizationComponent'
    component = make_bp(component_path, '/Script/TerSugetCustomization.TerSugetCustomizationComponent')
    unreal.get_default_object(component.generated_class()).set_editor_property(
        'PaintWidgetClass', classes['/TerSugetCustomization/UI/WBP_SugetPaint'])
    save(component_path)
    feature_path = '/TerSugetCustomization/TerSugetCustomization'
    backup(feature_path)
    feature = unreal.load_asset(feature_path)
    changed = 0
    for action in feature.get_editor_property('Actions'):
        if action.get_class().get_name() != 'GameFeatureAction_AddComponents':
            continue
        rows = list(action.get_editor_property('ComponentList'))
        for row in rows:
            text = row.export_text()
            if ('/Script/TerSugetCustomization.TerSugetCustomizationComponent' in text
                    or component.generated_class().get_path_name() in text):
                row.set_editor_property('ComponentClass', component.generated_class())
                changed += 1
        action.set_editor_property('ComponentList', rows)
    if changed != 1:
        raise RuntimeError('Expected one native customization component registration.')
    save(feature_path)
    for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        for previous in data['instances']:
            if actor.get_path_name() == previous['path']:
                assert checks(actor) == previous['checks'], 'Placed instance tuning changed.'
    old_args = list(sys.argv)
    try:
        for experience in ('B_MainExperience', 'B_PrototypeExperience'):
            sys.argv = ['setup_suget_experience_preload.py', '--apply', '--experience', '/Game/Ter/Experiences/' + experience]
            runpy.run_path(str(PROJECT / 'Content/Python/setup_suget_experience_preload.py'), run_name='__main__')
    finally:
        sys.argv = old_args
    print('SUGET_BP_ASSET_MIGRATION_APPLIED')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--apply', action='store_true')
    args = parser.parse_args()
    apply() if args.apply else capture()
