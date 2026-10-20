"""Transient source-mesh comparison; no edits to materials, meshes or Niagara assets."""
import unreal
def sample(amplitude):
 world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
 pawn=unreal.GameplayStatics.get_player_pawn(world,0)
 component=next(x for x in pawn.get_components_by_class(unreal.StaticMeshComponent) if x.get_name()=='StaticMeshComponent_0')
 mesh=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/SM_TerShield')
 material=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_NativeHit')
 scale=130/mesh.get_bounds().sphere_radius
 center=pawn.get_actor_location()
 component.set_static_mesh(mesh)
 component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
 component.set_world_transform(unreal.Transform(location=center-mesh.get_bounds().origin*scale,
  scale=unreal.Vector(scale,scale,scale)),False,True)
 mid=component.create_dynamic_material_instance(0,material)
 mid.set_scalar_parameter_value('Hit_Time',.23589477)
 mid.set_scalar_parameter_value('Hit_WPO',float(amplitude))
 camera=unreal.GameplayStatics.get_player_camera_manager(world,0)
 direction=(camera.get_camera_location()-center).normal()
 hit=center+direction*130
 unreal.MaterialLibrary.set_vector_parameter_value(world,unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MPC_Shield'),
 'ShieldPos',unreal.LinearColor(hit.x,hit.y,hit.z,1))
 unreal.EditorLevelLibrary.editor_invalidate_viewports()
 print('Temporary source mesh comparison, WPO='+str(amplitude))
def cleanup():
 world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
 pawn=unreal.GameplayStatics.get_player_pawn(world,0)
 for x in pawn.get_components_by_class(unreal.StaticMeshComponent):
  if x.get_name()=='StaticMeshComponent_0':x.destroy_component(pawn)
