"""Render independent atlas eye frames on a temporary bot; preserve saved BP/map settings."""
from pathlib import Path
import json
import unreal


def verify():
    world = unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    bot = actors.spawn_actor_from_class(
        unreal.load_class(None, "/Game/Ter/Character/Suget/BP_SugetBot.BP_SugetBot_C"),
        unreal.Vector())
    library = unreal.load_asset("/Game/Ter/Character/Suget/Face/Atlas/DA_SugetAtlasPoses")
    output = Path(unreal.Paths.project_saved_dir()) / "SugetFace/AtlasVerification"
    output.mkdir(parents=True, exist_ok=True)
    try:
        face = bot.get_component_by_class(unreal.TerSugetFaceComponent)
        face.set_editor_property("pose_library", library)
        face = bot.get_component_by_class(unreal.TerSugetFaceComponent)
        assert face.set_expression_by_name("Base", False, False)
        assert face.initialize_face()
        mid = face.get_face_material()
        # Commandlets do not tick the editor to replace asynchronous texture placeholders.
        unreal.SystemLibrary.execute_console_command(world, "Editor.AsyncAssetCompilationFinishAll")
        target = unreal.RenderingLibrary.create_render_target2d(
            world, 256, 256, unreal.TextureRenderTargetFormat.RTF_RGBA8)
        results = {}
        for left, right in [(0, 0), (0, 1), (1, 0), (2, 4)]:
            pose = face.get_current_pose()
            left_eye = pose.left_eye
            right_eye = pose.right_eye
            left_eye.set_editor_property("atlas_frame", left)
            right_eye.set_editor_property("atlas_frame", right)
            face.set_eye_settings(unreal.TerSugetFaceEye.LEFT, left_eye, False)
            face.set_eye_settings(unreal.TerSugetFaceEye.RIGHT, right_eye, False)
            assert mid.get_scalar_parameter_value("LeftEyeAtlasFrame") == left
            assert mid.get_scalar_parameter_value("RightEyeAtlasFrame") == right
            unreal.RenderingLibrary.draw_material_to_render_target(world, target, mid)
            pixels = unreal.RenderingLibrary.read_render_target(world, target)
            spans = []
            for side in range(2):
                points = [(i % 256, i // 256) for i, c in enumerate(pixels)
                          if side * 128 <= i % 256 < (side + 1) * 128 and c.g > 50 and c.b > 100]
                assert points, (left, right, side)
                spans.append([max(p[0] for p in points) - min(p[0] for p in points) + 1,
                              max(p[1] for p in points) - min(p[1] for p in points) + 1])
            results[f"{left}_{right}"] = spans
            unreal.RenderingLibrary.export_render_target(world, target, str(output), f"Atlas_{left}_{right}.png")
        assert results["0_1"][0][1] > results["0_1"][1][1] * 2, results
        assert results["1_0"][1][1] > results["1_0"][0][1] * 2, results
        (output / "Verification.json").write_text(json.dumps(results, indent=2), encoding="utf-8")
        print("FACE_ATLAS_RENDER_VERIFIED", results)
    finally:
        actors.destroy_actor(bot)


verify()
