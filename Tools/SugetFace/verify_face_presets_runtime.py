"""Verify preset selection, notification and real interpolation in Simulate."""
import json
from pathlib import Path
import traceback
import unreal


@unreal.uclass()
class SugetPresetObserver(unreal.Object):
    @unreal.ufunction(params=[unreal.Name])
    def on_changed(self, expression_name):
        events.append(str(expression_name))


events = []


def run():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    assert world and "L_SugetFacePresets" in world.get_name()
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.StaticMeshActor)
    actor = next(a for a in actors if a.get_actor_label() == "P2_A_Basic")
    face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
    mid = face.get_face_material()
    original_duration = face.get_editor_property("interpolation_duration")
    assert len(face.get_editor_property("expression_presets")) == 11
    names = list(face.get_expression_preset_names())
    assert names == sorted(names) and len(names) == 12 and "Smile_2" in names
    observer = SugetPresetObserver()
    delegate = face.get_editor_property("on_expression_preset_changed")
    delegate.add_function(observer, "on_changed")
    assert face.set_expression_by_name("smile_2", False)
    assert str(face.get_editor_property("preset_name")).lower() == "smile_2"
    assert len(events) == 1
    face.call_method("SetPresetName", (unreal.Name("Smile_2"),))
    assert len(events) == 1
    assert abs(mid.get_scalar_parameter_value("LeftEyeCurveBlend") - 1.0) < 0.001
    assert abs(mid.get_scalar_parameter_value("RightEyeOvalBlend") - 1.0) < 0.001
    assert abs(mid.get_scalar_parameter_value("RightEyeCurveBlend")) < 0.001
    assert not face.set_expression_by_name("MissingPreset")
    assert not face.set_expression_by_name("None")
    assert abs(mid.get_scalar_parameter_value("LeftEyeCurveBlend") - 1.0) < 0.001
    assert not face.save_expression_preset("None")
    assert face.save_expression_preset("RuntimeOnly")
    assert face.save_expression_preset("runtimeonly")
    assert len(face.get_editor_property("expression_presets")) == 12
    assert "RuntimeOnly" in face.get_expression_preset_names()
    face.set_editor_property("new_preset_name", "SavedByButton")
    assert face.get_face_material() == mid
    face.call_method("SaveCurrentExpressionPreset")
    assert "SavedByButton" in face.get_expression_preset_names()
    report = {"passed": False, "checks": ["saved_list_loaded", "case_insensitive_name",
              "independent_left_right", "missing_name_preserves_state", "none_rejected",
              "same_name_updates", "sorted_dynamic_options", "setter_delegate_no_repeat",
              "separate_capture_name"], "samples": []}
    face.set_editor_property("interpolation_duration", 1.5)
    face.set_editor_property("preset_name", "A_Basic")
    assert len(events) == 2 and events[-1] == "A_Basic"
    assert abs(mid.get_scalar_parameter_value("LeftEyeCurveBlend") - 1.0) < 0.001
    state = {"start": unreal.GameplayStatics.get_time_seconds(world), "intermediate": False}

    def finish(error=None):
        unreal.unregister_slate_post_tick_callback(state["handle"])
        delegate.remove_function(observer, "on_changed")
        face.set_editor_property("interpolation_duration", original_duration)
        report.update(passed=error is None, error=error)
        output = Path(unreal.Paths.project_saved_dir()) / "SugetFace/Presets_RuntimeReport.json"
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(report, indent=2), encoding="utf-8")
        print("PRESETS_RUNTIME_REPORT", str(output), report["passed"])

    def tick(_delta):
        try:
            age = unreal.GameplayStatics.get_time_seconds(world) - state["start"]
            value = mid.get_scalar_parameter_value("LeftEyeCurveBlend")
            report["samples"].append({"time": age, "curve_blend": value})
            if 0.001 < value < 0.999:
                state["intermediate"] = True
            assert face.get_face_material() == mid
            assert face.set_expression_by_name("A_Basic")
            assert len(events) == 2
            if age >= 2.0:
                assert state["intermediate"]
                assert abs(value) < 0.001
                assert not face.is_component_tick_enabled()
                report["checks"].extend(["no_snap", "interpolation", "repeat_name_completes",
                                         "tick_stops"])
                finish()
        except Exception:
            finish(traceback.format_exc())

    state["handle"] = unreal.register_slate_post_tick_callback(tick)
    print("PRESETS_RUNTIME_VERIFICATION_STARTED")


run()
