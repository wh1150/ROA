import unreal
from pathlib import Path
path='/Game/Ter/UI/Style/Materials/HUDPrimitives/M_UI_SkillLogoProjection'
assert not unreal.find_object(None,path+'.M_UI_SkillLogoProjection') and not unreal.EditorAssetLibrary.does_asset_exist(path)
m=unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_UI_SkillLogoProjection','/Game/Ter/UI/Style/Materials/HUDPrimitives',unreal.Material,unreal.MaterialFactoryNew())
m.set_editor_property('material_domain',unreal.MaterialDomain.MD_UI);m.set_editor_property('blend_mode',unreal.BlendMode.BLEND_TRANSLUCENT)
lib=unreal.MaterialEditingLibrary
c=lib.create_material_expression(m,unreal.MaterialExpressionCustom,-180,0)
c.set_editor_property('output_type',unreal.CustomMaterialOutputType.CMOT_FLOAT4)
c.set_editor_property('code',(Path(unreal.Paths.project_dir())/'Documentation/Features/UI/SkillLogoProjection/LogoProjection.hlsl').read_text(encoding='utf-8-sig'))
params={'ViewZoom':1.5,'ViewCenterX':.49,'ViewCenterY':.3,'CameraDepth':.7,'FOV':80,'EyeHorizontal':0,'EyeHeight':.15,'LookAhead':6,'LensDistortion':.32896,'RingSpacing':1.5,'RingCount':8,'RingIndex':4,'ReferenceRadius':174,'ReferenceWidth':1920,'ReferenceHeight':1080}
inputs=[]
for name in ['UV','Texture']+list(params):
 i=unreal.CustomInput();i.set_editor_property('input_name',name);inputs.append(i)
c.set_editor_property('inputs',inputs)
uv=lib.create_material_expression(m,unreal.MaterialExpressionTextureCoordinate,-600,-200);lib.connect_material_expressions(uv,'',c,'UV')
tex=lib.create_material_expression(m,unreal.MaterialExpressionTextureObjectParameter,-600,-100);tex.set_editor_property('parameter_name','Texture');tex.set_editor_property('texture',unreal.load_asset('/Engine/EngineResources/WhiteSquareTexture'));lib.connect_material_expressions(tex,'',c,'Texture')
for index,(name,value) in enumerate(params.items()):
 n=lib.create_material_expression(m,unreal.MaterialExpressionScalarParameter,-1100+(index//8)*250,(index%8)*110)
 n.set_editor_property('parameter_name',name);n.set_editor_property('default_value',value);n.set_editor_property('group','Logo Anchor' if name.startswith('Reference') or name=='RingIndex' else 'Background Projection')
 lib.connect_material_expressions(n,'',c,name)
for alpha,y in [(False,0),(True,160)]:
 n=lib.create_material_expression(m,unreal.MaterialExpressionComponentMask,80,y)
 for field in ['r','g','b']:n.set_editor_property(field,not alpha)
 n.set_editor_property('a',alpha)
 lib.connect_material_expressions(c,'',n,'');lib.connect_material_property(n,'',unreal.MaterialProperty.MP_OPACITY if alpha else unreal.MaterialProperty.MP_EMISSIVE_COLOR)
lib.recompile_material(m);print('saved',unreal.EditorAssetLibrary.save_loaded_asset(m))
