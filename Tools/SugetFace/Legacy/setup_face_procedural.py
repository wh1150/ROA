"""Unreal Editor Python: create P1 assets without replacing P0 or atlas assets."""
import unreal

FOLDER = "/Game/Ter/Character/Suget/Face"
FUNCTION_PATH = FOLDER + "/MF_SugetEyeShape"
MATERIAL_PATH = FOLDER + "/M_SugetFaceProcedural"


def run():
    assets = unreal.EditorAssetLibrary
    library = unreal.MaterialEditingLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    if assets.does_asset_exist(FUNCTION_PATH) or assets.does_asset_exist(MATERIAL_PATH):
        raise RuntimeError("P1 assets already exist; inspect them instead of overwriting.")
    assets.make_directory(FOLDER)
    function = tools.create_asset(
        "MF_SugetEyeShape", FOLDER, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    material = tools.create_asset(
        "M_SugetFaceProcedural", FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    assert function and material

    specifications = [
        ("UV", unreal.FunctionInputType.FUNCTION_INPUT_VECTOR2),
        ("Center", unreal.FunctionInputType.FUNCTION_INPUT_VECTOR2),
        ("HalfSize", unreal.FunctionInputType.FUNCTION_INPUT_VECTOR2),
        ("Rotation", unreal.FunctionInputType.FUNCTION_INPUT_SCALAR),
        ("Radius", unreal.FunctionInputType.FUNCTION_INPUT_SCALAR),
        ("Aspect", unreal.FunctionInputType.FUNCTION_INPUT_SCALAR),
    ]
    inputs = []
    custom_inputs = []
    for index, (name, kind) in enumerate(specifications):
        node = library.create_material_expression_in_function(
            function, unreal.MaterialExpressionFunctionInput, -600, index * 140)
        node.set_editor_property("input_name", name)
        node.set_editor_property("input_type", kind)
        node.set_editor_property("sort_priority", index)
        inputs.append(node)
        custom_input = unreal.CustomInput()
        custom_input.set_editor_property("input_name", name)
        custom_inputs.append(custom_input)
    shape = library.create_material_expression_in_function(
        function, unreal.MaterialExpressionCustom, -250, 0)
    shape.set_editor_property("description", "P1: inverse rotation, rounded-box SDF and AA")
    shape.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    shape.set_editor_property("inputs", custom_inputs)
    shape.set_editor_property("code", """
float aspect = max(Aspect, 0.0001);
float2 p = (UV - Center) * float2(aspect, 1.0);
float angle = radians(Rotation);
float s = sin(angle);
float c = cos(angle);
p = float2(c * p.x + s * p.y, -s * p.x + c * p.y);
float2 size = max(HalfSize, float2(0.0001, 0.0001)) * float2(aspect, 1.0);
float r = clamp(Radius, 0.0, min(size.x, size.y));
float2 q = abs(p) - size + r;
float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
float aa = clamp(fwidth(d), 0.00001, 0.01);
return 1.0 - smoothstep(-aa, aa, d);
""")
    for node, (name, _) in zip(inputs, specifications):
        assert library.connect_material_expressions(node, "", shape, name)
    output = library.create_material_expression_in_function(
        function, unreal.MaterialExpressionFunctionOutput, 100, 0)
    output.set_editor_property("output_name", "Mask")
    assert library.connect_material_expressions(shape, "", output, "")
    library.update_material_function(function)
    assert assets.save_loaded_asset(function, only_if_is_dirty=False)

    def expression(kind, x, y):
        return library.create_material_expression(material, kind, x, y)

    def parameter(name, value, y):
        vector = isinstance(value, tuple)
        kind = (unreal.MaterialExpressionVectorParameter if vector
                else unreal.MaterialExpressionScalarParameter)
        node = expression(kind, -1000, y)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", unreal.LinearColor(*value) if vector else value)
        return node

    uv = expression(unreal.MaterialExpressionTextureCoordinate, -1000, -200)
    uv.set_editor_property("coordinate_index", 0)
    aspect = parameter("UVAspectRatio", 1.0, -100)
    eye_colors = []
    for index, prefix in enumerate(("LeftEye", "RightEye")):
        y = index * 1000
        call = expression(unreal.MaterialExpressionMaterialFunctionCall, -500, y)
        assert call.set_material_function(function)
        center = parameter(prefix + "Center", (0.28125 if index == 0 else 0.71875,
                                               0.5, 0.0, 0.0), y)
        size = parameter(prefix + "HalfSize", (0.09375, 0.125, 0.0, 0.0), y + 150)
        rotation = parameter(prefix + "Rotation", 0.0, y + 300)
        radius = parameter(prefix + "CornerRadius", 0.046875, y + 450)
        color = parameter(prefix + "Color", (0.1, 0.8, 1.0, 1.0), y + 600)
        emission = parameter(prefix + "Emission", 1.0, y + 750)
        for node, name in ((uv, "UV"), (center, "Center"), (size, "HalfSize"),
                           (rotation, "Rotation"), (radius, "Radius"), (aspect, "Aspect")):
            assert library.connect_material_expressions(node, "", call, name)
        masked_color = expression(unreal.MaterialExpressionMultiply, -200, y)
        assert library.connect_material_expressions(call, "Mask", masked_color, "A")
        assert library.connect_material_expressions(color, "", masked_color, "B")
        glow = expression(unreal.MaterialExpressionMultiply, 0, y)
        assert library.connect_material_expressions(masked_color, "", glow, "A")
        assert library.connect_material_expressions(emission, "", glow, "B")
        eye_colors.append(glow)
    combined = expression(unreal.MaterialExpressionAdd, 250, 0)
    for color, pin in zip(eye_colors, ("A", "B")):
        assert library.connect_material_expressions(color, "", combined, pin)
    assert library.connect_material_property(combined, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    # The opaque, lit visor keeps its black surface; only the eyes emit light.
    library.recompile_material(material)
    assert assets.save_loaded_asset(material, only_if_is_dirty=False)
    print("P1_ASSETS_CREATED", FUNCTION_PATH, MATERIAL_PATH)


run()
