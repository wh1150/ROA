# Shield projectile test emitter

Place `/Game/Ter/VFX/Test/ShieldProjectiles/BP_TerShieldProjectileEmitter` in a
test level. Its native parent is `ATerShieldProjectileTestActor`.

The actor's local Y/Z plane is the circular launch disk; the arrow is local +X.
Its current disk is drawn only while the emitter is selected in the editor.
The editor-only LaunchPreview scene proxy follows the actor and reads SpawnRadius;
it does not append persistent/debug lines, and is hidden during gameplay.
Aim the arrow toward the player and place the emitter outside the shield.
Aim At Target=true aims once at the target's current shield center at launch.
Aim At Target=false fires all spheres parallel to the actor's arrow (local +X),
without consulting target position for direction; it also works without a target.
Both modes keep launch velocity afterward and never home in. Changing the emitter's
rotation affects only subsequent shots. Target selection still determines shield contact.
An empty Target Actor selects local player 0. Shield center uses the player's
existing VFX CenterOffset. Target Shield Radius must match the shield's MI radius
(130 cm by default). Moving-target contacts use a relative swept intersection;
the Niagara render mesh itself is not collision geometry.

| Details setting | Meaning | Default |
|---|---|---|
| Auto Fire | Begin firing during gameplay | true |
| Aim At Target | Aim once at target; disable for fixed arrow direction | true |
| Fire Rate | Bursts per second, 0 pauses emission | 1 |
| Spheres Per Burst | Requested simultaneous shots, clamped to 1–10 | 1 |
| Spawn Radius | Uniform random point inside local circular disk, cm; 0 = one point | 100 |
| Sphere Speed | cm/s, captured at launch | 700 |
| Sphere Radius | Visible and swept radius, cm | 6 |
| Damage Per Sphere | Incoming combat damage, captured at launch | 5 |
| Sphere Lifetime | Missed-shot timeout before recycling, seconds | 5 |

Example: Fire Rate=2, Spheres Per Burst=2 requests four spheres per second.
Ten mesh slots are created at BeginPlay and reused. A full pool skips excess
shots. Hits and timeouts hide/release the slot; no actor/component is allocated
per shot. Idle movement Tick is disabled. One timer schedules automatic bursts.

Impact goes through FTerCombatHitDispatcher: normal guard, dodge, damage split,
shield hit/break/recovery and existing cheats apply. Damage is incoming damage,
so actual shield loss follows the player's authored damage distribution.
Damage=0 produces no damage-driven shield reaction. The test is authority-only;
use standalone PIE. It targets the selected shield directly, without wall traces.

For extended visual testing: `TerPlayerInfiniteShield 1` prevents depletion;
`TerPlayerCheatMode 1` separately protects health. Neither is enabled by the emitter.

Validation: `Ter.VFX.PlayerShield.ProjectilePool` in standalone PIE with a Ter
player checks capacity, saturation, reuse, zero/random spawn radius, high-speed
contact, actual per-shot damage, impact VFX, expiry and idle Tick.

Verified 2026-10-20 in Matrix_XI_Demo_P_Baked_VFXCrunchTest: automation passed
1/1 with zero errors/warnings, including after the repeating-timer adjustment.
Live PIE rate check at FireRate=2 / SpheresPerBurst=2 emitted 52 spheres in
13.000 seconds; pool size remained 10 (4 active at readback). Native Editor
build and subsequent Live Coding compile passed; Blueprint compile has zero
errors/warnings. Scene captures were obstructed/dark and were not accepted as
visual proof. Temporary preview actors were removed by stopping PIE; no level
placement was saved.
