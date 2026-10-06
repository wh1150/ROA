"""Add lower-lid pins and parameters to the existing P2 assets without rebuilding their graphs."""
from pathlib import Path
import shutil
import unreal


def run():
    folder = "/Game/Ter/Character/Suget/Face/"
    function = unreal.load_asset(folder + "MF_SugetEyeShapeP2")
    material = unreal.load_asset(folder + "M_SugetFaceShapes")
    assert function and material
    library = unreal.MaterialEditingLibrary
    nodes = library.get_material_function_expressions(function)
    custom = next(n for n in nodes if isinstance(n, unreal.MaterialExpressionCustom))
    inputs = {str(n.get_editor_property("input_name")): n for n in nodes
              if isinstance(n, unreal.MaterialExpressionFunctionInput)}
    calls = [n for n in library.get_material_expressions(material)
             if isinstance(n, unreal.MaterialExpressionMaterialFunctionCall)
             and n.get_editor_property("material_function") == function]
    assert len(calls) == 2
    project = Path(unreal.Paths.project_dir())
    backup = project / "Saved/SugetFace/LowerLidBackup"
    backup.mkdir(parents=True, exist_ok=True)
    for name in ("MF_SugetEyeShapeP2", "M_SugetFaceShapes"):
        destination = backup / (name + ".uasset")
        if not destination.exists():
            shutil.copy2(project / "Content/Ter/Character/Suget/Face" / destination.name,
                         destination)
    custom_inputs = list(custom.get_editor_property("inputs"))
    specs = [("LowerLidHeight", 1.0), ("LowerLidTilt", 0.0), ("LowerLidCurve", 0.0)]
    for name, default in specs:
        node = inputs.get(name)
        if not node:
            node = library.create_material_expression_in_function(
                function, unreal.MaterialExpressionFunctionInput, -600, len(inputs) * 140)
            node.set_editor_property("input_name", name)
            node.set_editor_property("input_type", unreal.FunctionInputType.FUNCTION_INPUT_SCALAR)
            node.set_editor_property("sort_priority", len(inputs))
        preview = unreal.Vector4f()
        preview.set_editor_property("x", default)
        node.set_editor_property("preview_value", preview)
        node.set_editor_property("use_preview_value_as_default", True)
        inputs[name] = node
        if name not in [str(i.get_editor_property("input_name")) for i in custom_inputs]:
            custom_input = unreal.CustomInput()
            custom_input.set_editor_property("input_name", name)
            custom_inputs.append(custom_input)
    custom.set_editor_property("inputs", custom_inputs)
    custom.set_editor_property("code", (project / "Tools/SugetFace/SugetEyeShapeP2.hlsl")
                               .read_text(encoding="utf-8"))
    for name, _ in specs:
        assert library.connect_material_expressions(inputs[name], "", custom, name)
    library.update_material_function(function)
    parameters = {str(n.get_editor_property("parameter_name")): n
                  for n in library.get_material_expressions(material)
                  if isinstance(n, unreal.MaterialExpressionScalarParameter)}
    for call in calls:
        old_inputs = list(library.get_inputs_for_material_expression(material, call))
        center = next(n for n in old_inputs if isinstance(n, unreal.MaterialExpressionVectorParameter)
                      and str(n.get_editor_property("parameter_name")).endswith("Center"))
        prefix = str(center.get_editor_property("parameter_name"))[:-6]
        assert call.set_material_function(function)
        for index, (name, default) in enumerate(specs):
            parameter = prefix + name
            node = parameters.get(parameter)
            if not node:
                node = library.create_material_expression(
                    material, unreal.MaterialExpressionScalarParameter,
                    -1000, (0 if prefix == "LeftEye" else 2600) + 2200 + index * 140)
                node.set_editor_property("parameter_name", parameter)
                node.set_editor_property("default_value", default)
                node.set_editor_property("group", prefix + " Shape")
            assert library.connect_material_expressions(node, "", call, name)
        new_inputs = list(library.get_inputs_for_material_expression(material, call))
        assert all(n in new_inputs for n in old_inputs if n), "Existing connections changed"
    library.recompile_material(material)
    assert unreal.EditorAssetLibrary.save_loaded_asset(function, only_if_is_dirty=False)
    assert unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
    print("LOWER_LID_ASSETS_UPDATED")


run()
