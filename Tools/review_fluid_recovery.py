"""Review slow recovery in the live editor, then restore its previous map without saving PIE."""
from pathlib import Path
import json
import unreal

def start_live_review():
    assert not unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages(), 'Save the current map before reviewing'
    previous_map = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_path_name().split('.')[0]
    source = Path('C:/Users/samaj/RiderProjects/Ter/Tools/review_fluid_interaction.py').read_text(encoding='utf-8')
    source = source.rsplit('\nstart()', 1)[0]
    source = source.replace('/DA_FluidSlam\'', '/DA_FluidSlamSlowRecovery\'')
    source = source.replace('milestones = [.25, .85, 1.7, 2.6, 3.6]', 'milestones = [.85, 1.6, 2.35, 3.1, 4.05]')
    namespace = {'__name__': 'fluid_recovery_review'}
    exec(compile(source, 'review_fluid_interaction.py', 'exec'), namespace)
    state = namespace['state']
    state['previous_editor_map'] = previous_map
    output = Path('C:/Users/samaj/RiderProjects/Ter/Saved/FluidRecoveryReview.json')

    def cleanup(delta):
        if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world():
            return
        unreal.unregister_slate_post_tick_callback(state.pop('callback'))
        state['editor_map_restored'] = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(previous_map)
        output.write_text(json.dumps(state, indent=2), encoding='utf-8')

    def finish(error=None):
        if error is not None:
            state['error'] = repr(error)
        if 'overlap_and_stop' in state:
            early_change = state['rows'][0]['radius'] - state['rows'][1]['radius']
            late_change = state['rows'][3]['radius']
            if not late_change < early_change * .25:
                state['error'] = 'Small-radius closure did not slow sufficiently'
        unreal.unregister_slate_post_tick_callback(state.pop('callback'))
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
        state['callback'] = unreal.register_slate_post_tick_callback(cleanup)

    namespace['finish'] = finish
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level('/Game/Ter/VFX/Test/L_VFXTest')
    state['callback'] = unreal.register_slate_post_tick_callback(namespace['tick'])
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()

start_live_review()
