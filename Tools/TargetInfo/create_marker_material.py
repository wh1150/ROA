"""Generate the P2 UI marker material. Run in the Unreal editor Python console."""
import unreal

PATH = '/Game/Ter/UI/TargetInfo/M_TargetInfoMarker'
material = unreal.load_asset(PATH)
if material is None:
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        'M_TargetInfoMarker', '/Game/Ter/UI/TargetInfo', unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI)
    material.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    edit = unreal.MaterialEditingLibrary
    uv = edit.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate)
    size = edit.create_material_expression(material, unreal.MaterialExpressionVectorParameter)
    size.set_editor_property('parameter_name', 'Size')
    size.set_editor_property('default_value', unreal.LinearColor(100, 100, 0, 0))
    color = edit.create_material_expression(material, unreal.MaterialExpressionVectorParameter)
    color.set_editor_property('parameter_name', 'MarkerColor')
    color.set_editor_property('default_value', unreal.LinearColor(0.1, 0.8, 1, 1))
    parameters = {}
    for name, default in [('Thickness', 2), ('Expansion', 1), ('Shape', 1), ('Corner', 0)]:
        node = edit.create_material_expression(material, unreal.MaterialExpressionScalarParameter)
        node.set_editor_property('parameter_name', name)
        node.set_editor_property('default_value', default)
        parameters[name] = node
    sdf = edit.create_material_expression(material, unreal.MaterialExpressionCustom)
    sdf.set_editor_property('description', 'Pixel sized morphing marker: dot, ellipse, rounded box')
    sdf.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    names = ['UV', 'Size', 'Thickness', 'Expansion', 'Shape', 'Corner']
    inputs = []
    for name in names:
        item = unreal.CustomInput()
        item.set_editor_property('input_name', name)
        inputs.append(item)
    sdf.set_editor_property('inputs', inputs)
    sdf.set_editor_property('code', '''
float2 size = max(Size.xy, float2(1, 1));
float padding = Thickness + 2;
float2 p = (UV - 0.5) * (size + padding * 2);
float radius = max(Thickness * 1.5, 2);
float2 halfSize = lerp(float2(radius, radius), size * 0.5, Expansion);
halfSize = max(halfSize, float2(radius, radius));
float ellipse = (length(p / halfSize) - 1) * min(halfSize.x, halfSize.y);
float rounding = min(halfSize.x, halfSize.y) * 0.45 * Corner;
float2 q = abs(p) - halfSize + rounding;
float box = length(max(q, 0)) + min(max(q.x, q.y), 0) - rounding;
float distance = lerp(ellipse, box, Shape);
float outline = 1 - smoothstep(Thickness * 0.5, Thickness * 0.5 + 1, abs(distance));
float dot = 1 - smoothstep(radius - 1, radius, length(p));
return lerp(dot, outline, saturate(Expansion * 8));
''')
    edit.connect_material_expressions(uv, '', sdf, 'UV')
    edit.connect_material_expressions(size, '', sdf, 'Size')
    for name, node in parameters.items():
        edit.connect_material_expressions(node, '', sdf, name)
    edit.connect_material_property(color, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    edit.connect_material_property(sdf, '', unreal.MaterialProperty.MP_OPACITY)
    edit.recompile_material(material)
    unreal.EditorAssetLibrary.save_asset(PATH)
assert material.get_editor_property('material_domain') == unreal.MaterialDomain.MD_UI
print('P2_MARKER_MATERIAL_READY', material.get_path_name())
blueprint = unreal.load_asset('/Game/Ter/UI/TargetInfo/WBP_TargetInfoHUD')
assert blueprint
unreal.get_default_object(blueprint.generated_class()).set_editor_property('marker_material', material)
unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
unreal.EditorAssetLibrary.save_loaded_asset(blueprint)
print('P2_WBP_MATERIAL_ASSIGNED')
