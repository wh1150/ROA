"""Verify source graph preservation after authoring the Niagara Index 0 curve."""
import unreal,json
from pathlib import Path
E=unreal.MaterialEditingLibrary
root='/Game/Ter/VFX/Combat/Shield/Materials/'
source=unreal.load_asset(root+'M_TerShield')
runtime=unreal.load_asset(root+'M_TerShield_NativeHit')
nodes=lambda m:[x for x in unreal.ObjectIterator(unreal.MaterialExpression) if x.get_outer()==m and not isinstance(x,unreal.MaterialExpressionComment)]
a=nodes(source);b=nodes(runtime)
assert len(a)==len(b)==98
changed=[]
for src in a:
 dst=unreal.find_object(None,runtime.get_path_name()+':'+src.get_name())
 assert dst and dst.get_class()==src.get_class()
 inputs=lambda m,x:[v.get_name() if v else None for v in E.get_inputs_for_material_expression(m,x)]
 if inputs(source,src)!=inputs(runtime,dst):changed.append(src.get_name())
assert not changed,changed
for p in (unreal.MaterialProperty.MP_EMISSIVE_COLOR,unreal.MaterialProperty.MP_OPACITY,
 unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET,unreal.MaterialProperty.MP_REFRACTION):
 assert E.get_material_property_input_node(source,p).get_name()==E.get_material_property_input_node(runtime,p).get_name()
report={'preserved_original_nodes':98,'added_nodes':0,'changed_original_connections':changed,
 'original_outputs_preserved':True,'dynamic_index_0':{'R_curve':[[0,.95],[1,.25]],'G':.2,'B':2,'A':1},
 'contact_position':'MPC_Shield.ShieldPos','UV_pole_orientation':'local +Z aligns with hit direction',
 'appearance_matches_reference':False}
(Path(__file__).parent/'native_index0_verification.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report))
