"""Create isolated contour examples; never replace the user's existing face assets."""
import unreal

folder = "/Game/Ter/Character/Suget/Face/Contour"
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
names = ["DA_SugetContourPoses", "DA_SugetContourBlink",
         "DA_SugetContourSmile", "DA_SugetContourSad"]
if any(assets.does_asset_exist(folder + "/" + name) for name in names):
    raise RuntimeError("Contour examples exist; preserve them.")
material = unreal.load_asset(folder + "/M_SugetContourPreview")
assert material, "Create the C0 preview material first."


def create(name, cls):
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", cls)
    asset = tools.create_asset(name, folder, cls, factory)
    assert asset
    return asset


def points(coords):
    # Same clockwise anchor roles in every shape; center differences form smooth handles.
    result = []
    for i, (x, y) in enumerate(coords):
        prev = coords[(i - 1) % 8]
        nxt = coords[(i + 1) % 8]
        handle = ((nxt[0] - prev[0]) / 6, (nxt[1] - prev[1]) / 6)
        p = unreal.TerSugetContourPoint()
        p.set_editor_property("position", unreal.Vector2D(x, y))
        p.set_editor_property("incoming", unreal.Vector2D(-handle[0], -handle[1]))
        p.set_editor_property("outgoing", unreal.Vector2D(*handle))
        result.append(p)
    return result


shapes = {
    "A_Basic": [(0.5, .18), (.66, .22), (.7, .5), (.66, .78),
                (.5, .82), (.34, .78), (.3, .5), (.34, .22)],
    "B_ClosingDrop": [(.5, .3), (.58, .4), (.66, .58), (.64, .77),
                      (.5, .8), (.36, .77), (.34, .58), (.42, .4)],
    "C_Closed": [(.5, .75), (.75, .75), (.83, .765), (.75, .79),
                 (.5, .79), (.25, .79), (.17, .765), (.25, .75)],
    "D_OpeningMound": [(.5, .61), (.61, .66), (.67, .74), (.61, .79),
                       (.5, .8), (.39, .79), (.33, .74), (.39, .66)],
    "E_OpeningDrop": [(.5, .16), (.55, .36), (.6, .58), (.59, .78),
                      (.5, .82), (.41, .78), (.4, .58), (.45, .36)],
    "F_Oval": [(.5, .18), (.64, .27), (.68, .5), (.64, .73),
               (.5, .82), (.36, .73), (.32, .5), (.36, .27)],
    "Smile": [(.5, .38), (.67, .44), (.8, .59), (.65, .55),
              (.5, .52), (.35, .55), (.2, .59), (.33, .44)],
    "Sad_Full": [(.5, .4), (.66, .35), (.7, .55), (.64, .76),
                 (.5, .8), (.36, .76), (.3, .55), (.34, .4)],
    "Sad_Small": [(.5, .66), (.68, .59), (.76, .54), (.67, .73),
                  (.5, .77), (.33, .73), (.24, .54), (.32, .59)],
}
library = create(names[0], unreal.TerSugetFaceLibrary)
poses = {}
for name, coords in shapes.items():
    pose = unreal.TerSugetFacePreset()
    for side in ["left_eye", "right_eye"]:
        eye = pose.get_editor_property(side)
        side_coords = coords
        if side == "right_eye" and name.startswith("Sad"):
            # Reverse reflected order to keep anchor 0 at top and 2 on the right.
            side_coords = [(1 - coords[-i % 8][0], coords[-i % 8][1]) for i in range(8)]
        contour = points(side_coords)
        eye.set_editor_property("contour_points", contour)
        pose.set_editor_property(side, eye)
    poses[name] = pose
library.set_editor_property("poses", poses)
library.set_editor_property("contour_preview_material", material)


def keys(timed):
    result = []
    for time, name in timed:
        key = unreal.TerSugetFaceKey()
        key.set_editor_property("time", time)
        key.set_editor_property("pose_name", name)
        key.set_editor_property("blend", unreal.TerSugetFaceBlend.SMOOTH)
        result.append(key)
    return result


blink = create(names[1], unreal.TerSugetFaceAnimation)
blink.set_editor_property("library", library)
blink.set_editor_property("duration", .2)
sequence = ["A_Basic", "B_ClosingDrop", "C_Closed",
            "D_OpeningMound", "E_OpeningDrop", "F_Oval", "A_Basic", "A_Basic"]
blink.set_editor_property("right_keys", keys([(i * .025, name)
                                             for i, name in enumerate(sequence)]))
left_sequence = [sequence[0]] + sequence[:7]
blink.set_editor_property("left_keys", keys([(i * .025, name)
                                            for i, name in enumerate(left_sequence)]))
for asset_name, target in [(names[2], "Smile"), (names[3], "Sad_Small")]:
    animation = create(asset_name, unreal.TerSugetFaceAnimation)
    animation.set_editor_property("library", library)
    animation.set_editor_property("duration", .6)
    animation.set_editor_property("left_keys", keys([(0, "A_Basic"), (.4, target)]))
    animation.set_editor_property("right_keys", keys([(0, "A_Basic"), (.5, target)]))
    assert assets.save_loaded_asset(animation, only_if_is_dirty=False)
assert assets.save_loaded_asset(library, only_if_is_dirty=False)
assert assets.save_loaded_asset(blink, only_if_is_dirty=False)
unreal.SystemLibrary.execute_console_command(None, "Ter.SugetFaceEditor "
    + folder + "/" + names[0] + " " + folder + "/" + names[1])
print("CONTOUR_POSES_CREATED", len(poses), names)
