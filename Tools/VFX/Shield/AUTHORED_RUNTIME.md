# Active shield: authored source revision

**Impact is superseded by [NATIVE_MPC_HIT.md](NATIVE_MPC_HIT.md).** It now uses
the unchanged 98-expression original graph, original mesh and MPC_Shield;
the authored adapters below remain only on the previous break/restore path.

Latest Niagara-driven revision: use_niagara_source_hit.py and
finish_niagara_source_hit.py supersede the initial presentation preset below.
Impact now bypasses added scope/emissive/opacity gains and directly uses the
source Add_11 / Multiply_7 outputs. Original SphereMask/Hit_Alpha provides local
visibility while Dynamic index 0 R=1.2 keeps the creation branch closed.

Dynamic index 1 R is FloatFromCurve (stock descending linear curve) scaled by 2;
particle Lifetime=2 seconds. The shader converts 2-R back to particle age, so
Hit_Time/Hit_Alpha and event timing are actually driven by Niagara, not solely
by the C++ ShieldAge MID override. Index 1 uses enum NewEnumerator1, not the
invalid numeric string "1". Compilation passed after correcting that enum.

The actual untouched SM_TerShield + MI_TerShield were also rendered on a
transient PIE StaticMeshComponent for comparison. It was removed with PIE,
without saving the test map. Native output brightness, creation gating and
incorrectly reversed color roles explained the earlier differences.

Final impact controls: Color_Hit=(1,.015,.005) is the red continuous hit field;
Color_HitLine=(.01,4,.6) is the green inverted-R seam reaction. Hit_WPO=10,
Hit_Radius=50 cm, Hit_Hardness=.65. Color_Line=(.1,1,.5), Color_LineMask=(0,2,4),
Color_Shield=(.05,.1,.2). The source node math is not replaced by ring shaping.
ExposureScale=.035 and SurfaceOpacity=.4 now affect only non-impact events.

Niagara editor-only OwnerTransform scale=130 matches the runtime shell size;
PlaybackRangeMax=1.2 makes replay review practical. These are editor preview
settings, not another runtime particle scale.

Verification: 98 source nodes/7 expected source-input adapters still verified;
UV0, normals and colors still match source exactly. Niagara compilation passed,
and GameplayTransitions passed 1/1 with no errors/warnings. Actual particle
simulation frames at .20/.40/.64 seconds showed expansion and disappearance;
final-color frame .24 is ShieldHit_Final.png in the new backup folder.
Break .20 and restore .36 were also inspected with the particle clock.
This is a sampled in-engine comparison, not proof of pixel-identical reference
video reproduction. C++ and original M/MI/SM files remain unchanged.
Pre-change backup: Saved/VFXBackups/PlayerShieldNiagaraBaseline_20261020.

The following sections describe the initial authored-copy revision; values
overridden above are historical.

Player ShieldVFXComponent -> NS_TerShield_Reaction -> User.ShieldMaterial = MI_TerShield_Reference -> M_TerShield_AuthoredRuntime. The old M_TerShield_Reference is superseded. M_TerShield, MI_TerShield and SM_TerShield remain preserved user sources.

## Source fidelity

The new base duplicates the latest 98-node source, including VertexColor.R -> OneMinus_3 -> Multiply_24 -> Color_HitLine. Source Cosine/SphereMask hit, Clamp/Subtract/Power formation, texture distortion, panners and VertexNormalWS deformation remain intact. No radial hit UV, separate annulus, crest sharpening, minimum line visibility or radial-normal replacement is used.

SM_TerShield_Reactive now has the original 272 panels / 4316 triangles. Positions are centered and normalized for adjustable radius. Readback UV0, vertex colors and normals match the original with zero error. This prioritizes the latest faithful-source request over earlier densification. UV1/2 add fragment pivots/seed; UV3.y transports original R for Niagara. The MI preview uses the same geometry scaled to 130 cm.

exact_authored_verification.json records seven source input adapters: per-hit position instead of shared MPC position; age-driven Hit_Time/Hit_Alpha; vertex-R transport into the two preserved OneMinus nodes; restore Dynamic R and restore-only bottom-up UV. All other original input connections remain unchanged.

The original emissive/opacity outputs are multiplied by event visibility and MI brightness/opacity. Hit visibility reuses the source SphereMask, without inventing a ring. WPO retains source Multiply_17 and sideways bevel normals. Break adds existing fragment motion to original WPO. Refraction is limited to visible regions.

## Artist controls

Use MI_TerShield_Reference for presentation. Use Niagara DynamicMaterialParameters index 0 for source flow controls.

| Parameter | Role | Value |
|---|---|---|
| Color_HitLine | Red original inverted-R gap reaction | (25, .1, .02) |
| Color_Hit | Softer green original hit field | (.02, 1.5, .2) |
| Color_Line | Texture-driven gaps | (.5, 3, 2) |
| Color_LineMask | Creation/restore boundary | (0, 15, 30) |
| Color_Shield | Transparent faces | (.2, .5, 1) |
| Hit_WPO / Hit_Alpha / Hit_Radius | Original displacement, strength, range | 25 / .5 / 100 cm |
| ShieldRadius | Adjustable radius | 130 cm |
| ExposureScale / SurfaceOpacity | Emissive / opacity gain | .035 / .4 |
| ImpactDuration / BreakDuration / RestoreDuration | Durations | .65 / 1.05 / 1.1 s |

Material defaults and Niagara dynamic inputs agree: R=-1 (formation offset), G=1 (UV distortion), B=15 (formation displacement), A=1 (speed). Impact leaves original UV0 coordinates unchanged. Restore animates R and reverses only V for bottom-to-top creation.

C++ is unchanged: supplies only ShieldCenter, ShieldHitDirection, ShieldAge, ShieldMode; reads MI radius/durations for scale and cleanup. Modes 0/1/2 mean impact/break/restore. Idle spawns no shell; each reaction has its own MID.

## Verification

- 98 source nodes preserved; seven expected adapters; no unexpected internal input changes. UV0/normal/color error 0 on all 4316 triangles.
- Niagara: four scripts up to date, no compile errors or warnings.
- Matrix_XI_Demo_P_Baked_VFXTest standalone PIE: GameplayTransitions passed 1/1, no errors/warnings. Initial attempt on restart's L_MainMenu failed because no Ter player; correct-map rerun passed.
- Frozen impact .15/.22, break .20 and restore .32 seconds inspected. Gap deformation and break motion visible. This is not a pixel-identical lighting or continuous-video comparison. Multiplayer not tested.
- First update crashed in Unreal UniformExpressionCache. Editor restarted; subsequent rebuild/save/testing completed successfully.
- Backup: Saved/VFXBackups/PlayerShieldExactAuthored_20261020_Resume. Original M/MI/mesh disk hashes verified unchanged. No C++ edits or test-map edits saved in this revision.

Do not rerun historical graph migration or dense mesh generation scripts on this active setup.
