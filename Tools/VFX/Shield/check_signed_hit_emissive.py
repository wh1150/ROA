import unreal,json
E=unreal.MaterialEditingLibrary;m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield')
def n(name):return unreal.find_object(None,m.get_path_name()+':'+name)
add=n('MaterialExpressionAdd_8');bias=n('MaterialExpressionConstantBiasScale_0');cos=n('MaterialExpressionCosine_0')
report={'add_const_b':add.get_editor_property('const_b'),'bias':bias.get_editor_property('bias'),
 'scale':bias.get_editor_property('scale'),'cos_period':cos.get_editor_property('period'),
 'emissive_hit_inputs':[x.get_name() if x else None for x in E.get_inputs_for_material_expression(m,n('MaterialExpressionMultiply_23'))],
 'emissive_line_inputs':[x.get_name() if x else None for x in E.get_inputs_for_material_expression(m,n('MaterialExpressionMultiply_16'))]}
report['wave_range']=[(-1+report['add_const_b']+report['bias'])*report['scale'],(1+report['add_const_b']+report['bias'])*report['scale']]
report['emissive_hit_input_outputs']=list(E.get_material_expression_output_names(n('MaterialExpressionMultiply_23')))
print(json.dumps(report))
