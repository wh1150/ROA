"""Keep green on the crest of the original cosine, not a filled reaction disk."""
import unreal
E=unreal.MaterialEditingLibrary
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reference')
mi=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')
def n(name): return unreal.find_object(None,m.get_path_name()+':'+name)
def p(name): return next(x for x in unreal.ObjectIterator(unreal.MaterialExpressionScalarParameter) if x.get_outer()==m and str(x.get_editor_property('parameter_name'))==name)
crest=E.create_material_expression(m,unreal.MaterialExpressionCustom)
crest.set_editor_properties({'desc':'Adjacent green crest of original cosine hit signal',
 'code':'return pow(saturate(Wave/.75),12)*Mask*Alpha;',
 'output_type':unreal.CustomMaterialOutputType.CMOT_FLOAT1})
values={'Wave':n('MaterialExpressionConstantBiasScale_0'),'Mask':n('MaterialExpressionSphereMask_0'),'Alpha':n('MaterialExpressionCustom_3')}
entries=[]
for name in values:
 i=unreal.CustomInput();i.set_editor_property('input_name',name);entries.append(i)
crest.set_editor_property('inputs',entries)
for name,src in values.items(): assert E.connect_material_expressions(src,'',crest,name)
scaled=E.create_material_expression(m,unreal.MaterialExpressionMultiply)
scaled.set_editor_property('desc','Original hit WPO gain applied to green crest color')
assert E.connect_material_expressions(crest,'',scaled,'A')
assert E.connect_material_expressions(p('Hit_WPO'),'',scaled,'B')
line=next(x for x in unreal.ObjectIterator(unreal.MaterialExpressionMultiply) if x.get_outer()==m and x.get_editor_property('desc')=='Original Color_HitLine: authored vertex R times hit deformation')
assert E.connect_material_expressions(scaled,'',line,'B')
assert E.connect_material_expressions(crest,'',n('MaterialExpressionAdd_12'),'B')
phase=n('MaterialExpressionCustom_2')
phase.set_editor_property('code',phase.get_editor_property('code').replace('front+.065','front+.1'))
E.recompile_material(m)
E.set_material_instance_vector_parameter_value(mi,'Color_HitLine',unreal.LinearColor(.1,3,.25,1))
E.set_material_instance_scalar_parameter_value(mi,'Hit_FlowBrightness',8)
E.update_material_instance(mi)
print('Green shading restricted to original cosine crest; original cosine deformation unchanged.')
