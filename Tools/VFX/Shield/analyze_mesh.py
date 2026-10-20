"""Read-only shield mesh analysis. Run in Unreal."""
import unreal, json, math
from pathlib import Path
from collections import Counter

root = Path(__file__).parent
Q = unreal.GeometryScript_MeshQueries
mesh = unreal.load_asset('/Game/Ter/VFX/Combat/Shield/SM_TerShield')
dynamic = unreal.DynamicMesh()
_, outcome = unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(mesh, dynamic, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
assert outcome == unreal.GeometryScriptOutcomePins.SUCCESS
_, ids, _ = Q.get_all_triangle_i_ds(dynamic)
ids = unreal.GeometryScript_List.convert_index_list_to_array(ids)
def xyz(v): return [v.x,v.y,v.z]
triangles=[]
colors=Counter()
for tid in ids:
    valid, *p = Q.get_triangle_positions(dynamic,tid)
    u1,u2,u3,uvvalid = Q.get_triangle_u_vs(dynamic,0,tid)
    _,n1,n2,n3,nvalid = Q.get_triangle_normals(dynamic,tid)
    _,c1,c2,c3,cvalid = Q.get_triangle_vertex_colors(dynamic,tid)
    for c in (c1,c2,c3): colors[tuple(round(getattr(c,k),3) for k in ('r','g','b','a'))]+=1
    triangles.append({'id':tid,'p':list(map(xyz,p)), 'uv':[[u.x,u.y] for u in (u1,u2,u3)],'n':list(map(xyz,(n1,n2,n3))), 'c':[[c.r,c.g,c.b,c.a] for c in (c1,c2,c3)]})
b = mesh.get_bounds()
summary={'bounds_origin':xyz(b.origin),'radius':b.sphere_radius, 'triangles':len(triangles), 'uv_sets':Q.get_num_uv_sets(dynamic),'colors':str(colors)}
(root/'mesh_analysis.json').write_text(json.dumps({'summary':summary,'triangles':triangles}),encoding='utf-8')
print(json.dumps(summary))
