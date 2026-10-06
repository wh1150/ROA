"""Add missing transition contours without replacing any existing pose or animation."""
from pathlib import Path
import json
import unreal

folder = "/Game/Ter/Character/Suget/Face/Contour"
library = unreal.load_asset(folder + "/DA_SugetContourPoses")
assert library, "Create the contour pose library first."
poses = {str(name): pose for name, pose in library.get_editor_property("poses").items()}
before = {str(name): pose.export_text() for name, pose in poses.items()}

# Anchor roles remain top, top-right, right, bottom-right, bottom, then the left side.
shapes = {
    "Smile_Transition": [(.5, .50), (.60, .52), (.64, .59), (.58, .69),
                         (.5, .77), (.42, .69), (.36, .59), (.40, .52)],
    "Sad_Transition": [(.5, .50), (.57, .59), (.64, .69), (.60, .75),
                       (.5, .77), (.40, .75), (.36, .69), (.43, .59)],
}
missing = [name for name in shapes if name not in before]
if missing:
    backup = Path(unreal.Paths.project_saved_dir()) / "SugetFace/ContourBeforeTransitions.json"
    backup.parent.mkdir(parents=True, exist_ok=True)
    if not backup.exists():
        backup.write_text(json.dumps(before, ensure_ascii=False, indent=2), encoding="utf-8")
    with unreal.ScopedEditorTransaction("Add Suget contour transition poses"):
        library.modify()
        for name in missing:
            # Copy styling and eye placement; only the new pose's contour is changed.
            pose = unreal.TerSugetFacePreset()
            pose.import_text(poses["A_Basic"].export_text())
            coords = shapes[name]
            for side in ["left_eye", "right_eye"]:
                eye = pose.get_editor_property(side)
                contour = []
                for i, (x, y) in enumerate(coords):
                    previous, following = coords[(i - 1) % 8], coords[(i + 1) % 8]
                    handle = ((following[0] - previous[0]) / 6,
                              (following[1] - previous[1]) / 6)
                    tip = i == (4 if name == "Smile_Transition" else 0)
                    point = unreal.TerSugetContourPoint()
                    point.set_editor_property("position", unreal.Vector2D(x, y))
                    point.set_editor_property("incoming", unreal.Vector2D(
                        0 if tip else -handle[0], 0 if tip else -handle[1]))
                    point.set_editor_property("outgoing", unreal.Vector2D(
                        0 if tip else handle[0], 0 if tip else handle[1]))
                    point.set_editor_property("smooth", not tip)
                    contour.append(point)
                eye.set_editor_property("contour_points", contour)
                pose.set_editor_property(side, eye)
            poses[name] = pose
        library.set_editor_property("poses", poses)
    after = {str(name): pose for name, pose in library.get_editor_property("poses").items()}
    assert all(after[name].export_text() == text for name, text in before.items())
    assert unreal.EditorAssetLibrary.save_loaded_asset(library, only_if_is_dirty=False)
print("CONTOUR_TRANSITIONS", "added", missing, "total", len(poses))
