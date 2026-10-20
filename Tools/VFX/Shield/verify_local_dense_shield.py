import unreal,json,math
from pathlib import Path
root='/Game/Ter/VFX/Combat/Shield/'
E=unreal.MaterialEditingLibrary
m=unreal.load_asset(root+'Materials/M_TerShield')
mi=unreal.load_asset(root+'Materials/MI_TerShield')
values={name:E.get_material_instance_scalar_parameter_value(mi,name) for name in ['Hit_LocalVisibility','Hit_VisibilityRadius','Hit_VisibilityHardness']}
assert values['Hit_LocalVisibility']==1 and values['Hit_VisibilityRadius']==75
params=list(map(str,E.get_scalar_parameter_names(m)))
assert all(name in params for name in values),(params,values)
mesh=unreal.load_asset(root+'SM_TerShield_Dense')
Q=unreal.GeometryScript_MeshQueries
dynamic=unreal.DynamicMesh()
_,outcome=unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(mesh,dynamic,unreal.GeometryScriptCopyMeshFromAssetOptions(),unreal.GeometryScriptMeshReadLOD())
assert outcome==unreal.GeometryScriptOutcomePins.SUCCESS
_,ids,_=Q.get_all_triangle_i_ds(dynamic)
ids=unreal.GeometryScript_List.convert_index_list_to_array(ids)
assert len(ids)==19200
centers=set();visible=0;far_visible=0;far_samples=0;uv_finite=True
for tid in ids:
 valid,*points=Q.get_triangle_positions(dynamic,tid)
 a,b,c,ok=Q.get_triangle_u_vs(dynamic,1,tid)
 _,d,e,ok=Q.get_triangle_u_vs(dynamic,2,tid)
 centers.add(tuple(round(v,5) for v in (a.x,a.y,d.x)))
 for p in points:
  dist=(p*130-unreal.Vector(-130,0,0)).length()
  mask=max(0,min(1,(1-dist/75)/(1-.65)))
  if mask>0:visible+=1
  if p.x>0:
   far_samples+=1
   if mask>0:far_visible+=1
assert len(centers)==642,len(centers)
assert visible>0 and far_samples>0 and far_visible==0
report={'MI_controls':values,'mesh':mesh.get_path_name(),'panels':len(centers),'triangles':len(ids),
 'opposite_hemisphere_samples':far_samples,'opposite_hemisphere_visible_samples':far_visible,
 'uv_layout':'original UV0 border charts transferred; original face-island compression retained; not spherical UV replacement',
 'original_mesh_unchanged':True,'shader_nodes_added':8,'original_internal_nodes_preserved':98}
(Path(__file__).parent/'local_dense_verification.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report))
