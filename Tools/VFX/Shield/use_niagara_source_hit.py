"""Drive the intact source hit from Niagara's material parameter stream."""
import unreal
E=unreal.MaterialEditingLibrary
root='/Game/Ter/VFX/Combat/Shield/Materials/'
m=unreal.load_asset(root+'M_TerShield_AuthoredRuntime')
mi=unreal.load_asset(root+'MI_TerShield_Reference')
editors=unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
for asset in (m,mi):editors.close_all_editors_for_asset(asset)
def n(name):
 x=unreal.find_object(None,m.get_path_name()+':'+name);assert x,name;return x
def desc(label):return next(x for x in unreal.ObjectIterator(unreal.MaterialExpressionCustom) if x.get_outer()==m and x.get_editor_property('desc')==label)
def p(name):return next(x for x in unreal.ObjectIterator(unreal.MaterialExpressionScalarParameter) if x.get_outer()==m and str(x.get_editor_property('parameter_name'))==name)
def custom(label,code,inputs,kind=unreal.CustomMaterialOutputType.CMOT_FLOAT1):
 x=E.create_material_expression(m,unreal.MaterialExpressionCustom)
 x.set_editor_properties({'desc':label,'code':code,'output_type':kind})
 entries=[]
 for name in inputs:
  entry=unreal.CustomInput();entry.set_editor_property('input_name',name);entries.append(entry)
 x.set_editor_property('inputs',entries)
 for name,node in inputs.items():assert E.connect_material_expressions(node,'',x,name)
 return x
assert not any(x.get_outer()==m and x.get_editor_property('desc')=='Niagara particle clock for shield events' for x in unreal.ObjectIterator(unreal.MaterialExpressionCustom)), 'Already applied.'
dp=E.create_material_expression(m,unreal.MaterialExpressionDynamicParameter)
dp.set_editor_properties({'parameter_index':1,'default_value':unreal.LinearColor(1.8,1,0,0),
                          'desc':'Niagara index 1 R: descending age curve, scale 2, lifetime 2s'})
clock=custom('Niagara particle clock for shield events','return max(0,2-CurveClock);',{'CurveClock':dp})
for x in list(unreal.ObjectIterator(unreal.MaterialExpressionCustom)):
 if x.get_outer()!=m or x==clock:continue
 names=[str(i.get_editor_property('input_name')) for i in x.get_editor_property('inputs')]
 if 'Age' in names:assert E.connect_material_expressions(clock,'',x,'Age')

# R keeps the source creation branch closed during impact. The source's existing
# SphereMask/Cosine/Hit_Alpha opacity alone exposes the local hit; no extra cap.
for name in ('MaterialExpressionDynamicParameter_0','MaterialExpressionDynamicParameter_2'):
 n(name).set_editor_property('default_value',unreal.LinearColor(1.2,1,15,1))
formation=desc('Restore animates original DynamicParameter R')
formation.set_editor_property('code','if(Mode<1.5) return DynamicR; float t=saturate(Age/Duration); return lerp(DynamicR,-2.25,smoothstep(0,.65,t));')
scope=desc('Visibility only: original hit shape remains untouched')
scope.set_editor_property('code','float t=saturate(Age/Duration); if(Mode>1.5) return 1-smoothstep(.78,1,t); if(Mode>.5) return (1-step(Patch,length(normalize(float3(TileXY,TileData.x))-normalize(Hit))))*(1-smoothstep(.55,.98,t))*smoothstep(0,.02,t); return 1;')
mode=p('ShieldMode')
for prop,source,kind in ((unreal.MaterialProperty.MP_EMISSIVE_COLOR,n('MaterialExpressionAdd_11'),unreal.CustomMaterialOutputType.CMOT_FLOAT3),
                        (unreal.MaterialProperty.MP_OPACITY,n('MaterialExpressionMultiply_7'),unreal.CustomMaterialOutputType.CMOT_FLOAT1)):
 previous=E.get_material_property_input_node(m,prop)
 select=custom('Unmodified authored impact output '+str(prop),
               'return Mode<.5 ? Original : OtherEvent;',
               {'Mode':mode,'Original':source,'OtherEvent':previous},kind)
 assert E.connect_material_property(select,'',prop)
E.recompile_material(m)
assert unreal.EditorAssetLibrary.save_loaded_asset(m,only_if_is_dirty=False)
for name,value in {'Hit_Radius':70,'Hit_WPO':25,'Hit_Alpha':.5,'Ref':.05}.items():
 E.set_material_instance_scalar_parameter_value(mi,name,value)
for name,rgb in {'Color_HitLine':(16,.02,.005),'Color_Hit':(0,1,.1),
                 'Color_Line':(.1,1,.5),'Color_LineMask':(0,2,4),'Color_Shield':(.05,.1,.2)}.items():
 E.set_material_instance_vector_parameter_value(mi,name,unreal.LinearColor(*rgb,1))
E.update_material_instance(mi)
assert unreal.EditorAssetLibrary.save_loaded_asset(mi,only_if_is_dirty=False)
print('Niagara DP1 clock drives event age; DP0 R hides creation during impact. Impact uses native Add_11 / Multiply_7 outputs without scope or gain correction.')
