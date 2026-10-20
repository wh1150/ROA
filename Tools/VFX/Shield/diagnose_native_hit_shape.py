"""Read-only topology and amplitude diagnosis of the authored hit."""
import unreal,json,math
from pathlib import Path
E=unreal.MaterialEditingLibrary
root='/Game/Ter/VFX/Combat/Shield/Materials/'
for suffix in ('','_NativeHit'):
 m=unreal.load_asset(root+'M_TerShield'+suffix)
 print('GRAPH',m.get_name())
 for name,props in {
 'MaterialExpressionWorldPosition_0':['world_position_shader_offset'],
 'MaterialExpressionComponentMask_3':['r','g','b','a'],
 'MaterialExpressionSphereMask_0':['hardness_percent','attenuation_radius'],
 'MaterialExpressionCosine_0':['period'],
 'MaterialExpressionAdd_8':['const_b'],
 'MaterialExpressionConstantBiasScale_0':['bias','scale'],
 'MaterialExpressionMultiply_13':['const_b'],
 'MaterialExpressionFresnel_0':['exponent','base_reflect_fraction']}.items():
  x=unreal.find_object(None,m.get_path_name()+':'+name)
  if not x:continue
  vals={}
  for prop in props:
   try:vals[prop]=str(x.get_editor_property(prop))
   except:pass
  print(name,vals,'inputs',[y.get_name() if y else None for y in E.get_inputs_for_material_expression(m,x)])
 # Traverse all ancestors of the authored hit, stopping at the independent flow branch.
 x=unreal.find_object(None,m.get_path_name()+':MaterialExpressionMultiply_18')
 seen=set()
 def visit(x):
  if not x or x.get_name() in seen:return
  seen.add(x.get_name())
  for y in E.get_inputs_for_material_expression(m,x):visit(y)
 visit(x)
 print('HIT_ANCESTORS',sorted(seen))
data=json.loads((Path(__file__).parent/'mesh_analysis.json').read_text())
origin=data['summary']['bounds_origin'];groups={}
for t in data['triangles']:
 for p,n,c in zip(t['p'],t['n'],t['c']):
  key='face' if c[1]>.5 else ('bevel' if c[0]>.5 else 'gap')
  d=[p[i]-origin[i] for i in range(3)];length=math.sqrt(sum(v*v for v in d))
  groups.setdefault(key,[]).append(sum(d[i]*n[i] for i in range(3))/length)
print('NORMAL_RADIAL_DOT', {k:{'min':min(v),'mean':sum(v)/len(v),'max':max(v)} for k,v in groups.items()})
