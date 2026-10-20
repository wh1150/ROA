import unreal
E=unreal.MaterialEditingLibrary
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reference')
def n(name):return unreal.find_object(None,m.get_path_name()+':'+name)
def scalar(name,value):
 x=next((x for x in unreal.ObjectIterator(unreal.MaterialExpressionScalarParameter) if x.get_outer()==m and str(x.get_editor_property('parameter_name'))==name),None)
 if not x:x=E.create_material_expression(m,unreal.MaterialExpressionScalarParameter);x.set_editor_properties({'parameter_name':name,'default_value':value,'group':'Hit Flow'})
 return x
sharp=scalar('Hit_FlowSharpness',18)
mode=scalar('ShieldMode',0)
select=next((x for x in unreal.ObjectIterator(unreal.MaterialExpressionCustom) if x.get_outer()==m and x.get_editor_property('desc')=='Original Power_2 hit width control'),None)
if not select:select=E.create_material_expression(m,unreal.MaterialExpressionCustom)
select.set_editor_properties({'desc':'Original Power_2 hit width control','code':'return Mode<.5 ? Sharpness : 5;','output_type':unreal.CustomMaterialOutputType.CMOT_FLOAT1})
inputs=[]
for name in ('Mode','Sharpness'):
 i=unreal.CustomInput();i.set_editor_property('input_name',name);inputs.append(i)
select.set_editor_property('inputs',inputs)
assert E.connect_material_expressions(mode,'',select,'Mode')
assert E.connect_material_expressions(sharp,'',select,'Sharpness')
assert E.connect_material_expressions(select,'',n('MaterialExpressionPower_2'),'Exp')
assert E.connect_material_expressions(n('MaterialExpressionTime_0'),'',n('MaterialExpressionMultiply_0'),'A')
E.recompile_material(m)
print('Narrower original Power boundary on hit; authored Time panners restored')
