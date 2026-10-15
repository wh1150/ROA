"""Create three scan-display variants and assign only the bot's face material.

Run with Unreal's Python executor after loading TerGame. No Blueprint/C++ compile.
Existing assets are never recreated. dry_run=True inventories targets only.
"""
from pathlib import Path
import json
import shutil
import unreal

ROOT = Path(unreal.Paths.project_dir())
FOLDER = "/Game/Ter/Character/Suget/Face/Scan"
BASE = "/Game/Ter/Character/Suget/Face/Contour/M_SugetFaceContours"
BOT = "/Game/Ter/Character/Suget/BP_SugetBot"
NAMES = ["M_SugetScanFace", "M_SugetScanHologram", "MI_SugetScanEyesOverlay",
         "MI_SugetScanAnalysis", "MI_SugetScanHologram"]
assets = unreal.EditorAssetLibrary
edit = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def param(mat, name, value):
    vector = isinstance(value, tuple)
    cls = unreal.MaterialExpressionVectorParameter if vector else unreal.MaterialExpressionScalarParameter
    node = edit.create_material_expression(mat, cls)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", unreal.LinearColor(*value) if vector else value)
    return node, "RGB" if vector else ""


def display(mat, mode):
    node = edit.create_material_expression(mat, unreal.MaterialExpressionCustom)
    node.set_editor_property("desc", "Suget scan digital readout")
    node.set_editor_property("code", (ROOT / "Tools/SugetFace/SugetScanDisplay.hlsl").read_text("utf-8"))
    node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    uv = edit.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate)
    inputs = [("UV", uv, "")]
    for name, value in [("Mode", mode), ("Active", 0.), ("Elapsed", 0.), ("Progress", 0.),
                        ("Tint", (.08, 1.1, 1.8, 1.))]:
        inputs.append((name, *param(mat, "ScanDisplay" + name, value)))
    custom_inputs = []
    for name, _, _ in inputs:
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        custom_inputs.append(item)
    node.set_editor_property("inputs", custom_inputs)
    for name, source, pin in inputs:
        assert edit.connect_material_expressions(source, pin, node, name)
    return node, inputs


def black_analysis_background(mat, inputs):
    base = edit.get_material_property_input_node(mat, unreal.MaterialProperty.MP_BASE_COLOR)
    node = edit.create_material_expression(mat, unreal.MaterialExpressionCustom)
    node.set_editor_property("desc", "Black background during full-face analysis")
    node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    node.set_editor_property("code", "float keep = 1.0 - saturate(Active) * step(0.5, Mode) * (1.0 - step(1.5, Mode)); return float4(Base * keep, 0.5 * keep);")
    sources = [("Base", base, "")]
    sources.extend((name, source, pin) for name, source, pin in inputs if name in ["Active", "Mode"])
    ci = []
    for name, _, _ in sources:
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        ci.append(item)
    node.set_editor_property("inputs", ci)
    for name, source, pin in sources:
        assert edit.connect_material_expressions(source, pin, node, name)
    for channels, prop in [("RGB", unreal.MaterialProperty.MP_BASE_COLOR),
                           ("A", unreal.MaterialProperty.MP_SPECULAR)]:
        mask = edit.create_material_expression(mat, unreal.MaterialExpressionComponentMask)
        for channel in "rgba":
            mask.set_editor_property(channel, channel.upper() in channels)
        assert edit.connect_material_expressions(node, "", mask, "")
        assert edit.connect_material_property(mask, "", prop)


