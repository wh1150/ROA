# Suget BP assets and Experience preloading

Suget content references are configured in BP defaults. Runtime constructors no
longer assign meshes, animation assets, materials, fonts, or the StateTree path.
Widget creation uses the configured widget BP class; there is no native widget
class fallback. StateTree and marker-font properties are hard object references.

## BP configuration

| BP | Editable resources |
|---|---|
| `BP_Suget`, `BP_SugetBot` | `SugetMesh` / `PlaceholderMesh` component assets, decals, animation state presentations, hit/idle animations, note material |
| Suget BP / `ScanComponent` | Scan materials, orbit/panel meshes, `MarkerWidgetClass` |
| Suget BP / `PaintComponent` | Body, visor and original visor materials |
| Suget BP / `BehaviorStateTree` | `BehaviorDefinition` |
| `PC_Character` | `SugetPingWidgetClass` |
| `WBP_SugetPing` | Command-wheel blur material |
| `WBP_SugetScanMarker` | Outline material and marker font |
| `WBP_SugetPaint` | Body/visor preview meshes |
| `BP_SugetCustomizationComponent` | `PaintWidgetClass`; registered by the existing Game Feature Add Components action |

Component properties are edited on the owning Suget BP's component templates.
Existing face libraries, face materials and curves already use BP-editable
references and retain that configuration.

## Experience action categories

`B_MainExperience` and `B_PrototypeExperience` each have one `Preload Suget Assets`
action. Under `Suget`, the action exposes these independent property categories:

| Category | Resources | Current count |
|---|---|---:|
| Body | Suget classes, body meshes, animations, textures/materials | 35 |
| Face | Face libraries, face animation, visor and emotion resources | 10 |
| Behavior | StateTree | 1 |
| Scan | Scan materials/meshes and marker widget | 7 |
| Ping UI | Ping widget and blur material | 2 |
| Customization | Base-game paint materials/textures | 4 |
| Shared | Engine resources, compression settings, shared fonts | 21 |

The action merges these lists without duplicate requests, retains a streaming
handle per world, and completes the existing Experience activation barrier only
when every requested asset resolves. Missing resources log `SUGET PRELOAD` and
keep the Experience from becoming ready. Client/Server bundle data also supports
travel preloading; dedicated servers skip the visual feature groups.

Optional Game Feature content stays owned by `TerSugetCustomization`. Its Client
bundle references `BP_SugetCustomizationComponent`, whose hard references load
`WBP_SugetPaint` and the preview meshes. Project Experience assets do not reference
Game Feature assets directly, satisfying the project's asset-reference rules.
Main enables this feature; Prototype retains its existing feature list.

## Maintenance scripts

- `setup_suget_experience_preload.py`: discover saved BP hard dependencies, assign
  each to a feature category, then update an Experience with `--apply`. Defaults
  to Main; use `--experience /Game/Ter/Experiences/B_PrototypeExperience` for Prototype.
  It rescans newly saved BP files before reading dependency data.
- `verify_suget_bp_assets.py`: read-only comparison of BP assets, full presentation
  structs, collision/transform checks, widget classes, Game Feature registration,
  grouped preload lists and empty native asset defaults. Works in a fresh process.
- `migrate_suget_assets_to_bp.py --apply`: one-time migration from the captured
  `SugetAssetDefaults.json`, creates/configures the widget/component BPs and
  refreshes both Experiences. The updated native module must be loaded first.
  Before saving, existing assets are backed up under `Saved/SugetBPAssetMigration`.

Example in the Unreal Python console:

```python
import runpy, sys, unreal
sys.argv = ['setup_suget_experience_preload.py', '--apply']
runpy.run_path(unreal.Paths.project_dir() + 'Content/Python/setup_suget_experience_preload.py', run_name='__main__')
```

Reports are written under `Saved/SugetExperiencePreload*.json` and
`Saved/SugetBPAssetVerification.json`. Changing an existing BP hard reference also
changes its transitive loading dependencies; regenerate the grouped lists when
adding/removing resources to keep them accurate and remove obsolete entries.

Prototype target actors and editor-only authoring tools retain their existing
setup. Paint save-game pixels, dynamic textures, render targets and MIDs remain
runtime data rather than preloaded content assets.

## Verification completed on 2026-10-16

- `TerGameEditor Win64 Development` native build succeeded.
- Seven changed/new BPs compiled and saved; ten target assets passed validation.
- Fresh-process checks matched the captured assets, full presentations, collision
  sizing and mesh transforms, and verified empty native asset defaults.
- All 23 related automation tests passed: 12 ping/StateTree, 8 face,
  2 paint (including actual-mesh/GPU projection), and the Game Feature definition.
- Main and Prototype both reached `Loaded` in gameplay-map PIE after 80 resources
  were ready. Main injected the BP customization provider and opened the BP paint
  widget. Scan and keyboard-triggered ping instantiated their configured BPs.
  Prototype did not inject the optional customization provider.
- PIE was stopped, the original developer override restored, and the original
  Main Menu editor map reopened. No map assets were saved by this workflow.
- Packaged and dedicated-server runtime execution were not tested.

Build/runtime logs and the summary are under `Saved/Logs/SugetBP*` and
`Saved/SugetBPVerificationSummary.json`.
