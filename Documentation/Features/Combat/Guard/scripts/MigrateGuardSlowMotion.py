"""Run in the Unreal Editor after compiling the guard slow-motion data changes."""

import unreal


guard = unreal.load_asset('/Game/Ter/Item/GuardMotion/DA_GuardMotion_Katana')
source_path = '/Game/Ter/Player/Curvs/Curv_PerfectGuard_TimeDelay'
light_path = '/Game/Ter/Player/Curvs/Curv_LightPerfectGuard_TimeDelay'

# Check the new fields before changing any assets.
for field in (
    'perfect_guard_slow_motion_duration',
    'perfect_guard_slow_motion_curve',
    'light_perfect_guard_slow_motion_duration',
    'light_perfect_guard_slow_motion_curve',
):
    guard.get_editor_property(field)

source_curve = unreal.load_asset(source_path)
if not source_curve:
    raise RuntimeError('The original Perfect Guard curve is missing.')

if unreal.EditorAssetLibrary.does_asset_exist(light_path):
    light_curve = unreal.load_asset(light_path)
else:
    light_curve = unreal.EditorAssetLibrary.duplicate_asset(source_path, light_path)
if not isinstance(light_curve, unreal.CurveFloat):
    raise RuntimeError('The Light Perfect Guard curve could not be prepared.')

for prefix, asset in (('perfect_guard', source_curve), ('light_perfect_guard', light_curve)):
    curve = unreal.RuntimeFloatCurve()
    curve.set_editor_property('external_curve', asset)
    guard.set_editor_property(prefix + '_slow_motion_curve', curve)
    # Captured from BP_PlayerCharacter_SchoolGirl's CombatComponent before migration.
    guard.set_editor_property(prefix + '_slow_motion_duration', 0.3)

if not unreal.EditorAssetLibrary.save_loaded_asset(light_curve):
    raise RuntimeError('Could not save the Light Perfect Guard curve.')
if not unreal.EditorAssetLibrary.save_loaded_asset(guard):
    raise RuntimeError('Could not save the guard data asset.')
print('Migrated Perfect Guard slow motion to DA_GuardMotion_Katana; both durations are 0.3 seconds.')