def create():
    paths = [FOLDER + "/" + n for n in NAMES]
    exists = [p for p in paths if assets.does_asset_exist(p)]
    print("SCAN_DISPLAY_PLAN", json.dumps({"new_assets": paths, "existing": exists,
          "bot": BOT, "base_preserved": BASE}))
    if globals().get("dry_run", False):
        return
    if exists:
        raise RuntimeError("Scan display assets already exist; inspect them before changing them.")
    assert assets.does_asset_exist(BASE)
    bp = unreal.load_asset(BOT)
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    face = None
    for h in sub.k2_gather_subobject_data_for_blueprint(bp):
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        if isinstance(obj, unreal.TerSugetFaceComponent):
            face = obj
            break
    assert face, "Bot face component missing"
    assert face.get_editor_property("face_material") == unreal.load_asset(BASE)
    assert not face.get_editor_property("pose_library").get_editor_property("use_texture_atlas")
    backup = Path(unreal.Paths.project_saved_dir()) / "SugetFace/BeforeScanDisplay"
    backup.mkdir(parents=True, exist_ok=True)
    original = ROOT / "Content/Ter/Character/Suget/BP_SugetBot.uasset"
    target = backup / original.name
    assert not target.exists(), "Preserve existing backup; inspect before rerun"
    shutil.copy2(original, target)
    (backup / "FaceMaterial.txt").write_text(BASE, encoding="utf-8")
    assets.make_directory(FOLDER)
    mat = tools.duplicate_asset(NAMES[0], FOLDER, unreal.load_asset(BASE))
    eyes = edit.get_material_property_input_node(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    assert eyes
    readout, inputs = display(mat, 0.)
    compose = edit.create_material_expression(mat, unreal.MaterialExpressionCustom)
    compose.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    compose.set_editor_property("code", "return Eyes * (1.0 - saturate(Active) * step(0.5, Mode)) + Display.rgb;")
    ci = []
    for name in ["Eyes", "Display", "Active", "Mode"]:
        i = unreal.CustomInput()
        i.set_editor_property("input_name", name)
        ci.append(i)
    compose.set_editor_property("inputs", ci)
    assert edit.connect_material_expressions(eyes, "", compose, "Eyes")
    assert edit.connect_material_expressions(readout, "", compose, "Display")
    for name, source, pin in inputs:
        if name in ["Active", "Mode"]:
            assert edit.connect_material_expressions(source, pin, compose, name)
    assert edit.connect_material_property(compose, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    black_analysis_background(mat, inputs)
    edit.layout_material_expressions(mat)
    edit.recompile_material(mat)
    assert assets.save_loaded_asset(mat, only_if_is_dirty=False)

    panel = tools.create_asset(NAMES[1], FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    panel.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    panel.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    panel.set_editor_property("two_sided", True)
    shader, _ = display(panel, 2.)
    for channels, prop in [("RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR),
                           ("A", unreal.MaterialProperty.MP_OPACITY)]:
        mask = edit.create_material_expression(panel, unreal.MaterialExpressionComponentMask)
        for channel in "rgba":
            mask.set_editor_property(channel, channel.upper() in channels)
        assert edit.connect_material_expressions(shader, "", mask, "")
        assert edit.connect_material_property(mask, "", prop)
    edit.layout_material_expressions(panel)
    edit.recompile_material(panel)
    assert assets.save_loaded_asset(panel, only_if_is_dirty=False)
    for name, parent, mode in [(NAMES[2], mat, 0.), (NAMES[3], mat, 1.), (NAMES[4], panel, 2.)]:
        mi = tools.create_asset(name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        edit.set_material_instance_parent(mi, parent)
        for key, value in [("Mode", mode), ("Active", 1.), ("Elapsed", .65), ("Progress", .45)]:
            edit.set_material_instance_scalar_parameter_value(mi, "ScanDisplay" + key, value)
            assert abs(edit.get_material_instance_scalar_parameter_value(mi, "ScanDisplay" + key) - value) < .0001
        edit.update_material_instance(mi)
        assert assets.save_loaded_asset(mi, only_if_is_dirty=False)
    # No Blueprint compilation: modify the existing component template and its material only.
    face.set_editor_property("face_material", mat)
    assert assets.save_loaded_asset(bp, only_if_is_dirty=False)
    print("SCAN_DISPLAY_CREATED", paths)


create()
