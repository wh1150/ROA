"""Transient PIE comparison using the actual untouched source mesh/material."""
import unreal
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
pawn=unreal.GameplayStatics.get_player_pawn(world,0)
assert pawn
source=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/SM_TerShield')
material=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield')
scale=130/source.get_bounds().sphere_radius
vfx=pawn.get_component_by_class(unreal.TerPlayerShieldVFXComponent)
niagara=None
for item in unreal.ObjectIterator(unreal.NiagaraComponent):
 if item.get_world()==world and item.get_name()=='NiagaraComponent_9':
  niagara=item;break
center=niagara.get_world_location() if niagara else pawn.get_actor_location()
origin=source.get_bounds().origin
location=center-origin*scale
transform=unreal.Transform(location=location,scale=unreal.Vector(scale,scale,scale))
actor=pawn
component=next(x for x in pawn.get_components_by_class(unreal.StaticMeshComponent) if x.get_name()=='StaticMeshComponent_0')
component.set_world_transform(transform,False,True)
component.set_static_mesh(source)
component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
mid=component.create_dynamic_material_instance(0,material)
component.set_material(0,mid)
direction=unreal.Vector(-.5,.866,0)
hit=center+direction*130
base=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield')
collection_nodes=[x for x in unreal.ObjectIterator(unreal.MaterialExpressionCollectionParameter) if x.get_outer()==base]
for x in collection_nodes:
 print('MPC',x.get_editor_property('collection'),x.get_editor_property('parameter_name'))
 unreal.MaterialLibrary.set_vector_parameter_value(world,x.get_editor_property('collection'),x.get_editor_property('parameter_name'),unreal.LinearColor(hit.x,hit.y,hit.z,1))
for name,value in {'Hit_Time':.35,'Hit_Alpha':.5,'Hit_Radius':70,'Hit_WPO':25,'Color_Shield_Particle':0,'Ref':.05}.items():
 mid.set_scalar_parameter_value(name,value)
for name,rgb in {'Color_HitLine':(8,.05,.01),'Color_Hit':(.01,1.5,.15),
 'Color_Line':(.1,1,.5),'Color_LineMask':(0,2,4),'Color_Shield':(.05,.1,.2)}.items():
 mid.set_vector_parameter_value(name,unreal.LinearColor(*rgb,1))
print('NATIVE ACTOR '+actor.get_path_name())
print('NATIVE MID '+mid.get_path_name())
print('NATIVE SOURCE: unchanged SM_TerShield + MI_TerShield, static mesh renderer (original VertexColor).')
print('Niagara component getters '+str([x for x in dir(unreal.NiagaraComponent) if 'particle_value' in x or 'material' in x]))
if niagara:niagara.set_visibility(False)
