"""One-time visual revision: narrower authored wave and denser runtime panels."""
import unreal,json
from pathlib import Path
root=Path(__file__).parent
asset=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/SM_TerShield_Reactive')
b=json.loads((root/'dense_tile_buffers.json').read_text())
buffers=unreal.GeometryScriptSimpleMeshBuffers()
buffers.set_editor_properties({'vertices':[unreal.Vector(*v) for v in b['vertices']],
    'normals':[unreal.Vector(*v) for v in b['normals']],
    'uv0':[unreal.Vector2D(*v) for v in b['uv0']],
    'uv1':[unreal.Vector2D(*v) for v in b['uv1']],
    'uv2':[unreal.Vector2D(*v) for v in b['uv2']],
    'uv3':[unreal.Vector2D(*v) for v in b['uv3']],
    'vertex_colors':[unreal.LinearColor(*v) for v in b['colors']],
    'triangles':[unreal.IntVector(*v) for v in b['triangles']]})
dynamic=unreal.DynamicMesh()
unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dynamic,buffers)
_,outcome=unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(dynamic,asset,unreal.GeometryScriptCopyMeshToAssetOptions(),unreal.GeometryScriptMeshWriteLOD())
assert outcome==unreal.GeometryScriptOutcomePins.SUCCESS
sub=unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
settings=sub.get_lod_build_settings(asset,0)
settings.set_editor_property('use_full_precision_u_vs',True)
settings.set_editor_property('generate_lightmap_u_vs',False)
sub.set_lod_build_settings(asset,0,settings)
assert unreal.EditorAssetLibrary.save_loaded_asset(asset,only_if_is_dirty=False)

E=unreal.MaterialEditingLibrary
m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield_Reactive')
def find(n):
    result=unreal.find_object(None,m.get_path_name()+':'+n)
    assert result,n
    return result
def wire(a,b,pin):assert E.connect_material_expressions(a,'',b,pin)
wave=find('MaterialExpressionConstantBiasScale_0')
envelope=find('MaterialExpressionCustom_2')
thin=find('MaterialExpressionCustom_10')
thin.set_editor_properties({'desc':'Narrow authored hit crest (sixth power)',
    'code':'return pow(saturate(Wave/0.75),6.0)*0.75*Spatial*Envelope;',
    'output_type':unreal.CustomMaterialOutputType.CMOT_FLOAT1})
entries=[]
for name in ('Wave','Envelope','Spatial'):
    i=unreal.CustomInput();i.set_editor_property('input_name',name);entries.append(i)
thin.set_editor_property('inputs',entries)
wire(wave,thin,'Wave');wire(envelope,thin,'Envelope')
wire(find('MaterialExpressionSphereMask_0'),thin,'Spatial')
# Thin only the visible crest. The signed original drives the same soft WPO.
wire(thin,find('MaterialExpressionCustom_7'),'Wave')
wire(thin,find('MaterialExpressionCustom_8'),'Wave')
wire(thin,find('MaterialExpressionMultiply_23'),'B')
find('MaterialExpressionCustom_7').set_editor_property('code','return Color*max(0,Wave)*1.5;')
# Explicit border weight is also encoded in UV3 for Niagara renderers whose
# VertexColor expression is replaced with particle color at render time.
edge=E.create_material_expression(m,unreal.MaterialExpressionTextureCoordinate)
edge.set_editor_properties({'coordinate_index':3,'desc':'Dense panel border weight'})
wire(edge,find('MaterialExpressionCustom_5'),'VC')
find('MaterialExpressionCustom_5').set_editor_property('code','return Tint*(0.10+saturate(VC.x)*1.4);')
E.layout_material_expressions(m);E.recompile_material(m)
assert unreal.EditorAssetLibrary.save_loaded_asset(m,only_if_is_dirty=False)
print('Saved 642-panel runtime mesh and narrow hit crest; original assets unchanged')
