"""Upgrade only the two Ter source-mask materials; never modifies FluidNinja assets.

Run from the editor. The original single-mask inputs remain usable (TerMaskCount=0).
Existing assets are backed up before editing. Refuses unfamiliar custom code.
"""
import unreal
import ast
import shutil
from pathlib import Path

PROJECT = Path(unreal.Paths.project_dir()).resolve()
assert PROJECT == Path('C:/Users/samaj/RiderProjects/Ter'), PROJECT
ASSETS = ['/Game/Ter/VFX/FluidInteraction/M_TerFluidSourceMask',
          '/Game/Ter/VFX/Boss_Crunch/Slam/Materials/M_TerSlamDensityInput']
tree = ast.parse((PROJECT / 'Tools/setup_fluid_interaction.py').read_text(encoding='utf-8-sig'))
ORIGINAL = next(ast.literal_eval(n.value) for n in tree.body
                if isinstance(n, ast.Assign) and any(isinstance(t, ast.Name) and t.id == 'MASK_CODE' for t in n.targets))
edit = unreal.MaterialEditingLibrary

def batch_code():
    code = 'if (TerMaskCount < 0.5) {\n' + ORIGINAL + '\n}\nfloat factor = 1.0;\n'
    for i in range(8):
        body = ORIGINAL.replace('if (radius <= 0.001) return 1.0;', 'if (radius > 0.001) {')
        body = body.replace('return 1.0 - saturate(mask * Suppression);', 'factor *= 1.0 - saturate(mask * Suppression);\n}')
        for old, new in [('SlamCenterRadius', f'TerMaskCenter{i}'), ('ShapeTransform', f'TerMaskTransform{i}'),
                         ('ShapeMode', f'TerMaskSettings{i}.x'), ('Suppression', f'TerMaskSettings{i}.y'),
                         ('ShapeMask', f'TerMaskTexture{i}')]:
            body = body.replace(old, new)
        code += f'if (TerMaskCount > {i}.5) {{\n' + body + '\n}\n'
    return code + 'return factor;'

def upgrade(path, dry_run=False):
    material = unreal.load_asset(path)
    assert material, path
    nodes = edit.get_material_expressions(material)
    custom = [n for n in nodes if isinstance(n, unreal.MaterialExpressionCustom)]
    assert len(custom) == 1, path
    mask = custom[0]
    current = mask.get_editor_property('code').replace('\r\n', '\n')
    upgraded_code = batch_code().replace('if (TerMaskCount > ', 'if (min(TerMaskCount, TerMaskBatchCapacity) > ')
    if current == upgraded_code:
        print('ALREADY_UPGRADED', path)
        return
    assert current.strip() == ORIGINAL.strip(), 'Unrecognized custom mask: ' + path
    print('TARGET', path, 'REFERENCES', unreal.EditorAssetLibrary.find_package_referencers_for_asset(path, False))
    if dry_run:
        return
    source = PROJECT / 'Content' / (path.removeprefix('/Game/') + '.uasset')
    backup = PROJECT / 'Saved/VFXBackups/FluidPerf_20261021' / source.relative_to(PROJECT / 'Content')
    backup.parent.mkdir(parents=True, exist_ok=True)
    if not backup.exists():
        shutil.copy2(source, backup)
    connections = []
    def param(cls, name, default):
        node = edit.create_material_expression(material, cls, -1100, len(connections) * 80)
        node.set_editor_property('parameter_name', name)
        if isinstance(node, unreal.MaterialExpressionTextureObjectParameter):
            node.set_editor_property('texture', unreal.load_asset('/Engine/EngineResources/WhiteSquareTexture'))
        else:
            node.set_editor_property('default_value', default)
        connections.append((name, node, 'RGBA' if isinstance(node, unreal.MaterialExpressionVectorParameter) else ''))
        return node
    param(unreal.MaterialExpressionScalarParameter, 'TerMaskCount', 0.0)
    # Connected capability marker cannot be optimized out of the material parameter set.
    param(unreal.MaterialExpressionScalarParameter, 'TerMaskBatchCapacity', 8.0)
    for i in range(8):
        param(unreal.MaterialExpressionVectorParameter, f'TerMaskCenter{i}', unreal.LinearColor(0, 0, 0, 1))
        param(unreal.MaterialExpressionVectorParameter, f'TerMaskTransform{i}', unreal.LinearColor(1, 0, 1, 1))
        param(unreal.MaterialExpressionVectorParameter, f'TerMaskSettings{i}', unreal.LinearColor(0, 0, 0, 0))
        param(unreal.MaterialExpressionTextureObjectParameter, f'TerMaskTexture{i}', None)
    inputs = list(mask.get_editor_property('inputs'))
    for name, _, _ in connections:
        item = unreal.CustomInput()
        item.set_editor_property('input_name', name)
        inputs.append(item)
    mask.set_editor_property('inputs', inputs)
    # Reference capacity at runtime so the marker stays reflected.
    mask.set_editor_property('code', upgraded_code)
    for name, node, output in connections:
        assert edit.connect_material_expressions(node, output, mask, name)
    edit.recompile_material(material)
    assert unreal.EditorAssetLibrary.save_loaded_asset(material)
    print('UPGRADED', path, 'BACKUP', backup)

def dry_run():
    for path in ASSETS:
        upgrade(path, True)

def run():
    for path in ASSETS:
        upgrade(path)
