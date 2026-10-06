"""Verify lower-lid interpolation and render the actual visor MID in PIE."""
import json
from pathlib import Path
import traceback
import unreal


def run():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    actor = next(a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
                 if a.get_component_by_class(unreal.TerSugetFaceComponent))
    face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
    auto = face.get_editor_property("auto_blink_enabled")
    name = face.get_editor_property("preset_name")
    face.call_method("SetAutoBlinkEnabled", (False,))
    face.set_expression_by_name("A_Basic", False)
    original = face.get_editor_property("left_eye").copy()
    duration = face.get_editor_property("interpolation_duration")
    face.set_editor_property("interpolation_duration", 0.5)
    target = original.copy()
    fields = [("lower_lid_height", "LowerLidHeight", 0.2),
              ("lower_lid_tilt", "LowerLidTilt", 0.3),
              ("lower_lid_curve", "LowerLidCurve", -0.3)]
    mid = face.get_face_material()
    parameters = [str(p) for p in unreal.MaterialEditingLibrary.get_scalar_parameter_names(
        face.get_editor_property("face_material"))]
    output = Path(unreal.Paths.project_saved_dir()) / "SugetFace"
    output.mkdir(parents=True, exist_ok=True)
    render_target = unreal.RenderingLibrary.create_render_target2d(
        world, 512, 256, unreal.TextureRenderTargetFormat.RTF_RGBA8)

    def render(filename):
        unreal.RenderingLibrary.draw_material_to_render_target(world, render_target, mid)
        options = unreal.ImageWriteOptions(format=unreal.DesiredImageFormat.PNG,
                                          overwrite_file=True, async_=False)
        unreal.ImageWriteBlueprintLibrary.export_to_disk(
            render_target, str(output / filename), options)

    for field, parameter, value in fields:
        assert "LeftEye" + parameter in parameters
        assert "RightEye" + parameter in parameters
        assert abs(mid.get_scalar_parameter_value("LeftEye" + parameter)
                   - original.get_editor_property(field)) < 0.001
        target.set_editor_property(field, value)
    render("LowerLid_Open.png")
    face.set_eye_settings(unreal.TerSugetFaceEye.LEFT, target, True)
    state = {"intermediate": set()}
    start = unreal.GameplayStatics.get_time_seconds(world)

    def finish(error=None):
        unreal.unregister_slate_post_tick_callback(state["handle"])
        face.set_editor_property("interpolation_duration", duration)
        face.set_expression_by_name(str(name), False)
        face.call_method("SetAutoBlinkEnabled", (auto,))
        (output / "LowerLid_RuntimeReport.json").write_text(
            json.dumps({"passed": error is None, "interpolated": sorted(state["intermediate"]),
                        "error": error}, indent=2), encoding="utf-8")
        print("LOWER_LID_RUNTIME_REPORT", error is None, error)

    def tick(_delta):
        try:
            age = unreal.GameplayStatics.get_time_seconds(world) - start
            for field, parameter, goal in fields:
                value = mid.get_scalar_parameter_value("LeftEye" + parameter)
                initial = original.get_editor_property(field)
                if min(initial, goal) + 0.001 < value < max(initial, goal) - 0.001:
                    state["intermediate"].add(field)
                assert abs(mid.get_scalar_parameter_value("RightEye" + parameter)
                           - initial) < 0.001
                if age >= 0.7:
                    assert abs(value - goal) < 0.001
            face.set_eye_settings(unreal.TerSugetFaceEye.LEFT, target, True)
            if age >= 0.7:
                assert len(state["intermediate"]) == 3
                assert not face.is_component_tick_enabled()
                render("LowerLid_Clipped.png")
                finish()
        except Exception:
            finish(traceback.format_exc())

    state["handle"] = unreal.register_slate_post_tick_callback(tick)


run()
