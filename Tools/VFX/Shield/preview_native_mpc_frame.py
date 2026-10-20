import unreal,json
def frame(age=.2):
 age=float(age)
 world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
 pawn=unreal.GameplayStatics.get_player_pawn(world,0)
 vfx=pawn.get_component_by_class(unreal.TerPlayerShieldVFXComponent)
 system=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/NS_TerShield_NativeHit')
 components=[x for x in unreal.ObjectIterator(unreal.NiagaraComponent) if x.get_world()==world and x.get_asset()==system]
 component=max(components,key=lambda x:int(x.get_name().rsplit('_',1)[-1]))
 mids=[x for x in unreal.ObjectIterator(unreal.MaterialInstanceDynamic) if x.get_outer()==vfx and x.get_editor_property('parent').get_name()=='MI_TerShield_NativeHit']
 mid=max(mids,key=lambda x:int(x.get_name().rsplit('_',1)[-1]))
 center=component.get_world_location()
 direction=component.get_up_vector()
 hit=center+direction*component.get_world_scale().x
 collection=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MPC_Shield')
 unreal.MaterialLibrary.set_vector_parameter_value(world,collection,'ShieldPos',unreal.LinearColor(hit.x,hit.y,hit.z,1))
 mid.set_scalar_parameter_value('Hit_Time',.1+age/.65)
 component.reinitialize_system()
 component.advance_simulation(max(1,round(age*120)),1/120)
 print(json.dumps({'material':mid.get_path_name(),'system':component.get_asset().get_path_name(),
 'MPC_hit':[hit.x,hit.y,hit.z],'age':age,'original_mesh':'SM_TerShield'}))
