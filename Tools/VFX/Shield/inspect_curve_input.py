import unreal
system=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/NS_TerShield_Reaction')
unreal.load_asset('/Niagara/DynamicInputs/ValueFromCurve/FloatFromCurve')
for x in unreal.ObjectIterator():
 try:
  cls=unreal.Object.get_class(x)
  if not cls or cls.get_name()!='NiagaraDataInterfaceCurve':continue
 except (TypeError,AttributeError):continue
 if system.get_path_name() in x.get_path_name() or x.get_path_name().startswith('/Niagara/DynamicInputs/ValueFromCurve/FloatFromCurve.'):
  print('CURVE '+x.get_path_name())
  print('DATA '+str(x.get_editor_property('curve').get_editor_property('keys')))
