"""Read-only discovery and reference impact report before shield cleanup."""
import unreal,json
from pathlib import Path
E=unreal.MaterialEditingLibrary; A=unreal.EditorAssetLibrary
root='/Game/Ter/VFX/Combat/Shield'
assets=A.list_assets(root,recursive=True,include_folder=False)
report={'assets':{},'materials':{}}
for path in assets:
 data=A.find_asset_data(path)
 kind=str(data.asset_class_path.asset_name)
 if kind in ('Material','MaterialInstanceConstant','NiagaraSystem','NiagaraEmitter','StaticMesh'):
  report['assets'][path]={'class':kind,'referencers':list(A.find_package_referencers_for_asset(path,load_assets_to_confirm=True))}
for name in ('M_TerShield','M_TerShield_AuthoredRuntime','M_TerShield_NativeHit'):
 m=unreal.load_asset(root+'/Materials/'+name)
 params={}
 for n in unreal.ObjectIterator(unreal.MaterialExpressionVectorParameter):
  if n.get_outer()==m:
   params[n.get_name()]={'parameter':str(n.get_editor_property('parameter_name')),'default':str(n.get_editor_property('default_value'))}
 links={}
 for node_name in ('MaterialExpressionMultiply_16','MaterialExpressionMultiply_22','MaterialExpressionMultiply_23','MaterialExpressionMultiply_24'):
  n=unreal.find_object(None,m.get_path_name()+':'+node_name)
  if n:links[node_name]=[x.get_name() if x else None for x in E.get_inputs_for_material_expression(m,n)]
 report['materials'][name]={'colors':params,'color_connections':links}
for name in ('MI_TerShield','MI_TerShield_NativeHit','MI_TerShield_Reference'):
 mi=unreal.load_asset(root+'/Materials/'+name)
 report['materials'][name]={'parent':mi.get_editor_property('parent').get_path_name(),
 'scalars':{str(x.parameter_info.name):x.parameter_value for x in mi.get_editor_property('scalar_parameter_values')},
 'colors':{str(x.parameter_info.name):[x.parameter_value.r,x.parameter_value.g,x.parameter_value.b,x.parameter_value.a] for x in mi.get_editor_property('vector_parameter_values')}}
(Path(__file__).parent/'cleanup_discovery.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report))
