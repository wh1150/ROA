import json
import os
import unreal

assert unreal.Paths.get_project_file_path().replace('\\', '/').endswith('/Ter/TerGame.uproject')
assert unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world() is None
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
FOLDER = os.path.join(ROOT, 'SourceArt/WeaponAxisNormalization')
REPORT = os.path.join(FOLDER, 'AppliedState.json')
assert not os.path.exists(REPORT), 'Already applied; do not bake the transforms twice.'
PLANS = [
    {'mesh': '/Game/Ter/Item/Definition/PresenterActor/Mesh/GreatSword/SM_Sword',
     'blueprint': '/Game/Ter/Item/Definition/PresenterActor/BP_Weapon_GreatSword',
     'scale': 1.0, 'offset_y': -4.0, 'flip_y': True, 'align_blade_plane': True},
    {'mesh': '/Game/Sci-fi_Swords_Pack_1/Meshes/SM_Void_Sword_Sword',
     'blueprint': '/Game/Ter/Item/Definition/PresenterActor/BP_Weapon_Katana1',
     'scale': 0.8, 'offset_y': 39.0, 'flip_y': False, 'align_blade_plane': False},
    {'mesh': '/Game/Sci-fi_Swords_Pack_1/Meshes/SM_Two_Colors_Epee_Sword',
     'blueprint': '/Game/Ter/Item/Definition/PresenterActor/BP_Weapon_GreatSword1',
     'scale': 1.0, 'offset_y': 54.0, 'flip_y': True, 'align_blade_plane': False},
    {'mesh': '/Game/Sci-fi_Swords_Pack_1/Meshes/SM_Two_Colors_Epee_Sheath',
     'blueprint': None, 'scale': 1.0, 'offset_y': 54.0, 'flip_y': True, 'align_blade_plane': False},
]

def vector(v):
    return [v.x, v.y, v.z]

def rotation(r):
    return [r.pitch, r.yaw, r.roll]

def transform(v, plan):
    x, y, z = v.x, v.y, v.z
    if plan['flip_y']:
        x, y = -x, -y
    if plan['align_blade_plane']:
        x, z = z, -x
    return unreal.Vector(x * plan['scale'], y * plan['scale'] + plan['offset_y'], z * plan['scale'])

def material_slots(mesh):
    return [(str(s.material_slot_name), s.material_interface.get_path_name() if s.material_interface else None)
            for s in mesh.get_editor_property('static_materials')]

def mesh_state(mesh):
    desc = mesh.get_static_mesh_description(0)
    box = mesh.get_bounding_box()
    return {'path': mesh.get_path_name(), 'lods': mesh.get_num_lods(),
        'vertices': desc.get_vertex_count(), 'triangles': desc.get_polygon_count(),
        'materials': material_slots(mesh), 'bounds': [vector(box.min), vector(box.max)],
        'sockets': [{'name': str(s.get_editor_property('socket_name')),
                     'location': vector(s.get_editor_property('relative_location')),
                     'rotation': rotation(s.get_editor_property('relative_rotation')),
                     'scale': vector(s.get_editor_property('relative_scale'))}
                    for s in unreal.ObjectIterator(unreal.StaticMeshSocket) if s.get_outer() == mesh]}

def component(bp):
    return unreal.get_default_object(bp.generated_class()).get_mesh_component()

def bp_state(bp):
    mesh = component(bp)
    return {'path': bp.get_path_name(), 'location': vector(mesh.get_editor_property('relative_location')),
        'rotation': rotation(mesh.get_editor_property('relative_rotation')),
        'scale': vector(mesh.get_editor_property('relative_scale3d')),
        'materials': [m.get_path_name() if m else None for m in mesh.get_editor_property('override_materials')]}

ss = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
before = {'meshes': [], 'blueprints': []}
for plan in PLANS:
    mesh = unreal.load_asset(plan['mesh'])
    before['meshes'].append(mesh_state(mesh))
    if plan['blueprint']:
        before['blueprints'].append(bp_state(unreal.load_asset(plan['blueprint'])))
with open(os.path.join(FOLDER, 'BeforeApplyState.json'), 'w', encoding='utf-8') as file:
    json.dump(before, file, ensure_ascii=False, indent=2)

after = {'meshes': [], 'blueprints': []}
for plan, original in zip(PLANS, before['meshes']):
    mesh = unreal.load_asset(plan['mesh'])
    filename = os.path.join(FOLDER, 'NormalizedExports', mesh.get_name() + '_LOD0.fbx')
    assert ss.import_lod(mesh, 0, filename) == 0
    current = mesh_state(mesh)
    assert current['lods'] == original['lods']
    assert current['materials'] == original['materials']
    assert current['vertices'] == original['vertices']
    assert current['triangles'] == original['triangles']
    for original_socket in original['sockets']:
        socket = mesh.find_socket(original_socket['name'])
        socket.set_editor_property('relative_location', transform(unreal.Vector(*original_socket['location']), plan))
        socket.set_editor_property('relative_rotation', unreal.Rotator())
        socket.set_editor_property('relative_scale', unreal.Vector(1, 1, 1))
    if mesh.get_name() == 'SM_Void_Sword_Sword':
        desc = mesh.get_static_mesh_description(0)
        points = [desc.get_vertex_position(unreal.VertexID(i)) for i in range(desc.get_vertex_count())]
        tip_y = max(p.y for p in points)
        near_tip = [p for p in points if p.y >= tip_y - 0.5]
        tip = unreal.Vector(sum(p.x for p in near_tip) / len(near_tip), tip_y - 0.5,
                            sum(p.z for p in near_tip) / len(near_tip))
        mesh.find_socket('Blade_Tip').set_editor_property('relative_location', tip)
    assert unreal.EditorAssetLibrary.save_loaded_asset(mesh, only_if_is_dirty=False)
    after['meshes'].append(mesh_state(mesh))

for plan in PLANS:
    if not plan['blueprint']:
        continue
    bp = unreal.load_asset(plan['blueprint'])
    target = component(bp)
    target.set_editor_property('relative_location', unreal.Vector())
    target.set_editor_property('relative_rotation', unreal.Rotator())
    target.set_editor_property('relative_scale3d', unreal.Vector(1, 1, 1))
    # Blueprint asset compilation refreshes templates and existing editor instances; no C++ build is run.
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert unreal.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False)
    state = bp_state(bp)
    assert state['location'] == [0, 0, 0] and state['rotation'] == [0, 0, 0] and state['scale'] == [1, 1, 1]
    original = next(s for s in before['blueprints'] if s['path'] == state['path'])
    assert state['materials'] == original['materials']
    after['blueprints'].append(state)

with open(REPORT, 'w', encoding='utf-8') as file:
    json.dump(after, file, ensure_ascii=False, indent=2)
print(json.dumps(after, ensure_ascii=False))
