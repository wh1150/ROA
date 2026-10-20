"""Keep every authored expression and wire; Niagara usage is the only material flag change."""
import unreal, json
from pathlib import Path
E=unreal.MaterialEditingLibrary
root='/Game/Ter/VFX/Combat/Shield/'
source=unreal.load_asset(root+'Materials/M_TerShield')
source_mi=unreal.load_asset(root+'Materials/MI_TerShield')
mesh=unreal.load_asset(root+'SM_TerShield')
def duplicate(src,path):
 if unreal.EditorAssetLibrary.does_asset_exist(path):return unreal.load_asset(path)
 return unreal.EditorAssetLibrary.duplicate_asset(src.get_path_name(),path)
m=duplicate(source,root+'Materials/M_TerShield_NativeHit')
m.set_editor_property('used_with_niagara_mesh_particles',True)
E.recompile_material(m)
assert unreal.EditorAssetLibrary.save_loaded_asset(m,only_if_is_dirty=False)
mi=duplicate(source_mi,root+'Materials/MI_TerShield_NativeHit')
E.set_material_instance_parent(mi,m)
# Only existing authored controls. No added mask, ring, UV, color or displacement nodes.
for name,value in {'Hit_Alpha':.5,'Hit_Time':.1,'Hit_Radius':100,'Hit_Hardness':0,
                   'Hit_WPO':10,'Color_Shield_Particle':0,'Ref':.05}.items():
 E.set_material_instance_scalar_parameter_value(mi,name,value)
for name,rgb in {'Color_Hit':(1,.03,.01),'Color_HitLine':(.02,8,.8),
 'Color_Line':(.1,1,.5),'Color_LineMask':(0,2,4),'Color_Shield':(.03,.08,.12)}.items():
 E.set_material_instance_vector_parameter_value(mi,name,unreal.LinearColor(*rgb,1))
mi.set_editor_property('preview_mesh',unreal.SoftObjectPath(mesh.get_path_name()))
E.update_material_instance(mi)
assert unreal.EditorAssetLibrary.save_loaded_asset(mi,only_if_is_dirty=False)
system=duplicate(unreal.load_asset(root+'NS_TerShield_Reaction'),root+'NS_TerShield_NativeHit')
renderer=None
for x in unreal.ObjectIterator():
 try:
  if unreal.Object.get_class(x).get_name()=='NiagaraMeshRendererProperties' and x.get_path_name().startswith(system.get_path_name()+':'):
   renderer=x;break
 except (TypeError,AttributeError):pass
assert renderer
entries=list(renderer.get_editor_property('meshes'))
entry=entries[0]
scale=1/mesh.get_bounds().sphere_radius
entry.set_editor_properties({'mesh':mesh,'scale':unreal.Vector(scale,scale,scale),
 'pivot_offset':-mesh.get_bounds().origin*scale})
renderer.set_editor_property('meshes',entries)
assert unreal.EditorAssetLibrary.save_loaded_asset(system,only_if_is_dirty=False)
# Read back every authored pin and output, not just the number of expressions.
changes=[];count=0
for src in unreal.ObjectIterator(unreal.MaterialExpression):
 if src.get_outer()!=source or isinstance(src,unreal.MaterialExpressionComment):continue
 dst=unreal.find_object(None,m.get_path_name()+':'+src.get_name())
 assert dst and dst.get_class()==src.get_class()
 count+=1
 a=[x.get_name() if x else None for x in E.get_inputs_for_material_expression(source,src)]
 b=[x.get_name() if x else None for x in E.get_inputs_for_material_expression(m,dst)]
 if a!=b:changes.append(src.get_name())
assert not changes,changes
outputs={}
for p in (unreal.MaterialProperty.MP_EMISSIVE_COLOR,unreal.MaterialProperty.MP_OPACITY,
          unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET,unreal.MaterialProperty.MP_REFRACTION):
 a=E.get_material_property_input_node(source,p);b=E.get_material_property_input_node(m,p)
 assert a.get_name()==b.get_name()
 outputs[str(p)]=a.get_name()
report={'source_nodes':count,'changed_connections':changes,'outputs':outputs,
        'mesh':mesh.get_path_name(),'material':m.get_path_name(),'MPC':'MPC_Shield.ShieldPos',
        'added_expressions':0,'only_material_flag_changed':'used_with_niagara_mesh_particles'}
(Path(__file__).parent/'native_mpc_verification.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report))
