"""Capture edited P2 pose values into a named list on a separate test map."""
import unreal


SOURCE_MAP = "/Game/Ter/Character/Suget/Tests/L_SugetFaceP2"
TEST_MAP = "/Game/Ter/Character/Suget/Tests/L_SugetFacePresets"


def run():
    assets = unreal.EditorAssetLibrary
    if assets.does_asset_exist(TEST_MAP):
        raise RuntimeError("Preset test map exists; preserve its edited values.")
    assert not unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()
    assert unreal.EditorLevelLibrary.load_level(SOURCE_MAP)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    poses = sorted((a for a in actors if a.get_actor_label().startswith("P2_")),
                   key=lambda a: a.get_actor_label())
    captured = []
    for pose in poses:
        source = pose.get_component_by_class(unreal.TerSugetFaceComponent)
        captured.append((pose.get_actor_label()[3:], source.get_editor_property("left_eye").copy(),
                         source.get_editor_property("right_eye").copy()))
    del poses, actors, pose, source
    assert unreal.EditorLevelLibrary.new_level(TEST_MAP)
    bp = unreal.load_asset("/Game/Ter/Character/Suget/Tests/BP_SugetFaceTest")
    material = unreal.load_asset("/Game/Ter/Character/Suget/Face/M_SugetFaceShapes")
    actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(
        bp.generated_class(), unreal.Vector(0, 0, 0))
    actor.set_actor_label("P2_A_Basic")
    actor.set_actor_scale3d(unreal.Vector(8, 8, 8))
    actor.static_mesh_component.set_material(0, material)
    face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
    face.set_editor_property("face_material", material)
    original_left, original_right = captured[0][1:]
    for name, left, right in captured:
        face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
        face.set_editor_property("left_eye", left)
        face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
        face.set_editor_property("right_eye", right)
        face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
        assert face.save_expression_preset(name)
    face.set_editor_property("left_eye", original_left)
    face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
    face.set_editor_property("right_eye", original_right)
    face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
    face.set_editor_property("preset_name", "A_Basic")
    assert len(face.get_editor_property("expression_presets")) == len(captured)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    world.get_world_settings().set_editor_property("default_game_mode", unreal.GameModeBase)
    unreal.EditorLevelLibrary.set_level_viewport_camera_info(
        unreal.Vector(0, 450, 0), unreal.Rotator(pitch=0, yaw=-90, roll=0))
    assert unreal.EditorLevelLibrary.save_current_level()
    print("PRESET_LIST_CREATED", TEST_MAP, len(captured))


run()
