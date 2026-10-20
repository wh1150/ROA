# Shield artist controls

**Superseded: the active setup is now documented in AUTHORED_RUNTIME.md.**
MI_TerShield_Reference now uses M_TerShield_AuthoredRuntime and the original
272-panel geometry/UV/normals. The historical values and masks below are not
the active setup. Do not rerun historical migration scripts.

## Runtime assets

Player ShieldVFXComponent -> NS_TerShield_Reaction -> User.ShieldMaterial = MI_TerShield_Reference -> M_TerShield_Reference. Mesh: SM_TerShield_Reactive (642 cells). SM_TerShield_ReferencePreview is the same geometry/UV/color data scaled to the current 130 cm radius for the MI editor.

M_TerShield / MI_TerShield / SM_TerShield remain user-authored source assets. The user's latest source material adds Color_HitLine (97 nodes); its graph snapshot is in Saved/VFXBackups/PlayerShieldAuthoredShockwave_20261020/UpdatedOriginalGraph.json. That latest user edit is preserved, rather than restored to an older 92-node version.

## Color roles — edit MI_TerShield_Reference / FX

| Parameter | Role | Current preset (linear HDR RGB) |
|---|---|---|
| Color_Shield | Translucent hexagonal faces | (0.2, 0.5, 1) |
| Color_Line | Original moving gradient along gap lines | (0, 8, 2), green |
| Color_HitLine | Narrow green reaction adjacent to red, using authored vertex R | (0.03, 0.8, 0.1), green |
| Color_Hit | Expanding thin impact shockwave | (18, 0.5, 0.2), red |
| Color_LineMask | Creation/restore boundary | (4, 18, 30), cyan |

ExposureScale (0.12) multiplies total emissive brightness. SurfaceOpacity (0.25) controls source surface opacity. Constant minimum seam glow/opacity nodes and parameters were removed: they made the whole patch look like a static wire grid. Color_Shield is now (0.12, 0.25, 0.4).

## Authored hit flow

The user's original Clamp_0 / Clamp_1 -> Subtract_0 -> Power_2 -> Multiply_11 -> Multiply_12 boundary now renders the impact shockwave, rather than a second cosine-based visual ring. On hit, its coordinate adapter uses distance from the individual impact while retaining the original flow distortion. DynamicParameter R sweeps the original boundary outward. Restore uses the authored UV V coordinate, reversed only for bottom-to-top creation, then holds the completed formation before fading. Original Time_0 once again drives the panners.

Color_HitLine uses the source's vertex R coverage (white faces plus red bevel), reconstructed from UV3.y because Niagara can substitute particle color for VertexColor. It no longer uses the incorrect 1-G gap-only mask. Green color/opacity extracts a narrow crest from the original cosine signal; deformation retains the original waveform. Its phase follows the radial boundary sweep, adjusted against observed sphere-mask falloff. The source hit-opacity addition is restored with the same green crest, avoiding a filled green disk.

| Hit control | Purpose | Default |
|---|---|---|
| Hit_Radius | Local impact range, cm | 82 |
| ImpactDuration | Reaction duration, seconds | 0.55 |
| Hit_FlowStart / Hit_FlowEnd | Original Dynamic R sweep endpoints | 1.05 / -1.1 |
| Hit_FlowTravelEnd | Normalized time at which the wave reaches the edge | 0.82 |
| Hit_FlowSharpness | Original Power_2 exponent on impact; higher is thinner | 18 |
| Hit_FlowBrightness | Shockwave brightness without changing its width/WPO | 8 |
| Hit_FlowDistortion | Original flowing distortion applied to the wave | 0.6 |
| Hit_FaceMotion / Hit_LineMotion | Relative face/gap deformation amounts | 0.15 / 0.6 |
| Hit_Alpha / Hit_WPO | Original cosine hit amplitude / displacement | 0.5 / 10 |

The obsolete added Hit_LineSharpness / cosine visual-ring control was removed. Power_2 still uses the original exponent 5 on restore.

## Original mesh UV basis

SM_TerShield has one UV channel. White faces occupy tiny compressed UV islands; red/black bevel and gap regions use an expanded chart. The 642-cell copy transfers the authored outer chart by radial barycentric interpolation and compresses face UVs using the measured source face/border ratio 0.01412. It does not use a generic spherical unwrap; it is not a byte-identical UV copy because the topology differs. See authored_uv_transfer.json. Geometry/UVs were not changed during this shockwave revision.

UV1/UV2 carry fragment pivots/random seed. UV3.x=R-G, UV3.y=R; therefore G=UV3.y-UV3.x. This preserves original white-face/red-bevel/black-gap classification for Niagara. The original OneMinus(R) still supplies the basic gap flow.

Niagara DynamicMaterialParameters index 0 and material preview defaults match: R=-1, G=0.35, B=4.5, A=1. Respectively these are formation offset baseline, UV-flow distortion, formation displacement and flow speed.

## Preview and ownership

MI ShieldMode=0 and ShieldAge=0.2 preview a hit. Sweep ShieldAge from 0 to 0.55 for impact; set ShieldMode=2 and sweep 0 to 1.1 for restore. ShieldHitDirection selects the impact side. Actual gameplay MIDs override mode/age/center/direction, so these preview defaults do not show an idle shield.

Use refresh_material_preview.py after changing ShieldRadius to refresh only the editor preview mesh. Do not rerun historical graph migration scripts. Preview lighting/exposure differs from the test map, even though material and mesh data match.

C++ writes only ShieldCenter, ShieldHitDirection, ShieldAge and ShieldMode; it reads the MI radius/durations for transforms and cleanup. It sets no colors. The player-owned component and damage/break/full-recharge bindings remain unchanged.

## Verification / recovery

- Latest source M_TerShield and MI_TerShield hashes match UpdatedOriginalHashes.json captured after the user's Color_HitLine edit.
- Standalone PIE in Matrix_XI_Demo_P_Baked_VFXTest: GameplayTransitions passed 1/1, zero errors/warnings.
- Subtle-flow revision: inspected impact at .14/.20/.25 seconds and restore at .32 seconds. No constant cyan wire grid remains. Red and adjacent green are visible; this is not a claim of a frame-identical reference match. Changing the preview MID to break mode at .35 seconds did not show visible fragments in that frozen frame; break transition automation passed, but that frame does not validate fragment appearance.
- No C++ changes in this revision. No test-map edits saved; existing unsaved map state was preserved. Multiplayer visuals were not tested.
- Pre-change runtime backup for subtle-flow revision: Saved/VFXBackups/PlayerShieldSubtleFlow_20261020. Original M/MI disk hashes verified unchanged.
