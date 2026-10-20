"""Run in Unreal Editor Python. Creates the dodge overlay without replacing an existing asset."""
from pathlib import Path
import unreal


ROOT = "/Game/Ter/Camera/Materials"
ASSET_PATH = ROOT + "/M_PP_JustDodge"
EDIT = unreal.MaterialEditingLibrary


def create():
    if unreal.EditorAssetLibrary.does_asset_exist(ASSET_PATH):
        raise RuntimeError(ASSET_PATH + " already exists; preserve the tuned asset")
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_PP_JustDodge", ROOT, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    material.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    material.set_editor_property("blendable_priority", 20)

    screen = EDIT.create_material_expression(material, unreal.MaterialExpressionScreenPosition)
    scene = EDIT.create_material_expression(material, unreal.MaterialExpressionSceneTexture)
    scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    effect = EDIT.create_material_expression(material, unreal.MaterialExpressionCustom)
    effect.set_editor_property("description", "Just dodge: peripheral radial blur, vignette and cool grade")
    effect.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    effect.set_editor_property("code", Path(__file__).with_name("JustDodgeCamera.hlsl").read_text(encoding="utf-8"))

    scalars = [
        ("EffectStrength", 0.0, "Runtime", "Zero is an exact pass-through; runtime drives this to one."),
        ("BlurRadius", 0.04, "Peripheral Blur", "Radial sample spread in viewport UV units."),
        ("InnerRadius", 0.15, "Peripheral Blur", "Clear center radius in normalized viewport coordinates."),
        ("OuterRadius", 0.70, "Peripheral Blur", "Radius at which the peripheral mask reaches full strength."),
        ("VignetteStrength", 0.42, "Color", "Peripheral darkening at peak strength."),
        ("Darken", 0.08, "Color", "Subtle full-screen darkening at peak strength."),
        ("Desaturation", 0.12, "Color", "Partial desaturation at peak strength."),
    ]
    vectors = [
        ("FocusCenter", unreal.LinearColor(0.5, 0.48, 0.0, 0.0), "Peripheral Blur"),
        ("CoolTint", unreal.LinearColor(0.94, 1.0, 1.04, 1.0), "Color"),
    ]
    inputs = []
    for name in ["UV", "SceneColor"] + [row[0] for row in scalars + vectors]:
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        inputs.append(item)
    effect.set_editor_property("inputs", inputs)

    def connect(node, output, pin):
        assert EDIT.connect_material_expressions(node, output, effect, pin), pin

    connect(screen, "ViewportUV", "UV")
    connect(scene, "Color", "SceneColor")
    for name, value, group, description in scalars:
        node = EDIT.create_material_expression(material, unreal.MaterialExpressionScalarParameter)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", value)
        node.set_editor_property("group", group)
        node.set_editor_property("desc", description)
        connect(node, "", name)
    for name, value, group in vectors:
        node = EDIT.create_material_expression(material, unreal.MaterialExpressionVectorParameter)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", value)
        node.set_editor_property("group", group)
        connect(node, "RGBA", name)
    assert EDIT.connect_material_property(effect, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    EDIT.layout_material_expressions(material)
    EDIT.recompile_material(material)
    assert unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
    print("JUST_DODGE_MATERIAL_CREATED", material.get_path_name())


create()
