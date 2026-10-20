# Current shield binding (2026-10-20)

Latest hit-only face transparency / expanding contact patch (23:09):

- Current on-disk material was 117 expressions before this revision (some
  historical notes below describe other revisions). It is now 123 expressions.
  Existing UV/noise/color/WPO logic is retained; the native sphere-mask radius
  and final output gates now accept hit-only Niagara controls.
- NS_TerShield_NativeHit -> Particle Update -> DynamicMaterialParameters:
  Index 1 Param 2 (material DynamicParameter index1.G / HitSpread) is a
  FloatFromCurve over normalized particle age: (0,.7), (.3,1), (.8,1.5), (1,1.65).
  It scales both MI Hit_VisibilityRadius and the original Hit_Radius.
  Index 1 Param 3 (index1.B / HitFaceOpacity) is .3: lower means more transparent
  faces. The original vertex R selects faces; seam multiplier remains 1.
- Existing Color Scale Alpha curve remains 1 -> 0. Original signed WPO is
  retained. The new controls return neutral 1 when ShieldMode is not Impact.
  MI values/colors, restore/break Niagara/assets, mesh and C++ were not changed.
- After editing the owned spread curve, its LUT was refreshed through the
  existing null CurveAsset property notification. Readback: .7 -> 1.65;
  renderer MaterialParamValidMask=255 and index1 binding exists on source.
- Validation: NativeHit all four scripts compile; material graph validates
  with 123/123 reachable nodes and no issues. VFXTest fixed-age scene captures
  did not show distinguishable Niagara frames, so animation appearance has
  NOT been visually confirmed. Test PIE was stopped afterward.
- Backup: Saved/VFXBackups/PlayerShieldHitSpread_20261020_225531/Shield.
  Hash comparison found only M_TerShield and NS_TerShield_NativeHit changed.

Latest transparency / signed-color correction:

- This is the actual original M_TerShield and MI_TerShield, but the material is
  extended, not byte-identical to the user's initial graph. It retains the 98
  original expression objects and currently has 119 expressions: 20 previously
  added event/visibility/refraction controls plus one new Max for hit color.
- Original hit displacement stays signed (-.25 to .75 before amplitude/mask).
  Max(Multiply_18,0) now feeds Multiply_23 and Multiply_24 ONLY. This prevents
  negative blue emission from producing a complementary yellow artifact while
  leaving displacement unchanged.
- Existing MI controls: Color_Shield_Particle=0 selects MI Color_Shield instead
  of white particle RGB; Color_Shield=(.015,.04,.12),
  Fresenel_Brightness=.12, Ref=.025. The original face opacity/refraction math
  remains in use. Color_LineMask=(1.5,.75,3), same hue at lower HDR intensity;
  Color_Line, Color_Hit and Color_HitLine were not changed this revision.
- Original panners have positive V speed and source V grows downwards. Niagara
  Index0.A=1.6 (formerly 1) increases their upward texture motion for both hit
  and restore. R/G/B remain their preceding settings. Index1.R still reveals
  restoration; the UV height normalization now correctly uses UV.y because
  TextureCoordinate_3 itself has V tiling 1 (the old .5 factor was incorrect).
- No C++ or break assets changed this revision. Both Niagara systems compiled
  without errors. Paused VFXTest captures inspected:
  ShieldNonnegativeImpact.png (blue impact, no yellow lobe) and
  ShieldTransparentRestoreFinal.png (transparent faces, cyan seams, purple
  fragmented lower edge). These frames do not measure animation speed.
- Backup: Saved/VFXBackups/PlayerShieldTransparent_20261020.

Earlier integration history follows.

Latest impact/restore integration (supersedes the history below):

- Impact: NS_TerShield_NativeHit -> original MI_TerShield / M_TerShield.
- Restore: NS_TerShield_Restore -> the SAME original MI_TerShield / M_TerShield.
- Break: NS_TerShield_Reaction -> existing MI_TerShield_Reference /
  M_TerShield_AuthoredRuntime, unchanged during this integration.
- Both original-MI systems use SM_TerShield_Dense at zero mesh rotation. Source
  UV V is approximately 0 at the top and 1 at the bottom. The source's fragmented
  lower edge stays below the character. Original flow R is held at -1.
- Restore reveals bottom-to-top independently through Niagara Index1.R:
  -.06 to 1.06 by normalized age .65, then hold. Its particle lifetime is 1.1s.
  Original UV flow, lower-edge displacement and colors remain active.
- Invisible surfaces now output neutral IOR=1 and WPO=0 as well as zero
  emissive/opacity. This fixes the full-sphere distortion remaining outside a hit.
- C++ provides hit position (updated as the shell follows the player), Hit_Time,
  ShieldMode and ShieldAge. It selects RestoreSystem separately from Break.
- MI controls: Hit_VisibilityRadius, Hit_VisibilityHardness, ShieldRadius,
  RestoreDuration=1.1s and Restore_HideStart=.8. Keep Niagara restore lifetime in
  sync if changing RestoreDuration. Colors retain their existing named controls.

