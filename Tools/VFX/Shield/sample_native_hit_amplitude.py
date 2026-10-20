"""Temporary MID-only comparison, leaving source assets and the user's pause state intact."""
import unreal,json
from pathlib import Path
state_file=Path(unreal.Paths.project_saved_dir())/'VFXBackups'/'ShieldHitDiagnosis_20261020'/'temporary_state.json'
def sample(amplitude):
 world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
 pawn=unreal.GameplayStatics.get_player_pawn(world,0)
 vfx=pawn.get_component_by_class(unreal.TerPlayerShieldVFXComponent)
 mids=[x for x in unreal.ObjectIterator(unreal.MaterialInstanceDynamic) if x.get_outer()==vfx and x.get_editor_property('parent').get_name()=='MI_TerShield_NativeHit']
 mid=max(mids,key=lambda x:int(x.get_name().rsplit('_',1)[-1]))
 if not state_file.exists():
  state_file.parent.mkdir(parents=True,exist_ok=True)
  state_file.write_text(json.dumps({'mid':mid.get_path_name(),'Hit_WPO':mid.get_scalar_parameter_value('Hit_WPO'),
   'paused':unreal.GameplayStatics.is_game_paused(world)}))
 unreal.GameplayStatics.set_game_paused(world,True)
 mid.set_scalar_parameter_value('Hit_WPO',float(amplitude))
 print(json.dumps({'Hit_WPO':mid.get_scalar_parameter_value('Hit_WPO'),'Hit_Time':mid.get_scalar_parameter_value('Hit_Time'),
 'Hit_Radius':mid.get_scalar_parameter_value('Hit_Radius'),'Hit_Alpha':mid.get_scalar_parameter_value('Hit_Alpha')}))
def restore():
 if not state_file.exists():return
 state=json.loads(state_file.read_text())
 mid=unreal.find_object(None,state['mid'])
 if mid:mid.set_scalar_parameter_value('Hit_WPO',state['Hit_WPO'])
 world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
 if world:unreal.GameplayStatics.set_game_paused(world,state['paused'])
 state_file.unlink()
 print('Restored transient amplitude and original pause state; no assets modified.')
