# Crunch groggy malfunction VFX

## Runtime

`ACrunchBossCharacter` owns eight inactive-by-default Niagara attachments. The existing replicated groggy glow flag starts them on `ArmorDepleted`. Entering the montage's `Recover` section deactivates emission; existing particles finish their lifetimes. Ordinary poise flinches do not start these effects. Dedicated servers skip activation.

| Attachment | Bone/socket | System |
| --- | --- | --- |
| Left shoulder | clavicle_l | NS_TerGroggy_JointFault |
| Right elbow | lowerarm_r | NS_TerGroggy_JointFault |
| Chest, scale 1.65 | Chest | NS_TerGroggy_JointFault |
| Back smoke | FX_UltSteam_Back | NS_BlackMachinerySmoke |
| Left/right inner-arm embers | lowerarm_l / lowerarm_r | NS_TerGroggy_JointFault, electric emitter disabled |
| Left/right oil | lowerarm_l / lowerarm_r | NS_ViscousOilLeak |

Left/right refer to the character. Offsets are in bone/socket space and start from the character constructor. The production BP_BossCrunch Groggy_Chest component overrides RelativeLocation to (32.5, -18.8, 16.4), matching the preview notify; this shifts it 14 cm outward along the rotated Chest socket local X axis without changing the skeleton socket or the C++ fallback. The components remain visible for inspection.

## Reusable assets

- `/Game/Ter/VFX/Boss_Crunch/Reusable/Malfunction/NS_TerBlackMachinerySmoke`: independent world-space smoke source with randomized upward velocity (Z 65-90 cm/s, X/Y +/-16 cm/s), drag 0.18, animated smoke texture, directionally lit charcoal soot and soft intersections. The initial sprite footprint is 150 cm, particle alpha 0.6, and material opacity gain 0.9. Simulation remains in world space, so the plume rises independently of the attaching bone's rotation. A future low-health component can activate/deactivate this system independently of groggy. No health threshold or additional low-health gameplay was added.
- `/Game/Ter/VFX/Boss_Crunch/Reusable/Malfunction/NS_TerViscousOilLeak`: independent world-space dripping source for arms or oil containers. Rounded mesh droplets have an elongated neck, dark brown base color, roughness 0.22 and specular 0.65. Particle lifetime is 0.6 seconds. This is a mesh-particle visual approximation of viscous oil; it does not simulate a fluid or create persistent puddles. The legacy engine Collision module is disabled because its CPU scene-query branch fails compilation in this project. Lifetime bounds the falling droplets; terrain collision/splats remain an explicit extension point for prop use.
- `/Game/Ter/VFX/Boss_Crunch/Groggy/NS_TerGroggy_JointFault`: compact electrical shorts with sparse tapered branches and a faint blue corona. Electric lifetime is 0.055 seconds, sprite footprint 31.5 x 20.25 cm, and spawn rate 4.5 with probability 0.8 before attachment scaling. The chest attachment scales the electrical shape up. Hot metal flecks use the separate `M_MachineFault_Ember` material, which cools from pale yellow through amber to dull red instead of using the combat glow material. Fleck sprite sizes are 1.44-3.60 cm wide and 2.70-8.25 cm long, lifetimes 0.20-0.42 seconds, initial speeds 260-550 cm/s and drag 1.8. An 85-degree cone around simulation/world +Z produces a broad upward/outward kick; gravity then curves the trajectories downward. The shorter sprite lengths keep the larger flecks from reading as continuous strands. Both the production joint system and the warm-only preview copy use fleck spawn rate 17 with probability 0.78 (about 55% more flecks than the preceding pass); the dedicated ember material uses a 1.2 emission gain. `realistic_arc.hlsl` and `metal_ember.hlsl` record the current custom shaders; `build_materials.py` retains the original initial-authoring shaders. Pre-change package backups are in `Backups/GroundedPass/` outside the Content tree.

The grounded oil pass reduces mesh scale to (0.45, 0.45, 0.52), emission to 1.8/s with probability 0.7 and lifetime to 0.6 seconds, and increases roughness to 0.22. Collision/puddle limitations above still apply. The current preview and production systems share these material changes.

## Verification

### Animation-editor review copy

Open `/Game/Ter/VFX/Boss_Crunch/Groggy/Preview/AM_Crunch_Groggy_VFX_Preview` and play the montage. This duplicates `AM_Crunch_Stunned_LeftArm`, uses the Crunch Military preview mesh, and adds eight Timed Niagara Effect notify states from the start until `Recover` at 3.333334 seconds. The full 5.933333-second start/loop/recovery sequence is preserved. Effects deactivate at recovery and finish their particle tails. The two inner-arm notifications use `NS_TerGroggy_ArmEmbers_Preview`, a copy containing only the existing hot-sparks emitter. All other notifications reference the production systems. Gameplay still uses the original montages and the character-owned components; this copy is for visual review only. The animation editor does not run the character's eye/arm glow-fade gameplay logic.

`verify_groggy.py` runs only in PIE and dispatches a real player weak-attack hit against a temporarily weakened Left_Arm armor entry. The temporary armor definition must be set to 1/0/0 on the PIE instance with reflection before the test. It records actual ArmorDepleted/Recover transitions, component lifetime tails, and CPU SimCache particle counts in `Saved/HitReview/crunch_groggy_fx_validation.json`. It captures front, back and side screenshots. End PIE to discard all temporary actor/armor/camera changes.

`build_materials.py` creates new assets and refuses to overwrite existing materials. `build_oil_mesh()` imports the small OBJ generated alongside the authoring script. Neither script is required at runtime.
