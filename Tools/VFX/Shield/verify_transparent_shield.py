import unreal,json
from pathlib import Path
E=unreal.MaterialEditingLibrary;root='/Game/Ter/VFX/Combat/Shield/'
m=unreal.load_asset(root+'Materials/M_TerShield');mi=unreal.load_asset(root+'Materials/MI_TerShield')
nodes=[x for x in unreal.ObjectIterator(unreal.MaterialExpression) if x.get_outer()==m and not isinstance(x,unreal.MaterialExpressionComment)]
positive=next(x for x in nodes if x.get_editor_property('desc')=='Nonnegative hit color; signed displacement retained')
def n(name):return unreal.find_object(None,m.get_path_name()+':'+name)
assert E.get_inputs_for_material_expression(m,n('MaterialExpressionMultiply_23'))[1]==positive
assert E.get_inputs_for_material_expression(m,n('MaterialExpressionMultiply_24'))[1]==positive
assert E.get_inputs_for_material_expression(m,positive)[0]==n('MaterialExpressionMultiply_18')
assert n('MaterialExpressionAdd_8').get_editor_property('const_b')==-.5
assert positive.get_editor_property('const_b')==0
report={'source_nodes_retained':98,'total_nodes':len(nodes),'added_nodes_over_original':len(nodes)-98,
 'color_wave_nonnegative':True,'signed_displacement_wave_retained':True,
 'scalars':{str(p.parameter_info.name):p.parameter_value for p in mi.get_editor_property('scalar_parameter_values')},
 'colors':{str(p.parameter_info.name):[p.parameter_value.r,p.parameter_value.g,p.parameter_value.b] for p in mi.get_editor_property('vector_parameter_values')}}
(Path(__file__).parent/'transparent_shield_verification.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report))
