"""Isolated PIE review; stores only numbers/paths between ticks and never saves the map."""
import unreal
import json
import time
from pathlib import Path

OUTPUT = Path('C:/Users/samaj/RiderProjects/Ter/Saved/FluidInteractionReview')
OUTPUT.mkdir(parents=True, exist_ok=True)
state = {'started': time.monotonic(), 'game_time': 0., 'stage': 0, 'rows': [], 'triggered': False, 'configured': False, 'warmup': False}

def ninja_component(actor):
    return actor.get_editor_property('fluid_receiver').get_simulation_component()

def finish(error=None):
    if error is not None:
        state['error'] = repr(error)
    (OUTPUT / 'review.json').write_text(json.dumps({k:v for k,v in state.items() if k != 'callback'}, indent=2), encoding='utf-8')
    unreal.unregister_slate_post_tick_callback(state.pop('callback'))
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
    unreal.EditorPythonScripting.set_keep_python_script_alive(False)

def tick(delta):
    try:
        if time.monotonic() - state['started'] > 100:
            finish('PIE review timed out')
            return
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
        if not world:
            return
        actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.TerFluidSlamTestActor)
        if not actors:
            return
        actor = next((a for a in actors if a.get_path_name() == state.get('selected_actor')), actors[0])
        if not state['configured']:
            state['selected_actor'] = actor.get_path_name()
            state['all_actors'] = [a.get_path_name() for a in actors]
            actor.set_editor_property('auto_repeat', False)
            actor.set_editor_property('interaction_profile', unreal.load_asset('/Game/Ter/VFX/FluidInteraction/DA_FluidSlam'))
            state['configured'] = True
        state['game_time'] = unreal.GameplayStatics.get_time_seconds(world)
        receiver = actor.get_editor_property('fluid_receiver')
        if not state['warmup'] and state['game_time'] >= 2:
            # Existing montage notifies move/retrigger the saved test controller.
            # Pause animation only in this disposable PIE world to isolate recovery.
            paused = 0
            for scene_actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
                for mesh in scene_actor.get_components_by_class(unreal.SkeletalMeshComponent):
                    mesh.set_editor_property('pause_anims', True)
                    paused += 1
            state['paused_meshes'] = paused
            receiver.initialize_fluid()
            actor.set_actor_location(receiver.get_simulation_center(), False, True)
            actor.trigger_slam()
            state['warmup'] = True
            state['warmup_time'] = state['game_time']
            return
        if state['game_time'] < state.get('warmup_time', 0) + 6:
            return
        if not state['triggered'] and state['game_time'] >= 2:
            state['actor'] = actor.get_path_name()
            for prop in ['ninja_live_actor', 'input_channel', 'density_input_material']:
                value = actor.get_editor_property(prop)
                state[prop] = value.get_path_name() if value else None
                receiver_value = receiver.get_editor_property(prop)
                state['receiver_' + prop] = receiver_value.get_path_name() if receiver_value else None
            state['receiver_initialize'] = receiver.initialize_fluid()
            nc = ninja_component(actor)
            state['actor_location'] = str(actor.get_actor_location())
            state['simulation_location'] = str(receiver.get_simulation_center())
            state['simulation_extents'] = str(receiver.get_simulation_extents())
            # The user's saved controller currently lies outside its assigned simulation.
            # Move only the PIE copy; never save or alter the source map.
            sim_position = receiver.get_simulation_center()
            actor.set_actor_location(sim_position, False, True)
            state['review_location'] = str(actor.get_actor_location())
            actor.trigger_slam()
            if receiver.get_active_interaction_count() == 0:
                state['direct_trigger'] = receiver.trigger_interaction(actor.get_editor_property('interaction_profile'), actor.get_actor_transform())
            assert receiver.get_active_interaction_count() == 1, 'Interaction failed to start'
            state['triggered'] = True
            state['trigger_time'] = state['game_time']
        if not state['triggered']:
            return
        age = state['game_time'] - state['trigger_time']
        milestones = [.25, .85, 1.7, 2.6, 3.6]
        stage = state['stage']
        if stage >= len(milestones):
            if state['game_time'] - state['overlap_time'] < .2:
                return
            assert receiver.get_active_interaction_count() == 2, 'Overlapping interactions were stopped'
            receiver.stop_interactions()
            assert receiver.get_active_interaction_count() == 0 and not receiver.is_component_tick_enabled()
            state['overlap_and_stop'] = 'passed'
            finish()
            return
        if age < milestones[stage]:
            return
        ninja = ninja_component(actor)
        row = {'age': age, 'active': receiver.get_active_interaction_count(), 'tick_enabled': receiver.is_component_tick_enabled(),
               'slam_age': actor.get_editor_property('slam_age')}
        row['radius'] = receiver.get_interaction_radius()
        row['actor'] = actor.get_path_name()
        row['location'] = str(actor.get_actor_location())
        row['ninja_valid'] = unreal.SystemLibrary.is_valid(ninja)
        row['ninja'] = ninja.get_path_name() if ninja else None
        profile = actor.get_editor_property('interaction_profile')
        row['profile'] = profile.get_path_name() if profile else None
        row['timing'] = [profile.get_editor_property(p) for p in ['expansion_time', 'hold_time', 'recovery_time']] if profile else None
        row['auto_repeat'] = actor.get_editor_property('auto_repeat')
        target = receiver.get_mask_render_target()
        center = actor.get_actor_location()
        sim_center = receiver.get_simulation_center()
        extent = receiver.get_simulation_extents()
        px = int(((center.x - sim_center.x) / extent.x + .5) * 512)
        py = int(((center.y - sim_center.y) / extent.y + .5) * 512)
        row['source_center'] = unreal.RenderingLibrary.read_render_target_raw_pixel(world, target, px, py, False).r
        for rt in unreal.ObjectIterator(unreal.TextureRenderTarget2D):
            if 'UEDPIE' in rt.get_path_name() and 'NinjaLiveComponent' in rt.get_path_name() and rt.get_editor_property('size_x') == 720:
                value = unreal.RenderingLibrary.read_render_target_raw_pixel(world, rt, int(px * 720 / 512), int(py * 720 / 512), False)
                row.setdefault('sim_buffers', []).append({'path': rt.get_name(), 'density': value.b, 'velocity': [value.r,value.g]})
        state['rows'].append(row)
        state['stage'] += 1
        if state['stage'] == len(milestones):
            assert row['active'] == 0 and not row['tick_enabled'], 'Receiver did not stop after recovery'
            assert state['rows'][2]['radius'] < state['rows'][1]['radius'], 'Recovery did not contract'
            assert state['rows'][3]['active'] == 1, 'Interaction stopped before configured recovery completed'
            actor.set_actor_location(receiver.get_simulation_center(), False, True)
            assert receiver.trigger_interaction(unreal.load_asset('/Game/Ter/VFX/FluidInteraction/DA_FluidSlam'), actor.get_actor_transform()), 'Repeat slam trigger rejected'
            assert receiver.trigger_interaction(unreal.load_asset('/Game/Ter/VFX/FluidInteraction/DA_FluidSwordArc'), actor.get_actor_transform()), 'Overlap arc trigger rejected'
            state['overlap_time'] = state['game_time']
    except Exception as error:
        finish(error)

def start():
    unreal.EditorPythonScripting.set_keep_python_script_alive(True)
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level('/Game/Ter/VFX/Test/L_VFXTest')
    state['callback'] = unreal.register_slate_post_tick_callback(tick)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()

start()
