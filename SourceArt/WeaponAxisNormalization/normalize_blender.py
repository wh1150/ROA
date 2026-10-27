import bpy
import os
from mathutils import Matrix, Vector

ROOT = r'E:\Projects\ue5\TeamProject\Ter\SourceArt\WeaponAxisNormalization'
PLANS = {
    'SM_Sword': {'scale': 1.0, 'offset_y': -4.0, 'flip_y': True, 'align_blade_plane': True},
    'SM_Void_Sword_Sword': {'scale': 0.8, 'offset_y': 39.0, 'flip_y': False, 'align_blade_plane': False},
    'SM_Two_Colors_Epee_Sword': {'scale': 1.0, 'offset_y': 54.0, 'flip_y': True, 'align_blade_plane': False},
    'SM_Two_Colors_Epee_Sheath': {'scale': 1.0, 'offset_y': 54.0, 'flip_y': True, 'align_blade_plane': False},
}
MATERIAL_SLOTS = {
    'SM_Sword': 'lambert1',
    'SM_Void_Sword_Sword': 'M_Void_Sword2',
    'SM_Two_Colors_Epee_Sword': 'M_Two_Colors_Epee-Remake',
    'SM_Two_Colors_Epee_Sheath': 'M_Two_Colors_Epee-Remake2',
}

assert bpy.context.mode == 'OBJECT'
assert bpy.data.collections.get('WeaponAxis_Normalized') is None
collection = bpy.data.collections.new('WeaponAxis_Normalized')
bpy.context.scene.collection.children.link(collection)
os.makedirs(os.path.join(ROOT, 'NormalizedExports'), exist_ok=True)
report = []
for source in list(bpy.data.collections['WeaponAxis_Originals'].objects):
    name = source.get('original_asset')
    if name not in PLANS or source.type != 'MESH' or source.name.startswith('UCX_'):
        continue
    plan = PLANS[name]
    mesh = source.data.copy()
    obj = bpy.data.objects.new(source.name + '_Normalized', mesh)
    collection.objects.link(obj)
    obj['original_asset'] = name
    lod = int(source.name.rsplit('_LOD', 1)[1]) if '_LOD' in source.name else 0
    obj['lod_index'] = lod
    assert len(mesh.materials) == 1
    material = bpy.data.materials.get(MATERIAL_SLOTS[name])
    if material is None:
        material = mesh.materials[0].copy()
        material.name = MATERIAL_SLOTS[name]
    mesh.materials[0] = material
    for vertex in mesh.vertices:
        position = source.matrix_world @ vertex.co
        x, y, z = position.x * 100, -position.y * 100, position.z * 100
        if plan['flip_y']:
            x, y = -x, -y
        if plan['align_blade_plane']:
            x, z = z, -x
        x *= plan['scale']
        y = y * plan['scale'] + plan['offset_y']
        z *= plan['scale']
        vertex.co = Vector((x / 100, -y / 100, z / 100))
    # Rotate authored split normals together with the vertices.
    normal_matrix = Matrix.Identity(3)
    for axis in range(3):
        normal = Vector((int(axis == 0), int(axis == 1), int(axis == 2)))
        x, y, z = normal.x, -normal.y, normal.z
        if plan['flip_y']:
            x, y = -x, -y
        if plan['align_blade_plane']:
            x, z = z, -x
        normal_matrix.col[axis] = Vector((x, -y, z))
    normals = [tuple((normal_matrix @ normal.vector).normalized()) for normal in source.data.corner_normals]
    if normals:
        mesh.normals_split_custom_set(normals)
    mesh.update()
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    filename = os.path.join(ROOT, 'NormalizedExports', name + '_LOD' + str(lod) + '.fbx')
    bpy.ops.export_scene.fbx(filepath=filename, use_selection=True, object_types={'MESH'},
        axis_forward='-Y', axis_up='Z', apply_unit_scale=True, use_mesh_modifiers=True,
        add_leaf_bones=False, bake_anim=False, use_custom_props=False, path_mode='AUTO')
    report.append({'asset': name, 'lod': lod, 'file': filename, 'vertices': len(mesh.vertices),
        'polygons': len(mesh.polygons), 'uv_layers': len(mesh.uv_layers)})
bpy.context.view_layer.update()
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ROOT, 'WeaponAxisNormalized.blend'))
result = {'exports': report}
