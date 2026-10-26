"""Create an opt-in border material for sheared/rotated UI without changing widget layouts."""
from pathlib import Path
import unreal

ROOT = "/Game/Ter/UI/Style/Materials"
INSTANCE_ROOT = ROOT + "/Instances/Common"
base = unreal.load_asset(ROOT + "/M_UI_Border_AA")
instance = unreal.load_asset(INSTANCE_ROOT + "/MI_UI_Border_AA")
assert base and instance, "Create the standard AA Border assets first"

material_path = ROOT + "/M_UI_Border_AA_Shear"
material = unreal.load_asset(material_path)
if material is None:
    material = unreal.EditorAssetLibrary.duplicate_asset(base.get_path_name(), material_path)
    assert material
    custom = next(obj for obj in unreal.ObjectIterator()
                  if isinstance(obj, unreal.MaterialExpressionCustom) and obj.get_outer() == material)
    code = (Path(__file__).parent / "UIBorderShearAA.ush").read_text(encoding="utf-8")
    custom.set_editor_property("code", code)
    custom.set_editor_property("description", "Projected screen-pixel coverage for sheared/rotated borders")
    unreal.MaterialEditingLibrary.recompile_material(material)
    assert unreal.EditorAssetLibrary.save_loaded_asset(material)

instance_path = INSTANCE_ROOT + "/MI_UI_Border_AA_Shear"
shear_instance = unreal.load_asset(instance_path)
if shear_instance is None:
    shear_instance = unreal.EditorAssetLibrary.duplicate_asset(instance.get_path_name(), instance_path)
    assert shear_instance
    unreal.MaterialEditingLibrary.set_material_instance_parent(shear_instance, material)
    assert unreal.EditorAssetLibrary.save_loaded_asset(shear_instance)

print("Shear AA Border ready:", material.get_path_name(), shear_instance.get_path_name())
