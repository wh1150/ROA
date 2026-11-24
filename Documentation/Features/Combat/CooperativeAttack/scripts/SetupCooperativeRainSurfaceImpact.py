"""Run in Unreal after building/reopening. setup() previews; setup(dry_run=False) applies."""

from datetime import datetime
from pathlib import Path
import shutil

import unreal


ROOT = "/Game/Ter/Player/Combat/CooperativeAttack/Rig/"
TRACK = "Coop Surface Impact"
MONTAGES = ("AM_Coop_PinRain", "AM_Coop_PinRainDense")
BIT_PROPERTIES = ("bit_a", "bit_b", "bit_c")


def windows(animation, notify_class):
    result = []
    for event in unreal.AnimationLibrary.get_animation_notify_events(animation):
        state = event.get_editor_property("notify_state_class")
        if state and isinstance(state, notify_class):
            result.append((
                unreal.AnimationLibrary.get_anim_notify_event_trigger_time(event),
                unreal.AnimationLibrary.get_anim_notify_event_duration(event),
                tuple(state.get_editor_property(bit) for bit in BIT_PROPERTIES),
                state,
            ))
    return sorted(result, key=lambda window: window[0])


def setup(dry_run=True):
    notify_class = getattr(unreal, "TerAnimNotifyState_CoopSurfaceImpact", None)
    if not dry_run and notify_class is None:
        raise RuntimeError("Build the C++ project and reopen the editor before applying.")
    plans = []
    for name in MONTAGES:
        animation = unreal.load_asset(ROOT + name)
        if not animation:
            raise RuntimeError("Missing montage: " + ROOT + name)
        source = windows(animation, unreal.TerAnimNotifyState_CoopTrail)
        if not source:
            raise RuntimeError("No Coop Trail windows to copy: " + name)
        existing = windows(animation, notify_class) if notify_class else []
        if existing:
            matches = len(existing) == len(source) and all(
                abs(old[0] - new[0]) < 0.0001 and abs(old[1] - new[1]) < 0.0001
                and old[2] == new[2] for old, new in zip(existing, source)
            )
            if not matches:
                raise RuntimeError("Existing surface windows differ; inspect manually: " + name)
        print(name, "existing" if existing else "add", len(source), "windows", "dry_run=", dry_run)
        plans.append((name, animation, source, bool(existing)))
    if dry_run:
        print("Surface notify loaded:", notify_class is not None)
        return
    project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    backup = project / "Saved/CooperativeSurfaceImpactSetup" / datetime.now().strftime("%Y%m%d_%H%M%S")
    for name, animation, source, exists in plans:
        if exists:
            continue
        # Back up the on-disk package before authoring its independent contact windows.
        relative = Path("Ter/Player/Combat/CooperativeAttack/Rig") / (name + ".uasset")
        backup.mkdir(parents=True, exist_ok=True)
        shutil.copy2(project / "Content" / relative, backup / (name + ".uasset"))
        if TRACK not in map(str, unreal.AnimationLibrary.get_animation_notify_track_names(animation)):
            unreal.AnimationLibrary.add_animation_notify_track(animation, TRACK)
        for start, duration, bits, _ in source:
            state = unreal.AnimationLibrary.add_animation_notify_state_event(
                animation, TRACK, start, duration, notify_class
            )
            if not state:
                raise RuntimeError("Failed to add surface notify: " + name)
            for prop, enabled in zip(BIT_PROPERTIES, bits):
                state.set_editor_property(prop, enabled)
            state.set_editor_property("radius", 2.0)
        actual = windows(animation, notify_class)
        if len(actual) != len(source) or any(
            abs(old[0] - new[0]) >= 0.0001 or abs(old[1] - new[1]) >= 0.0001
            or old[2] != new[2] for old, new in zip(actual, source)
        ):
            raise RuntimeError("Surface window verification failed: " + name)
        if not unreal.EditorAssetLibrary.save_loaded_asset(animation):
            raise RuntimeError("Failed to save: " + name)
    print("Done. Set BP_CoopBit > Surface Impact VFX > System to enable contacts.")
