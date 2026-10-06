"""Verify P4 on a PIE face/MID; never save or edit original actors or face assets."""
import json
from pathlib import Path
import traceback
import unreal


def run():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
    face = next(a.get_component_by_class(unreal.TerSugetFaceComponent) for a in actors
                if a.get_component_by_class(unreal.TerSugetFaceComponent))
    face.call_method("SetAutoBlinkEnabled", (False,))
    library = unreal.load_asset('/Game/Ter/Character/Suget/Face/DA_SugetFacePoses')
    face.set_editor_property('pose_library', library)
    face.set_editor_property('expression_blink_interval', 100.0)
    face.set_editor_property('blink_duration', 0.2)
    face.set_editor_property('interpolation_duration', 0.12)
    assert face.set_expression_by_name('A_Basic', False)
    mid = face.get_face_material()
    assert face.set_expression_by_name('Smile')
    assert face.is_blinking() and face.is_expression_transitioning()
    state = {'phase': 0, 'start': unreal.GameplayStatics.get_time_seconds(world)}
    report = {'passed': False, 'checks': ['first_request_blinks'], 'samples': []}

    def check_target(name):
        pose = library.get_editor_property('poses')[unreal.Name(name)]
        for prefix, prop in (('LeftEye', 'left_eye'), ('RightEye', 'right_eye')):
            eye = pose.get_editor_property(prop)
            size = mid.get_vector_parameter_value(prefix + 'HalfSize')
            assert abs(size.r - eye.half_size.x) < 0.0001
            assert abs(size.g - eye.half_size.y) < 0.0001
            assert abs(mid.get_scalar_parameter_value(prefix + 'CurveBlend') - eye.curve_blend) < 0.0001
        assert not face.is_component_tick_enabled()

    def finish(error=None):
        unreal.unregister_slate_post_tick_callback(state['handle'])
        report.update(passed=error is None, error=error)
        output = Path(unreal.Paths.project_saved_dir()) / 'SugetFace/P4_RuntimeReport.json'
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(report, indent=2), encoding='utf-8')
        print('P4_RUNTIME_REPORT', report['passed'], error)

    def tick(_delta):
        try:
            age = unreal.GameplayStatics.get_time_seconds(world) - state['start']
            assert face.get_face_material() == mid
            report['samples'].append({'time': age, 'blink': face.is_blinking(),
                                      'pending': face.is_expression_transitioning()})
            assert age < 10, 'P4 transition did not finish'
            if state['phase'] == 0 and not face.is_blinking():
                assert not face.is_expression_transitioning(), 'Old expression blend after blink'
            if face.is_expression_transitioning():
                return
            if state['phase'] == 0:
                check_target('Smile')
                report['checks'] += ['blink_then_exact_smile_and_idle', 'no_old_expression_after_blink']
                before = mid.get_vector_parameter_value('LeftEyeHalfSize')
                assert face.set_expression_by_name('Sad_Full')
                assert not face.is_blinking() and face.is_expression_transitioning()
                after = mid.get_vector_parameter_value('LeftEyeHalfSize')
                assert abs(before.g - after.g) < 0.0001
                report['checks'].append('cooldown_interpolates_without_jump')
                state['phase'] = 1
            else:
                check_target('Sad_Full')
                assert face.set_expression_by_name('Sad_Full')
                assert not face.is_expression_transitioning()
                animation = unreal.load_asset('/Game/Ter/Character/Suget/Face/DA_SugetSad')
                assert face.play_face_animation(animation)
                face.stop_face_animation()
                check_target('Sad_Full')
                report['checks'] += ['exact_sad_and_idle', 'repeat_does_not_restart',
                                     'manual_acting_animation', 'mid_preserved']
                finish()
        except Exception:
            finish(traceback.format_exc())

    state['handle'] = unreal.register_slate_post_tick_callback(tick)
    print('P4_VERIFICATION_STARTED')


run()
