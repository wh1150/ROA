import unreal
E=unreal.MaterialEditingLibrary
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reference');mi=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')
old=next((x for x in unreal.ObjectIterator(unreal.MaterialExpressionCustom) if x.get_outer()==m and x.get_editor_property('desc')=='Thin shading from original cosine wave; original deformation unchanged'),None)
if old:
 zero=E.create_material_expression(m,unreal.MaterialExpressionConstant);zero.set_editor_properties({'r':0,'desc':'Cosine shading disabled; authored boundary supplies impact color'})
 for name,pin in [('MaterialExpressionAdd_12','B'),('MaterialExpressionMultiply_23','B')]:assert E.connect_material_expressions(zero,'',unreal.find_object(None,m.get_path_name()+':'+name),pin)
 E.delete_material_expression(m,old)
 oldparam=next((x for x in unreal.ObjectIterator(unreal.MaterialExpressionScalarParameter) if x.get_outer()==m and str(x.get_editor_property('parameter_name'))=='Hit_LineSharpness'),None)
 if oldparam:E.delete_material_expression(m,oldparam)
 mi.set_editor_property('scalar_parameter_values',[x for x in mi.get_editor_property('scalar_parameter_values') if str(x.parameter_info.name)!='Hit_LineSharpness'])
E.recompile_material(m);E.update_material_instance(mi)
for a in (m,mi):assert unreal.EditorAssetLibrary.save_loaded_asset(a,only_if_is_dirty=False)
print('Removed obsolete added cosine-ring control; original cosine deformation retained')
