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

Each accepting receiver supports up to eight simultaneous interactions and lazily
allocates two mask RTs. At 512x512 RGBA16f their pixel storage totals about 4 MiB,
excluding engine/resource overhead. Resources are reused; receiver Tick is enabled
only while interactions are active.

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
Runtime checks: spawn smoke after PIE starts, attack with ReceiverActor empty,
check two overlapping receivers, reject a distant impulse, restore each original
RT on stop, and destroy smoke before attacking again. Evaluate final smoke shape
and GPU cost separately from routing/mask validation.
