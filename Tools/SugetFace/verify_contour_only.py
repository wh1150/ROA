"""Verify the real bot binding, contour-only shader and final expression output."""
from pathlib import Path
import json
import unreal

folder = "/Game/Ter/Character/Suget/Face/Contour"
material = unreal.load_asset(folder + "/M_SugetFaceContours")
library = unreal.load_asset(folder + "/DA_SugetContourPoses")
assert material and library
customs = [node for node in unreal.MaterialEditingLibrary.get_material_expressions(material)
           if isinstance(node, unreal.MaterialExpressionCustom)]
assert len(customs) == 2
for custom in customs:
    inputs = {str(i.get_editor_property("input_name"))
              for i in custom.get_editor_property("inputs")}
    assert not inputs.intersection({"UseContour", "Radius", "OvalBlend", "TopTaper",
                                   "BottomTaper", "CurveBlend", "UpperLidHeight", "LowerLidHeight"})
    assert "UseContour" not in custom.get_editor_property("code")

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
bot = actors.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(
    "/Game/Ter/Character/Suget/BP_SugetBot"), unreal.Vector(0, 0, -10000), transient=True)
assert bot
results = {}
try:
    face = bot.get_component_by_class(unreal.TerSugetFaceComponent)
    assert face.get_editor_property("pose_library") == library
    assert face.get_editor_property("face_material") == material
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    target = unreal.RenderingLibrary.create_render_target2d(
        world, 512, 256, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    output = Path(unreal.Paths.project_saved_dir()) / "SugetFace/ContourOnly"
    output.mkdir(parents=True, exist_ok=True)
    for name in ["Base", "Smile", "Sad", "Surprise"]:
        assert face.set_expression_by_name(name, False, False)
        assert face.initialize_face()
        current = face.get_current_pose()
        assert len(current.left_eye.contour_points) == len(current.right_eye.contour_points) == 8
        mid = face.get_face_material()
        unreal.RenderingLibrary.draw_material_to_render_target(world, target, mid)
        pixels = unreal.RenderingLibrary.read_render_target(world, target)
        visible = sum(c.g > 50 and c.b > 100 for c in pixels)
        assert visible > 0, name
        results[name] = {"visible_pixels": visible}
        unreal.RenderingLibrary.export_render_target(world, target, str(output), name + ".png")
    # Invalid geometry is hidden; it never selects the removed numeric renderer.
    eye = face.get_current_pose().left_eye
    eye.set_editor_property("contour_points", [])
    face.set_eye_settings(unreal.TerSugetFaceEye.LEFT, eye, False)
    assert face.get_face_material().get_scalar_parameter_value("LeftEyeEmission") == 0
    results["invalid_contour_hidden"] = True
    (output / "Verification.json").write_text(json.dumps(results, indent=2), encoding="utf-8")
    print("CONTOUR_ONLY_VERIFIED", results)
finally:
    actors.destroy_actor(bot)
