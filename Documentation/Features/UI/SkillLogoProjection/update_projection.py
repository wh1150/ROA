import unreal
from pathlib import Path
lib=unreal.MaterialEditingLibrary
base='/Game/Ter/UI/Style/Materials/HUDPrimitives/'
m=unreal.load_asset(base+'M_UI_SkillLogoProjection')
c=unreal.find_object(None,m.get_path_name()+'.MaterialExpressionCustom_0')
params={'ViewZoom':1.5,'ViewCenterX':.49,'ViewCenterY':.3,'CameraDepth':.7,'FOV':80,'EyeHorizontal':0,'EyeHeight':.15,'LookAhead':6,'LensDistortion':.32896,'RingSpacing':1.5,'RingCount':8,'ProjectionStrength':1,'RingIndex':4,'ReferenceCenterX':.5,'ReferenceCenterY':.5,'ReferenceRadiusX':174/1920,'ReferenceRadiusY':174/1080,'ViewportMinX':0,'ViewportMinY':0,'ViewportSizeX':1,'ViewportSizeY':1,'ScreenAspect':1920/1080,'OffsetX':0,'OffsetY':0}
existing={}
for i in range(80):
 n=unreal.find_object(None,m.get_path_name()+'.MaterialExpressionScalarParameter_'+str(i))
 if n: existing[str(n.get_editor_property('parameter_name'))]=n
inputs=[]
for name in ['UV','Texture']+list(params):
 i=unreal.CustomInput();i.set_editor_property('input_name',name);inputs.append(i)
c.set_editor_property('inputs',inputs)
for cls,name in [('MaterialExpressionTextureCoordinate','UV'),('MaterialExpressionTextureObjectParameter','Texture')]:
 n=unreal.find_object(None,m.get_path_name()+'.'+cls+'_0');assert n
 assert lib.connect_material_expressions(n,'',c,name)
for idx,(name,value) in enumerate(params.items()):
 n=existing.get(name)
 if not n:
  n=lib.create_material_expression(m,unreal.MaterialExpressionScalarParameter,-1400,(idx+1)*90)
  n.set_editor_property('parameter_name',name);n.set_editor_property('default_value',value);n.set_editor_property('group','Logo Projection')
 assert lib.connect_material_expressions(n,'',c,name)
c.set_editor_property('code',(Path(unreal.Paths.project_dir())/'Documentation/Features/UI/SkillLogoProjection/LogoProjection.hlsl').read_text(encoding='utf-8-sig'))
lib.recompile_material(m)
print('Material saved',unreal.EditorAssetLibrary.save_loaded_asset(m))
