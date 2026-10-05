"""Check stopped-editor selection and selected-list edits without saving test changes."""
import json
from pathlib import Path
import unreal


def run():
    assert not unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    actor = next(a for a in actors if a.get_actor_label() == "P2_A_Basic")
    face = actor.get_component_by_class(unreal.TerSugetFaceComponent)
    original_name = face.get_editor_property("preset_name")
    original_presets = dict(face.get_editor_property("expression_presets"))
    face.set_editor_property("preset_name", "Smile_2")
    assert actor.get_component_by_class(unreal.TerSugetFaceComponent) == face
    mid = face.get_face_material()
    assert mid and abs(mid.get_scalar_parameter_value("LeftEyeCurveBlend") - 1) < 0.001
    presets = dict(face.get_editor_property("expression_presets"))
    selected = presets[unreal.Name("Smile_2")]
    original_eye = selected.get_editor_property("left_eye")
    changed_eye = original_eye.copy()
    changed_eye.set_editor_property("curve_bend", 0.35)
    changed = selected.copy()
    changed.set_editor_property("left_eye", changed_eye)
    presets[unreal.Name("Smile_2")] = changed
    face.set_editor_property("expression_presets", presets)
    assert actor.get_component_by_class(unreal.TerSugetFaceComponent) == face
    assert face.get_face_material() == mid
    assert abs(mid.get_scalar_parameter_value("LeftEyeCurveBend") - 0.35) < 0.001
    face.set_editor_property("expression_presets", original_presets)
    face.set_editor_property("preset_name", original_name)
    report = {"passed": True, "checks": ["editor_selection_creates_preview",
              "selected_list_edit_applies", "preview_mid_preserved", "original_values_restored"]}
    output = Path(unreal.Paths.project_saved_dir()) / "SugetFace/Presets_EditorReport.json"
    output.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print("PRESETS_EDITOR_REPORT", report)


run()
