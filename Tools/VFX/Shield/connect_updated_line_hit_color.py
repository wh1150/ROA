"""Mirror the user's newly connected Color_HitLine branch on the runtime copy."""
import unreal
E=unreal.MaterialEditingLibrary
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reference');mi=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')
def n(name):
 x=unreal.find_object(None,m.get_path_name()+':'+name);assert x,name;return x
def bydesc(desc,cls):return next((x for x in unreal.ObjectIterator(cls) if x.get_outer()==m and x.get_editor_property('desc')==desc),None)
def mul(desc,a,b):
 x=bydesc(desc,unreal.MaterialExpressionMultiply) or E.create_material_expression(m,unreal.MaterialExpressionMultiply)
 x.set_editor_property('desc',desc)
 assert E.connect_material_expressions(a,'',x,'A');assert E.connect_material_expressions(b,'',x,'B');return x
uv3=next(x for x in unreal.ObjectIterator(unreal.MaterialExpressionTextureCoordinate) if x.get_outer()==m and x.get_editor_property('coordinate_index')==3)
face=bydesc('Authored white face channel G from preserved mesh data',unreal.MaterialExpressionCustom) or E.create_material_expression(m,unreal.MaterialExpressionCustom)
face.set_editor_properties({'desc':'Authored white face channel G from preserved mesh data','code':'return saturate(Encoded.y-Encoded.x);','output_type':unreal.CustomMaterialOutputType.CMOT_FLOAT1})
i=unreal.CustomInput();i.set_editor_property('input_name','Encoded');face.set_editor_property('inputs',[i]);assert E.connect_material_expressions(uv3,'',face,'Encoded')
gap=bydesc('Authored gap mask excluding white faces',unreal.MaterialExpressionOneMinus) or E.create_material_expression(m,unreal.MaterialExpressionOneMinus)
gap.set_editor_property('desc','Authored gap mask excluding white faces');assert E.connect_material_expressions(face,'',gap,'None')
color=next((x for x in unreal.ObjectIterator(unreal.MaterialExpressionVectorParameter) if x.get_outer()==m and str(x.get_editor_property('parameter_name'))=='Color_HitLine'),None)
if not color:
 color=E.create_material_expression(m,unreal.MaterialExpressionVectorParameter);color.set_editor_properties({'parameter_name':'Color_HitLine','default_value':unreal.LinearColor(0,8,18,1),'group':'FX'})
wave=mul('Original line hit branch: mesh gap times authored hit deformation',gap,n('MaterialExpressionMultiply_18'))
colored=mul('Original Color_HitLine branch',wave,color)
add=bydesc('Original Add_13 line-hit plus basic-hit branches',unreal.MaterialExpressionAdd) or E.create_material_expression(m,unreal.MaterialExpressionAdd)
add.set_editor_property('desc','Original Add_13 line-hit plus basic-hit branches')
assert E.connect_material_expressions(colored,'',add,'A')
assert E.connect_material_expressions(n('MaterialExpressionMultiply_23'),'',add,'B')
assert E.connect_material_expressions(add,'',n('MaterialExpressionAdd_11'),'A')
for desc in ('Original hit and boundary motion emphasized on mesh gap lines','Readability of original mesh seams on localized hit'):
 target=bydesc(desc,unreal.MaterialExpressionCustom);assert target,desc
 assert E.connect_material_expressions(face,'',target,'MeshRed')
for name,value in {'Color_Line':(0,22,5),'Color_HitLine':(0,8,18),'Color_Hit':(18,.5,.2)}.items():E.set_material_instance_vector_parameter_value(mi,name,unreal.LinearColor(*value,1))
E.recompile_material(m);E.update_material_instance(mi)
for a in (m,mi):assert unreal.EditorAssetLibrary.save_loaded_asset(a,only_if_is_dirty=False)
print('New source Color_HitLine branch mirrored with gap-only mask. Green flow, cyan/blue seam hit, red original-boundary shockwave. Original material untouched.')
