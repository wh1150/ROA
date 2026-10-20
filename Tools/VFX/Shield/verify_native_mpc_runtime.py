"""Run immediately after GameplayTransitions, whose final hits use world +X."""
import unreal,json
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
pawn=unreal.GameplayStatics.get_player_pawn(world,0)
vfx=pawn.get_component_by_class(unreal.TerPlayerShieldVFXComponent)
collection=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MPC_Shield')
actual=unreal.MaterialLibrary.get_vector_parameter_value(world,collection,'ShieldPos')
settings=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_Reference')
radius=unreal.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(settings,'ShieldRadius')
center=pawn.get_actor_transform().transform_location(vfx.get_editor_property('center_offset'))
expected=center+unreal.Vector(radius,0,0)
error=unreal.Vector(actual.r,actual.g,actual.b).distance(expected)
assert error<.1,(actual,expected,error)
print(json.dumps({'native_MPC_routing_error_cm':error,'MPC_ShieldPos':[actual.r,actual.g,actual.b],
 'expected_world_surface':[expected.x,expected.y,expected.z]}))
