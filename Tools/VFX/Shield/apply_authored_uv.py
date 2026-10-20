import unreal,json
from pathlib import Path
b=json.loads((Path(__file__).parent/'dense_tile_buffers.json').read_text())
buffers=unreal.GeometryScriptSimpleMeshBuffers()
buffers.set_editor_properties({'vertices':[unreal.Vector(*v) for v in b['vertices']],'normals':[unreal.Vector(*v) for v in b['normals']],
 'uv0':[unreal.Vector2D(*v) for v in b['uv0']],'uv1':[unreal.Vector2D(*v) for v in b['uv1']],
 'uv2':[unreal.Vector2D(*v) for v in b['uv2']],'uv3':[unreal.Vector2D(*v) for v in b['uv3']],
 'vertex_colors':[unreal.LinearColor(*v) for v in b['colors']],'triangles':[unreal.IntVector(*v) for v in b['triangles']]})
mesh=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/SM_TerShield_Reactive')
dynamic=unreal.DynamicMesh();unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dynamic,buffers)
_,outcome=unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(dynamic,mesh,unreal.GeometryScriptCopyMeshToAssetOptions(),unreal.GeometryScriptMeshWriteLOD())
assert outcome==unreal.GeometryScriptOutcomePins.SUCCESS
assert unreal.EditorAssetLibrary.save_loaded_asset(mesh,only_if_is_dirty=False)
print('Saved authored face/border UV transfer on runtime mesh')
