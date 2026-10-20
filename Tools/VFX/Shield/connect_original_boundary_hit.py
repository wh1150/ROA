"""Use the authored Clamp/Subtract/Power boundary as the localized impact shockwave."""
import unreal
E=unreal.MaterialEditingLibrary
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reference')
mi=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')
assert not any(x.get_outer()==m and str(x.get_editor_property('parameter_name'))=='Hit_FlowStart' for x in unreal.ObjectIterator(unreal.MaterialExpressionScalarParameter)), 'Historical migration already superseded; use the MI or refresh_material_preview.py.'

def n(name):
 x=unreal.find_object(None,m.get_path_name()+':'+name);assert x,name;return x
def param(name,value=None):
 for kind in ('Scalar','Vector'):
  for i in range(160):
   x=unreal.find_object(None,m.get_path_name()+':MaterialExpression%sParameter_%d'%(kind,i))
   if x and str(x.get_editor_property('parameter_name'))==name:return x
 assert value is not None,name
 x=E.create_material_expression(m,unreal.MaterialExpressionScalarParameter)
 x.set_editor_properties({'parameter_name':name,'default_value':value,'group':'Hit Flow'});return x
def custom(desc,code,inputs,kind=unreal.CustomMaterialOutputType.CMOT_FLOAT1,reuse=None):
 x=reuse or next((x for x in unreal.ObjectIterator(unreal.MaterialExpressionCustom) if x.get_outer()==m and x.get_editor_property('desc')==desc),None)
 if not x:x=E.create_material_expression(m,unreal.MaterialExpressionCustom)
 x.set_editor_properties({'desc':desc,'code':code,'output_type':kind})
 entries=[]
 for name in inputs:
  entry=unreal.CustomInput();entry.set_editor_property('input_name',name);entries.append(entry)
 x.set_editor_property('inputs',entries)
 for name,source in inputs.items():
  ok=E.connect_material_expressions(source,'',x,name)
  if not ok:ok=E.connect_material_expressions(source,E.get_material_expression_output_names(source)[0],x,name)
  assert ok,(name,source.get_name())
 return x
age=param('ShieldAge');mode=param('ShieldMode');duration=n('MaterialExpressionCustom_0')
r=custom('Animate original DynamicParameter R creation/dissolve',
 'float t=saturate(Age/Duration); if(Mode<.5) return lerp(HitStart,HitEnd,smoothstep(0,TravelEnd,t))+(DynamicR+1); if(Mode<1.5) return DynamicR; return lerp(Start,End,smoothstep(0,CreateEnd,t))+(DynamicR+1);',
 {'Age':age,'Mode':mode,'Duration':duration,'DynamicR':n('MaterialExpressionDynamicParameter_2'),'Start':param('Restore_MaskStart'),'End':param('Restore_MaskEnd'),'CreateEnd':param('Restore_CreateEnd'),'HitStart':param('Hit_FlowStart',1.05),'HitEnd':param('Hit_FlowEnd',-1.1),'TravelEnd':param('Hit_FlowTravelEnd',.82)},reuse=n('MaterialExpressionCustom_4'))
coord=custom('Bottom-up height into original formation mask',
 'if(Mode>.5) {if(Mode>1.5) return float2(FlowCoords.x,FlowCoords.y+2-4*UV.y); return FlowCoords;} float distortion=FlowCoords.y-2*UV.y-CurrentR; float distanceFromHit=length(WorldPos-(Center+normalize(Hit)*Radius))/max(HitRadius,1); return float2(FlowCoords.x,2*distanceFromHit+CurrentR+distortion*NoiseAmount);',
 {'FlowCoords':n('MaterialExpressionAdd_5'),'UV':n('MaterialExpressionTextureCoordinate_3'),'Mode':mode,'CurrentR':r,'WorldPos':n('MaterialExpressionWorldPosition_1'),'Center':param('ShieldCenter'),'Hit':param('ShieldHitDirection'),'Radius':param('ShieldRadius'),'HitRadius':param('Hit_Radius'),'NoiseAmount':param('Hit_FlowDistortion',.6)},unreal.CustomMaterialOutputType.CMOT_FLOAT2)
assert E.connect_material_expressions(coord,'',n('MaterialExpressionComponentMask_2'),'None')
# The user's original boundary (Clamp/Subtract/Power_2/Multiply_11/Multiply_12)
# remains the only visible shockwave. The old cosine remains deformation only.
old=next(x for x in unreal.ObjectIterator(unreal.MaterialExpressionCustom) if x.get_outer()==m and x.get_editor_property('desc')=='Thin shading from original cosine wave; original deformation unchanged')
old.set_editor_property('code','return 0;')
color=custom('Original boundary color selected by event','return Mode<.5 ? HitColor : FormationColor;',
 {'Mode':mode,'HitColor':param('Color_Hit'),'FormationColor':param('Color_LineMask')},unreal.CustomMaterialOutputType.CMOT_FLOAT3)
assert E.connect_material_expressions(color,'',n('MaterialExpressionMultiply_22'),'A')
scope=n('MaterialExpressionCustom_7')
scope.set_editor_property('code','float t=saturate(Age/Duration); if(Mode>1.5) return 1-smoothstep(RestoreHideStart,1,t); if(Mode>.5) return (1-step(BreakPatch,length(normalize(float3(TileXY,TileData.x))-normalize(Hit))))*(1-smoothstep(.55,.98,t))*smoothstep(0,.02,t); float d=length(WorldPos-(Center+normalize(Hit)*Radius)); return (1-smoothstep(HitRadius,HitRadius*1.12,d))*(1-smoothstep(.7,1,t))*smoothstep(0,.035,t);')
motion=custom('Original hit and boundary motion emphasized on mesh gap lines',
 'if(Mode>.5) return OriginalMotion; return OriginalMotion*lerp(FaceMotion,LineMotion,saturate(1-MeshRed));',
 {'Mode':mode,'OriginalMotion':n('MaterialExpressionCustom_9'),'MeshRed':n('MaterialExpressionCustom_5'),'FaceMotion':param('Hit_FaceMotion',.15),'LineMotion':param('Hit_LineMotion',.6)},unreal.CustomMaterialOutputType.CMOT_FLOAT3)
assert E.connect_material_property(motion,'',unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
E.set_material_instance_vector_parameter_value(mi,'Color_Hit',unreal.LinearColor(18,.5,.2,1))
E.set_material_instance_scalar_parameter_value(mi,'ShieldMode',0)
E.set_material_instance_scalar_parameter_value(mi,'ShieldAge',.2)
E.recompile_material(m);E.update_material_instance(mi)
for asset in (m,mi):assert unreal.EditorAssetLibrary.save_loaded_asset(asset,only_if_is_dirty=False)
print('Authored boundary drives radial impact. Cosine visual ring removed; gap lines deform more than transparent faces. Restore and rigid break retained.')
