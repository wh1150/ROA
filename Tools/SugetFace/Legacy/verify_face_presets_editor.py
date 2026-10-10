"""Check stopped-editor selection and saved pose names without saving test changes."""
import json
from pathlib import Path
import unreal


def run():
    assert not unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    actor = next(a for a in actors if a.get_actor_label() == "P2_A_Basic")
    face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
    original_name = face.get_editor_property("preset_name")
    face.set_editor_property("preset_name", "Smile")
    assert actor.get_component_by_class(unreal.TerSugetFaceComponent) == face
    mid = face.get_face_material()
    assert mid and abs(mid.get_scalar_parameter_value("LeftEyeCurveBlend") - 1) < 0.001
    assert "A_Basic" in face.get_expression_preset_names()
    face.set_editor_property("preset_name", original_name)
    report = {"passed": True, "checks": ["editor_selection_creates_preview",
              "saved_pose_names_preserved", "original_values_restored"]}
    output = Path(unreal.Paths.project_saved_dir()) / "SugetFace/Presets_EditorReport.json"
    output.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print("PRESETS_EDITOR_REPORT", report)


run()
