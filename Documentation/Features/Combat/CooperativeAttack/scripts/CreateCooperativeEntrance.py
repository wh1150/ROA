"""Author entrance keys on LS_CoopRig_Entrance and bake its linked AnimSequence in Unreal."""

import unreal


def add_assembly_feedback(channels):
    # Positions are in rig space; rotation tuples are channel X/Y/Z angles in degrees.
    poses = {
        "bit_a": {
            39: (-25, 0, 0, 0, 0, 0),
            40: (-28, 0, -0.8, 0, 2, 0),
            42: (-24.3, 0, 0.2, 0, -0.5, 0),
            45: (-25, 0, 0, 0, 0, 0),
            55: (-25, 0, 0, 0, 0, 0),
            56: (-27, 0, -1.5, 0, 1.2, 0),
            58: (-24.5, 0, 0.3, 0, -0.3, 0),
            60: (-25, 0, 0, 0, 0, 0),
        },
        "bit_b": {
            37: (6, 0, 0, 0, 0, 0),
            39: (0, 0, 0, 0, 0, 0),
            40: (2, 0, -0.5, 0, -1.2, 0),
            42: (-0.5, 0, 0.15, 0, 0.3, 0),
            45: (0, 0, 0, 0, 0, 0),
            55: (0, 0, 0, 0, 0, 0),
            56: (-2, 0, -1.5, 0, 1.2, 0),
            58: (0.5, 0, 0.3, 0, -0.3, 0),
            60: (0, 0, 0, 0, 0, 0),
        },
        "bit_c": {
            53: (25, 0, 6, 0, 0, 0),
            55: (25, 0, 0, 0, 0, 0),
            56: (25, 0, -1.5, 0, 0, 0),
            58: (25, 0, 0.3, 0, 0, 0),
            60: (25, 0, 0, 0, 0, 0),
        },
    }
    references = {"bit_a": -40, "bit_b": 0, "bit_c": 40}
    for bone, frames in poses.items():
        for index, name in enumerate(["Location.X", "Location.Y", "Location.Z",
                                      "Rotation.X", "Rotation.Y", "Rotation.Z"]):
            channel = channels[f"{bone}_CONTROL.{name}"]
            for key in list(channel.get_keys()):
                if key.get_time().frame_number.value in frames:
                    channel.remove_key(key)
            for frame, pose in frames.items():
                value = pose[index] - (references[bone] if index == 0 else 0)
                key = channel.add_key(unreal.FrameNumber(frame), float(value),
                                      interpolation=unreal.MovieSceneKeyInterpolation.AUTO)
                key.set_tangent_mode(unreal.RichCurveTangentMode.RCTM_USER)
                key.set_arrive_tangent(0.0)
                key.set_leave_tangent(0.0)


def create_entrance():
    root = "/Game/Ter/Player/Combat/CooperativeAttack/Rig/"
    sequence = unreal.load_asset(root + "Sequences/LS_CoopRig_Entrance")
    if not sequence:
        raise RuntimeError("Duplicate LS_CoopRig_ForwardFan as LS_CoopRig_Entrance first.")
    editor = unreal.LevelSequenceEditorBlueprintLibrary
    editor.open_level_sequence(sequence)
    editor.refresh_current_level_sequence()
    editor.set_current_time(0)
    rig = unreal.ControlRigSequencerLibrary.get_control_rigs(sequence)[0]
    section = rig.track.get_sections()[0]
    channels = {c.get_name().rsplit("_", 1)[0]: c for c in section.get_all_channels()}
    if len(channels) != 36:
        raise RuntimeError("Expected the existing four-bone FK rig's 36 transform channels.")

    sequence.modify()
    for channel in channels.values():
        for key in list(channel.get_keys()):
            channel.remove_key(key)
        channel.set_default(1.0 if ".Scale." in channel.get_name() else 0.0)

    # start, bend, arrival: bottom a, middle b, then top c on the late beat.
    plan = {
        "bit_a": (0, 17, 33, (-220, -180, 160), (-85, -65, 95), -25, (35, 30, -50)),
        "bit_b": (8, 25, 39, (155, 150, 240), (45, 45, 120), 0, (-25, -20, 130)),
        "bit_c": (20, 39, 55, (-315, 40, 280), (-65, 25, 130), 25, (65, 40, -110)),
    }

    def write(channel, values, smooth_all=False):
        keys = [channel.add_key(unreal.FrameNumber(frame), float(value),
                                interpolation=unreal.MovieSceneKeyInterpolation.AUTO)
                for frame, value in values]
        for index, key in enumerate(keys):
            if smooth_all or index == 0 or index == len(keys) - 1:
                key.set_tangent_mode(unreal.RichCurveTangentMode.RCTM_USER)
                key.set_arrive_tangent(0.0)
                key.set_leave_tangent(0.0)

    references = {"bit_a": -40, "bit_b": 0, "bit_c": 40}
    for bone, (start, bend, arrival, origin, via, end_x, angles) in plan.items():
        for axis, label in enumerate("XYZ"):
            reference = references[bone] if axis == 0 else 0
            destination = end_x if axis == 0 else 0
            positions = {0: origin[axis] - reference, start: origin[axis] - reference,
                         bend: via[axis] - reference, arrival: destination - reference,
                         60: destination - reference}
            write(channels[f"{bone}_CONTROL.Location.{label}"], sorted(positions.items()))
            rotations = {0: angles[axis], start: angles[axis], arrival: 0, 60: 0}
            write(channels[f"{bone}_CONTROL.Rotation.{label}"], sorted(rotations.items()), True)
            scales = {0: 0, start: 0, arrival: 1, 60: 1}
            write(channels[f"{bone}_CONTROL.Scale.{label}"], sorted(scales.items()), True)

    add_assembly_feedback(channels)
    sequence.set_playback_start(0)
    sequence.set_playback_end(60)
    for binding in sequence.get_bindings():
        for track in binding.get_tracks():
            for track_section in track.get_sections():
                track_section.set_range(0, 61)
    editor.refresh_current_level_sequence()
    editor.set_current_time(0)
    if not unreal.EditorAssetLibrary.save_loaded_asset(sequence, only_if_is_dirty=False):
        raise RuntimeError("Failed to save the entrance LevelSequence.")

    path = root + "Animations/A_Coop_Entrance"
    animation = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else (
        unreal.EditorAssetLibrary.duplicate_asset(root + "Animations/A_Coop_ForwardFan", path))
    if not animation:
        raise RuntimeError("Failed to create the entrance AnimSequence.")
    binding = next(b for b in sequence.get_bindings() if str(b.get_display_name()) == "SK_CoopBits")
    options = unreal.AnimSeqExportOption()
    options.set_editor_property("record_in_world_space", False)
    if not unreal.ControlRigSequencerLibrary.export_anim_sequence_from_sequencer(animation, options, binding, True):
        raise RuntimeError("Entrance animation export failed.")
    if not unreal.EditorAssetLibrary.save_loaded_asset(animation, only_if_is_dirty=False):
        raise RuntimeError("Failed to save the baked entrance animation.")
    if not unreal.EditorAssetLibrary.save_loaded_asset(sequence, only_if_is_dirty=False):
        raise RuntimeError("Failed to save the sequence's animation link.")
    print("Saved " + sequence.get_path_name())
    print("Saved " + animation.get_path_name() + "; duration=" + str(animation.get_play_length()))


if __name__ == "__main__":
    create_entrance()
