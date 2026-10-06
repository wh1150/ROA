"""Unreal Editor Python: isolated P0 visor/UV calibration, without changing the atlas BP."""
import json
import unreal

FOLDER = "/Game/Ter/Character/Suget/Tests"
MATERIAL_PATH = FOLDER + "/M_SugetFaceCalibration"
LEVEL_PATH = FOLDER + "/L_SugetFaceCalibration"
VISOR_PATH = "/Game/Ter/Character/Suget/Skeleton/SugetBotVisor"


def run():
    assets = unreal.EditorAssetLibrary
    library = unreal.MaterialEditingLibrary
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    visor = unreal.load_asset(VISOR_PATH)
    if not visor:
        raise RuntimeError("P0 visor mesh was not found.")
    if unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages():
        raise RuntimeError("Save your current map before creating the isolated calibration map.")
    if assets.does_asset_exist(MATERIAL_PATH) or assets.does_asset_exist(LEVEL_PATH):
        raise RuntimeError(
            "P0 assets already exist. Open them for inspection; do not overwrite them.")

    assets.make_directory(FOLDER)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_SugetFaceCalibration", FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    if not material:
        raise RuntimeError("Calibration material creation failed.")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)

    def expression(kind, x, y):
        return library.create_material_expression(material, kind, x, y)

    def vector(name, value, y):
        result = expression(unreal.MaterialExpressionVectorParameter, -800, y)
        result.set_editor_property("parameter_name", name)
        result.set_editor_property("default_value", unreal.LinearColor(*value))
        return result

    def scalar(name, value, y):
        result = expression(unreal.MaterialExpressionScalarParameter, -800, y)
        result.set_editor_property("parameter_name", name)
        result.set_editor_property("default_value", value)
        return result

    uv = expression(unreal.MaterialExpressionTextureCoordinate, -800, -200)
    uv.set_editor_property("coordinate_index", 0)
    # Front-view verification: U increases toward screen-right / mesh +X.
    left = vector("LeftEyeCenter", (0.28125, 0.5, 0.0, 1.0), 0)
    right = vector("RightEyeCenter", (0.71875, 0.5, 0.0, 1.0), 150)
    half_size = vector("EyeHalfSize", (0.09375, 0.125, 0.0, 1.0), 300)
    color = vector("EyeColor", (0.1, 0.8, 1.0, 1.0), 450)
    radius = scalar("CornerRadius", 0.046875, 600)
    debug = scalar("DebugUV", 0.0, 750)
    mask = expression(unreal.MaterialExpressionCustom, -350, 0)
    mask.set_editor_property("description", "P0 only: visor axes and neutral-eye placement")
    mask.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    sources = [(uv, "UV"), (left, "LeftCenter"), (right, "RightCenter"),
               (half_size, "HalfSize"), (color, "Color"), (radius, "Radius"), (debug, "Debug")]
    inputs = []
    for _, name in sources:
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        inputs.append(item)
    mask.set_editor_property("inputs", inputs)
    # Calibration uses UV-space distances. Final aspect/shape controls belong to SDF P1/P2.
    mask.set_editor_property("code", """
float2 size = max(HalfSize.xy, float2(0.0001, 0.0001));
float radius = clamp(Radius, 0.0, min(size.x, size.y));
float2 qL = abs(UV - LeftCenter.xy) - size + radius;
float2 qR = abs(UV - RightCenter.xy) - size + radius;
float dL = length(max(qL, 0.0)) + min(max(qL.x, qL.y), 0.0) - radius;
float dR = length(max(qR, 0.0)) + min(max(qR.x, qR.y), 0.0) - radius;
float aL = clamp(fwidth(dL), 0.00001, 0.01);
float aR = clamp(fwidth(dR), 0.00001, 0.01);
float L = 1.0 - smoothstep(-aL, aL, dL);
float R = 1.0 - smoothstep(-aR, aR, dR);
float3 normal = max(L, R) * Color;
float lineU = 1.0 - smoothstep(0.002, 0.004, abs(UV.x - 0.5));
float lineV = 1.0 - smoothstep(0.002, 0.004, abs(UV.y - 0.5));
float top = (1.0 - step(0.025, abs(UV.x - 0.5)))
          * (1.0 - step(0.015, abs(UV.y - 0.25)));
float3 axes = float3(UV.x * 0.08, 0.0, UV.y * 0.08);
axes += L * float3(0.0, 1.0, 0.0) + R * float3(0.0, 0.3, 1.0);
axes += lineU * float3(0.5, 0.0, 0.0) + lineV * float3(0.3, 0.2, 0.0);
axes += top * float3(1.0, 0.0, 1.0);
return lerp(normal, axes, saturate(Debug));
""")
    for source, name in sources:
        if not library.connect_material_expressions(source, "", mask, name):
            raise RuntimeError("Calibration input connection failed: " + name)
    if not library.connect_material_property(mask, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("Calibration emissive connection failed.")
    library.recompile_material(material)
    if not assets.save_loaded_asset(material, only_if_is_dirty=False):
        raise RuntimeError("Calibration material save failed.")

    if not levels.new_level(LEVEL_PATH):
        raise RuntimeError("Calibration map creation failed.")
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0))
    actor.set_actor_label("P0_Visor_NoFaceController")
    component = actor.static_mesh_component
    component.set_static_mesh(visor)
    component.set_material(0, material)
    actor.set_actor_scale3d(unreal.Vector(10, 10, 10))
    # +Y is front. In Unreal front view, local +X appears on screen-right.
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(
        unreal.Vector(0, 450, 0), unreal.Rotator(pitch=0, yaw=-90, roll=0))
    if not levels.save_current_level():
        raise RuntimeError("Calibration map save failed.")
    report = {"material": MATERIAL_PATH, "map": LEVEL_PATH,
          "visor": VISOR_PATH, "slot": str(component.get_material_slot_names()[0]),
              "face_controllers": [c.get_class().get_name()
                                   for c in actor.get_components_by_class(unreal.ActorComponent)
                                   if "Face" in c.get_class().get_name()]}
    print("P0_CREATED", json.dumps(report, ensure_ascii=False))


run()
