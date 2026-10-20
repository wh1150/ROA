"""Bottom-up formation through the authored mask, and matching editor preview."""
import unreal,json
from pathlib import Path
E=unreal.MaterialEditingLibrary
root=Path(__file__).parent
folder='/Game/Ter/VFX/Combat/Shield/'
m=unreal.load_asset(folder+'Materials/M_TerShield_Reference')
mi=unreal.load_asset(folder+'Materials/MI_TerShield_Reference')
assert not any(x.get_outer()==m and str(x.get_editor_property('parameter_name'))=='Hit_FlowStart' for x in unreal.ObjectIterator(unreal.MaterialExpressionScalarParameter)), 'Historical migration already superseded; use the MI or refresh_material_preview.py.'

def n(name):
 x=unreal.find_object(None,m.get_path_name()+':'+name);assert x,name;return x
def param(name):
 for kind in ('Scalar','Vector'):
  for i in range(120):
   x=unreal.find_object(None,m.get_path_name()+':MaterialExpression%sParameter_%d'%(kind,i))
   if x and str(x.get_editor_property('parameter_name'))==name:return x
 raise AssertionError(name)
def custom(desc,code,sources):
 x=next((o for o in unreal.ObjectIterator(unreal.MaterialExpressionCustom) if o.get_outer()==m and o.get_editor_property('desc')==desc),None)
 if not x:x=E.create_material_expression(m,unreal.MaterialExpressionCustom)
 x.set_editor_properties({'desc':desc,'code':code,'output_type':unreal.CustomMaterialOutputType.CMOT_FLOAT2})
 entries=[]
 for name in sources:
  entry=unreal.CustomInput();entry.set_editor_property('input_name',name);entries.append(entry)
 x.set_editor_property('inputs',entries)
 for name,source in sources.items():
  ok=E.connect_material_expressions(source,'',x,name)
  if not ok:
   outputs=E.get_material_expression_output_names(source)
   ok=E.connect_material_expressions(source,outputs[0],x,name)
  assert ok,(name,source.get_name(),list(E.get_material_expression_input_names(x)))
 return x
# Add_5 contains 2*V + flowing distortion + Dynamic R. Flip only the
# authored UV V direction; keep source noise, clamp/floor, edge color and WPO.
coord=custom('Bottom-up height into original formation mask',
 'if(Mode<1.5) return FlowCoords; return float2(FlowCoords.x,FlowCoords.y+2-4*UV.y);',
 {'FlowCoords':n('MaterialExpressionAdd_5'),'UV':n('MaterialExpressionTextureCoordinate_3'),'Mode':param('ShieldMode')})
assert E.connect_material_expressions(coord,'',n('MaterialExpressionComponentMask_2'),'None')
n('MaterialExpressionCustom_4').set_editor_property('code','if(Mode<1.5) return DynamicR; float t=saturate(Age/Duration); float form=smoothstep(0,CreateEnd,t); return lerp(Start,End,form)+(DynamicR+1);')
scope=n('MaterialExpressionCustom_7')
code=scope.get_editor_property('code')
if 'RestoreHideStart' not in code:
 inputs=list(scope.get_editor_property('inputs'));extra=unreal.CustomInput();extra.set_editor_property('input_name','RestoreHideStart');inputs.append(extra);scope.set_editor_property('inputs',inputs)
 code=code.replace('if(Mode>1.5) return 1;','if(Mode>1.5) return 1-smoothstep(RestoreHideStart,1,t);')
 scope.set_editor_property('code',code)
assert E.connect_material_expressions(param('Restore_HideStart'),'',scope,'RestoreHideStart')
# These defaults are what static-mesh preview uses without Niagara's parameter stream.
for name in ('MaterialExpressionDynamicParameter_0','MaterialExpressionDynamicParameter_2'):
 n(name).set_editor_property('default_value',unreal.LinearColor(-1,.35,4.5,1))
# A preview copy uses the exact runtime UVs/vertex masks and current physical radius.
preview_path=folder+'SM_TerShield_ReferencePreview'
preview=unreal.load_asset(preview_path)
if not preview:preview=unreal.EditorAssetLibrary.duplicate_asset(folder+'SM_TerShield_Reactive',preview_path)
b=json.loads((root/'dense_tile_buffers.json').read_text())
radius=E.get_material_instance_scalar_parameter_value(mi,'ShieldRadius')
buffers=unreal.GeometryScriptSimpleMeshBuffers()
buffers.set_editor_properties({'vertices':[unreal.Vector(*(v*radius for v in xyz)) for xyz in b['vertices']],
 'normals':[unreal.Vector(*v) for v in b['normals']],
 'uv0':[unreal.Vector2D(*v) for v in b['uv0']],'uv1':[unreal.Vector2D(*v) for v in b['uv1']],
 'uv2':[unreal.Vector2D(*v) for v in b['uv2']],'uv3':[unreal.Vector2D(*v) for v in b['uv3']],
 'vertex_colors':[unreal.LinearColor(*v) for v in b['colors']],
 'triangles':[unreal.IntVector(*v) for v in b['triangles']]})
dynamic=unreal.DynamicMesh();unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dynamic,buffers)
_,outcome=unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(dynamic,preview,unreal.GeometryScriptCopyMeshToAssetOptions(),unreal.GeometryScriptMeshWriteLOD())
assert outcome==unreal.GeometryScriptOutcomePins.SUCCESS
for a in (m,mi):a.set_editor_property('preview_mesh',unreal.SoftObjectPath(preview.get_path_name()))
# These four parameters are explicitly replaced on every actual gameplay MID.
# In the MI editor they expose the SAME restore phase without a second shader.
E.set_material_instance_scalar_parameter_value(mi,'ShieldMode',2)
E.set_material_instance_scalar_parameter_value(mi,'ShieldAge',.3)
E.recompile_material(m);E.update_material_instance(mi)
for a in (preview,m,mi):assert unreal.EditorAssetLibrary.save_loaded_asset(a,only_if_is_dirty=False)
print('Bottom-up original mask; full formation held before fade. Preview uses runtime UVs at radius '+str(radius)+', matching DynamicParameter defaults; ShieldMode=2 ShieldAge=.3')


