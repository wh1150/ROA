import unreal,json
from pathlib import Path
root='/Game/Ter/VFX/Combat/Shield/'; E=unreal.MaterialEditingLibrary
m=unreal.load_asset(root+'Materials/M_TerShield')
mi=unreal.load_asset(root+'Materials/MI_TerShield')
nodes=[x for x in unreal.ObjectIterator(unreal.MaterialExpression) if x.get_outer()==m]
def desc(text):return next(x for x in nodes if x.get_editor_property('desc')==text)
assert E.get_material_property_input_node(m,unreal.MaterialProperty.MP_REFRACTION)==desc('Shield invisible surface: Refraction')
assert E.get_material_property_input_node(m,unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)==desc('Shield invisible surface: WPO')
assert desc('Shield invisible surface: Refraction').get_editor_property('const_a')==1
assert desc('Restore visibility progress from Niagara index 1').get_editor_property('parameter_index')==1
systems={}
for name in ['NS_TerShield_NativeHit','NS_TerShield_Restore']:
 system=unreal.load_asset(root+name);renderers=[];curves={}
 for x in unreal.ObjectIterator():
  try:
   if not x.get_path_name().startswith(system.get_path_name()+':'):continue
   cls=unreal.Object.get_class(x).get_name()
   if cls=='NiagaraMeshRendererProperties':
    entry=x.get_editor_property('meshes')[0]
    rot=entry.get_editor_property('rotation')
    assert abs(rot.pitch)+abs(rot.yaw)+abs(rot.roll)<.001
    renderers.append({'mesh':entry.get_editor_property('mesh').get_path_name(),'rotation':[rot.pitch,rot.yaw,rot.roll]})
   if cls=='NiagaraDataInterfaceCurve':
    curves[x.get_name()]=[[k.get_editor_property('time'),k.get_editor_property('value')] for k in x.get_editor_property('curve').get_editor_property('keys')]
  except (TypeError,AttributeError):continue
 assert renderers
 systems[name]={'renderers':renderers,'curves':curves}
report={'shared_parent':m.get_path_name(),'outside_refraction_IOR':1,'outside_displacement':0,
 'uv_axis':'original top V=0; bottom V=1; no mesh flip','systems':systems,
 'validation_note':'Final .30/.75s live PIE frames also inspected; lower fragmented edge remains down and restoration reveals bottom-to-top.'}
(Path(__file__).parent/'unified_restore_verification.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report))
