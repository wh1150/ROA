"""Regression: runtime mesh Details reconstruction must retain the selected face."""
import json
from pathlib import Path
import traceback
import unreal


def run():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    assert world, "Start PIE/Simulate on L_HUDTest first"
    actor = next(a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
                 if a.get_component_by_class(unreal.TerSugetFaceComponent)
                 and a.get_component_by_class(unreal.SkeletalMeshComponent))
    library = unreal.load_asset("/Game/Ter/Character/Suget/Face/DA_SugetFacePoses")
    report = {"passed": False, "checks": []}
    state = {"phase": 0}
    start = unreal.GameplayStatics.get_time_seconds(world)

    def face():
        return actor.get_component_by_class(unreal.TerSugetFaceComponent)

    def check_pose(name):
        current = face()
        assert str(current.get_editor_property("preset_name")) == name
        pose = library.get_editor_property("poses")[unreal.Name(name)]
        mid = current.get_face_material()
        assert mid.get_editor_property("parent") == current.get_editor_property("face_material")
        parameters = unreal.MaterialEditingLibrary.get_scalar_parameter_names(
            current.get_editor_property("face_material"))
        assert "LeftEyeCurveBlend" in [str(p) for p in parameters]
        visor = next(m for m in actor.get_components_by_class(unreal.MeshComponent)
                     if m.get_material_index("MI_EmoRobot_GlassVisor") >= 0)
        assert visor.get_material(visor.get_material_index("MI_EmoRobot_GlassVisor")) == mid
        for prefix, prop in (("LeftEye", "left_eye"), ("RightEye", "right_eye")):
            goal = pose.get_editor_property(prop)
            size = mid.get_vector_parameter_value(prefix + "HalfSize")
            assert abs(size.r - goal.half_size.x) < 0.0001
            assert abs(size.g - goal.half_size.y) < 0.0001
            assert abs(mid.get_scalar_parameter_value(prefix + "CurveBlend")
                       - goal.curve_blend) < 0.0001

    def reconstruct(animation, name):
        old = face()
        sk = actor.get_component_by_class(unreal.SkeletalMeshComponent)
        data = sk.get_editor_property("animation_data").copy()
        asset = unreal.load_asset("/Game/Ter/Character/Suget/Animation/RTG_Anim/" + animation)
        assert asset
        data.set_editor_property("anim_to_play", asset)
        sk.set_editor_property("animation_data", data)
        assert face() != old, "Details did not recreate the component"
        face().call_method("SetAutoBlinkEnabled", (False,))
        check_pose(name)
        report["checks"].append("reconstruction_retains_" + name)

    face().call_method("SetAutoBlinkEnabled", (False,))
    assert face().set_expression_by_name("Smile", False)
    check_pose("Smile")
    reconstruct("A_EmoRobot02_EmoLaught", "Smile")
    face().set_editor_property("preset_name", "Sad_Curve")

    def finish(error=None):
        unreal.unregister_slate_post_tick_callback(state["handle"])
        report.update(passed=error is None, error=error)
        output = Path(unreal.Paths.project_saved_dir()) / "SugetFace/SkeletalAnimation_RuntimeReport.json"
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(report, indent=2), encoding="utf-8")
        print("SKELETAL_ANIMATION_RUNTIME_REPORT", report["passed"], error)

    def tick(_delta):
        try:
            assert unreal.GameplayStatics.get_time_seconds(world) - start < 10
            if face().is_expression_transitioning():
                return
            if state["phase"] == 0:
                check_pose("Sad_Curve")
                report["checks"].append("details_expression_after_reconstruction")
                reconstruct("A_EmoRobot02_EmoCry", "Sad_Curve")
                face().call_method("SetPresetName", (unreal.Name("Smile"),))
                state["phase"] = 1
            else:
                check_pose("Smile")
                report["checks"].append("expression_after_second_reconstruction")
                finish()
        except Exception:
            finish(traceback.format_exc())

    state["handle"] = unreal.register_slate_post_tick_callback(tick)
    print("SKELETAL_ANIMATION_VERIFICATION_STARTED")


run()
