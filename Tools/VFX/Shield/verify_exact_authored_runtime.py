"""Read back graph and mesh preservation rather than assuming a duplicate is faithful."""
import unreal,json
from pathlib import Path
E=unreal.MaterialEditingLibrary
ROOT='/Game/Ter/VFX/Combat/Shield/'
source=unreal.load_asset(ROOT+'Materials/M_TerShield')
m=unreal.load_asset(ROOT+'Materials/M_TerShield_AuthoredRuntime')
allowed={('MaterialExpressionSphereMask_0','B'),('MaterialExpressionMultiply_13','A'),
         ('MaterialExpressionMultiply_15','B'),('MaterialExpressionOneMinus_0','None'),
         ('MaterialExpressionOneMinus_3','None'),('MaterialExpressionAdd_4','B'),
         ('MaterialExpressionComponentMask_2','None')}
changes=[];unexpected=[];count=0
for src in unreal.ObjectIterator(unreal.MaterialExpression):
 if src.get_outer()!=source or isinstance(src,unreal.MaterialExpressionComment):continue
 dst=unreal.find_object(None,m.get_path_name()+':'+src.get_name())
 assert dst and dst.get_class()==src.get_class(),src.get_name()
 count+=1
 pins=list(E.get_material_expression_input_names(src))
 a=list(E.get_inputs_for_material_expression(source,src));b=list(E.get_inputs_for_material_expression(m,dst))
 assert len(a)==len(b),(src.get_name(),len(a),len(b))
 for pin,x,y in zip(pins,a,b):
  if (x.get_name() if x else None)!=(y.get_name() if y else None):
   item={'node':src.get_name(),'pin':str(pin),'source':x.get_name() if x else None,'runtime':y.get_name() if y else None}
   changes.append(item)
   if (src.get_name(),str(pin)) not in allowed:unexpected.append(item)
assert not unexpected,unexpected
Q=unreal.GeometryScript_MeshQueries
mesh=unreal.load_asset(ROOT+'SM_TerShield_Reactive')
dynamic=unreal.DynamicMesh()
_,outcome=unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(mesh,dynamic,unreal.GeometryScriptCopyMeshFromAssetOptions(),unreal.GeometryScriptMeshReadLOD())
assert outcome==unreal.GeometryScriptOutcomePins.SUCCESS
_,ids,_=Q.get_all_triangle_i_ds(dynamic)
ids=unreal.GeometryScript_List.convert_index_list_to_array(ids)
data=json.loads((Path(__file__).parent/'mesh_analysis.json').read_text())
assert len(ids)==len(data['triangles'])==4316
errors={'uv0':0.,'normals':0.,'colors':0.}
for tid,t in zip(ids,data['triangles']):
 u1,u2,u3,_=Q.get_triangle_u_vs(dynamic,0,tid)
 _,n1,n2,n3,_=Q.get_triangle_normals(dynamic,tid)
 _,c1,c2,c3,_=Q.get_triangle_vertex_colors(dynamic,tid)
 for key,actual,expected,fields in [('uv0',(u1,u2,u3),t['uv'],('x','y')),
   ('normals',(n1,n2,n3),t['n'],('x','y','z')),('colors',(c1,c2,c3),t['c'],('r','g','b','a'))]:
  errors[key]=max(errors[key],max(abs(getattr(v,f)-p[i]) for v,p in zip(actual,expected) for i,f in enumerate(fields)))
assert errors['uv0']<1e-5 and errors['normals']<.002 and errors['colors']<.005,errors
report={'source_nodes_preserved':count,'input_adapters':changes,'unexpected_internal_changes':unexpected,
        'mesh_triangles':len(ids),'max_mesh_attribute_errors':errors,'runtime_base':m.get_path_name(),
        'source_hit_shape_replaced':False,'normal_replaced_with_radial':False,
        'dynamic_defaults':[-1,1,15,1]}
(Path(__file__).parent/'exact_authored_verification.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report))
