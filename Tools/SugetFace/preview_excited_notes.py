"""Render notes around a temporary smiling bot, without compiling or saving the level.

Planes stand in for runtime camera-facing billboards. Set note_preview_time to
capture different phases in separate editor calls. This does not test gameplay.
"""
from pathlib import Path
import json
import math
import unreal

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
out = Path(unreal.Paths.project_saved_dir()) / "SugetFace/ExcitedNotesPreview"
out.mkdir(parents=True, exist_ok=True)
material = unreal.load_asset("/Game/Ter/Character/Suget/Effects/M_SugetExcitedNote")
assert material
created = []
try:
    bot = actors.spawn_actor_from_class(unreal.load_class(None,
        "/Game/Ter/Character/Suget/BP_SugetBot.BP_SugetBot_C"), unreal.Vector(0, 0, 50000))
    created.append(bot)
    bot.set_actor_scale3d(unreal.Vector(.5, .5, .5))
    face = bot.get_component_by_class(unreal.TerSugetFaceComponent)
    assert face.initialize_face()
    assert face.set_expression_by_name("Smile", False, False)
    visor = face.get_editor_property("face_mesh")
    transform = visor.get_world_transform()
    center = bot.get_visual_root().get_world_location()
    camera_location = unreal.MathLibrary.transform_location(transform, unreal.Vector(8, 100, 10))
    camera = actors.spawn_actor_from_class(unreal.SceneCapture2D, camera_location,
        unreal.MathLibrary.find_look_at_rotation(camera_location, center + unreal.Vector(0, 0, 8)))
    created.append(camera)
    capture = camera.get_component_by_class(unreal.SceneCaptureComponent2D)
    capture.set_editor_property("capture_every_frame", False)
    capture.set_editor_property("capture_on_movement", False)
    capture.set_editor_property("projection_type", unreal.CameraProjectionMode.ORTHOGRAPHIC)
    capture.set_editor_property("ortho_width", 100.)
    capture.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    target = unreal.RenderingLibrary.create_render_target2d(world, 1000, 750,
        unreal.TextureRenderTargetFormat.RTF_RGBA8)
    capture.set_editor_property("texture_target", target)
    time = globals().get("note_preview_time", 1.6)
    samples = []
    for index in range(5):
        age = time - index * .32
        phase = age % 2. / 2. if age >= 0 else 0.
        angle = index * 2.399963 + math.sin(age * 2.) * .12
        burst = 1. - math.exp(-phase * 12.)
        radius = (46. + 38. * burst + 8. * phase) * .5
        burst_height = (index % 3 - 1) * 12. * burst
        position = center + unreal.Vector(math.cos(angle) * radius,
            math.sin(angle) * radius, (8. + burst_height + 48. * phase) * .5)
        opacity = min(phase / .03, 1.) * min((1. - phase) / .25, 1.) if age >= 0 else 0.
        mid = unreal.MaterialLibrary.create_dynamic_material_instance(world, material)
        mid.set_scalar_parameter_value("NoteVariant", index % 2)
        mid.set_scalar_parameter_value("NoteOpacity", opacity)
        mid.set_scalar_parameter_value("NoteTilt", math.sin(age * 3. + index) * .15)
        rotation = unreal.MathLibrary.transform_rotation(transform,
            unreal.MathLibrary.make_rot_from_xy(unreal.Vector(1, 0, 0), unreal.Vector(0, 0, -1)))
        note = actors.spawn_actor_from_class(unreal.StaticMeshActor, position, rotation)
        created.append(note)
        mesh = note.get_component_by_class(unreal.StaticMeshComponent)
        mesh.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Plane"))
        mesh.set_material(0, mid)
        mesh.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        mesh.set_cast_shadow(False)
        note.set_actor_scale3d(unreal.Vector(.10, .14, 1.))
        samples.append({"index": index, "opacity": opacity, "phase": phase})
    capture.capture_scene()
    unreal.RenderingLibrary.export_render_target(world, target, str(out), f"ExcitedNotes_{time:.2f}.png")
    (out / f"Samples_{time:.2f}.json").write_text(json.dumps(samples, indent=2), encoding="utf-8")
    print("EXCITED_NOTES_PREVIEW_EXPORTED", str(out), time)
finally:
    for actor in reversed(created):
        actors.destroy_actor(actor)