Full TerGameEditor build passed, GameplayTransitions passed 1/1, restore Niagara
compiled without errors. Impact was compared with a no-VFX image in the same
paused scene. Final restoration frames .30/.75 seconds were inspected: the lower
section appears first, then the sphere completes with the fragmented edge below.
Captures: Saved/Screenshots/ShieldUnifiedImpact.png,
ShieldUnifiedBaseline.png, ShieldFinalRestore030.png, ShieldFinalRestore075.png.
Backup: Saved/VFXBackups/PlayerShieldRestoreUnified_20261020_1900.

The paragraphs below are historical notes.

Latest local/dense revision: impact still uses the original M/MI. Eight final
visibility expressions were added without changing any of the original 98
nodes' internal connections. MI controls: Hit_LocalVisibility=1,
Hit_VisibilityRadius=75 cm, Hit_VisibilityHardness=0.65. The mask uses undeformed
world position and the existing MPC contact position, so UV distortion/WPO
does not reveal the opposite hemisphere. These controls only exist on the
original impact material; break/restore retain their own existing masks.

Both Niagara systems now render SM_TerShield_Dense: 642 panels (630 hexagons
and 12 pentagons), 19,200 triangles. Original SM_TerShield is unchanged (hash
checked). UV0 retains the original border chart distribution and measured
face-island compression (0.01412), transferred to the new vertices. It is not
an identical vertex-for-vertex UV array because topology has changed. UV1/2
encode panel pivots for existing break motion. Face/bevel/gap normals are
transported from the source by region, rather than all replaced by radial
normals. At the same radius cells are approximately 35% narrower.

Native-hit DynamicParameter B is now 6 to avoid excessive deformation of the
smaller cells; R=-1, G=1, A=1. Colors were not changed. C++ was not modified.

Local/dense backup: Saved/VFXBackups/PlayerShieldLocalDense_20261020_1846.
Validation: both systems compile, GameplayTransitions passed 1/1, dense mesh
readback reports 642 panel pivots, opposite-hemisphere mask is zero at all
28,386 sampled vertices. Front/back paused PIE captures were inspected.
Latest capture: Saved/Screenshots/ShieldLocalDenseFinal.png.

The paragraphs below document the preceding original-binding cleanup.

This supersedes the older ribbon experiments in NATIVE_MPC_HIT.md and
ARTIST_CONTROLS.md. The user clarified that the reference ribbon belongs to a
different effect. Do not run the historical material migration scripts.

Impact: player ShieldVFXComponent -> NS_TerShield_NativeHit ->
User.ShieldMaterial = MI_TerShield -> M_TerShield. Mesh = SM_TerShield,
with its original UV0, normals and vertex colors. Renderer normalization and
pivot centering do not alter the mesh asset.

The original material's 98 expressions and connections were preserved. Only
the Niagara mesh usage flag was enabled. MI_TerShield keeps the user's color
overrides; Hit_Alpha is now 0.05 instead of the inherited zero, allowing the
authored hit response to render. ParticleColor.A fades each event.

| Original MI parameter | Authored role |
| --- | --- |
| Color_Hit | Local hit field driven by MPC_Shield.ShieldPos |
| Color_HitLine | Hit color on the inverted vertex R seam mask |
| Color_Line | Base textured seam color |
| Color_LineMask | Flowing UV/formation mask color |

No color wires were swapped. C++ writes contact position to MPC_Shield and
advances Hit_Time; it does not set the colors. Niagara DynamicMaterialParameters
Index 0 is (-1, 1, 15, 1), the original defaults. Its R curve is constant -1;
the former .95-to-.25 sweep and hit-direction UV-pole rotation were removed.
Legacy Index 1 is unused by the original material; do not remove its shared
graph nodes through the bridge's remove_dynamic_input handler.

Break/restore still use NS_TerShield_Reaction -> MI_TerShield_Reference ->
M_TerShield_AuthoredRuntime with SM_TerShield_Reactive. These are active, not
cleanup candidates. Their appearance/settings remain separate MI controls.

Removed unused assets (Materials/): MI_TerShield_NativeHit,
M_TerShield_NativeHit, M_TerShield_Reactive, M_TerShield_Reference.
Both Niagara systems and NE_TerShieldShell remain in use and were retained.

Backup: Saved/VFXBackups/PlayerShieldCleanup_20261020_183022 contains the
pre-change Shield assets and C++ component files.

Validation: Live Coding succeeded, all four native-hit Niagara scripts compiled
without errors, GameplayTransitions passed 1/1. Runtime inspection confirmed
MID parent MI_TerShield and original mesh; MPC world-contact error was 0.0016 cm.
Saved/Screenshots/ShieldOriginalCleanup.png is a paused impact preview in the
VFXTest PIE world. This is not a claim of visual identity to the tutorial.
