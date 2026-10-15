"""Capture one temporary bot; run separately with preview_mode=0, 1, 2.

Separate editor calls let scene-capture render commands finish between variants.
Never save the level.
"""
from pathlib import Path
import unreal

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
out = Path(unreal.Paths.project_saved_dir()) / "SugetFace/ScanDisplayPreview"
out.mkdir(parents=True, exist_ok=True)
created = []
try:
    bot = actors.spawn_actor_from_class(unreal.load_class(None,
        "/Game/Ter/Character/Suget/BP_SugetBot.BP_SugetBot_C"), unreal.Vector(0, 0, 50000))
    created.append(bot)
    bot.set_actor_scale3d(unreal.Vector(.5, .5, .5))
    face = bot.get_component_by_class(unreal.TerSugetFaceComponent)
    assert face.initialize_face()
    mid = face.get_face_material()
    visor = face.get_editor_property("face_mesh")
    transform = visor.get_world_transform()
    center = unreal.MathLibrary.transform_location(transform, unreal.Vector(0, 8, 0))
    location = unreal.MathLibrary.transform_location(transform, unreal.Vector(8, 85, 10))
    camera = actors.spawn_actor_from_class(unreal.SceneCapture2D, location,
        unreal.MathLibrary.find_look_at_rotation(location, center))
    created.append(camera)
    capture = camera.get_component_by_class(unreal.SceneCaptureComponent2D)
    capture.set_editor_property("capture_every_frame", False)
    capture.set_editor_property("capture_on_movement", False)
    capture.set_editor_property("projection_type", unreal.CameraProjectionMode.ORTHOGRAPHIC)
    capture.set_editor_property("ortho_width", 70.)
    capture.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    target = unreal.RenderingLibrary.create_render_target2d(world, 960, 720,
        unreal.TextureRenderTargetFormat.RTF_RGBA8)
    capture.set_editor_property("texture_target", target)
    panel = None
    variants = [(0, "01_EyesOverlay"), (1, "02_AnalysisScreen"), (2, "03_HologramPanel")]
    for mode, label in [variants[globals().get("preview_mode", 0)]]:
        mid.set_scalar_parameter_value("ScanDisplayActive", 1. if mode < 2 else 0.)
        mid.set_scalar_parameter_value("ScanDisplayMode", float(mode))
        mid.set_scalar_parameter_value("ScanDisplayElapsed", .65)
        mid.set_scalar_parameter_value("ScanDisplayProgress", .45)
        if mode == 2:
            panel_location = unreal.MathLibrary.transform_location(transform, unreal.Vector(0, 18, 0))
            panel_rotation = unreal.MathLibrary.transform_rotation(transform,
                unreal.MathLibrary.make_rot_from_xy(unreal.Vector(1, 0, 0), unreal.Vector(0, 0, -1)))
            panel = actors.spawn_actor_from_class(unreal.StaticMeshActor, panel_location, panel_rotation)
            created.append(panel)
            mesh = panel.get_component_by_class(unreal.StaticMeshComponent)
            mesh.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Plane"))
            mesh.set_material(0, unreal.load_asset("/Game/Ter/Character/Suget/Face/Scan/MI_SugetScanHologram"))
            mesh.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            scale = visor.get_world_scale()
            panel.set_actor_scale3d(unreal.Vector(.32 * scale.x, .20 * scale.y, scale.z))
        capture.capture_scene()
        unreal.RenderingLibrary.export_render_target(world, target, str(out), label + "_Bot.png")
    print("SCAN_BOT_PREVIEWS_EXPORTED", str(out))
finally:
    for actor in reversed(created):
        actors.destroy_actor(actor)
