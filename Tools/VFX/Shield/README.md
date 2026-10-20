# Player reactive shield

**Current setup:** originals are restored. Runtime uses **M_TerShield_Reference / MI_TerShield_Reference**, copied from the restored original surface/formation graph. See [ARTIST_CONTROLS.md](ARTIST_CONTROLS.md) for current wiring, all authoring controls and rollback. C++ writes only position, age and event state. The sections below document earlier revisions and are superseded where they describe the Reactive material or component-side art settings.

Original `M_TerShield`, `MI_TerShield`, `MPC_Shield` and `SM_TerShield` remain unchanged.

Runtime assets:
- `SM_TerShield_Reactive`: centered, radius-one copy, original UV0/colors/normals preserved. UV1 stores each panel's center XY, UV2 its center Z and stable random seed. 272 panels, including 12 pentagons. Full-precision UVs retain pivot accuracy.
- `M_TerShield_Reactive`: retains original texture-flow/color graph; adds per-instance hit mask, brief inward/outward ripple, localized rotating/falling panels, and a whole-shell bottom-up restoration. Uses per-instance MID parameters instead of the source's global MPC for visibility/fragment movement.
- `NS_TerShield_Reaction`: CPU mesh emitter, one shell particle, no continuous emission. Material user binding `User.ShieldMaterial`. One sphere draw per active reaction, capped at six concurrent instances by the component.

`UTerPlayerShieldVFXComponent` is a native default subobject on `ATerCharacter`. Initialized after the damage receiver. Actual resolved `RegenerativeArmorDamage > 0` causes impact or break according to remaining armor; dodges, perfect guards and armorless health hits do not trigger it. On zero-to-full armor recovery, restore plays once. Initial full armor and ordinary partial-to-full recovery do not trigger restoration. Combat damage, guard rules and recovery timings are unchanged.

Component settings in the player's **ShieldVFXComponent / Shield VFX**: radius (cm), center offset, impact/break patch radius, event durations, tint and intensity. Defaults: radius 130cm, impact 0.55s, break 1.05s, restore 1.1s. The patch radius is a chord distance on a unit sphere, bounded at 1 (at most a 60-degree cap).

The spheres remain world-aligned, following player translation during impact/restore. Break fragments stay at the original impact world center while falling; panels move rigidly through WPO around their stored pivots. This is visual-only fragmentation: no rigid-body collision or persistent debris.

## Backups / recovery

Latest user-authored baseline: `Saved/VFXBackups/PlayerShield_20261020_AfterMaterialEdit` (Source tree, original Shield directory, SHA256 manifest). Earlier pre-pause baseline remains in `PlayerShield_20261020_Baseline`.

To undo only this feature: close UE, restore **only** `Source/TerGame/Character/TerCharacter.h/.cpp` from the latest baseline; remove new `Source/TerGame/VFX/TerPlayerShieldVFXComponent.h/.cpp` and `Source/TerGame/Private/Tests/TerPlayerShieldVFXTests.cpp`; move the new `SM_TerShield_Reactive`, `M_TerShield_Reactive`, `NS_TerShield_Reaction` and `Emitters/NE_TerShieldShell` out of Content into a backup location; rebuild and reopen. Do not restore the whole Source tree over later unrelated changes. Original material/mesh require no restoration because they were not edited. Keep `Tools/VFX/Shield` with the archived assets if desired.

## Authoring evidence

`analyze_mesh.py` exports source triangles/UVs/normals/colors. `prepare_tiles.py` constructs normalized buffers offline. `build_assets.py` builds copies in UE. `reaction_mask.hlsl` and `tile_motion.hlsl` are the added material code. `geometry_report.json` records measured source bounds and encoding.

Reference: https://www.youtube.com/watch?v=HwxuTd9nKCE&t=1960s (Rinban Shield Line 02). Viewed authorized video segment describing mesh emitter, dynamic parameters, and creation/destruction animation. Adapted from legacy Cascade to Niagara and actual gameplay events.

## Verification

- Tested in `Matrix_XI_Demo_P_Baked_VFXTest` without saving any map edits.
- `Ter.VFX.PlayerShield.GameplayTransitions`: passed in standalone PIE using the actual combat dispatcher/GAS damage bridge; verifies shielded hit, depletion, armorless hit, partial/full/duplicate recovery, ordinary top-up, overlapping hit cap, destruction and idle tick shutdown.
- Niagara: all four scripts NCS_UpToDate, no compile errors/warnings. Material and runtime mesh validated by actual PIE rendering of a localized cap, separated tumbling panels, and whole-sphere restoration.
- Original mesh/material/MI/MPC SHA256 matches the after-material-edit baseline.
- Single-player/standalone verified. Network replication of visual events is not implemented; the existing receiver emits its combat delegate on authority.

## Authored hit ripple correction (2026-10-20)

Runtime hit now uses the original SphereMask -> Cosine -> Hit_Alpha branch for an outward-travelling colored mask and signed Hit_WPO deformation. Hit position comes from each MID's center/direction/radius, so simultaneous hits do not share the original global MPC position. The original red Color_Hit is retained. A continuous spherical normal avoids cracks caused by the source's tangential bevel normals; WPO scales with shield radius. Break/restore masking and rigid fragment movement remain unchanged.

`connect_authored_hit.py` is a one-time migration for the previous runtime material, not a repeatedly runnable builder. The runtime material is already migrated and saved. Earlier runtime material/tools are backed up in `Saved/VFXBackups/PlayerShieldHitRipple_20261020`. Restore only its `M_TerShield_Reactive.uasset` with UE closed to undo this correction.

Verified actual PIE frames at 0.16s and 0.30s: the filled impact becomes an expanding ring and the surface displaces without bevel separation. GameplayTransitions passed again (1/1, no errors/warnings). No C++ or original authoring assets changed for this correction.

## Thin crest / dense panels revision (2026-10-20)

The runtime mesh now has 642 dual-icosphere panels (630 hexagons, 12 pentagons), replacing 272 panels at the same radius. Cell width is approximately 65% of before. `prepare_dense_tiles.py` builds 19,200 triangles with per-panel source UV shapes remapped into UV0, pivot/seed data in UV1/2, and explicit border weights in UV3. The source mesh remains unchanged. `dense_geometry_report.json` records the new counts. The denser mesh increases vertex work; draw count and the six-reaction concurrency cap are unchanged. GPU frame time was not profiled.

The original cosine crest is raised to the sixth power **before** applying spatial attenuation and the hit envelope, narrowing its visible red band without narrowing the WPO deformation. UV3 drives crisp panel borders independently of Niagara's vertex-color handling. Verified impact ring, individually rotating/falling panels and full-shell restoration in test PIE. Runtime material and mesh saved; no map/C++ edits. Pre-change copies are in `Saved/VFXBackups/PlayerShieldThinDense_20261020`.

`apply_thin_dense.py` is the one-time revision script for the already-migrated material. Do not run the earlier `connect_authored_hit.py` again over this version.

