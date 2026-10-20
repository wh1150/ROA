"""Refresh only the MI preview mesh at the current radius; do not migrate shader graphs."""
import unreal,json
from pathlib import Path
E=unreal.MaterialEditingLibrary
root=Path(__file__).parent
folder='/Game/Ter/VFX/Combat/Shield/'
m=unreal.load_asset(folder+'Materials/M_TerShield_Reference')
mi=unreal.load_asset(folder+'Materials/MI_TerShield_Reference')
preview_path=folder+'SM_TerShield_ReferencePreview'
preview=unreal.load_asset(preview_path)
if not preview:preview=unreal.EditorAssetLibrary.duplicate_asset(folder+'SM_TerShield_Reactive',preview_path)
b=json.loads((root/'dense_tile_buffers.json').read_text())
radius=E.get_material_instance_scalar_parameter_value(mi,'ShieldRadius')
buffers=unreal.GeometryScriptSimpleMeshBuffers()
buffers.set_editor_properties({'vertices':[unreal.Vector(*(v*radius for v in xyz)) for xyz in b['vertices']],
 'normals':[unreal.Vector(*v) for v in b['normals']],
 'uv0':[unreal.Vector2D(*v) for v in b['uv0']],'uv1':[unreal.Vector2D(*v) for v in b['uv1']],
 'uv2':[unreal.Vector2D(*v) for v in b['uv2']],'uv3':[unreal.Vector2D(*v) for v in b['uv3']],
 'vertex_colors':[unreal.LinearColor(*v) for v in b['colors']],
 'triangles':[unreal.IntVector(*v) for v in b['triangles']]})
dynamic=unreal.DynamicMesh();unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dynamic,buffers)
_,outcome=unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(dynamic,preview,unreal.GeometryScriptCopyMeshToAssetOptions(),unreal.GeometryScriptMeshWriteLOD())
assert outcome==unreal.GeometryScriptOutcomePins.SUCCESS
for a in (m,mi):a.set_editor_property('preview_mesh',unreal.SoftObjectPath(preview.get_path_name()))

for a in (preview,m,mi):assert unreal.EditorAssetLibrary.save_loaded_asset(a,only_if_is_dirty=False)
print('Refreshed matching preview mesh without changing effect timing or shading')
