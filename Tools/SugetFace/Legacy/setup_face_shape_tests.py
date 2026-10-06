"""Create an isolated P2 pose gallery; never overwrite P0/P1 maps or the main bot BP."""
import unreal


MAP_PATH = "/Game/Ter/Character/Suget/Tests/L_SugetFaceP2"
MATERIAL_PATH = "/Game/Ter/Character/Suget/Face/M_SugetFaceShapes"
BP_PATH = "/Game/Ter/Character/Suget/Tests/BP_SugetFaceTest"

# A-F are static comparison poses, not an approved blink playback timeline.
POSES = [
    ("A_Basic", {}, {}),
    ("B_ClosingDrop", {"half_size": (0.085, 0.10), "oval_blend": 1.0,
                       "top_taper": 0.65}, {}),
    ("C_Closed", {"half_size": (0.105, 0.012), "oval_blend": 1.0}, {}),
    ("D_OpeningMound", {"half_size": (0.065, 0.035), "oval_blend": 1.0,
                        "top_taper": 0.55}, {}),
    ("E_OpeningDrop", {"half_size": (0.045, 0.13), "oval_blend": 1.0,
                       "top_taper": 0.85}, {}),
    ("F_Oval", {"half_size": (0.065, 0.12), "oval_blend": 1.0}, {}),
    ("Smile_1", {"half_size": (0.045, 0.045), "oval_blend": 1.0,
                 "bottom_taper": 0.75}, {"half_size": (0.055, 0.012),
                                         "oval_blend": 1.0, "rotation": -20.0}),
    ("Smile_2", {"half_size": (0.095, 0.075), "curve_blend": 1.0,
                 "curve_bend": 0.65, "curve_thickness": 0.22},
                {"half_size": (0.03, 0.04), "oval_blend": 1.0}),
    ("Smile_3", {"half_size": (0.095, 0.075), "curve_blend": 1.0,
                 "curve_bend": 0.65, "curve_thickness": 0.22},
                {"half_size": (0.03, 0.05), "oval_blend": 1.0, "bottom_taper": 0.7}),
    ("Sad_Full", {"half_size": (0.075, 0.075), "upper_lid_height": -0.45,
                  "upper_lid_tilt": -0.25, "upper_lid_curve": 0.12},
                 {"half_size": (0.075, 0.075), "upper_lid_height": -0.45,
                  "upper_lid_tilt": 0.25, "upper_lid_curve": 0.12}),
    ("Sad_Curve", {"half_size": (0.095, 0.055), "curve_blend": 1.0,
                   "curve_bend": -0.5, "curve_thickness": 0.3, "rotation": -12.0},
                  {"half_size": (0.095, 0.055), "curve_blend": 1.0,
                   "curve_bend": -0.5, "curve_thickness": 0.3, "rotation": 12.0}),
]


def settings(index, values):
    eye = unreal.TerSugetEyeSettings()
    eye.center = unreal.Vector2D(0.28125 if index == 0 else 0.71875, 0.5)
    for name, value in values.items():
        eye.set_editor_property(name, unreal.Vector2D(*value) if isinstance(value, tuple) else value)
    return eye


def run():
    assets = unreal.EditorAssetLibrary
    if assets.does_asset_exist(MAP_PATH):
        raise RuntimeError("P2 gallery exists; inspect it instead of overwriting.")
    material = unreal.load_asset(MATERIAL_PATH)
    bp = unreal.load_asset(BP_PATH)
    assert material and bp
    assert not unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()
    assert unreal.EditorLevelLibrary.new_level(MAP_PATH)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for index, (name, left, right) in enumerate(POSES):
        actor = actors.spawn_actor_from_class(bp.generated_class(),
                                             unreal.Vector((index % 4) * 320, 0, -(index // 4) * 240))
        actor.set_actor_label("P2_" + name)
        actor.set_actor_scale3d(unreal.Vector(8, 8, 8))
        actor.static_mesh_component.set_material(0, material)
        face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
        assert face
        face.set_editor_property("face_material", material)
        face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
        face.set_editor_property("left_eye", settings(0, left))
        face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
        face.set_editor_property("right_eye", settings(1, right or left))
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    world.get_world_settings().set_editor_property("default_game_mode", unreal.GameModeBase)
    unreal.EditorLevelLibrary.set_level_viewport_camera_info(
        unreal.Vector(480, 1700, -230), unreal.Rotator(pitch=0, yaw=-90, roll=0))
    assert unreal.EditorLevelLibrary.save_current_level()
    print("P2_POSE_GALLERY_CREATED", MAP_PATH, len(POSES))


run()
