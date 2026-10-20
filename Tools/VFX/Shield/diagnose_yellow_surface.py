"""Read-only graph, MI and live MID color/refraction inspection."""
import unreal,json
E=unreal.MaterialEditingLibrary;root='/Game/Ter/VFX/Combat/Shield/'
m=unreal.load_asset(root+'Materials/M_TerShield');mi=unreal.load_asset(root+'Materials/MI_TerShield')
report={'MI_vectors':{str(p.parameter_info.name):[p.parameter_value.r,p.parameter_value.g,p.parameter_value.b,p.parameter_value.a] for p in mi.get_editor_property('vector_parameter_values')},
 'MI_scalars':{str(p.parameter_info.name):p.parameter_value for p in mi.get_editor_property('scalar_parameter_values')},'graph':[],'live_mids':[]}
seen=set()
def visit(n):
 if not n or n.get_name() in seen:return
 seen.add(n.get_name());parents=list(E.get_inputs_for_material_expression(m,n))
 row={'name':n.get_name(),'type':n.get_class().get_name(),'inputs':[p.get_name() if p else None for p in parents]}
 for prop in ['parameter_name','default_value','constant','code']:
  try:row[prop]=str(n.get_editor_property(prop))
  except Exception:pass
 report['graph'].append(row)
 for p in parents:visit(p)
visit(E.get_material_property_input_node(m,unreal.MaterialProperty.MP_EMISSIVE_COLOR))
for mid in unreal.ObjectIterator(unreal.MaterialInstanceDynamic):
 parent=mid.get_editor_property('parent')
 if parent and parent.get_name()=='MI_TerShield':
  report['live_mids'].append({'name':mid.get_path_name(),'vectors':{str(p.parameter_info.name):str(p.parameter_value) for p in mid.get_editor_property('vector_parameter_values')}})
from pathlib import Path
(Path(__file__).parent/'yellow_surface_diagnosis.json').write_text(json.dumps(report,indent=2))
print(json.dumps({'MI_vectors':report['MI_vectors'],'MI_scalars':report['MI_scalars'],'live_mids':report['live_mids'],'graph_nodes':len(seen)}))
