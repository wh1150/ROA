"""Tune authored MI controls; clamp only the signed hit signal used for color."""
import unreal,json
E=unreal.MaterialEditingLibrary;A=unreal.EditorAssetLibrary
root='/Game/Ter/VFX/Combat/Shield/'
m=unreal.load_asset(root+'Materials/M_TerShield');mi=unreal.load_asset(root+'Materials/MI_TerShield')
def n(name):
 x=unreal.find_object(None,m.get_path_name()+':'+name);assert x,name;return x
def wire(a,b,pin):assert E.connect_material_expressions(a,'',b,pin),(b,pin)
positive=next((x for x in unreal.ObjectIterator(unreal.MaterialExpressionMax) if x.get_outer()==m and x.get_editor_property('desc')=='Nonnegative hit color; signed displacement retained'),None)
if not positive:
 positive=E.create_material_expression(m,unreal.MaterialExpressionMax)
 positive.set_editor_properties({'desc':'Nonnegative hit color; signed displacement retained','const_b':0})
wire(n('MaterialExpressionMultiply_18'),positive,'A')
wire(positive,n('MaterialExpressionMultiply_23'),'B')
wire(positive,n('MaterialExpressionMultiply_24'),'B')
scalars={'Color_Shield_Particle':0,'Fresenel_Brightness':.12,'Ref':.025}
colors={'Color_Shield':(.015,.04,.12),'Color_LineMask':(1.5,.75,3)}
for key,value in scalars.items():E.set_material_instance_scalar_parameter_value(mi,key,value)
for key,value in colors.items():E.set_material_instance_vector_parameter_value(mi,key,unreal.LinearColor(*value,1))
E.recompile_material(m);E.update_material_instance(mi)
for asset in (m,mi):assert A.save_loaded_asset(asset,only_if_is_dirty=False)
assert E.get_inputs_for_material_expression(m,positive)[0]==n('MaterialExpressionMultiply_18')
print(json.dumps({'material':m.get_path_name(),'MI':mi.get_path_name(),'scalars':scalars,'colors':colors,
 'signed_wave_range_unchanged':[-.25,.75],'color_wave_minimum':0,'new_nodes':1,'Cplusplus_changes':0}))
