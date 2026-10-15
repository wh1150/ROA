"""Read-only validation in a fresh Unreal process; compiles shaders and reloads baked assets."""
import unreal
import json
from pathlib import Path

def validate():
    root = '/Game/Ter/VFX/FluidInteraction/'
    report = {}
    for path in [root + 'M_TerFluidSourceMask', '/Game/Ter/VFX/Boss_Crunch/Slam/Materials/M_TerSlamDensityInput']:
        material = unreal.load_asset(path)
        assert material
        errors = unreal.MaterialEditingLibrary.recompile_material(material)
        report[path] = {'shader_errors': list(errors)}
        assert not errors, str(errors)
    for name in ['DA_FluidSlam', 'DA_FluidSwordArc', 'DA_FluidMeshExample']:
        profile = unreal.load_asset(root + name)
        assert profile
        report[name] = {'shape': str(profile.get_editor_property('shape'))}
        if name == 'DA_FluidMeshExample':
            texture = profile.get_editor_property('mesh_footprint')
            assert texture
            assert texture.blueprint_get_size_x() == 128
            assert texture.blueprint_get_size_y() == 128
            report[name]['reloaded_footprint'] = texture.get_path_name()
    Path('C:/Users/samaj/RiderProjects/Ter/Saved/FluidInteractionValidation.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    unreal.log('FluidInteraction validation succeeded: ' + str(report))

validate()
