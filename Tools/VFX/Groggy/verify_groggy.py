"""PIE-only review: dispatch a real weak hit against a depleted armor entry."""
import json
from pathlib import Path
import unreal

state = {}

def start():
    w=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    assert w, 'PIE required'
    b=next(a for a in unreal.GameplayStatics.get_all_actors_of_class(w,unreal.Actor) if 'BP_BossCrunch_C' in a.get_class().get_name())
    p=unreal.GameplayStatics.get_player_pawn(w,0)
    armor=b.get_component_by_class(unreal.BossArmorComponent)
    assert next(e for e in armor.armor_entries if str(e.entry_id)=='Left_Arm').weak_armor==1, 'Set PIE-only Left_Arm to 1/0/0 for this review'
    armor.init_armor_entry('Left_Arm')
    mesh=b.get_editor_property('mesh');mesh.set_editor_property('pause_anims',False)
    box=next(c for c in b.get_components_by_class(unreal.AIHurtboxComponent) if c.get_name()=='Hurtbox_Forearm_L')
    hit=unreal.SystemLibrary.line_trace_single_for_objects(w,box.get_world_location()+unreal.Vector(0,0,160),box.get_world_location(),[unreal.ObjectTypeQuery.ECC_ENEMY],False,[p],unreal.DrawDebugTrace.NONE)
    assert hit
    asc=p.get_editor_property('player_state').get_component_by_class(unreal.AbilitySystemComponent)
    assert asc.try_activate_ability_by_class(unreal.load_class(None,'/Game/Ter/Player/Abilities/GA_WeakAttack.GA_WeakAttack_C'))
    ability=next(a for a in unreal.ObjectIterator(unreal.TerGameplayAbility_Attack) if isinstance(a,unreal.TerGameplayAbility_Attack) and 'PersistentLevel' in a.get_path_name() and a.get_name().startswith('GA_Weak'))
    state.update(boss=b,world=w,start=unreal.GameplayStatics.get_time_seconds(w),rows=[],shots=[],particles={},done=False)
    ability.call_method('HandleAttackTraceHit',(hit,))
    assert b.combat_component.get_active_reaction()==unreal.TerCombatReaction.ARMOR_DEPLETED
    state['handle']=unreal.register_slate_post_tick_callback(tick)
    print('GROGGY_REVIEW_STARTED: real armor depletion')

def shot(label, angle):
    b=state['boss'];w=state['world']
    camera=unreal.GameplayStatics.get_all_actors_of_class(w,unreal.CameraActor)[0]
    center=b.get_actor_location()+unreal.Vector(0,0,25)
    forward=b.get_actor_forward_vector();right=b.get_actor_right_vector()
    offsets={'front':forward*450+right*210,'back':-forward*420+right*180,'side':right*470+forward*50}
    loc=center+offsets[angle]+unreal.Vector(0,0,100)
    camera.set_actor_location(loc,False,False)
    camera.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(loc,center),False)
    pc=unreal.GameplayStatics.get_player_controller(w,0);pc.set_view_target_with_blend(camera,0)
    filename=unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())+'HitReview/groggy_'+label+'.png'
    unreal.SystemLibrary.execute_console_command(w,'HighResShot 1280x720 filename='+filename,pc)
    state['shots'].append(label)
    counts={}
    for c in b.groggy_effects:
        if not c.is_active(): continue
        cache=unreal.NiagaraSimCacheFunctionLibrary.create_niagara_sim_cache(w)
        cache=unreal.NiagaraSimCacheFunctionLibrary.capture_niagara_sim_cache_immediate(cache,unreal.NiagaraSimCacheCreateParameters(),c,False,.0167)
        if cache: counts[c.get_name()]={str(n):len(cache.read_position_attribute(emitter_name=n)) for n in cache.get_emitter_names()}
    state['particles'][label]=counts

def tick(dt):
    b=state['boss'];w=state['world'];mesh=b.get_editor_property('mesh');anim=mesh.get_anim_instance()
    elapsed=unreal.GameplayStatics.get_time_seconds(w)-state['start']
    montage=anim.get_current_active_montage()
    section=str(anim.montage_get_current_section(montage)) if montage else 'None'
    state['rows'].append({'t':round(elapsed,4),'reaction':str(b.combat_component.get_active_reaction()),'section':section,'active':[c.is_active() for c in b.groggy_effects]})
    for at,label,angle in [(0.7,'front','front'),(2.0,'back','back'),(3.1,'side','side')]:
        if elapsed>=at and label not in state['shots']:shot(label,angle)
    finished=elapsed>4 and b.combat_component.get_active_reaction()==unreal.TerCombatReaction.NONE and not any(c.is_active() for c in b.groggy_effects)
    if finished and 'recovered' not in state['shots']:shot('recovered','front')
    if finished or elapsed>=20:
        unreal.unregister_slate_post_tick_callback(state['handle'])
        rows=state['rows']
        checks={'actual_armor_depleted':any('ARMOR_DEPLETED' in r['reaction'] for r in rows),
            'all_eight_effects_started':any(all(r['active']) for r in rows),
            # Deactivate lets existing particles finish. Smoke has a longer tail.
            'recover_stops_new_emission':any(r['section']=='Recover' and not any(v for i,v in enumerate(r['active']) if i!=3) for r in rows),
            'all_effects_inactive_at_end':not any(rows[-1]['active']),
            'oil_emits':any(any(v>0 for v in counts.get('Groggy_LeftOilLeak',{}).values()) for counts in state['particles'].values()),
            'back_smoke_emits':any(any(v>0 for v in counts.get('Groggy_BackSmoke',{}).values()) for counts in state['particles'].values())}
        path=Path(unreal.Paths.project_saved_dir())/'HitReview/crunch_groggy_fx_validation.json'
        path.write_text(json.dumps({'checks':checks,'particles':state['particles'],'rows':rows},indent=2),encoding='utf-8')
        state['done']=True
        print('GROGGY_REVIEW_DONE',checks)

if __name__=='__main__':start()
