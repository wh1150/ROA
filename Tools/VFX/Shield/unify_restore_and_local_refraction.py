"""Share original MI for impact/restore and neutralize all invisible-surface outputs."""
import unreal,json
E=unreal.MaterialEditingLibrary; A=unreal.EditorAssetLibrary
root='/Game/Ter/VFX/Combat/Shield/'
m=unreal.load_asset(root+'Materials/M_TerShield');mi=unreal.load_asset(root+'Materials/MI_TerShield')
def find(desc):
 return next((x for x in unreal.ObjectIterator(unreal.MaterialExpression) if x.get_outer()==m and x.get_editor_property('desc')==desc),None)
def node(cls,desc,**props):
 x=find(desc)
 if not x:x=E.create_material_expression(m,cls);x.set_editor_properties(dict(props,desc=desc))
 return x
def param(name,value):return node(unreal.MaterialExpressionScalarParameter,name,parameter_name=name,default_value=value,group='Shield events')
def wire(a,b,pin,out=''):assert E.connect_material_expressions(a,out,b,pin),(b,pin)
def custom(desc,code,inputs,kind=unreal.CustomMaterialOutputType.CMOT_FLOAT1):
 x=find(desc)
 if x:return x
 x=node(unreal.MaterialExpressionCustom,desc,code=code,output_type=kind)
 entries=[]
 for name in inputs:
  p=unreal.CustomInput();p.set_editor_property('input_name',name);entries.append(p)
 x.set_editor_property('inputs',entries)
 for name,source in inputs.items():
  src,out=source if isinstance(source,tuple) else (source,'')
  wire(src,x,name,out)
 return x
mode=param('ShieldMode',0);age=param('ShieldAge',0);duration=param('RestoreDuration',1.1)
scope=custom('Shield event visibility: local impact or full restoration',
 'return Mode>1.5 ? 1-smoothstep(HideStart,1,saturate(Age/max(Duration,.05))) : Local;',
 {'Mode':mode,'Age':age,'Duration':duration,'HideStart':param('Restore_HideStart',.8),
 'Local':find('Local visibility: optional final output gate')})
for label in ['Emissive','Opacity']:wire(scope,find('Local visibility: '+label),'B')
particle=unreal.find_object(None,m.get_path_name()+':MaterialExpressionParticleColor_0')
assert particle
envelope=node(unreal.MaterialExpressionMultiply,'Shield invisible surface: include particle fade')
wire(scope,envelope,'A');wire(particle,envelope,'B','A')
for prop,label in [(unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET,'WPO'),(unreal.MaterialProperty.MP_REFRACTION,'Refraction')]:
 desc='Shield invisible surface: '+label
 gate=find(desc)
 if not gate:
  source=E.get_material_property_input_node(m,prop)
  out=E.get_material_property_input_node_output_name(m,prop)
  if label=='WPO':
   gate=node(unreal.MaterialExpressionMultiply,desc);wire(source,gate,'A',out);wire(envelope,gate,'B')
  else:
   gate=node(unreal.MaterialExpressionLinearInterpolate,desc,const_a=1)
   wire(source,gate,'B',out);wire(envelope,gate,'Alpha')
 assert E.connect_material_property(gate,'',prop)
# Restore must not inherit the last global MPC hit waveform.
hit_alpha=unreal.find_object(None,m.get_path_name()+':MaterialExpressionScalarParameter_6')
assert str(hit_alpha.get_editor_property('parameter_name'))=='Hit_Alpha'
alpha=custom('Restore suppresses hit response; retains original hit controls',
 'return Mode>1.5 ? 0 : Strength;',{'Mode':mode,'Strength':hit_alpha})
wire(alpha,unreal.find_object(None,m.get_path_name()+':MaterialExpressionMultiply_15'),'B')
# ShieldRadius remains a real MI control and scales the local patch with the shell.
radius=param('ShieldRadius',130)
vr=find('Hit_VisibilityRadius')
scaled=custom('Local patch scales with authored shield radius','return Patch*max(30,Radius)/130;',{'Patch':vr,'Radius':radius})
wire(scaled,find('Local visibility: soft contact patch'),'Radius')
for name,value in {'ShieldMode':0,'ShieldAge':0,'ShieldRadius':130,'RestoreDuration':1.1,'Restore_HideStart':.8}.items():
 E.set_material_instance_scalar_parameter_value(mi,name,value)
E.recompile_material(m);E.update_material_instance(mi)
for asset in (m,mi):assert A.save_loaded_asset(asset,only_if_is_dirty=False)

system=unreal.load_asset(root+'NS_TerShield_Restore')
curves={}
for x in unreal.ObjectIterator():
 try:
  cls=unreal.Object.get_class(x).get_name()
  if not x.get_path_name().startswith(system.get_path_name()+':'):continue
  if cls=='NiagaraDataInterfaceCurve':curves[x.get_name()]=x
  if cls=='NiagaraMeshRendererProperties':
   entries=list(x.get_editor_property('meshes'))
   # Keep the authored lower fragmented edge beneath the character.
   entries[0].set_editor_property('rotation',unreal.Rotator(0,0,0))
   x.set_editor_property('meshes',entries)
 except (TypeError,AttributeError):continue
def keys(interface,values):
 curve=interface.get_editor_property('curve');new=[]
 for time,value in values:
  k=unreal.RichCurveKey()
  k.set_editor_properties({'time':time,'value':value,'interp_mode':unreal.RichCurveInterpMode.RCIM_LINEAR})
  new.append(k)
 curve.set_editor_property('keys',new);interface.set_editor_property('curve',curve)
assert 'FloatFromCurve002_FloatCurve' in curves,list(curves)
keys(curves['FloatFromCurve002_FloatCurve'],[(0,-1),(1,-1)])
keys(curves['FloatFromCurve_FloatCurve'],[(0,-.06),(.65,1.06),(1,1.06)])
keys(curves['FloatFromCurve001_FloatCurve'],[(0,1),(1,1)])
assert A.save_loaded_asset(system,only_if_is_dirty=False)
print(json.dumps({'shared_instance':mi.get_path_name(),'restore_system':system.get_path_name(),
 'outside_IOR':1,'outside_WPO':0,'original_dynamic_R':-1,'restore_progress':'Index1.R: -.06 to 1.06','break_unchanged':True}))
