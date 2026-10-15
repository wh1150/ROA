"""Review placement through the existing montage in a disposable PIE world."""
import json,time,math,unreal
from pathlib import Path
slam_review={'start':time.monotonic(),'stage':0,'seen':[],'rows':[]}
def finish_slam_review(error=None):
    if error: slam_review['error']=str(error)
    Path('C:/Users/samaj/RiderProjects/Ter/Intermediate/SlamPlacement/pie_review.json').write_text(json.dumps({k:v for k,v in slam_review.items() if k!='callback'},indent=2))
    unreal.unregister_slate_post_tick_callback(slam_review.pop('callback'))
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
    unreal.EditorPythonScripting.set_keep_python_script_alive(False)
def tick_slam_review(delta):
    try:
        if time.monotonic()-slam_review['start']>45:
            finish_slam_review('Timed out waiting for montage slam');return
        world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
        if not world:return
        bosses=unreal.GameplayStatics.get_all_actors_of_class(world,unreal.SkeletalMeshActor)
        if not bosses:return
        boss=next((a for a in bosses if 'SkeletalMeshActor_2' in a.get_name()),bosses[0])
        yaw=[90,180,0][slam_review['stage']]
        boss.set_actor_rotation(unreal.Rotator(pitch=0,yaw=yaw,roll=0),False)
        cls=unreal.load_object(None,'/Game/Ter/VFX/Boss_Crunch/Slam/GroundBreak/BP_TerCrunchSlamGroundBreak.BP_TerCrunchSlamGroundBreak_C')
        if 'initialized' not in slam_review:
            slam_review['seen']=[a.get_path_name() for a in unreal.GameplayStatics.get_all_actors_of_class(world,cls)]
            slam_review['initialized']=True
        fresh=[a for a in unreal.GameplayStatics.get_all_actors_of_class(world,cls) if a.get_path_name() not in slam_review['seen']]
        for ground in fresh:
            slam_review['seen'].append(ground.get_path_name())
            if time.monotonic()<slam_review.get('ready_after',0):continue
            p=ground.get_actor_location()
            assert abs(p.z+0.5)<0.05,('Effect is above the actual test floor',str(p))
            decals=[c for c in unreal.ObjectIterator(unreal.DecalComponent) if c.get_world()==world]
            decal=min(decals,key=lambda c:(c.get_world_location()-p).length())
            assert ground.get_actor_forward_vector().dot(boss.skeletal_mesh_component.get_right_vector())>.999,(yaw,str(ground.get_actor_rotation()),str(decal.get_world_rotation()),str(boss.get_actor_rotation()),str(p))
            # Original reference yaw 0 at test actor yaw 90.
            delta=math.radians(yaw-90)
            expected_u=unreal.Vector(math.cos(delta),math.sin(delta),0)
            assert decal.get_up_vector().dot(expected_u)>.999,'Decal differs from the original reference pose'
            assert (decal.get_world_location()-p).length()<.01,'Decal and ground origins differ'
            slam_review['rows'].append({'boss_yaw':yaw,'ground_rotation':str(ground.get_actor_rotation()),'position':str(p),'decal_rotation':str(decal.get_world_rotation()),'passed':True})
            slam_review['stage']+=1
            slam_review['ready_after']=time.monotonic()+1
            if slam_review['stage']==3:finish_slam_review();return
            boss.set_actor_rotation(unreal.Rotator(pitch=0,yaw=[90,180,0][slam_review['stage']],roll=0),False)
            return
    except Exception as error:finish_slam_review(error)
unreal.EditorAssetLibrary.load_blueprint_class('/Game/Ter/VFX/Boss_Crunch/Slam/GroundBreak/BP_TerCrunchSlamGroundBreak')
unreal.EditorPythonScripting.set_keep_python_script_alive(True)
slam_review['callback']=unreal.register_slate_post_tick_callback(tick_slam_review)
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()

