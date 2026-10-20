import unreal,json

def inspect():
 s=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/NS_TerShield_NativeHit')
 for x in unreal.ObjectIterator():
  try:
   if not x.get_path_name().startswith(s.get_path_name()+':'):continue
   cls=unreal.Object.get_class(x).get_name()
   if cls=='NiagaraMeshRendererProperties':
    x=unreal.NiagaraMeshRendererProperties.cast(x)
    for prop in ['dynamic_material_binding','dynamic_material1_binding','dynamic_material2_binding','material_parameters']:
     try:print(prop,str(x.get_editor_property(prop)))
     except Exception as e:print(prop,str(e))
   if cls=='NiagaraDataInterfaceCurve' and x.get_name()=='FloatFromCurve003_FloatCurve':
    print('SPREAD',x.get_path_name(),str(x.get_editor_property('curve').get_editor_property('keys')))
  except (TypeError,AttributeError):continue
 print('DEBUG_API',[x for x in dir(unreal.NiagaraFunctionLibrary) if 'particle' in x.lower()])
 m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield')
 for x in unreal.ObjectIterator(unreal.MaterialExpressionDynamicParameter):
  if x.get_outer()==m:print('MATERIAL_DP',x.get_name(),x.get_editor_property('parameter_index'),str(x.get_editor_property('param_names')))

if __name__=='__main__':inspect()

def preview(age='.1'):
 import runpy
 namespace=runpy.run_path('C:/Users/samaj/RiderProjects/Ter/Tools/VFX/Shield/preview_unified_shield.py')
 namespace['frame']('Impact',age)
 from pathlib import Path
 report=json.loads((Path(__file__).parent/'unified_preview_frame.json').read_text())
 c=unreal.find_object(None,report['component'])
 c.set_age_update_mode(unreal.NiagaraAgeUpdateMode.DESIRED_AGE)
 c.set_desired_age(float(age))
 c.set_paused(False)
 unreal.GameplayStatics.set_game_paused(c.get_world(),False)
 print(json.dumps(report))
