# Native MPC hit (2026-10-20)

Latest Index 0 correction: R now uses an owned FloatFromCurve002, linear .95 to
.25 over particle normalized age; G=.2 (original UV noise strength), B=2
(original band WPO), A=1 (original panner speed). C++ aligns local +Z / original
UV pole with the hit direction. No shader expressions or wires were edited.
Index 1 remains present but unused; removing it through the bridge severed
shared parameter maps, so the system was recovered from the pre-change backup
and only the Index 0 override was added. Do not remove that legacy input with
the current bridge handler.

Current native MI: Hit_Alpha=.15, Hit_WPO=25, Color_Hit=(3,.5,.4),
Color_HitLine=(.02,1.5,.4), Color_LineMask=(0,.12,.25). These are authoring
settings, not original tutorial values. Source M/MI/SM hashes remain unchanged.
TerGameEditor full build succeeded; Niagara compiles without errors and
GameplayTransitions passed. Captures verify a moving local band, but the
reference's smooth distorted ribbon appearance is still not reproduced.
The source appearance / preview setup has been asked of the user for comparison.

Backup: Saved/VFXBackups/PlayerShieldDynamic0_20261020_172843.

Impact now selects NS_TerShield_NativeHit and its MI_TerShield_NativeHit.
M_TerShield_NativeHit is an exact duplicate of the current original graph:
98 expressions, zero added expressions, zero changed input connections, and
unchanged emissive/opacity/WPO/refraction outputs. Only the Niagara mesh usage
flag differs. No radial UV, replacement normals, UV3 vertex-color transport,
visibility cap, output gain, clock or event Custom nodes are added.

The renderer directly uses SM_TerShield. Its renderer scale normalizes the
original bounds; the renderer pivot offset centers it without editing the mesh.
Original UV0, vertex colors and normals are therefore the actual source data.
Dynamic index 0 uses the original (-1, 1, 15, 1) values. The copied index 1 clock
is unused by this material. Particle lifetime is 0.65 seconds. The Color module's
Scale Alpha uses Niagara's stock descending FloatFromCurve, so the source
ParticleColor.A fades the surface without an extra material mask.

The component's editable ImpactSystem soft asset reference retains the native
system and its dependencies for cooking. At impact C++ writes the shield-surface world position to the original
MPC_Shield.ShieldPos. Original SphereMask, Cosine, OneMinus vertex-R branches and
VertexNormalWS displacement handle the response. C++ advances the existing
Hit_Time scalar; Hit_Alpha, Hit_WPO, Hit_Radius, Hit_Hardness and colors belong
to the native MI. Size and cleanup duration still use the existing Reference
MI settings. Break and restore retain their previous implementation.

MPC_Shield has one world-wide ShieldPos. Overlapping native hit instances share
the latest position; this is not an independent per-hit position store.

Verification: native_mpc_verification.json compares the 98 expressions' inputs
and all four outputs. Original M_TerShield, MI_TerShield and SM_TerShield SHA256
hashes match the preserved baseline. Niagara compile: four scripts up to date,
no errors. GameplayTransitions passed 1/1 with no errors or warnings. Native
MPC position was read back after real combat dispatch: shield-surface position
error was 0.00152 cm. Final C++ Live Coding patch succeeded and the new
ImpactSystem reference was read back on the PIE player component.
Native
simulation frames at .10/.20/.32 seconds were visually inspected; reference
appearance is not claimed identical. No test map changes were saved.

Backup before implementation:
Saved/VFXBackups/PlayerShieldMPC_20261020_164929.
