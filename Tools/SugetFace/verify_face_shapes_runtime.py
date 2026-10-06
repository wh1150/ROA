"""Run in Simulate on L_SugetFaceP2; test each new shape field through real component Tick."""
import json
from pathlib import Path
import traceback
import unreal


FIELDS = [
    ("oval_blend", "OvalBlend", 0.7),
    ("top_taper", "TopTaper", 0.65),
    ("bottom_taper", "BottomTaper", 0.5),
    ("curve_blend", "CurveBlend", 0.8),
    ("curve_bend", "CurveBend", -0.5),
    ("curve_thickness", "CurveThickness", 0.4),
    ("upper_lid_height", "UpperLidHeight", -0.3),
    ("upper_lid_tilt", "UpperLidTilt", 0.2),
    ("upper_lid_curve", "UpperLidCurve", 0.15),
    ("lower_lid_height", "LowerLidHeight", 0.3),
    ("lower_lid_tilt", "LowerLidTilt", -0.2),
    ("lower_lid_curve", "LowerLidCurve", -0.15),
]


def run():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    assert world and "L_SugetFaceP2" in world.get_name()
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.StaticMeshActor)
    actor = next(a for a in actors if a.get_actor_label() == "P2_A_Basic")
    other = next(a for a in actors if a.get_actor_label() == "P2_B_ClosingDrop")
    face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
    other_face = other.get_component_by_class(unreal.TerSugetFaceComponent)
    mid = face.get_face_material()
    assert mid and mid != other_face.get_face_material()
    original = face.get_editor_property("left_eye").copy()
    original_duration = face.get_editor_property("interpolation_duration")
    face.set_editor_property("interpolation_duration", 1.5)
    other_value = other_face.get_face_material().get_scalar_parameter_value("LeftEyeTopTaper")
    report = {"passed": False, "checks": [], "samples": []}
    state = {"index": 0, "saw_intermediate": False}

    def request():
        field, parameter, value = FIELDS[state["index"]]
        target = original.copy()
        target.set_editor_property(field, value)
        face.set_eye_settings(unreal.TerSugetFaceEye.LEFT, original, False)
        start_value = mid.get_scalar_parameter_value("LeftEye" + parameter)
        face.set_eye_settings(unreal.TerSugetFaceEye.LEFT, target)
        assert face.is_component_tick_enabled()
        assert abs(mid.get_scalar_parameter_value("LeftEye" + parameter) - start_value) < 0.001
        state.update(target=target, start_value=start_value, saw_intermediate=False,
                     start=unreal.GameplayStatics.get_time_seconds(world))

    def finish(error=None):
        unreal.unregister_slate_post_tick_callback(state["handle"])
        face.set_eye_settings(unreal.TerSugetFaceEye.LEFT, original, False)
        face.set_editor_property("interpolation_duration", original_duration)
        report.update(passed=error is None, error=error)
        output = Path(unreal.Paths.project_saved_dir()) / "SugetFace/P2_RuntimeReport.json"
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(report, indent=2), encoding="utf-8")
        print("P2_RUNTIME_REPORT", str(output), report["passed"])

    def tick(_delta):
        try:
            field, parameter, target = FIELDS[state["index"]]
            age = unreal.GameplayStatics.get_time_seconds(world) - state["start"]
            value = mid.get_scalar_parameter_value("LeftEye" + parameter)
            report["samples"].append({"field": field, "time": age, "value": value})
            assert face.get_face_material() == mid
            assert abs(other_face.get_face_material().get_scalar_parameter_value("LeftEyeTopTaper")
                       - other_value) < 0.001
            assert abs(mid.get_vector_parameter_value("RightEyeHalfSize").r - 0.09375) < 0.001
            if min(state["start_value"], target) + 0.001 < value < max(
                    state["start_value"], target) - 0.001:
                state["saw_intermediate"] = True
            # A request repeated every frame must not restart shape interpolation.
            face.set_eye_settings(unreal.TerSugetFaceEye.LEFT, state["target"])
            if age >= 2.0:
                assert state["saw_intermediate"], field
                assert abs(value - target) < 0.001, field
                assert not face.is_component_tick_enabled(), field
                report["checks"].append(field + ": no_snap/interpolated/repeat_completes/tick_stops")
                state["index"] += 1
                if state["index"] == len(FIELDS):
                    report["checks"].extend(["independent_mids", "right_eye_unchanged",
                                             "other_bot_unchanged"])
                    finish()
                else:
                    request()
        except Exception:
            finish(traceback.format_exc())

    request()
    state["handle"] = unreal.register_slate_post_tick_callback(tick)
    print("P2_RUNTIME_VERIFICATION_STARTED")


run()
