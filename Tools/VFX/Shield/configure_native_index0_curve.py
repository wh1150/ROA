"""Configure an owned Niagara curve; never edit the original material or engine curve."""
import unreal,json
def configure(function_name):
 system=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/NS_TerShield_NativeHit')
 matches=[]
 for x in unreal.ObjectIterator():
  try:
   if unreal.Object.get_class(x).get_name()!='NiagaraDataInterfaceCurve':continue
   if not x.get_path_name().startswith(system.get_path_name()+':'):continue
   if x.get_name()==str(function_name)+'_FloatCurve':matches.append(x)
  except (TypeError,AttributeError):pass
 assert len(matches)==1,[x.get_path_name() for x in matches]
 interface=matches[0]
 curve=interface.get_editor_property('curve')
 keys=list(curve.get_editor_property('keys'))
 assert len(keys)==2
 for key,time,value in zip(keys,(0,1),(.95,.25)):
  key.set_editor_property('time',time)
  key.set_editor_property('value',value)
 curve.set_editor_property('keys',keys)
 interface.set_editor_property('curve',curve)
 assert unreal.EditorAssetLibrary.save_loaded_asset(system,only_if_is_dirty=False)
 print(json.dumps({'owned_curve':interface.get_path_name(),'R':[[0,.95],[1,.25]],
 'G_UV_distortion':1,'B_band_WPO':15,'A_flow_speed':1,'material_graph_changed':False}))
