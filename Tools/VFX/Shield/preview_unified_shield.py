"""Fixed-age gameplay preview using the actual component-selected original MI."""
import unreal,json
from pathlib import Path
def frame(event='Impact',age='.18',visible='true'):
 age=float(age)
 world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
 pawn=unreal.GameplayStatics.get_player_pawn(world,0)
 vfx=pawn.get_component_by_class(unreal.TerPlayerShieldVFXComponent)
 assert vfx,'Wait for the playable Ter pawn before pausing the world'
 unreal.GameplayStatics.set_game_paused(world,True)
 root='/Game/Ter/VFX/Combat/Shield/'
 system=unreal.load_asset(root+('NS_TerShield_Restore' if event=='Restore' else 'NS_TerShield_NativeHit'))
 for c in unreal.ObjectIterator(unreal.NiagaraComponent):
  if c.get_world()==world and c.get_asset() and c.get_asset().get_path_name().startswith(root):c.set_visibility(False)
 vfx.preview_shield_effect(unreal.TerShieldVisualEvent.RESTORE if event=='Restore' else unreal.TerShieldVisualEvent.IMPACT,unreal.Vector(-1,0,0))
 vfx.set_component_tick_enabled(False)
 components=[c for c in unreal.ObjectIterator(unreal.NiagaraComponent) if c.get_world()==world and c.get_asset()==system]
 component=max(components,key=lambda c:int(c.get_name().rsplit('_',1)[-1]))
 mids=[x for x in unreal.ObjectIterator(unreal.MaterialInstanceDynamic) if x.get_outer()==vfx and x.get_editor_property('parent').get_name()=='MI_TerShield']
 mid=max(mids,key=lambda x:int(x.get_name().rsplit('_',1)[-1]))
 mid.set_scalar_parameter_value('ShieldAge',age)
 mid.set_scalar_parameter_value('ShieldMode',2 if event=='Restore' else 0)
 mid.set_scalar_parameter_value('Hit_Time',.1+age/.65)
 center=component.get_world_location();hit=center+unreal.Vector(-component.get_world_scale().x,0,0)
 collection=unreal.load_asset(root+'Materials/MPC_Shield')
 unreal.MaterialLibrary.set_vector_parameter_value(world,collection,'ShieldPos',unreal.LinearColor(hit.x,hit.y,hit.z,1))
 component.reinitialize_system();component.advance_simulation(max(1,round(age*120)),1/120)
 component.set_visibility(visible=='true')
 report={'event':event,'age':age,'parent':mid.get_editor_property('parent').get_path_name(),
 'component':component.get_path_name(),'center':[center.x,center.y,center.z],
 'camera':{'x':center.x-400,'y':center.y,'z':center.z+70},'visible':visible=='true'}
 (Path(__file__).parent/'unified_preview_frame.json').write_text(json.dumps(report))
 print(json.dumps(report))
def visibility(value='true'):
 report=json.loads((Path(__file__).parent/'unified_preview_frame.json').read_text())
 component=unreal.find_object(None,report['component']);component.set_visibility(value=='true')
