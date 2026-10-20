import unreal,json
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield')
for x in unreal.ObjectIterator(unreal.MaterialExpressionPanner):
 if x.get_outer()==m:print(json.dumps({'node':x.get_name(),'speed_x':x.get_editor_property('speed_x'),'speed_y':x.get_editor_property('speed_y')}))
