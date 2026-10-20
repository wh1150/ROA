"""Import the reconstructed gradient only; does not assign it to M_TerShield."""
from pathlib import Path
import json
import unreal

root = Path(__file__).parent
name = 'T_TerShield_GradientLine01_M_Rebuild_v01'
path = '/Game/Ter/VFX/Combat/Shield/Textures/'+name
reimport = unreal.EditorAssetLibrary.does_asset_exist(path)
task = unreal.AssetImportTask()
for key,value in {'filename':str(root/(name+'.png')),'destination_path':'/Game/Ter/VFX/Combat/Shield/Textures',
                  'destination_name':name,'automated':True,'replace_existing':reimport,
                  'replace_existing_settings':False,'save':True}.items():
    task.set_editor_property(key,value)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
texture = unreal.load_asset(path)
assert isinstance(texture,unreal.Texture2D)
texture.set_editor_property('compression_settings',unreal.TextureCompressionSettings.TC_MASKS)
texture.set_editor_property('srgb',False)
texture.set_editor_property('address_x',unreal.TextureAddress.TA_WRAP)
texture.set_editor_property('address_y',unreal.TextureAddress.TA_WRAP)
assert unreal.EditorAssetLibrary.save_loaded_asset(texture,only_if_is_dirty=False)
assert not texture.get_editor_property('srgb')
assert texture.get_editor_property('compression_settings')==unreal.TextureCompressionSettings.TC_MASKS
assert texture.blueprint_get_size_x()==1024 and texture.blueprint_get_size_y()==1024
report={'asset':texture.get_path_name(),'size':[texture.blueprint_get_size_x(),texture.blueprint_get_size_y()],
        'compression':str(texture.get_editor_property('compression_settings')),'sRGB':False,
        'intended_slot':'TX_D_02','assigned_to_material':False,'reimported':reimport}
(root/'GradientLine01_unreal_import.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
print(json.dumps(report))
