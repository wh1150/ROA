"""Read-only final binding and cleanup checks after restarting the editor."""
import unreal, json
from pathlib import Path
A=unreal.EditorAssetLibrary
E=unreal.MaterialEditingLibrary
root='/Game/Ter/VFX/Combat/Shield/'
removed=['MI_TerShield_NativeHit','M_TerShield_NativeHit','M_TerShield_Reactive','M_TerShield_Reference']
assert all(not A.does_asset_exist(root+'Materials/'+n) for n in removed)
m=unreal.load_asset(root+'Materials/M_TerShield')
mi=unreal.load_asset(root+'Materials/MI_TerShield')
assert mi.get_editor_property('parent')==m
nodes=[n for n in unreal.ObjectIterator(unreal.MaterialExpression) if n.get_outer()==m and not isinstance(n,unreal.MaterialExpressionComment)]
assert len(nodes)==98
assert m.get_editor_property('used_with_niagara_mesh_particles')
assert abs(E.get_material_instance_scalar_parameter_value(mi,'Hit_Alpha')-.05)<.0001
assert root+'NS_TerShield_NativeHit' in A.find_package_referencers_for_asset(mi.get_path_name(),load_assets_to_confirm=True)
for n in ['NS_TerShield_NativeHit','NS_TerShield_Reaction','Emitters/NE_TerShieldShell','SM_TerShield','SM_TerShield_Reactive','Materials/MI_TerShield_Reference','Materials/M_TerShield_AuthoredRuntime']:
 assert A.does_asset_exist(root+n),n
report={'original_nodes':len(nodes),'instance_parent':m.get_path_name(),'removed':removed,'active_systems_preserved':True,
 'colors':{str(p.parameter_info.name):[p.parameter_value.r,p.parameter_value.g,p.parameter_value.b,p.parameter_value.a] for p in mi.get_editor_property('vector_parameter_values')}}
(Path(__file__).parent/'original_cleanup_verification.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report))
