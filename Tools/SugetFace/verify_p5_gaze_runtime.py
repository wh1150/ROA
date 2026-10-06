"""Verify BP gaze API and rendered contour output on a transient real bot instance."""
from pathlib import Path
import json
import unreal

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
bot = actors.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(
    "/Game/Ter/Character/Suget/BP_SugetBot"), unreal.Vector(0, 0, -10000), transient=True)
assert bot
try:
    face = bot.get_component_by_class(unreal.TerSugetFaceComponent)
    face.set_editor_property("gaze_duration", 0.0)
    face = bot.get_component_by_class(unreal.TerSugetFaceComponent)
    assert face.initialize_face()
    assert face.set_expression_by_name("Base", False, False)
    base = face.get_current_pose()
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    target = unreal.RenderingLibrary.create_render_target2d(
        world, 512, 256, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    output = Path(unreal.Paths.project_saved_dir()) / "SugetFace/P5"
    output.mkdir(parents=True, exist_ok=True)
    results = {}
    for hour in [3, 6, 9, 12]:
        request = unreal.TerSugetGazeRequest()
        request.set_editor_property("mode", unreal.TerSugetGazeMode.CLOCK_DIRECTION)
        request.set_editor_property("clock_hour", hour)
        assert face.set_gaze(request, unreal.TerSugetFaceEye.RIGHT)
        current = face.get_current_pose()
        assert abs(current.left_eye.center.x - base.left_eye.center.x) < .00001
        offset = face.get_gaze_offset(unreal.TerSugetFaceEye.RIGHT)
        if hour == 3:
            assert offset.x > 0
        elif hour == 9:
            assert offset.x < 0
        elif hour == 6:
            assert offset.y > 0
        else:
            assert offset.y < 0
        mid = face.get_face_material()
        center = mid.get_vector_parameter_value("RightEyeCenter")
        assert abs(center.r - current.right_eye.center.x) < .00001
        assert abs(center.g - current.right_eye.center.y) < .00001
        unreal.RenderingLibrary.draw_material_to_render_target(world, target, mid)
        pixels = unreal.RenderingLibrary.read_render_target(world, target)
        visible = sum(c.g > 50 and c.b > 100 for c in pixels)
        assert visible > 0
        name = "RightClock" + str(hour)
        results[name] = {"offset": [offset.x, offset.y], "visible_pixels": visible}
        unreal.RenderingLibrary.export_render_target(world, target, str(output), name + ".png")
    before = face.get_gaze_offset(unreal.TerSugetFaceEye.RIGHT)
    assert face.set_expression_by_name("Smile", False, False)
    after = face.get_gaze_offset(unreal.TerSugetFaceEye.RIGHT)
    assert abs(before.x - after.x) + abs(before.y - after.y) < .00001
    request.set_editor_property("mode", unreal.TerSugetGazeMode.DEFAULT)
    assert face.set_gaze(request, unreal.TerSugetFaceEye.BOTH)
    front = face.get_gaze_offset(unreal.TerSugetFaceEye.BOTH)
    assert abs(front.x) + abs(front.y) < .00001
    results["expression_preserves_gaze"] = True
    results["default_restores_front"] = True
    (output / "Verification.json").write_text(json.dumps(results, indent=2), encoding="utf-8")
    print("P5_RENDER_VERIFIED", results)
finally:
    actors.destroy_actor(bot)
