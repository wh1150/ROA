"""Check face-animation evaluation against real MID ticks without editing source actors/assets."""
import json
from pathlib import Path
import traceback
import unreal


def run():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.StaticMeshActor)
    actor = next(a for a in actors if a.get_component_by_class(unreal.TerSugetFaceComponent))
    face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
    mid = face.get_face_material()
    saved = unreal.load_asset("/Game/Ter/Character/Suget/Face/DA_SugetBlink")
    library = saved.get_editor_property("library")
    face.set_editor_property("pose_library", library)
    assert face.get_face_material() == mid
    assert face.set_expression_by_name("A_Basic", False)
    base = unreal.TerSugetFacePreset()
    base.set_editor_property("left_eye", face.get_editor_property("left_eye"))
    base.set_editor_property("right_eye", face.get_editor_property("right_eye"))
    animation = unreal.TerSugetFaceAnimation()
    animation.set_editor_property("library", library)
    animation.set_editor_property("duration", 2.0)
    for prop in ("left_keys", "right_keys"):
        keys = []
        for key in saved.get_editor_property(prop):
            copy = key.copy()
            copy.set_editor_property("time", key.get_editor_property("time") * 10)
            keys.append(copy)
        animation.set_editor_property(prop, keys)
    assert face.play_face_animation(animation)
    assert not face.play_face_animation(animation) and not face.blink()
    report = {"passed": False, "samples": [], "checks": []}
    state = {"start": unreal.GameplayStatics.get_time_seconds(world)}

    def finish(error=None):
        unreal.unregister_slate_post_tick_callback(state["handle"])
        face.stop_face_animation()
        report.update(passed=error is None, error=error)
        output = Path(unreal.Paths.project_saved_dir()) / "SugetFace/Framework_RuntimeReport.json"
        output.write_text(json.dumps(report, indent=2), encoding="utf-8")
        print("FRAMEWORK_RUNTIME_REPORT", report["passed"], error)

    def tick(_delta):
        try:
            age = unreal.GameplayStatics.get_time_seconds(world) - state["start"]
            assert face.get_face_material() == mid
            expected = animation.evaluate(age, base) if age < 2 else base
            for prefix, prop in (("LeftEye", "left_eye"), ("RightEye", "right_eye")):
                eye = expected.get_editor_property(prop)
                actual = mid.get_vector_parameter_value(prefix + "HalfSize")
                assert abs(actual.g - eye.half_size.y) < 0.0001
            report["samples"].append(age)
            if age >= 2.1:
                assert not face.is_component_tick_enabled()
                assert face.play_face_animation(animation)
                face.stop_face_animation()
                assert not face.is_component_tick_enabled()
                assert abs(mid.get_vector_parameter_value("LeftEyeHalfSize").g
                           - base.get_editor_property("left_eye").half_size.y) < 0.0001
                report["checks"] = ["library_pose_applied", "same_evaluator_as_preview",
                    "left_right_tracks", "no_repeat_restart", "blink_exclusion", "mid_preserved",
                    "completion_restores_current_pose", "stop_restores_current_pose", "tick_stops"]
                finish()
        except Exception:
            finish(traceback.format_exc())

    state["handle"] = unreal.register_slate_post_tick_callback(tick)
    print("FRAMEWORK_VERIFICATION_STARTED")


run()
