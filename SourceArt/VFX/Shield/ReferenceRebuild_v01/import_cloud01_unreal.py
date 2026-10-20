"""Import only the Cloud01 reference reconstruction for later TX_Flow_02 use."""
import json
from pathlib import Path
import unreal

root = Path(__file__).parent
name = 'T_TerShield_Cloud01_M_Rebuild_v01'
destination = '/Game/Ter/VFX/Combat/Shield/Textures'
path = destination+'/'+name
assert not unreal.EditorAssetLibrary.does_asset_exist(path), 'Do not overwrite an existing texture'
task = unreal.AssetImportTask()
task.set_editor_property('filename', str(root/(name+'.png')))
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
# The generated source is 1254 square; UE builds the game texture at 1024 square.
texture.set_editor_property('power_of_two_mode', unreal.TexturePowerOfTwoSetting.RESIZE_TO_SPECIFIC_RESOLUTION)
texture.set_editor_property('ResizeDuringBuildX', 1024)
texture.set_editor_property('ResizeDuringBuildY', 1024)
# Mirror prevents a hard opposite-edge jump in the reconstructed, imperfectly periodic source.
texture.set_editor_property('address_x', unreal.TextureAddress.TA_MIRROR)
texture.set_editor_property('address_y', unreal.TextureAddress.TA_MIRROR)
assert unreal.EditorAssetLibrary.save_loaded_asset(texture, only_if_is_dirty=False)
assert texture.get_editor_property('compression_settings') == unreal.TextureCompressionSettings.TC_MASKS
assert not texture.get_editor_property('srgb')
assert texture.get_editor_property('AdjustSaturation') == 0
assert texture.get_editor_property('ResizeDuringBuildX') == 1024
assert texture.get_editor_property('ResizeDuringBuildY') == 1024
assert texture.get_editor_property('address_x') == unreal.TextureAddress.TA_MIRROR
assert texture.get_editor_property('address_y') == unreal.TextureAddress.TA_MIRROR
report = {'asset':texture.get_path_name(), 'intended_slot':'TX_Flow_02',
          'compression':str(texture.get_editor_property('compression_settings')),
          'sRGB':False, 'saturation':0, 'built_size':[1024,1024], 'source_size':[1254,1254],
          'address':'Mirror', 'original_material_modified':False,
          'source':'Built-in imagegen, referenced TX_Cloud_01 thumbnail and tutorial at 20:20; inferred reconstruction, not original',
          'raw_rgb_mean':107.0642,'raw_rgb_std':54.4741,
          'raw_mean_abs_R_G_difference':.4770,'raw_seam_step':9.9086,'raw_average_adjacent_step':2.8282}
(root/'Cloud01_unreal_import.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
print(json.dumps(report))
