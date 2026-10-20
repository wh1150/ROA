"""Keep the source lower UV edge down; reveal restoration independently in Niagara."""
import unreal,json
E=unreal.MaterialEditingLibrary;A=unreal.EditorAssetLibrary
root='/Game/Ter/VFX/Combat/Shield/'
m=unreal.load_asset(root+'Materials/M_TerShield')
def desc(text):return next((x for x in unreal.ObjectIterator(unreal.MaterialExpression) if x.get_outer()==m and x.get_editor_property('desc')==text),None)
def wire(a,b,pin,out=''):assert E.connect_material_expressions(a,out,b,pin),(b,pin)
progress=desc('Restore visibility progress from Niagara index 1')
if not progress:
 progress=E.create_material_expression(m,unreal.MaterialExpressionDynamicParameter)
 progress.set_editor_properties({'desc':'Restore visibility progress from Niagara index 1','parameter_index':1,
  'param_names':['RestoreProgress','RestoreUnusedG','RestoreUnusedB','RestoreUnusedA'],'default_value':unreal.LinearColor(1.06,0,0,0)})
scope=desc('Shield event visibility: local impact or full restoration')
scope.set_editor_property('code','if(Mode<1.5) return Local; float height=1-saturate(UV.y); '
 'float reveal=1-smoothstep(Progress,Progress+.06,height); '
 'return reveal*(1-smoothstep(HideStart,1,saturate(Age/max(Duration,.05))));')
sources={'Mode':desc('ShieldMode'),'Age':desc('ShieldAge'),'Duration':desc('RestoreDuration'),
 'HideStart':desc('Restore_HideStart'),'Local':desc('Local visibility: optional final output gate'),
 'UV':unreal.find_object(None,m.get_path_name()+':MaterialExpressionTextureCoordinate_3'),'Progress':progress}
inputs=[]
for name in sources:
 p=unreal.CustomInput();p.set_editor_property('input_name',name);inputs.append(p)
scope.set_editor_property('inputs',inputs)
for name,source in sources.items():wire(source,scope,name)
E.recompile_material(m)
assert A.save_loaded_asset(m,only_if_is_dirty=False)
system=unreal.load_asset(root+'NS_TerShield_Restore');curves={}
for x in unreal.ObjectIterator():
 try:
  if not x.get_path_name().startswith(system.get_path_name()+':'):continue
  cls=unreal.Object.get_class(x).get_name()
  if cls=='NiagaraDataInterfaceCurve':curves[x.get_name()]=x
  elif cls=='NiagaraMeshRendererProperties':
   entries=list(x.get_editor_property('meshes'))
   entries[0].set_editor_property('rotation',unreal.Rotator(0,0,0));x.set_editor_property('meshes',entries)
 except (TypeError,AttributeError):continue
for name,values in {'FloatFromCurve002_FloatCurve':[(0,-1),(1,-1)],
 'FloatFromCurve_FloatCurve':[(0,-.06),(.65,1.06),(1,1.06)]}.items():
 assert name in curves,list(curves)
 di=curves[name];curve=di.get_editor_property('curve');keys=[]
 for time,value in values:
  k=unreal.RichCurveKey();k.set_editor_properties({'time':time,'value':value,'interp_mode':unreal.RichCurveInterpMode.RCIM_LINEAR});keys.append(k)
 curve.set_editor_property('keys',keys);di.set_editor_property('curve',curve)
assert A.save_loaded_asset(system,only_if_is_dirty=False)
print(json.dumps({'rotation':'original, no flip','original_UV_V':'top approximately 0; bottom approximately 1',
 'original_flow_R':-1,'restore_reveal':'Niagara Index1.R: -.06 to 1.06','lower_fragmented_edge':'retained at bottom'}))
