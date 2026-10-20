"""Create runtime copies only. Original shield material and mesh are never edited."""
import unreal, json
from pathlib import Path
ROOT='/Game/Ter/VFX/Combat/Shield'
folder=Path(__file__).parent
E=unreal.MaterialEditingLibrary

def node(m,cls,**props):
    n=E.create_material_expression(m,cls)
    for k,v in props.items(): n.set_editor_property(k,v)
    return n
def connect(a,out,b,pin): assert E.connect_material_expressions(a,out,b,pin),(b.get_name(),pin)
def scalar(m,name,value):return node(m,unreal.MaterialExpressionScalarParameter,parameter_name=name,default_value=value,group='Reactive Shield')
def vector(m,name,value):return node(m,unreal.MaterialExpressionVectorParameter,parameter_name=name,default_value=unreal.LinearColor(*value,1),group='Reactive Shield')

def mesh():
    dst=ROOT+'/SM_TerShield_Reactive'
    assert not unreal.EditorAssetLibrary.does_asset_exist(dst)
    asset=unreal.EditorAssetLibrary.duplicate_asset(ROOT+'/SM_TerShield',dst)
    b=json.loads((folder/'tile_buffers.json').read_text())
    buffers=unreal.GeometryScriptSimpleMeshBuffers()
    buffers.set_editor_properties({'vertices':[unreal.Vector(*v) for v in b['vertices']], 'normals':[unreal.Vector(*v) for v in b['normals']], 'uv0':[unreal.Vector2D(*v) for v in b['uv0']], 'uv1':[unreal.Vector2D(*v) for v in b['uv1']], 'uv2':[unreal.Vector2D(*v) for v in b['uv2']], 'vertex_colors':[unreal.LinearColor(*v) for v in b['colors']], 'triangles':[unreal.IntVector(*v) for v in b['triangles']]})
    dynamic=unreal.DynamicMesh()
    unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dynamic,buffers)
    _,outcome=unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(dynamic,asset,unreal.GeometryScriptCopyMeshToAssetOptions(),unreal.GeometryScriptMeshWriteLOD())
    assert outcome==unreal.GeometryScriptOutcomePins.SUCCESS
    # Preserve the pivot data accurately; these UVs encode positions, not only sampling coordinates.
    subsystem=unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    settings=subsystem.get_lod_build_settings(asset,0)
    settings.set_editor_property('use_full_precision_u_vs',True)
    settings.set_editor_property('generate_lightmap_u_vs',False)
    subsystem.set_lod_build_settings(asset,0,settings)
    asset.set_editor_property('positive_bounds_extension',unreal.Vector(3,3,3))
    asset.set_editor_property('negative_bounds_extension',unreal.Vector(3,3,3))
    assert unreal.EditorAssetLibrary.save_loaded_asset(asset,only_if_is_dirty=False)
    print('Runtime mesh: '+str(asset.get_bounds()))

def material():
    dst=ROOT+'/Materials/M_TerShield_Reactive'
    assert not unreal.EditorAssetLibrary.does_asset_exist(dst), 'Existing runtime material must be edited in place, not rebuilt'
    m=unreal.EditorAssetLibrary.duplicate_asset(ROOT+'/Materials/M_TerShield',dst)
    base=E.get_material_property_input_node(m,unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    baseout=E.get_material_property_input_node_output_name(m,unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    m.set_editor_property('used_with_niagara_mesh_particles',True)
    age=scalar(m,'ShieldAge',0)
    duration=scalar(m,'ShieldDuration',0.55)
    mode=scalar(m,'ShieldMode',0)
    radius=scalar(m,'ShieldRadius',130)
    patch=scalar(m,'ShieldPatchRadius',0.55)
    intensity=scalar(m,'ShieldIntensity',1)
    center=vector(m,'ShieldCenter',(0,0,0))
    hit=vector(m,'ShieldHitDirection',(1,0,0))
    wp=node(m,unreal.MaterialExpressionWorldPosition,world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    uv1=node(m,unreal.MaterialExpressionTextureCoordinate,coordinate_index=1)
    uv2=node(m,unreal.MaterialExpressionTextureCoordinate,coordinate_index=2)
    vc=node(m,unreal.MaterialExpressionVertexColor)
    # C++ uses world-aligned spheres, so tile-space directions stay stable as the player turns.
    inputs={'Age':age,'Duration':duration,'Mode':mode,'Radius':radius,'Patch':patch,'Center':center,'Hit':hit,'WorldPos':wp,'TileXY':uv1,'TileZSeed':uv2}
    def custom(code,kind):
        n=node(m,unreal.MaterialExpressionCustom,output_type=kind,code=code)
        entries=[]
        for name in inputs:
            i=unreal.CustomInput();i.set_editor_property('input_name',name);entries.append(i)
        n.set_editor_property('inputs',entries)
        for name,src in inputs.items():connect(src,'',n,name)
        return n
    mask=custom((folder/'reaction_mask.hlsl').read_text(),unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    motion=custom((folder/'tile_motion.hlsl').read_text(),unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    color=node(m,unreal.MaterialExpressionVectorParameter,parameter_name='ShieldTint',default_value=unreal.LinearColor(.12,.65,3,1),group='Reactive Shield')
    # Preserve authored texture flow/color detail while guaranteeing a readable face and border flash.
    accent=node(m,unreal.MaterialExpressionCustom,code='float edge=saturate(VC.r-VC.g); return Tint*(0.14+edge*1.4);',output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    ci=[]
    for name in ('VC','Tint'):
        i=unreal.CustomInput();i.set_editor_property('input_name',name);ci.append(i)
    accent.set_editor_property('inputs',ci);connect(vc,'',accent,'VC');connect(color,'',accent,'Tint')
    detail=node(m,unreal.MaterialExpressionMultiply,const_b=.035);connect(base,baseout,detail,'A')
    add=node(m,unreal.MaterialExpressionAdd);connect(accent,'',add,'A');connect(detail,'',add,'B')
    gain=node(m,unreal.MaterialExpressionMultiply);connect(add,'',gain,'A');connect(intensity,'',gain,'B')
    glow=node(m,unreal.MaterialExpressionMultiply);connect(gain,'',glow,'A');connect(mask,'',glow,'B')
    opacity=node(m,unreal.MaterialExpressionMultiply,const_b=.82);connect(mask,'',opacity,'A')
    assert E.connect_material_property(glow,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    assert E.connect_material_property(opacity,'',unreal.MaterialProperty.MP_OPACITY)
    assert E.connect_material_property(motion,'',unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    # Neutral IOR=1 avoids distortion leaking outside the transparent localized patch.
    neutral=node(m,unreal.MaterialExpressionConstant,r=1)
    E.connect_material_property(neutral,'',unreal.MaterialProperty.MP_REFRACTION)
    E.layout_material_expressions(m);E.recompile_material(m)
    assert unreal.EditorAssetLibrary.save_loaded_asset(m,only_if_is_dirty=False)
    print('Created '+m.get_path_name())

if __name__=='__main__':
    if not unreal.EditorAssetLibrary.does_asset_exist(ROOT+'/SM_TerShield_Reactive'): mesh()
    material()
