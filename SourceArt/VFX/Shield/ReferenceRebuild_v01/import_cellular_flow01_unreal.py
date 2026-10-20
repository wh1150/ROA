"""Import a new cellular mask for the user's TX_D_02 slot; no material edits."""
import json
from pathlib import Path
import unreal

root = Path(__file__).parent
name = 'T_TerShield_CellularFlow01_M_Rebuild_v01'
destination = '/Game/Ter/VFX/Combat/Shield/Textures'
path = destination + '/' + name
assert not unreal.EditorAssetLibrary.does_asset_exist(path), 'Do not overwrite an existing asset'
task = unreal.AssetImportTask()
task.set_editor_property('filename', str(root / (name + '.png')))
task.set_editor_property('destination_path', destination)
task.set_editor_property('destination_name', name)
task.set_editor_property('automated', True)
task.set_editor_property('replace_existing', False)
task.set_editor_property('save', True)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
texture = unreal.load_asset(path)
assert isinstance(texture, unreal.Texture2D)
texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_MASKS)
texture.set_editor_property('srgb', False)
texture.set_editor_property('AdjustSaturation', 0.0)
texture.set_editor_property('power_of_two_mode', unreal.TexturePowerOfTwoSetting.RESIZE_TO_SPECIFIC_RESOLUTION)
texture.set_editor_property('ResizeDuringBuildX', 1024)
texture.set_editor_property('ResizeDuringBuildY', 1024)
# Generated borders are not exactly periodic; mirror removes a hard border discontinuity.
texture.set_editor_property('address_x', unreal.TextureAddress.TA_MIRROR)
texture.set_editor_property('address_y', unreal.TextureAddress.TA_MIRROR)
assert unreal.EditorAssetLibrary.save_loaded_asset(texture, only_if_is_dirty=False)
assert not texture.get_editor_property('srgb')
assert texture.get_editor_property('compression_settings') == unreal.TextureCompressionSettings.TC_MASKS
assert texture.get_editor_property('AdjustSaturation') == 0
assert texture.get_editor_property('address_x') == unreal.TextureAddress.TA_MIRROR
assert texture.get_editor_property('address_y') == unreal.TextureAddress.TA_MIRROR
size = [texture.blueprint_get_size_x(), texture.blueprint_get_size_y()]
assert size == [1024, 1024], size
report = {'asset': texture.get_path_name(), 'intended_slot': 'TX_D_02',
          'built_size': size, 'compression': 'Masks', 'sRGB': False,
          'saturation': 0, 'address': 'Mirror', 'material_modified': False,
          'source': 'Built-in imagegen reconstruction of user thumbnail; not original tutorial file'}
(root / 'CellularFlow01_unreal_import.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
print(json.dumps(report))
