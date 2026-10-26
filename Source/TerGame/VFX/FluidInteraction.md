# Fluid interaction runtime integration

## Production flow

`Ter Fluid Interaction` montage notify -> Crunch's `FluidInteraction` component
-> world subsystem -> overlapping, registered smoke receivers.

No placed `BP_TerBossSlamFluidTest`, level Blueprint, or manager actor is needed.
The smoke simulation itself must exist, either as an environment effect or spawned
at runtime. Attacks do not spawn a new FluidNinja simulation.

## Boss setup

- `ACrunchBossCharacter` owns `FluidInteraction` as a default component. Do not
  add another copy to `BP_BossCrunch`.
- Leave `ReceiverActor` empty for automatic targeting. A nonempty value retains
  the legacy explicit-target behavior, with no automatic fallback.
- Put `Ter Fluid Interaction` on each attack's montage at the intended impulse
  time. Set its Profile and socket. A missing notify profile uses DefaultProfile
  on the component; if both are empty, no effect is triggered.
- Circle, Semicircle, and baked MeshFootprint profiles retain their existing
  radius, expansion, hold, recovery, velocity, and source-suppression controls.
- The notify samples the socket once. It does not follow a swinging fist.
- The transform's scale affects the radius. Check socket/character scale before
  tuning profile radius, especially on the scaled VFX test actors.

## Smoke setup

- `ATerSmokeGrenade` now owns a receiver. Its existing Blueprint can be spawned
  normally. After landing and binding the source, it assigns its spawned
  NinjaLive to the receiver automatically.
- The default receiver assets on the grenade use NinjaDataChannel1_Global and
  M_TerFluidSourceMask. Match the channel if using a different Ninja preset.
- For environment smoke, add one receiver to the actor that owns NinjaLive, or
  set NinjaLiveActor on its receiver. Configure InputChannel and
  DensityInputMaterial. No attack-side actor reference is necessary.
- Receivers register on BeginPlay and unregister on EndPlay. The registry holds
  weak references and is scoped to the world (including separate PIE worlds).
- Each receiver masks its own live source RT, without modifying the source RT.
  Completion/cancellation restores the original input binding and density filter.

## Bounds and cost

Automatic routing checks registered receivers only, at attack time, then rejects
out-of-bounds impulses before allocating mask resources. There is no registry or
attacker Tick and no per-attack scan of all level actors.

Each accepting receiver supports up to eight simultaneous interactions. The two
Ter source-mask materials support a single composite pass and lazily allocate one
mask RT (512x512 RGBA16f: about 2 MiB of pixel storage). The original source is
sampled once; circle, semicircle and baked footprint suppression factors are
multiplied in the shader. Hemisphere-only interactions still skip the 2D pass.
Externally authored single-mask materials keep the two-RT sequential path for
compatibility. Resources are reused; receiver Tick is enabled only while
interactions or trails are active.

Trail/dome parameter names are fixed FNames. Empty slots are cleared on material
changes and when occupied slots disappear, rather than every Tick. Reflected
properties are cached per component class with field paths, and DataChannel
layout detection is refreshed when its channel/version changes. Velocity writes
reuse two bounded sample buffers and precomputed 10x10 local sample offsets.

The same automatically routed attack writes velocity once per DataChannel per
engine frame, even when multiple receivers accept it. Each still masks its own
source. Shared global channels are not strict recipient isolation: other readers
in the same spatial region may also read the velocity. Readers must use compatible
brush/channel settings; use separate channels if isolation is required.

## Scope and validation

The solver remains for stationary, unrotated, scale-one XY NinjaLive containers.
It does not add camera-facing character smoke, moving containers, vertical fluid
motion, continuous socket tracking, or network synchronization.

Automation: `Ter.VFX.FluidInteraction` (Recovery and RuntimeRegistry).
`Tools/fluid_perf_validation.py` (`run` entry point in Unreal Python) compares
actual 64x64 GPU results from sequential and batched masks at 1, 2 and 8
interactions, including rotated/scaled and baked-footprint shapes. It performs
editor-only synchronous readback, never runtime readback. Results are saved to
`Saved/FluidPerfValidation.json`. `Tools/upgrade_fluid_batch_mask.py` upgrades
only the two known Ter mask graphs and backs them up under
`Saved/VFXBackups/FluidPerf_20261021`; run its `dry_run` before `run` if the
legacy setup script has regenerated these materials.

CPU scopes `TerFluid_RenderSourceMask`, `TerFluid_WriteVelocity`,
`TerFluid_WriteVelocityPoints` and `TerInteraction_RefreshOptions` are available
in Unreal Insights. Pass-count reduction is structural; frame-time/GPU-time
savings still need representative combat captures.
Runtime checks: spawn smoke after PIE starts, attack with ReceiverActor empty,
check two overlapping receivers, reject a distant impulse, restore each original
RT on stop, and destroy smoke before attacking again. Evaluate final smoke shape
and GPU cost separately from routing/mask validation.
