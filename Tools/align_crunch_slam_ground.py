"""Patch only the existing slam notify's placement; keep meshes, sizes and fade unchanged."""
import json
import shutil
from pathlib import Path
import unreal

BP = '/Game/Ter/VFX/Boss_Crunch/Slam/AN_TerCrunchSlamDecal'
GRAPH = 'Received_Notify'
ROOT = Path('C:/Users/samaj/RiderProjects/Ter')
BACKUP = ROOT / 'Intermediate/SlamPlacement'
LIB = unreal.CURemoteLibrary

def checked(result):
    if isinstance(result, bool):
        assert result
        return {'success': True}
    result = json.loads(result)
    assert result.get('success'), result
    return result

def align_notify():
    BACKUP.mkdir(parents=True, exist_ok=True)
    original_file = ROOT / 'Content/Ter/VFX/Boss_Crunch/Slam/AN_TerCrunchSlamDecal.uasset'
    if not (BACKUP / original_file.name).exists():
        shutil.copy2(original_file, BACKUP / original_file.name)
        (BACKUP / 'before.t3d').write_text(checked(LIB.export_blueprint_nodes_to_text(BP, GRAPH))['t3d_text'], encoding='utf-8')
        (BACKUP / 'before.json').write_text(LIB.get_blueprint_graph_data(BP, GRAPH), encoding='utf-8')
    before = json.loads((BACKUP / 'before.json').read_text(encoding='utf-8'))
    def existing(title):
        return next(n['node_guid'] for n in before['nodes'] if title in n['node_title'])
    entry, spawn, ground = existing('Received_Notify'), existing('Spawn Decal'), existing('SpawnActor')
    candidate, rotation, result = existing('Transform Location'), existing('Get DecalRotation'), existing('Return Node')
    ids_file = BACKUP / 'added_nodes.json'
    ids = json.loads(ids_file.read_text()) if ids_file.exists() else {}
    # Object queries also hit overlap-only FluidNinja volumes. Visibility ignores them.
    if 'object_types' in ids:
        for obsolete in ['trace', 'object_types']:
            checked(LIB.delete_blueprint_node(BP, ids.pop(obsolete)))
        ids_file.write_text(json.dumps(ids, indent=2))
    if 'decal_axes' in ids:
        checked(LIB.delete_blueprint_node(BP, ids.pop('decal_axes')))
        ids_file.write_text(json.dumps(ids, indent=2))
    def node(name, kind, x, y, props=None):
        if name not in ids:
            ids[name] = checked(LIB.create_blueprint_node(BP, GRAPH, kind, x, y, json.dumps(props or {})))['node_guid']
            ids_file.write_text(json.dumps(ids, indent=2))
        return ids[name]
    def call(name, owner, function, x, y):
        return node(name, 'CallFunction', x, y, {'FunctionPath': f'/Script/Engine.{owner}:{function}'})
    def wire(a, ap, b, bp):
        checked(LIB.connect_pins_by_name(BP, a, ap, b, bp))
    def default(n, pin, value):
        checked(LIB.set_pin_default_value_by_name(BP, n, pin, value))
    def disconnect(a, ap, b, bp):
        data = checked(LIB.get_blueprint_graph_data(BP, GRAPH))
        link = next((c for c in data.get('connections', []) if c['source_node'] == a and c['source_pin'] == ap and c['target_node'] == b and c['target_pin'] == bp), None)
        if link:
            checked(LIB.disconnect_pins(BP, link['source_pin_id'], link['target_pin_id']))

    owner = call('owner', 'ActorComponent', 'GetOwner', -400, 500)
    forward = call('forward', 'Actor', 'GetActorForwardVector', -100, 500)
    owner_class = call('owner_class', 'GameplayStatics', 'GetObjectClass', -100, 800)
    is_character = call('is_character', 'KismetMathLibrary', 'ClassIsChildOf', 150, 800)
    mesh_forward = call('mesh_forward', 'SceneComponent', 'GetRightVector', -100, 1050)
    chosen_forward = call('chosen_forward', 'KismetMathLibrary', 'SelectVector', 500, 950)
    start = call('trace_start', 'KismetMathLibrary', 'Add_VectorVector', 0, 100)
    end = call('trace_end', 'KismetMathLibrary', 'Add_VectorVector', 0, 250)
    ignored = node('ignored_owner', 'MakeArray', 200, 650)
    trace = call('trace', 'KismetSystemLibrary', 'LineTraceSingle', 450, 0)
    hit = call('hit', 'GameplayStatics', 'BreakHitResult', 800, 350)
    hit_branch = node('hit_branch', 'Branch', 850, 0)
    dot = call('floor_dot', 'KismetMathLibrary', 'Dot_VectorVector', 1100, 500)
    floor_test = call('floor_test', 'KismetMathLibrary', 'GreaterEqual_DoubleDouble', 1350, 500)
    floor_branch = node('floor_branch', 'Branch', 1200, 0)
    surface_rotation = call('surface_rotation', 'KismetMathLibrary', 'MakeRotFromZX', 1400, 350)
    decal_rotation = call('decal_rotation', 'KismetMathLibrary', 'ComposeRotators', 1700, 350)
    decal_reference = call('decal_reference_frame', 'KismetMathLibrary', 'ComposeRotators', 1450, 750)

    # Visibility is blocked by real ground and ignored by FluidNinja trigger volumes.
    wire(ignored, 'Array', trace, 'ActorsToIgnore')
    wire(entry, 'MeshComp', owner, 'self')
    wire(owner, 'ReturnValue', ignored, '[0]')
    wire(owner, 'ReturnValue', forward, 'self')
    wire(owner, 'ReturnValue', owner_class, 'Object')
    wire(owner_class, 'ReturnValue', is_character, 'TestClass')
    default(is_character, 'ParentClass', '/Script/Engine.Character')
    wire(entry, 'MeshComp', mesh_forward, 'self')
    wire(forward, 'ReturnValue', chosen_forward, 'A')
    wire(mesh_forward, 'ReturnValue', chosen_forward, 'B')
    wire(is_character, 'ReturnValue', chosen_forward, 'bPickA')
    wire(entry, 'MeshComp', trace, 'WorldContextObject')
    wire(entry, 'MeshComp', spawn, 'WorldContextObject')
    wire(candidate, 'ReturnValue', start, 'A')
    wire(candidate, 'ReturnValue', end, 'A')
    wire(start, 'ReturnValue', trace, 'Start')
    wire(end, 'ReturnValue', trace, 'End')
    default(start, 'B', '0,0,200')
    default(end, 'B', '0,0,-2000')
    default(trace, 'TraceChannel', 'TraceTypeQuery1')
    default(trace, 'bTraceComplex', 'true')
    default(trace, 'DrawDebugType', 'None')
    default(trace, 'bIgnoreSelf', 'true')
    wire(trace, 'OutHit', hit, 'Hit')
    wire(trace, 'ReturnValue', hit_branch, 'Condition')
    wire(hit, 'ImpactNormal', dot, 'A')
    default(dot, 'B', '0,0,1')
    wire(dot, 'ReturnValue', floor_test, 'A')
    default(floor_test, 'B', '0.5')
    wire(floor_test, 'ReturnValue', floor_branch, 'Condition')
    wire(hit, 'ImpactNormal', surface_rotation, 'Z')
    wire(chosen_forward, 'ReturnValue', surface_rotation, 'X')
    # Keep the authored decal orientation; only make it follow the boss/ground frame.
    wire(rotation, 'DecalRotation', decal_rotation, 'A')
    # Preserve the original reference orientation; no extra quarter turn.
    default(decal_reference, 'A', '0,180,0')
    wire(surface_rotation, 'ReturnValue', decal_reference, 'B')
    wire(decal_reference, 'ReturnValue', decal_rotation, 'B')

    disconnect(entry, 'then', spawn, 'execute')
    disconnect(candidate, 'ReturnValue', spawn, 'Location')
    disconnect(candidate, 'ReturnValue', ground, 'SpawnTransform_Location')
    disconnect(rotation, 'DecalRotation', spawn, 'Rotation')
    wire(entry, 'then', trace, 'execute')
    wire(trace, 'then', hit_branch, 'execute')
    wire(hit_branch, 'then', floor_branch, 'execute')
    wire(hit_branch, 'else', result, 'execute')
    wire(floor_branch, 'then', spawn, 'execute')
    wire(floor_branch, 'else', result, 'execute')
    wire(hit, 'ImpactPoint', spawn, 'Location')
    wire(hit, 'ImpactPoint', ground, 'SpawnTransform_Location')
    wire(surface_rotation, 'ReturnValue', ground, 'SpawnTransform_Rotation')
    wire(decal_rotation, 'ReturnValue', spawn, 'Rotation')
    default(ground, 'CollisionHandlingOverride', 'AlwaysSpawn')
    # Move the unchanged spawn/fade nodes after the new trace chain for readability.
    fade = existing('Set Fade Out')
    checked(LIB.set_node_positions(BP, GRAPH, json.dumps([
        {'node_guid':spawn, 'pos_x':2000, 'pos_y':0},
        {'node_guid':fade, 'pos_x':2400, 'pos_y':0},
        {'node_guid':ground, 'pos_x':2750, 'pos_y':0},
        {'node_guid':result, 'pos_x':3150, 'pos_y':0}])))
    compile_result = checked(LIB.compile_blueprint(BP))
    assert unreal.EditorAssetLibrary.save_asset(BP)
    (BACKUP / 'compile.json').write_text(json.dumps(compile_result, indent=2))
    (BACKUP / 'after.json').write_text(LIB.get_blueprint_graph_data(BP, GRAPH))
    print(json.dumps(compile_result))

align_notify()
