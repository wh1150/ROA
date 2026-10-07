"""Run in Simulate on L_SugetFaceP1. Verifies real Tick/MID state without blocking the editor."""
import json
import pathlib
import traceback
import unreal


def run():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    if not world or "L_SugetFaceP1" not in world.get_name():
        raise RuntimeError("Simulate L_SugetFaceP1 before running this verification.")
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.StaticMeshActor)
    faces = [a.get_component_by_class(unreal.TerSugetFaceComponent) for a in actors]
    faces = [f for f in faces if f]
    assert len(faces) == 2
    face, other = faces
    mid = face.get_face_material()
    assert mid and other.get_face_material() and mid != other.get_face_material()
    other_center = other.get_face_material().get_vector_parameter_value("LeftEyeCenter")
    original = face.get_editor_property("left_eye").copy()
    original_right = face.get_editor_property("right_eye").copy()
    face.set_editor_property("interpolation_duration", 0.6)

    right = original_right.copy()
    right.rotation = -15.0
    right.color = unreal.LinearColor(0.2, 1.0, 0.3, 1.0)
    face.set_eye_settings(unreal.TerSugetFaceEye.RIGHT, right, False)
    assert abs(mid.get_scalar_parameter_value("RightEyeRotation") + 15.0) < 0.001
    assert abs(mid.get_vector_parameter_value("LeftEyeCenter").r - original.center.x) < 0.001

    target = original.copy()
    target.center = unreal.Vector2D(0.35, 0.45)
    target.half_size = unreal.Vector2D(0.07, 0.11)
    target.rotation = 25.0
    target.corner_radius = 0.025
    target.color = unreal.LinearColor(1.0, 0.2, 0.1, 1.0)
    target.emission = 2.0
    face.set_eye_settings(unreal.TerSugetFaceEye.LEFT, target)
    assert abs(mid.get_vector_parameter_value("LeftEyeCenter").r - original.center.x) < 0.001
    assert face.is_component_tick_enabled()
    assert face.initialize_face() and face.get_face_material() == mid

    report = {"passed": False, "checks": ["independent_mids", "right_only_immediate",
                                          "left_no_snap", "initialize_idempotent"],
              "samples": []}
    state = {"phase": 0, "start": unreal.GameplayStatics.get_time_seconds(world)}
    output = pathlib.Path(unreal.Paths.project_saved_dir()) / "SugetFace" / "P1_RuntimeReport.json"

    def finish(error=None):
        unreal.unregister_slate_post_tick_callback(state["handle"])
        report["error"] = error
        report["passed"] = error is None
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(report, indent=2), encoding="utf-8")
        print("P1_RUNTIME_REPORT", str(output), "passed", report["passed"])

    def tick(_delta):
        try:
            age = unreal.GameplayStatics.get_time_seconds(world) - state["start"]
            position = mid.get_vector_parameter_value("LeftEyeCenter").r
            report["samples"].append({"phase": state["phase"], "time": age, "u": position})
            assert abs(mid.get_scalar_parameter_value("RightEyeRotation") + 15.0) < 0.001
            assert abs(other.get_face_material().get_vector_parameter_value("LeftEyeCenter").r
                       - other_center.r) < 0.001
            if state["phase"] == 0 and age >= 0.25:
                assert original.center.x < position < target.center.x
                report["checks"].append("intermediate_interpolation")
                next_target = target.copy()
                next_target.center = unreal.Vector2D(0.23, 0.5)
                next_target.rotation = -20.0
                face.set_eye_settings(unreal.TerSugetFaceEye.LEFT, next_target)
                assert abs(mid.get_vector_parameter_value("LeftEyeCenter").r - position) < 0.001
                state["target"] = next_target
                state["phase"] = 1
                state["start"] = unreal.GameplayStatics.get_time_seconds(world)
                report["checks"].append("retarget_no_snap")
            elif state["phase"] == 1:
                # Repeating the same request every frame must still reach its endpoint.
                face.set_eye_settings(unreal.TerSugetFaceEye.LEFT, state["target"])
                if age >= 0.85:
                    assert abs(position - 0.23) < 0.001
                    assert abs(mid.get_scalar_parameter_value("LeftEyeRotation") + 20.0) < 0.001
                    assert abs(mid.get_scalar_parameter_value("LeftEyeEmission") - 2.0) < 0.001
                    assert not face.is_component_tick_enabled()
                    report["checks"].extend(["repeat_request_completes", "final_parameters",
                                             "tick_stops", "other_bot_unchanged"])
                    face.set_eye_settings(unreal.TerSugetFaceEye.LEFT, original, False)
                    face.set_eye_settings(unreal.TerSugetFaceEye.RIGHT, original_right, False)
                    finish()
            if age > 5.0:
                raise RuntimeError("Runtime verification timed out.")
        except Exception:
            finish(traceback.format_exc())

    state["handle"] = unreal.register_slate_post_tick_callback(tick)
    print("P1_RUNTIME_VERIFICATION_STARTED")


run()
