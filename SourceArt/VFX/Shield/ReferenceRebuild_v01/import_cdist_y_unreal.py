"""Import only the reconstructed texture. Does not modify M_TerShield or any system."""
import json
from pathlib import Path
import unreal

root = Path(__file__).parent
name = 'T_TerShield_CDistY01_N_Rebuild_v01'
destination = '/Game/Ter/VFX/Combat/Shield/Textures'
path = destination+'/'+name
assert not unreal.EditorAssetLibrary.does_asset_exist(path), 'Use a new version instead of overwriting'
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
texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
texture.set_editor_property('srgb', False)
texture.set_editor_property('address_x', unreal.TextureAddress.TA_WRAP)
texture.set_editor_property('address_y', unreal.TextureAddress.TA_WRAP)
texture.set_editor_property('flip_green_channel', False)
assert unreal.EditorAssetLibrary.save_loaded_asset(texture, only_if_is_dirty=False)
assert texture.get_editor_property('compression_settings') == unreal.TextureCompressionSettings.TC_NORMALMAP
assert not texture.get_editor_property('srgb')
assert texture.get_editor_property('address_x') == unreal.TextureAddress.TA_WRAP
assert texture.get_editor_property('address_y') == unreal.TextureAddress.TA_WRAP
report = {'asset':texture.get_path_name(), 'compression':str(texture.get_editor_property('compression_settings')),
          'sRGB':texture.get_editor_property('srgb'), 'wrap':True, 'existing_material_modified':False}
(root/'CDistY01_unreal_import.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
print(json.dumps(report))
