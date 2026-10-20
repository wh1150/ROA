import unreal,json
root='/Game/Ter/VFX/Combat/Shield/NS_TerShield_NativeHit.NS_TerShield_NativeHit:'
for x in unreal.ObjectIterator():
 try:
  name=unreal.Object.get_class(x).get_name()
  path=x.get_path_name()
 except (TypeError,AttributeError):continue
 if not path.startswith(root):continue
 if name=='NiagaraDataInterfaceCurve':
  print('CURVE',path,'OUTER',x.get_outer().get_path_name())
  print('KEYS',str(x.get_editor_property('curve').get_editor_property('keys')))
 if name=='NiagaraNodeFunctionCall':
  try:
   function=str(x.get_editor_property('function_name'))
   if 'FloatFromCurve' in function:print('FUNCTION',function,path)
  except:pass
