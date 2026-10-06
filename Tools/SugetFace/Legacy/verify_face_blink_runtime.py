"""Evaluate real P3 ticks against the eight-pose contract; change only the PIE copy."""
import json
from pathlib import Path
import traceback
import unreal


def snapshot_presets(face):
    result = {}
    for name, preset in face.get_editor_property("pose_library").get_editor_property("poses").items():
        values = []
        for prop in ("left_eye", "right_eye"):
            eye = preset.get_editor_property(prop)
            values.extend([eye.center.x, eye.center.y, eye.half_size.x, eye.half_size.y,
                           eye.color.r, eye.color.g, eye.color.b, eye.color.a])
            values.extend(eye.get_editor_property(p) for p in ("rotation", "corner_radius",
                          "oval_blend", "top_taper", "bottom_taper", "curve_blend",
                          "curve_bend", "curve_thickness", "upper_lid_height",
                          "upper_lid_tilt", "upper_lid_curve", "lower_lid_height",
                          "lower_lid_tilt", "lower_lid_curve", "emission"))
        result[str(name)] = values
    return result


def run():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.StaticMeshActor)
    actor = next(a for a in actors if a.get_actor_label() == "P2_A_Basic")
    face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
    face.set_editor_property("pose_library",
        unreal.load_asset("/Game/Ter/Character/Suget/Face/DA_SugetFacePoses"))
    mid = face.get_face_material()
    presets = dict(face.get_editor_property("pose_library").get_editor_property("poses"))
    original_values = snapshot_presets(face)
    original_duration = face.get_editor_property("blink_duration")
    poses = face.get_editor_property("blink_poses").copy()
    keys = [str(poses.get_editor_property(p)) for p in
            ("open", "closing_drop", "closed", "opening_mound", "opening_drop", "oval")]
    emotion = "Smile" if unreal.Name("Smile") in presets else "A_Basic"
    assert face.set_expression_by_name(emotion, False)
    bases = [face.get_editor_property(p).copy() for p in ("left_eye", "right_eye")]
    face.set_editor_property("blink_duration", 3.2)
    assert face.blink() and face.is_blinking() and not face.blink()
    start = unreal.GameplayStatics.get_time_seconds(world)
    report = {"passed": False, "checks": [], "samples": []}
    state = {"stage": 0, "start": start, "frames": set()}
    sequence = [[0, 0, 1, 2, 3, 4, 5, 0], [0, 1, 2, 3, 4, 5, 0, 0]]

    def finish(error=None):
        unreal.unregister_slate_post_tick_callback(state["handle"])
        face.set_editor_property("blink_duration", original_duration)
        report.update(passed=error is None, error=error)
        output = Path(unreal.Paths.project_saved_dir()) / "SugetFace/P3_RuntimeReport.json"
        output.write_text(json.dumps(report, indent=2), encoding="utf-8")
        print("P3_RUNTIME_REPORT", report["passed"], error)

    def tick(_delta):
        try:
            age = unreal.GameplayStatics.get_time_seconds(world) - state["start"]
            assert face.get_face_material() == mid
            if state["stage"] == 0:
                frame = min(age / 3.2 * 8, 7)
                first = int(frame)
                last = min(first + 1, 7)
                alpha = frame - first
                alpha = alpha * alpha * (3 - 2 * alpha)
                state["frames"].add(first)
                sample = {"time": age, "frame": first}
                for index, (prefix, prop) in enumerate(
                        (("LeftEye", "left_eye"), ("RightEye", "right_eye"))):
                    base = bases[index]
                    open_eye = presets[unreal.Name(keys[0])].get_editor_property(prop)
                    values = []
                    for f in (first, last):
                        pose_id = sequence[index][f]
                        pose = presets[unreal.Name(keys[pose_id])].get_editor_property(prop)
                        height = base.half_size.y if pose_id == 0 else (
                            pose.half_size.y * base.half_size.y / open_eye.half_size.y)
                        values.append(height)
                    expected = values[0] + (values[1] - values[0]) * alpha
                    actual = mid.get_vector_parameter_value(prefix + "HalfSize").g
                    assert abs(actual - expected) < 0.0001, (age, prefix, actual, expected)
                    color = mid.get_vector_parameter_value(prefix + "Color")
                    assert abs(color.g - base.color.g) < 0.001
                    sample[prefix] = actual
                report["samples"].append(sample)
                assert not face.blink() if age < 3.2 else not face.is_blinking()
                if age >= 3.2:
                    assert len(state["frames"]) >= 6 and not face.is_component_tick_enabled()
                    assert str(face.get_editor_property("preset_name")) == emotion
                    missing = poses.copy()
                    missing.set_editor_property("closed", "MissingP3Pose")
                    face.set_editor_property("blink_poses", missing)
                    assert not face.blink() and not face.is_blinking()
                    face.set_editor_property("blink_poses", poses)
                    face.set_editor_property("blink_duration", 0.2)
                    assert face.blink()
                    assert face.set_expression_by_name("Sad_Full", False)
                    assert face.is_component_tick_enabled() and face.is_blinking()
                    state.update(stage=1, start=unreal.GameplayStatics.get_time_seconds(world))
            elif age >= 0.3:
                assert not face.is_blinking() and not face.is_component_tick_enabled()
                target = face.get_editor_property("left_eye")
                assert abs(mid.get_scalar_parameter_value("LeftEyeUpperLidCurve")
                           - target.upper_lid_curve) < 0.001
                assert snapshot_presets(face) == original_values
                report["checks"] = ["eight_pose_sampling", "right_eye_leads", "interpolation",
                    "current_emotion_color", "no_repeat_restart", "no_preset_overwrite",
                    "missing_pose_rejected", "duration_0_2", "large_delta_completes",
                    "latest_expression_restored", "mid_preserved", "tick_stops"]
                finish()
        except Exception:
            finish(traceback.format_exc())

    state["handle"] = unreal.register_slate_post_tick_callback(tick)
    print("P3_VERIFICATION_STARTED")


run()
