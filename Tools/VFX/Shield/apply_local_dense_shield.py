"""Add only final hit visibility; preserve source UV chart semantics on dense panels."""
import unreal,json
from pathlib import Path
root='/Game/Ter/VFX/Combat/Shield/'
A=unreal.EditorAssetLibrary; E=unreal.MaterialEditingLibrary
m=unreal.load_asset(root+'Materials/M_TerShield')
mi=unreal.load_asset(root+'Materials/MI_TerShield')
def node(cls,desc,**props):
 for x in unreal.ObjectIterator(unreal.MaterialExpression):
  if x.get_outer()==m and x.get_editor_property('desc')==desc:return x
 x=E.create_material_expression(m,cls)
 x.set_editor_properties(dict(props,desc=desc))
 return x
def wire(a,b,pin,out=''):
 assert E.connect_material_expressions(a,out,b,pin),(b,pin)
def param(name,value):
 return node(unreal.MaterialExpressionScalarParameter,name,parameter_name=name,default_value=value,group='Hit visibility')
originals={x.get_name():[v.get_name() if v else None for v in E.get_inputs_for_material_expression(m,x)]
 for x in unreal.ObjectIterator(unreal.MaterialExpression) if x.get_outer()==m and not isinstance(x,unreal.MaterialExpressionComment)}
world=node(unreal.MaterialExpressionWorldPosition,'Local visibility: undeformed world position',world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
collection=unreal.find_object(None,m.get_path_name()+':MaterialExpressionComponentMask_3')
assert collection
mask=node(unreal.MaterialExpressionSphereMask,'Local visibility: soft contact patch')
wire(world,mask,'A');wire(collection,mask,'B')
wire(param('Hit_VisibilityRadius',75),mask,'Radius')
wire(param('Hit_VisibilityHardness',.65),mask,'Hardness')
scope=node(unreal.MaterialExpressionLinearInterpolate,'Local visibility: optional final output gate',const_a=1)
wire(mask,scope,'B');wire(param('Hit_LocalVisibility',0),scope,'Alpha')
for prop,label in [(unreal.MaterialProperty.MP_EMISSIVE_COLOR,'Emissive'),(unreal.MaterialProperty.MP_OPACITY,'Opacity')]:
 desc='Local visibility: '+label
 gate=None
 for x in unreal.ObjectIterator(unreal.MaterialExpressionMultiply):
  if x.get_outer()==m and x.get_editor_property('desc')==desc:gate=x
 if gate is None:
  src=E.get_material_property_input_node(m,prop)
  out=E.get_material_property_input_node_output_name(m,prop)
  gate=node(unreal.MaterialExpressionMultiply,desc)
  wire(src,gate,'A',out)
 wire(scope,gate,'B')
 assert E.connect_material_property(gate,'',prop)
for name,value in {'Hit_LocalVisibility':1,'Hit_VisibilityRadius':75,'Hit_VisibilityHardness':.65}.items():
 E.set_material_instance_scalar_parameter_value(mi,name,value)
E.recompile_material(m);E.update_material_instance(mi)
for asset in (m,mi):assert A.save_loaded_asset(asset,only_if_is_dirty=False)
for name,inputs in originals.items():
 x=unreal.find_object(None,m.get_path_name()+':'+name)
 assert inputs==[v.get_name() if v else None for v in E.get_inputs_for_material_expression(m,x)],name

b=json.loads((Path(__file__).parent/'dense_tile_buffers.json').read_text())
meshpath=root+'SM_TerShield_Dense'
mesh=unreal.load_asset(meshpath) if A.does_asset_exist(meshpath) else A.duplicate_asset(root+'SM_TerShield',meshpath)
buffers=unreal.GeometryScriptSimpleMeshBuffers()
buffers.set_editor_properties({'vertices':[unreal.Vector(*v) for v in b['vertices']],
 'normals':[unreal.Vector(*v) for v in b['normals']],
 'uv0':[unreal.Vector2D(*v) for v in b['uv0']], 'uv1':[unreal.Vector2D(*v) for v in b['uv1']],
 'uv2':[unreal.Vector2D(*v) for v in b['uv2']], 'uv3':[unreal.Vector2D(*v) for v in b['uv3']],
 'vertex_colors':[unreal.LinearColor(*v) for v in b['colors']], 'triangles':[unreal.IntVector(*v) for v in b['triangles']]})
dynamic=unreal.DynamicMesh();unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dynamic,buffers)
_,outcome=unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(dynamic,mesh,unreal.GeometryScriptCopyMeshToAssetOptions(),unreal.GeometryScriptMeshWriteLOD())
assert outcome==unreal.GeometryScriptOutcomePins.SUCCESS
sub=unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
settings=sub.get_lod_build_settings(mesh,0)
settings.set_editor_properties({'recompute_normals':False,'recompute_tangents':False,'use_full_precision_u_vs':True,'generate_lightmap_u_vs':False})
sub.set_lod_build_settings(mesh,0,settings)
assert A.save_loaded_asset(mesh,only_if_is_dirty=False)
updated=[]
for name in ['NS_TerShield_NativeHit','NS_TerShield_Reaction']:
 system=unreal.load_asset(root+name)
 for x in unreal.ObjectIterator():
  try:
   if unreal.Object.get_class(x).get_name()!='NiagaraMeshRendererProperties' or not x.get_path_name().startswith(system.get_path_name()+':'):continue
  except (TypeError,AttributeError):continue
  entries=list(x.get_editor_property('meshes'))
  entries[0].set_editor_properties({'mesh':mesh,'scale':unreal.Vector(1,1,1),'pivot_offset':unreal.Vector(0,0,0)})
  x.set_editor_property('meshes',entries);updated.append(name)
 assert A.save_loaded_asset(system,only_if_is_dirty=False)
assert set(updated)=={'NS_TerShield_NativeHit','NS_TerShield_Reaction'},updated
print(json.dumps({'source_internal_connections_preserved':len(originals),'visibility_radius_cm':75,'dense_mesh':meshpath,'panels':b['tile_count'],'updated_systems':updated}))
