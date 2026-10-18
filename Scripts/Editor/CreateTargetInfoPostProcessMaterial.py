"""Create a separate target noise postprocess; never modify the source UI assets."""
import unreal


ROOT = "/Game/Ter/UI/Hud/TargetInfo/Material"
EDIT = unreal.MaterialEditingLibrary
ASSETS = unreal.EditorAssetLibrary
MATERIAL_PATH = ROOT + "/M_PP_TargetInfoBackgroundNoise"
INSTANCE_PATH = ROOT + "/MI_PP_TargetInfoBackgroundNoise"


def custom(material, description, names, code, output_type):
    node = EDIT.create_material_expression(material, unreal.MaterialExpressionCustom)
    node.set_editor_property("description", description)
    node.set_editor_property("output_type", output_type)
    inputs = []
    for name in names:
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        inputs.append(item)
    node.set_editor_property("inputs", inputs)
    node.set_editor_property("code", code)
    return node


def connect(source, output, destination, pin):
    assert EDIT.connect_material_expressions(source, output, destination, pin), pin


def scalar(material, name, value, description):
    node = EDIT.create_material_expression(material, unreal.MaterialExpressionScalarParameter)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    node.set_editor_property("group", "Target Background")
    node.set_editor_property("desc", description)
    return node


def create():
    # Refuse to replace an existing designer-edited asset on subsequent runs.
    assert not ASSETS.does_asset_exist(MATERIAL_PATH), MATERIAL_PATH + " already exists"
    assert not ASSETS.does_asset_exist(INSTANCE_PATH), INSTANCE_PATH + " already exists"
    material = ASSETS.duplicate_asset(ROOT + "/M_BackgroundNoise", MATERIAL_PATH)
    assert material
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    material.set_editor_property(
        "blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)

    original_color = unreal.find_object(material, "MaterialExpressionMultiply_0")
    original_opacity = unreal.find_object(material, "MaterialExpressionMultiply_1")
    texture = unreal.find_object(material, "MaterialExpressionTextureSample_0")
    gradient = unreal.find_object(material, "MaterialExpressionMaterialFunctionCall_0")
    assert all((original_color, original_opacity, texture, gradient))

    screen = EDIT.create_material_expression(material, unreal.MaterialExpressionScreenPosition)
    rect = EDIT.create_material_expression(material, unreal.MaterialExpressionVectorParameter)
    rect.set_editor_property("parameter_name", "RenderBox")
    rect.set_editor_property("default_value", unreal.LinearColor(0, 0, 1, 1))
    rect.set_editor_property("group", "Target Background")
    rect.set_editor_property("desc", "Viewport normalized min X, min Y, max X, max Y (RGBA).")
    local_uv = custom(material, "Noise UV inside target rectangle", ["UV", "Box"],
        "return (UV - Box.xy) / max(Box.zw - Box.xy, float2(0.00001, 0.00001));",
        unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    connect(screen, "ViewportUV", local_uv, "UV")
    connect(rect, "RGBA", local_uv, "Box")
    connect(local_uv, "", texture, "UVs")
    connect(local_uv, "", gradient, "UVs")

    names = ["UV", "Box", "SceneColor", "NoiseColor", "NoiseOpacity", "Stencil",
             "CustomDepth", "SceneDepth", "EffectOpacity", "TargetStencil",
             "DepthBias", "EdgeSoftnessPixels"]
    composite = custom(material, "Scene + target noise, excluding visible target stencil", names,
        """float2 pixelUV = max(abs(ddx(UV)) + abs(ddy(UV)), float2(0.000001, 0.000001));
float2 feather = pixelUV * max(EdgeSoftnessPixels, 0.01);
float2 edge = min(UV - Box.xy, Box.zw - UV);
float coverage = saturate(edge.x / feather.x) * saturate(edge.y / feather.y);
float validBox = (Box.z > Box.x && Box.w > Box.y) ? 1.0 : 0.0;
float stencilMatch = abs(Stencil.r - clamp(round(TargetStencil), 1.0, 255.0)) < 0.5;
float visibleTarget = stencilMatch * (CustomDepth.r <= SceneDepth.r + max(DepthBias, 0.0));
float alpha = saturate(NoiseOpacity * EffectOpacity) * coverage * validBox * (1.0 - visibleTarget);
return lerp(SceneColor.rgb, NoiseColor.rgb, alpha);""",
        unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    connect(screen, "ViewportUV", composite, "UV")
    connect(rect, "RGBA", composite, "Box")
    connect(original_color, "", composite, "NoiseColor")
    connect(original_opacity, "", composite, "NoiseOpacity")
    for pin, texture_id in [
        ("SceneColor", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0),
        ("Stencil", unreal.SceneTextureId.PPI_CUSTOM_STENCIL),
        ("CustomDepth", unreal.SceneTextureId.PPI_CUSTOM_DEPTH),
        ("SceneDepth", unreal.SceneTextureId.PPI_SCENE_DEPTH)
    ]:
        node = EDIT.create_material_expression(material, unreal.MaterialExpressionSceneTexture)
        node.set_editor_property("scene_texture_id", texture_id)
        connect(node, "Color", composite, pin)
    for name, value, description in [
        ("EffectOpacity", 0.0, "0 disables the overlay; 1 preserves the source UI opacity."),
        ("TargetStencil", 1.0, "Enemy CustomDepth stencil ID, 1 to 255. Must match target meshes."),
        ("DepthBias", 1.0, "Visible target depth comparison tolerance, in world centimeters."),
        ("EdgeSoftnessPixels", 1.0, "Rectangle edge feather width in output pixels.")
    ]:
        connect(scalar(material, name, value, description), "", composite, name)
    assert EDIT.connect_material_property(composite, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    EDIT.disconnect_material_property(material, unreal.MaterialProperty.MP_OPACITY)
    EDIT.delete_material_expression(
        material, unreal.find_object(material, "MaterialExpressionTextureCoordinate_0"))
    EDIT.layout_material_expressions(material)
    EDIT.recompile_material(material)
    instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "MI_PP_TargetInfoBackgroundNoise", ROOT, unreal.MaterialInstanceConstant,
        unreal.MaterialInstanceConstantFactoryNew())
    assert instance
    EDIT.set_material_instance_parent(instance, material)
    source = unreal.load_asset(ROOT + "/MI_TargetInfoBackgroundNoise")
    color = EDIT.get_material_instance_vector_parameter_value(source, "BaseColor")
    EDIT.set_material_instance_vector_parameter_value(instance, "BaseColor", color)
    ASSETS.save_loaded_asset(material, only_if_is_dirty=False)
    ASSETS.save_loaded_asset(instance, only_if_is_dirty=False)
    print("CREATED", material.get_path_name(), instance.get_path_name())


create()
