import unreal
from pathlib import Path
ROOT='/Game/Ter/UI/Style/Materials/HUDPrimitives'
NAME='M_UI_HUDPrimitives'
tools=unreal.AssetToolsHelpers.get_asset_tools()
material=unreal.find_object(None,ROOT+'/'+NAME+'.'+NAME)
if not material and unreal.EditorAssetLibrary.does_asset_exist(ROOT+'/'+NAME):
    material=unreal.load_asset(ROOT+'/'+NAME)
if material:
    if not globals().get('HUD_RESUME_PARTIAL',False) or unreal.MaterialEditingLibrary.get_num_material_expressions(material)>1:
        raise RuntimeError('Refusing to overwrite an existing graph')
    unreal.MaterialEditingLibrary.delete_all_material_expressions(material)
else:
    material=tools.create_asset(NAME,ROOT,unreal.Material,unreal.MaterialFactoryNew())
material.set_editor_property('material_domain',unreal.MaterialDomain.MD_UI)
material.set_editor_property('blend_mode',unreal.BlendMode.BLEND_TRANSLUCENT)
material.set_editor_property('two_sided',True)
lib=unreal.MaterialEditingLibrary
custom=lib.create_material_expression(material,unreal.MaterialExpressionCustom,-250,0)
custom.set_editor_property('code',(Path(unreal.Paths.project_dir())/'Documentation/Features/UI/HUDPrimitives/HUDPrimitives.hlsl').read_text(encoding='utf-8-sig'))
custom.set_editor_property('description','Pixel-sized HUD primitives: Shape 0 Ring, 1 Ticks, 2 Sector, 3 Box, 4 Triangle, 5 Dot, 6 Line, 7 Grid, 8 Background, 9 Scatter')
custom.set_editor_property('output_type',unreal.CustomMaterialOutputType.CMOT_FLOAT4)
scalars={
'Shape':(0,'00 Shape','0 Ring, 1 Radial ticks, 2 Sector, 3 Rectangle, 4 Triangle, 5 Disc, 6 Line, 7 Grid, 8 Background, 9 Scatter'),
'Radius':(150,'01 Ring','Radius in designer pixels'), 'InnerRadius':(0,'01 Ring','Sector inner radius in pixels; zero fills a disc'),
'Stroke':(2,'01 Ring','Line width or radial tick length in pixels'), 'StartAngle':(0,'01 Ring','Degrees clockwise from 12 o clock'), 'ArcSpan':(360,'01 Ring','Visible arc length in degrees, 0 to 360'),
'Count':(0,'02 Dash','Ring dash/tick or line dash count; zero means continuous'), 'DashDuty':(.5,'02 Dash','Visible fraction of each dash interval, 0 to 1'), 'DashWidth':(1.3,'02 Dash','Radial tick tangential width in pixels'), 'MajorEvery':(0,'02 Dash','AccentColor every N ticks; zero disables'),
'Filled':(0,'03 Polygon','0 outline, 1 filled rectangle/triangle'), 'Diagonals':(0,'03 Polygon','Rectangle 0 None, 1 Slash, 2 Backslash, 3 Both; uses SecondaryColor'),
'DotRadius':(1.5,'04 Grid','Intersection dot radius or scatter half size in pixels'), 'Density':(.15,'04 Grid','Scatter occupancy fraction, 0 to 1'), 'Seed':(1,'04 Grid','Deterministic scatter seed'),
'Rotation':(0,'05 Motion','Initial clockwise rotation in degrees'), 'Spin':(0,'05 Motion','Clockwise degrees per real second; negative reverses'),
'Feather':(1,'06 Appearance','Antialias width multiplier'), 'GlowWidth':(0,'06 Appearance','Soft halo falloff width in pixels'), 'GlowStrength':(.2,'06 Appearance','Soft halo opacity strength'), 'Opacity':(1,'06 Appearance','Layer opacity, 0 to 1'), 'Brightness':(1,'06 Appearance','RGB intensity multiplier'), 'Warp':(0,'06 Appearance','Subtle radial coordinate curvature'), 'Vignette':(2,'06 Appearance','Background edge darkening')}
vectors={'Color':((1,1,1,1),'06 Appearance'),'SecondaryColor':((1,1,1,1),'06 Appearance'),'AccentColor':((1,1,1,1),'06 Appearance'),'LayerSize':((400,400,0,0),'00 Shape'),'RectSize':((100,20,0,0),'03 Polygon'),'GridPitch':((148,148,0,0),'04 Grid')}
inputs=['UV','RealTime']+list(scalars)+list(vectors)
custom_inputs=[]
for name in inputs:
    item=unreal.CustomInput()
    item.set_editor_property('input_name',name)
    custom_inputs.append(item)
custom.set_editor_property('inputs',custom_inputs)
uv=lib.create_material_expression(material,unreal.MaterialExpressionTextureCoordinate,-650,-220)
t=lib.create_material_expression(material,unreal.MaterialExpressionTime,-650,-120)
t.set_editor_property('ignore_pause',True)
assert lib.connect_material_expressions(uv,'',custom,'UV')
assert lib.connect_material_expressions(t,'',custom,'RealTime')
for i,(name,(value,group,description)) in enumerate(scalars.items()):
    n=lib.create_material_expression(material,unreal.MaterialExpressionScalarParameter,-1500+(i//12)*260,(i%12)*110)
    n.set_editor_property('parameter_name',name);n.set_editor_property('default_value',value);n.set_editor_property('group',group);n.set_editor_property('desc',description)
    assert lib.connect_material_expressions(n,'',custom,name),name
for i,(name,(value,group)) in enumerate(vectors.items()):
    n=lib.create_material_expression(material,unreal.MaterialExpressionVectorParameter,-1800,1400+i*140)
    n.set_editor_property('parameter_name',name);n.set_editor_property('default_value',unreal.LinearColor(*value));n.set_editor_property('group',group)
    if name in ['Color','SecondaryColor']:
        append=lib.create_material_expression(material,unreal.MaterialExpressionAppendVector,-800,1400+i*140)
        assert lib.connect_material_expressions(n,'',append,'A')
        assert lib.connect_material_expressions(n,'A',append,'B')
        assert lib.connect_material_expressions(append,'',custom,name)
    else: assert lib.connect_material_expressions(n,'',custom,name)
for alpha,y in [(False,0),(True,160)]:
    mask=lib.create_material_expression(material,unreal.MaterialExpressionComponentMask,100,y)
    mask.set_editor_property('r',not alpha);mask.set_editor_property('g',not alpha);mask.set_editor_property('b',not alpha);mask.set_editor_property('a',alpha)
    assert lib.connect_material_expressions(custom,'',mask,'')
    assert lib.connect_material_property(mask,'',unreal.MaterialProperty.MP_OPACITY if alpha else unreal.MaterialProperty.MP_EMISSIVE_COLOR)
lib.recompile_material(material)
assert unreal.EditorAssetLibrary.save_loaded_asset(material)
print('Created',material.get_path_name(),'expressions',lib.get_num_material_expressions(material))
