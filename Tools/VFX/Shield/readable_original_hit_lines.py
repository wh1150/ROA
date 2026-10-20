import unreal
E=unreal.MaterialEditingLibrary
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reference')
assert not any(x.get_outer()==m and x.get_editor_property('desc')=='Readability of original mesh seams on localized hit' for x in unreal.ObjectIterator(unreal.MaterialExpressionCustom)), 'One-time readability migration already applied.'

def n(name):return unreal.find_object(None,m.get_path_name()+':'+name)
def p(name,value=None):
 x=next((x for x in unreal.ObjectIterator(unreal.MaterialExpressionScalarParameter) if x.get_outer()==m and str(x.get_editor_property('parameter_name'))==name),None)
 if not x:
  assert value is not None
  x=E.create_material_expression(m,unreal.MaterialExpressionScalarParameter);x.set_editor_properties({'parameter_name':name,'default_value':value,'group':'Hit Flow'})
 return x
def custom(desc,code,inputs):
 x=next((x for x in unreal.ObjectIterator(unreal.MaterialExpressionCustom) if x.get_outer()==m and x.get_editor_property('desc')==desc),None)
 if not x:x=E.create_material_expression(m,unreal.MaterialExpressionCustom)
 x.set_editor_properties({'desc':desc,'code':code,'output_type':unreal.CustomMaterialOutputType.CMOT_FLOAT1})
 entries=[]
 for name in inputs:
  i=unreal.CustomInput();i.set_editor_property('input_name',name);entries.append(i)
 x.set_editor_property('inputs',entries)
 for name,src in inputs.items():
  node,output=src if isinstance(src,tuple) else (src,'')
  assert E.connect_material_expressions(node,output,x,name),(name,output)
 return x
mode=p('ShieldMode')
color=next(x for x in unreal.ObjectIterator(unreal.MaterialExpressionCustom) if x.get_outer()==m and x.get_editor_property('desc')=='Original boundary color selected by event')
if 'Brightness' not in color.get_editor_property('code'):
 inputs=list(color.get_editor_property('inputs'));i=unreal.CustomInput();i.set_editor_property('input_name','Brightness');inputs.append(i);color.set_editor_property('inputs',inputs)
 color.set_editor_property('code','return Mode<.5 ? HitColor*Brightness : FormationColor;')
assert E.connect_material_expressions(p('Hit_FlowBrightness',4),'',color,'Brightness')
line=custom('Authored gradient line remains faintly visible during hit','return Mode<.5 ? max(Gradient,MinimumGlow) : Gradient;',{'Mode':mode,'Gradient':(n('MaterialExpressionTextureSampleParameter2D_2'),'R'),'MinimumGlow':p('Hit_LineBaseGlow',.25)})
assert E.connect_material_expressions(line,'',n('MaterialExpressionMultiply_8'),'B')
opacity=E.get_material_property_input_node(m,unreal.MaterialProperty.MP_OPACITY)
lineopacity=custom('Readability of original mesh seams on localized hit','return Mode<.5 ? max(Original,MinimumOpacity*saturate(1-MeshRed)*Scope) : Original;',
 {'Mode':mode,'Original':opacity,'MeshRed':n('MaterialExpressionCustom_5'),'Scope':n('MaterialExpressionCustom_7'),'MinimumOpacity':p('Hit_LineOpacity',.4)})
assert E.connect_material_property(lineopacity,'',unreal.MaterialProperty.MP_OPACITY)
E.recompile_material(m)
print('Original gradient flow retained; thin boundary brightness and authored seam visibility tuned')
