import unreal
import json
from pathlib import Path

def validate_material(path):
    """Editor-only GPU regression: old sequential vs batched masks at 64x64."""
    render = unreal.RenderingLibrary
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    material = unreal.load_asset(path)
    white = unreal.load_asset('/Engine/EngineResources/WhiteSquareTexture')
    footprint = unreal.load_asset('/Game/Ter/VFX/FluidInteraction/DA_FluidMeshExample').get_editor_property('mesh_footprint')
    assert footprint
    mids = [unreal.MaterialLibrary.create_dynamic_material_instance(world, material) for _ in range(9)]
    targets = [render.create_render_target2d(world, 64, 64) for _ in range(3)]
    for mid in mids:
        mid.set_vector_parameter_value('SimCenterSize', unreal.LinearColor(0, 0, 1000, 1000))
    report = []
    try:
        for count in [1, 2, 8]:
            source = white
            batch = mids[-1]
            for i in range(count):
                center = unreal.LinearColor((i % 3 - 1) * 125, (i // 3 - 1) * 120, 290 - i * 15, 45)
                transform = unreal.LinearColor(0.8, 0.6, 1.1, 0.85)
                mode = i % 3
                strength = 0.6
                mid = mids[i]
                mid.set_texture_parameter_value('DensitySource', source)
                mid.set_scalar_parameter_value('TerMaskCount', 0)
                mid.set_vector_parameter_value('SlamCenterRadius', center)
                mid.set_vector_parameter_value('ShapeTransform', transform)
                mid.set_scalar_parameter_value('ShapeMode', mode)
                mid.set_scalar_parameter_value('Suppression', strength)
                mid.set_texture_parameter_value('ShapeMask', footprint)
                render.draw_material_to_render_target(world, targets[i % 2], mid)
                source = targets[i % 2]
                batch.set_vector_parameter_value(f'TerMaskCenter{i}', center)
                batch.set_vector_parameter_value(f'TerMaskTransform{i}', transform)
                batch.set_vector_parameter_value(f'TerMaskSettings{i}', unreal.LinearColor(mode, strength, 0, 0))
                batch.set_texture_parameter_value(f'TerMaskTexture{i}', footprint)
            batch.set_texture_parameter_value('DensitySource', white)
            batch.set_scalar_parameter_value('TerMaskCount', count)
            render.draw_material_to_render_target(world, targets[2], batch)
            old = render.read_render_target_raw(world, source, False)
            new = render.read_render_target_raw(world, targets[2], False)
            assert len(old) == len(new) == 4096
            error = max(abs(a.r - b.r) for a, b in zip(old, new))
            values = [p.r for p in new]
            # Prevent a failed shader's constant/default output passing equality.
            assert min(values) < 0.8 and max(values) > 0.98, (min(values), max(values))
            assert error < 0.005, error  # RGBA16f sequential quantization tolerance.
            row = {'material': path, 'interactions': count, 'legacy_passes': count, 'batch_passes': 1, 'max_red_error': error}
            print('PASS', row)
            report.append(row)
        return report
    finally:
        for target in targets:
            render.release_render_target2d(target)

def run():
    report = []
    for path in ['/Game/Ter/VFX/FluidInteraction/M_TerFluidSourceMask',
                 '/Game/Ter/VFX/Boss_Crunch/Slam/Materials/M_TerSlamDensityInput']:
        report.extend(validate_material(path))
    Path(unreal.Paths.project_saved_dir(), 'FluidPerfValidation.json').write_text(json.dumps(report, indent=2))



