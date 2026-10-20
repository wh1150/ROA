import unreal
E=unreal.MaterialEditingLibrary
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reference')
def n(name):return unreal.find_object(None,m.get_path_name()+':'+name)
formation=n('MaterialExpressionCustom_4')
assert 'DynamicParameter R' in formation.get_editor_property('desc')
formation.set_editor_property('code',
    'float t=saturate(Age/Duration); if(Mode<.5) {float open=smoothstep(0,.4,t); float close=smoothstep(.6,1,t); return lerp(lerp(Start*.6,lerp(DynamicR,End,.25),open),Start*.6,close);} if(Mode<1.5) return DynamicR; float form=smoothstep(0,CreateEnd,t); float dissolve=smoothstep(HideStart,1,t); return lerp(lerp(Start,End,form),Start,dissolve)+(DynamicR+1);')
# Event age drives the authored panners, allowing original textures/formation
# to animate consistently during each short reaction and during frozen preview.
age=next(x for i in range(80) if (x:=n('MaterialExpressionScalarParameter_%d'%i)) and str(x.get_editor_property('parameter_name'))=='ShieldAge')
assert E.connect_material_expressions(age,'',n('MaterialExpressionMultiply_0'),'A')
E.recompile_material(m)
print('Original panners and formation mask animate together on hit and restore')
