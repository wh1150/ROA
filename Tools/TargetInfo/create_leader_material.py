"""Create the UI material used by TargetInfo's two-segment leader path."""
import unreal

path = '/Game/Ter/UI/TargetInfo/M_TargetInfoLeader'
material = unreal.load_asset(path)
if material is None:
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        'M_TargetInfoLeader', '/Game/Ter/UI/TargetInfo', unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI)
    material.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    edit = unreal.MaterialEditingLibrary
    uv = edit.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate)
    nodes = {'UV': uv}
    for name, value in [('Size', (200, 100)), ('StartPoint', (2, 98)),
                        ('BendPoint', (98, 2)), ('EndPoint', (198, 2))]:
        node = edit.create_material_expression(material, unreal.MaterialExpressionVectorParameter)
        node.set_editor_property('parameter_name', name)
        node.set_editor_property('default_value', unreal.LinearColor(*value, 0, 0))
        nodes[name] = node
    thickness = edit.create_material_expression(material, unreal.MaterialExpressionScalarParameter)
    thickness.set_editor_property('parameter_name', 'Thickness')
    thickness.set_editor_property('default_value', 2)
    nodes['Thickness'] = thickness
    color = edit.create_material_expression(material, unreal.MaterialExpressionVectorParameter)
    color.set_editor_property('parameter_name', 'MarkerColor')
    color.set_editor_property('default_value', unreal.LinearColor(0.1, 0.8, 1, 1))
    mask = edit.create_material_expression(material, unreal.MaterialExpressionCustom)
    mask.set_editor_property('description', 'Pixel sized distance to diagonal and horizontal segments')
    mask.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    inputs = []
    for name in nodes:
        item = unreal.CustomInput()
        item.set_editor_property('input_name', name)
        inputs.append(item)
    mask.set_editor_property('inputs', inputs)
    mask.set_editor_property('code', '''
float2 p = UV * max(Size.xy, float2(1, 1));
float2 a = StartPoint.xy;
float2 b = BendPoint.xy;
float2 c = EndPoint.xy;
float2 ab = b - a;
float2 bc = c - b;
float t0 = saturate(dot(p - a, ab) / max(dot(ab, ab), 0.0001));
float t1 = saturate(dot(p - b, bc) / max(dot(bc, bc), 0.0001));
float d = min(length(p - (a + ab * t0)), length(p - (b + bc * t1)));
return 1 - smoothstep(Thickness * 0.5, Thickness * 0.5 + 1, d);
''')
    for name, node in nodes.items():
        edit.connect_material_expressions(node, '', mask, name)
    edit.connect_material_property(color, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    edit.connect_material_property(mask, '', unreal.MaterialProperty.MP_OPACITY)
    edit.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
assert material.get_editor_property('material_domain') == unreal.MaterialDomain.MD_UI
print('TARGET_INFO_LEADER_MATERIAL_READY', material.get_path_name())
