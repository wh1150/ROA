import unreal, json
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
pawn=unreal.GameplayStatics.get_player_pawn(world,0)
assert pawn
vfx=pawn.get_component_by_class(unreal.TerPlayerShieldVFXComponent)
assert vfx, 'Native shield component missing on player'
print('Pawn '+pawn.get_path_name())
print('Shield '+vfx.get_path_name())
print('Count '+str(vfx.get_active_shield_effect_count()))
print('ASC methods '+str([x for x in dir(pawn.get_ter_ability_system_component()) if 'attribute' in x or 'effect' in x]))
unreal.GameplayStatics.set_game_paused(world,True)
vfx.preview_shield_effect(unreal.TerShieldVisualEvent.IMPACT,unreal.Vector(-1,0,0))
vfx.set_component_tick_enabled(False)
print('Spawned preview count '+str(vfx.get_active_shield_effect_count()))
