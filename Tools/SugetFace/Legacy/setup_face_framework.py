"""Copy saved presets into new framework assets; never replace existing assets or actor data."""
import unreal


def run():
    assert not unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    actor = next(a for a in actors if a.get_component_by_class(unreal.TerSugetFaceComponent))
    source = actor.get_component_by_class(unreal.TerSugetFaceComponent)
    folder = "/Game/Ter/Character/Suget/Face"
    library_path = folder + "/DA_SugetFacePoses"
    animation_path = folder + "/DA_SugetBlink"
    assets = unreal.EditorAssetLibrary
    if assets.does_asset_exist(library_path) or assets.does_asset_exist(animation_path):
        raise RuntimeError("Framework assets already exist; preserve them.")
    source_library = source.get_editor_property("pose_library")
    if not source_library:
        raise RuntimeError("Import existing presets into a library in the Face Editor first.")
    source_presets = dict(source_library.get_editor_property("poses"))
    links = source.get_editor_property("blink_poses")
    names = ["None"] + [str(links.get_editor_property(p)) for p in
                        ("closing_drop", "closed", "opening_mound", "opening_drop", "oval")]
    assert all(unreal.Name(n) in source_presets for n in names[1:])
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.TerSugetFaceLibrary)
    library = tools.create_asset("DA_SugetFacePoses", folder, unreal.TerSugetFaceLibrary, factory)
    library.set_editor_property("poses", source_presets)
    factory.set_editor_property("data_asset_class", unreal.TerSugetFaceAnimation)
    animation = tools.create_asset("DA_SugetBlink", folder, unreal.TerSugetFaceAnimation, factory)
    animation.set_editor_property("library", library)
    for prop, sequence in (("left_keys", [0, 0, 1, 2, 3, 4, 5, 0]),
                           ("right_keys", [0, 1, 2, 3, 4, 5, 0, 0])):
        keys = []
        for frame, pose in enumerate(sequence):
            key = unreal.TerSugetFaceKey()
            key.set_editor_property("time", frame * 0.2 / 8)
            key.set_editor_property("pose_name", names[pose])
            keys.append(key)
        animation.set_editor_property(prop, keys)
    assert assets.save_loaded_asset(library) and assets.save_loaded_asset(animation)
    print("FACE_FRAMEWORK_CREATED", library_path, animation_path, len(source_presets))


run()
