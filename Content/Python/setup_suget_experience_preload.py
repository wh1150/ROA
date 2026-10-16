"""Discover Suget resources; --apply attaches the action to --experience (Main by default).

Run after the new native action is available. Default mode only writes a report.
Never compiles Blueprints or changes Suget defaults, components, or placed actors.
"""
import argparse
import json
from pathlib import Path
import shutil

import unreal


PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
EXPERIENCE = '/Game/Ter/Experiences/B_MainExperience'
REPORT = PROJECT / 'Saved' / 'SugetExperiencePreload.json'
ROOTS = (
    '/Game/Ter/Companion/BP_Suget',
    '/Game/Ter/Character/Suget/BP_SugetBot',
    '/Game/Ter/UI/Companion/WBP_SugetPing',
    '/Game/Ter/UI/Scan/WBP_SugetScanMarker',
)
GROUPS = ('BodyAssets', 'FaceAssets', 'BehaviorAssets', 'ScanAssets',
          'PingAssets', 'CustomizationAssets', 'SharedAssets')


def group_for(path):
    if path.startswith('/TerSugetCustomization/') or '/Customization/' in path:
        return 'CustomizationAssets'
    if '/StateTree/' in path:
        return 'BehaviorAssets'
    if '/Companion/Scan/' in path or '/UI/Scan/' in path or '/Face/Scan/' in path:
        return 'ScanAssets'
    if '/UI/Companion/' in path or 'M_SugetWheel' in path:
        return 'PingAssets'
    if '/Face/' in path or 'SugetBotGlassVisor' in path or 'M_SugetBotVisor' in path or '/Suget/Effects/' in path:
        return 'FaceAssets'
    if '/EmoRobot02/' in path or '/Character/Suget/' in path or '/Companion/BP_Suget' in path:
        return 'BodyAssets'
    return 'SharedAssets'


def discover():
    """Saved BP references and their runtime hard dependencies; plugins own their assets."""
    paths = set(ROOTS)
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    registry.wait_for_completion()
    # The migration may have saved these BPs earlier in the same editor frame.
    registry.scan_modified_asset_files([
        str(PROJECT / 'Content' / (path.removeprefix('/Game/') + '.uasset')) for path in ROOTS
    ])
    options = unreal.AssetRegistryDependencyOptions(
        include_soft_package_references=False,
        include_hard_package_references=True,
        include_game_package_references=True,
        include_editor_only_package_references=False,
        include_searchable_names=False,
        include_soft_management_references=False,
        include_hard_management_references=False,
    )
    packages = [path.split('.')[0] for path in paths]
    visited = set()
    while packages:
        package = packages.pop()
        if package in visited or package.startswith('/Script/'):
            continue
        visited.add(package)
        for asset_data in registry.get_assets_by_package_name(package):
            paths.add(str(asset_data.package_name) + '.' + str(asset_data.asset_name))
        packages.extend(str(dep) for dep in (registry.get_dependencies(package, options) or []))

    # Resolve redirects and use generated classes for BP resources in cooked games.
    resolved = {}
    missing = []
    for path in sorted(paths):
        asset = unreal.load_asset(path)
        if not asset:
            missing.append(path)
            continue
        if isinstance(asset, unreal.Blueprint):
            asset = asset.generated_class()
        if not asset:
            missing.append(path)
            continue
        resolved[asset.get_path_name()] = asset
    return resolved, missing


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--apply', action='store_true')
    parser.add_argument('--experience', default=EXPERIENCE)
    args = parser.parse_args()
    blueprint = unreal.load_asset(args.experience)
    if not blueprint:
        raise RuntimeError('Experience does not exist: ' + args.experience)
    default = unreal.get_default_object(blueprint.generated_class())
    features = list(default.get_editor_property('game_features_to_enable'))
    for action_set in default.get_editor_property('action_sets'):
        features.extend(action_set.get_editor_property('game_features_to_enable'))
    resolved, missing = discover()
    report_path = REPORT if args.experience == EXPERIENCE else REPORT.with_name(
        'SugetExperiencePreload-' + blueprint.get_name() + '.json')
    report = {
        'experience': args.experience,
        'assets': sorted(resolved),
        'count': len(resolved),
        'missing': missing,
        'game_features': features,
        'applied': False,
    }
    report['groups'] = {group: [path for path in sorted(resolved) if group_for(path) == group]
                        for group in GROUPS}
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    if missing:
        raise RuntimeError('Missing Suget resources; nothing saved: ' + ', '.join(missing))
    if not args.apply:
        print('SUGET_PRELOAD_DRY_RUN', len(resolved), str(report_path))
        return

    action_class = unreal.load_class(None, '/Script/TerGame.TerGameFeatureAction_PreloadSugetAssets')
    if not action_class:
        raise RuntimeError('New native preload action is not available. Load the updated TerGame module first.')
    actions = list(default.get_editor_property('actions'))
    matches = [action for action in actions if action.get_class() == action_class]
    if len(matches) > 1:
        raise RuntimeError('Duplicate Suget preload actions; refusing to change the Experience.')
    backup = PROJECT / 'Saved' / 'SugetExperiencePreload' / (blueprint.get_name() + '.before-preload.uasset')
    backup.parent.mkdir(parents=True, exist_ok=True)
    if not backup.exists():
        shutil.copy2(PROJECT / 'Content' / (args.experience.removeprefix('/Game/') + '.uasset'), backup)
    action = matches[0] if matches else unreal.new_object(action_class, outer=default)
    for group, paths in report['groups'].items():
        action.set_editor_property(group, [resolved[path] for path in paths])
    if not matches:
        actions.append(action)
    default.set_editor_property('actions', actions)
    # UPrimaryDataAsset::PreSave refreshes the Experience's Client/Server bundles.
    if not unreal.EditorAssetLibrary.save_loaded_asset(blueprint, only_if_is_dirty=False):
        raise RuntimeError('Could not save ' + args.experience)
    saved_paths = sorted(asset.get_path_name() for group in GROUPS
                         for asset in action.get_editor_property(group))
    if saved_paths != sorted(resolved):
        raise RuntimeError('Saved preload list differs from discovery report.')
    report['applied'] = True
    report_path.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print('SUGET_PRELOAD_APPLIED', len(resolved),
          {group: len(paths) for group, paths in report['groups'].items()}, str(report_path))


if __name__ == '__main__':
    main()
