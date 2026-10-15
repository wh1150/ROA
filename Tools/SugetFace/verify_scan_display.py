"""Render readout variants without saving or changing the active level."""
from pathlib import Path
import json
import unreal

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
out = Path(unreal.Paths.project_saved_dir()) / "SugetFace/ScanDisplayPreview"
out.mkdir(parents=True, exist_ok=True)
folder = "/Game/Ter/Character/Suget/Face/Scan/"
target = unreal.RenderingLibrary.create_render_target2d(
    world, 768, 512, unreal.TextureRenderTargetFormat.RTF_RGBA8)
results = {}
for label, name in [("01_EyesOverlay", "MI_SugetScanEyesOverlay"),
                    ("02_AnalysisScreen", "MI_SugetScanAnalysis"),
                    ("03_HologramPanel", "MI_SugetScanHologram")]:
    mid = unreal.MaterialLibrary.create_dynamic_material_instance(world, unreal.load_asset(folder + name))
    frames = []
    for index, time in enumerate([.2, .65, 1.3]):
        mid.set_scalar_parameter_value("ScanDisplayElapsed", time)
        mid.set_scalar_parameter_value("ScanDisplayProgress", time / 2.)
        unreal.RenderingLibrary.clear_render_target2d(world, target, unreal.LinearColor(0, 0, 0, 0))
        unreal.RenderingLibrary.draw_material_to_render_target(world, target, mid)
        pixels = unreal.RenderingLibrary.read_render_target(world, target)
        assert sum(1 for p in pixels if p.b > 40) > 1000, label
        frames.append([(p.r, p.g, p.b) for p in pixels])
        unreal.RenderingLibrary.export_render_target(world, target, str(out), f"{label}_{index}.png")
    changed = sum(a != b for a, b in zip(frames[0], frames[2]))
    assert changed > 1000, (label, changed)
    results[label] = {"animated_pixels": changed}

# Check that inactive full-screen composition is pixel-identical to the original face.
images = []
for path in ["/Game/Ter/Character/Suget/Face/Contour/M_SugetFaceContours", folder + "M_SugetScanFace"]:
    mid = unreal.MaterialLibrary.create_dynamic_material_instance(world, unreal.load_asset(path))
    mid.set_scalar_parameter_value("ScanDisplayMode", 1.)
    mid.set_scalar_parameter_value("ScanDisplayActive", 0.)
    unreal.RenderingLibrary.clear_render_target2d(world, target, unreal.LinearColor(0, 0, 0, 0))
    unreal.RenderingLibrary.draw_material_to_render_target(world, target, mid)
    images.append([(p.r, p.g, p.b) for p in unreal.RenderingLibrary.read_render_target(world, target)])
assert images[0] == images[1], "Inactive display changed the normal face"
results["inactive_matches_original"] = True
(out / "Verification.json").write_text(json.dumps(results, indent=2), encoding="utf-8")
print("SCAN_DISPLAY_RENDER_VERIFIED", results)
