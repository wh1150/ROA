"""Verify real automatic timers and MID restoration on a PIE copy only."""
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
    face.set_editor_property("pose_library",
        unreal.load_asset("/Game/Ter/Character/Suget/Face/DA_SugetFacePoses"))
    assert face.set_expression_by_name("Smile", False)
    face.set_editor_property("auto_blink_min_interval", 0.25)
    face.set_editor_property("auto_blink_max_interval", 0.4)
    mid = face.get_face_material()
    before = [mid.get_scalar_parameter_value(p + "CurveBlend")
              for p in ("LeftEye", "RightEye")]
    start = unreal.GameplayStatics.get_time_seconds(world)
    state = {"last_end": start, "blinking": False, "cycles": 0, "disabled": None}
    report = {"passed": False, "intervals": [], "checks": []}
    face.call_method("SetAutoBlinkEnabled", (True,))
    assert not face.is_component_tick_enabled(), "Waiting should not tick the face"

    def finish(error=None):
        unreal.unregister_slate_post_tick_callback(state["handle"])
        face.call_method("SetAutoBlinkEnabled", (False,))
        report.update(passed=error is None, error=error)
        output = Path(unreal.Paths.project_saved_dir()) / "SugetFace/AutoBlink_RuntimeReport.json"
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(report, indent=2), encoding="utf-8")
        print("AUTO_BLINK_RUNTIME_REPORT", report["passed"], error)

    def tick(_delta):
        try:
            now = unreal.GameplayStatics.get_time_seconds(world)
            assert now - start < 10, "Automatic blink timeout"
            assert face.get_face_material() == mid
            assert not face.is_expression_transitioning()
            blinking = face.is_blinking()
            if blinking and not state["blinking"]:
                interval = now - state["last_end"]
                assert 0.23 <= interval <= 0.48, interval
                report["intervals"].append(interval)
            if state["blinking"] and not blinking:
                state["cycles"] += 1
                state["last_end"] = now
                for index, prefix in enumerate(("LeftEye", "RightEye")):
                    assert abs(mid.get_scalar_parameter_value(prefix + "CurveBlend")
                               - before[index]) < 0.0001
                assert not face.is_component_tick_enabled()
                if state["cycles"] == 3:
                    face.call_method("SetAutoBlinkEnabled", (False,))
                    state["disabled"] = now
            state["blinking"] = blinking
            if state["disabled"] is not None:
                assert not blinking
                if now - state["disabled"] > 0.8:
                    assert max(report["intervals"]) - min(report["intervals"]) > 0.001
                    report["checks"] = ["three_timer_triggered_blinks", "random_intervals",
                        "current_expression_restored", "waiting_tick_disabled",
                        "runtime_disable_cancels_timer", "mid_preserved"]
                    finish()
        except Exception:
            finish(traceback.format_exc())

    state["handle"] = unreal.register_slate_post_tick_callback(tick)
    print("AUTO_BLINK_VERIFICATION_STARTED")


run()
