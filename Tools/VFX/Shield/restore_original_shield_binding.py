"""Use the user's original M/MI and stop animating the unrelated UV band on hit."""
import unreal,json
E=unreal.MaterialEditingLibrary; A=unreal.EditorAssetLibrary
root='/Game/Ter/VFX/Combat/Shield/'
m=unreal.load_asset(root+'Materials/M_TerShield')
mi=unreal.load_asset(root+'Materials/MI_TerShield')
editors=unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
for asset in (m,mi):editors.close_all_editors_for_asset(asset)
def graph():
 result={}
 for x in unreal.ObjectIterator(unreal.MaterialExpression):
  if x.get_outer()!=m or isinstance(x,unreal.MaterialExpressionComment):continue
  result[x.get_name()]=[v.get_name() if v else None for v in E.get_inputs_for_material_expression(m,x)]
 return result
before=graph()
colors_before={str(x.parameter_info.name):[x.parameter_value.r,x.parameter_value.g,x.parameter_value.b,x.parameter_value.a] for x in mi.get_editor_property('vector_parameter_values')}
if not m.get_editor_property('used_with_niagara_mesh_particles'):
 m.set_editor_property('used_with_niagara_mesh_particles',True)
 E.recompile_material(m)
 assert A.save_loaded_asset(m,only_if_is_dirty=False)
# The component is spawned only for shield damage. Keep native hit opacity
# nonzero on its MI; Niagara ParticleColor.A handles the event fade.
E.set_material_instance_scalar_parameter_value(mi,'Hit_Alpha',.05)
E.update_material_instance(mi)
assert A.save_loaded_asset(mi,only_if_is_dirty=False)
system=unreal.load_asset(root+'NS_TerShield_NativeHit')
curves=[]
for x in unreal.ObjectIterator():
 try:
  if unreal.Object.get_class(x).get_name()=='NiagaraDataInterfaceCurve' and x.get_path_name().startswith(system.get_path_name()+':') and x.get_name()=='FloatFromCurve002_FloatCurve':curves.append(x)
 except (TypeError,AttributeError):pass
assert len(curves)==1,[x.get_path_name() for x in curves]
curve=curves[0].get_editor_property('curve')
keys=list(curve.get_editor_property('keys'))
for key in keys:key.set_editor_property('value',-1)
curve.set_editor_property('keys',keys)
curves[0].set_editor_property('curve',curve)
assert A.save_loaded_asset(system,only_if_is_dirty=False)
assert graph()==before,'Original material graph was changed'
colors_after={str(x.parameter_info.name):[x.parameter_value.r,x.parameter_value.g,x.parameter_value.b,x.parameter_value.a] for x in mi.get_editor_property('vector_parameter_values')}
assert colors_before==colors_after,'User colors must remain on their authored controls'
print(json.dumps({'original_material':m.get_path_name(),'original_instance':mi.get_path_name(),
 'original_nodes_preserved':len(before),'original_connections_changed':False,'user_colors_preserved':colors_after,
 'Hit_Alpha':.05,'Index0_R':-1,'color_roles':{
 'Color_Hit':'MPC local hit field','Color_HitLine':'hit response on inverted vertex R seams',
 'Color_LineMask':'UV flow/formation mask','Color_Line':'baseline textured seams'}}))
