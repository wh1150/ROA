"""Regression: switch acting animations, then request the already selected expression."""
import json
from pathlib import Path
import traceback
import unreal


def run():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    assert world, "Start PIE/Simulate first"
    face = next(a.get_component_by_class(unreal.TerSugetFaceComponent)
                for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
                if a.get_component_by_class(unreal.TerSugetFaceComponent))
    face.call_method("SetAutoBlinkEnabled", (False,))
    library = unreal.load_asset("/Game/Ter/Character/Suget/Face/DA_SugetFacePoses")
    face.set_editor_property("pose_library", library)
    assert face.set_expression_by_name("A_Basic", False)
    mid = face.get_face_material()
    animations = []
    for name in ("Smile", "Sad_Curve"):
        animation = unreal.TerSugetFaceAnimation()
        animation.set_editor_property("library", library)
        animation.set_editor_property("duration", 5.0)
        key = unreal.TerSugetFaceKey()
        key.set_editor_property("pose_name", name)
        animation.set_editor_property("left_keys", [key])
        animation.set_editor_property("right_keys", [key])
        animations.append(animation)
    assert face.play_face_animation(animations[0])
    assert face.play_face_animation(animations[1])
    visible = mid.get_scalar_parameter_value("LeftEyeCurveBlend")
    assert visible == 1.0
    assert face.set_expression_by_name("A_Basic", True, False)
    assert face.is_expression_transitioning(), "Same-name return request was ignored"
    assert mid.get_scalar_parameter_value("LeftEyeCurveBlend") == visible
    start = unreal.GameplayStatics.get_time_seconds(world)
    state = {"phase": 0}
    report = {"passed": False, "checks": ["animation_replacement", "same_name_request_starts",
              "transition_starts_at_displayed_pose"]}

    def check_target(name):
        pose = library.get_editor_property("poses")[unreal.Name(name)]
        for prefix, prop in (("LeftEye", "left_eye"), ("RightEye", "right_eye")):
            eye = pose.get_editor_property(prop)
            size = mid.get_vector_parameter_value(prefix + "HalfSize")
            assert abs(size.r - eye.half_size.x) < 0.0001
            assert abs(size.g - eye.half_size.y) < 0.0001
            assert abs(mid.get_scalar_parameter_value(prefix + "CurveBlend")
                       - eye.curve_blend) < 0.0001
        assert not face.is_component_tick_enabled()

    def finish(error=None):
        unreal.unregister_slate_post_tick_callback(state["handle"])
        report.update(passed=error is None, error=error)
        output = Path(unreal.Paths.project_saved_dir()) / "SugetFace/AnimationExpression_RuntimeReport.json"
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(report, indent=2), encoding="utf-8")
        print("ANIMATION_EXPRESSION_RUNTIME_REPORT", report["passed"], error)

    def tick(_delta):
        try:
            assert unreal.GameplayStatics.get_time_seconds(world) - start < 10
            assert face.get_face_material() == mid
            if face.is_expression_transitioning():
                return
            if state["phase"] == 0:
                check_target("A_Basic")
                report["checks"].append("same_name_returns_to_exact_pose")
                assert face.play_face_animation(animations[1])
                face.call_method("SetPresetName", (unreal.Name("A_Basic"),))
                assert face.is_expression_transitioning()
                state["phase"] = 1
            elif state["phase"] == 1:
                check_target("A_Basic")
                report["checks"].append("bp_setter_returns_to_exact_pose")
                assert face.play_face_animation(animations[1])
                assert not face.set_expression_by_name("MissingPreset")
                assert face.set_expression_by_name("Smile", True, False)
                state["phase"] = 2
            else:
                check_target("Smile")
                report["checks"] += ["different_expression_still_works",
                                      "invalid_request_rejected", "mid_preserved"]
                finish()
        except Exception:
            finish(traceback.format_exc())

    state["handle"] = unreal.register_slate_post_tick_callback(tick)
    print("ANIMATION_EXPRESSION_VERIFICATION_STARTED")


run()
