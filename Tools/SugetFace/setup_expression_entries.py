"""Add example expression links and entry animations without replacing authored poses."""
import math
import unreal

folder = "/Game/Ter/Character/Suget/Face/Contour"
assets = unreal.EditorAssetLibrary
library = unreal.load_asset(folder + "/DA_SugetContourPoses")
assert library, "Select/create the contour library first."
poses = {str(name): pose for name, pose in library.get_editor_property("poses").items()}
before = {name: pose.export_text() for name, pose in poses.items()}
definitions = dict(library.get_editor_property("expressions"))

if "Surprise" not in poses:
    pose = unreal.TerSugetFacePreset()
    pose.import_text(poses["A_Basic"].export_text())
    points = []
    for i in range(8):
        angle = i * math.pi / 4 - math.pi / 2
        handle = 4 / 3 * math.tan(math.pi / 16)
        point = unreal.TerSugetContourPoint()
        point.set_editor_property("position", unreal.Vector2D(
            .5 + .23 * math.cos(angle), .5 + .35 * math.sin(angle)))
        dx, dy = -.23 * math.sin(angle) * handle, .35 * math.cos(angle) * handle
        point.set_editor_property("incoming", unreal.Vector2D(-dx, -dy))
        point.set_editor_property("outgoing", unreal.Vector2D(dx, dy))
        points.append(point)
    for side in ["left_eye", "right_eye"]:
        eye = pose.get_editor_property(side)
        eye.set_editor_property("contour_points", points)
        pose.set_editor_property(side, eye)
    poses["Surprise"] = pose


def keys(sequence):
    result = []
    for time, name in sequence:
        key = unreal.TerSugetFaceKey()
        key.set_editor_property("time", time)
        key.set_editor_property("pose_name", name)
        result.append(key)
    return result


samples = [
    ("Base", "A_Basic", .3, [(0, "None"), (.1, "C_Closed"), (.3, "A_Basic")]),
    ("Smile", "Smile", .4, [(0, "None"), (.14, "Smile_Transition"), (.4, "Smile")]),
    ("Sad", "Sad_Small", .5, [(0, "None"), (.12, "Sad_Transition"),
                             (.28, "Sad_Full"), (.5, "Sad_Small")]),
    ("Surprise", "Surprise", .3, [(0, "None"), (.08, "C_Closed"), (.3, "Surprise")]),
]
tools = unreal.AssetToolsHelpers.get_asset_tools()
with unreal.ScopedEditorTransaction("Add Suget expression entry samples"):
    library.modify()
    library.set_editor_property("poses", poses)
    for name, final, duration, sequence in samples:
        if unreal.Name(name) in definitions:
            continue
        path = folder + "/DA_SugetEntry" + name
        entry = unreal.load_asset(path) if assets.does_asset_exist(path) else None
        if entry is None:
            factory = unreal.DataAssetFactory()
            factory.set_editor_property("data_asset_class", unreal.TerSugetFaceAnimation)
            entry = tools.create_asset("DA_SugetEntry" + name, folder,
                                       unreal.TerSugetFaceAnimation, factory)
            assert entry
            entry.set_editor_property("library", library)
            entry.set_editor_property("duration", duration)
            entry.set_editor_property("left_keys", keys(sequence))
            entry.set_editor_property("right_keys", keys(sequence))
            assert assets.save_loaded_asset(entry, only_if_is_dirty=False)
        assert entry.get_editor_property("library") == library
        definition = unreal.TerSugetFaceExpression()
        definition.set_editor_property("final_pose", final)
        definition.set_editor_property("entry_animation", entry)
        definition.set_editor_property("allow_auto_blink", name in ("Base", "Surprise"))
        definitions[unreal.Name(name)] = definition
    library.set_editor_property("expressions", definitions)
after = {str(name): pose for name, pose in library.get_editor_property("poses").items()}
assert all(after[name].export_text() == text for name, text in before.items())
assert assets.save_loaded_asset(library, only_if_is_dirty=False)
unreal.SystemLibrary.execute_console_command(None, "Ter.SugetFaceEditor "
    + library.get_path_name() + " " + folder + "/DA_SugetEntrySmile")
print("EXPRESSION_ENTRIES", [str(name) for name in definitions], "existing poses preserved")
