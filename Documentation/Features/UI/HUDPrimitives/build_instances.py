import unreal,json
from pathlib import Path
root=Path(unreal.Paths.project_dir())
layers=json.loads((root/globals().get('HUD_SPEC_PATH','Documentation/Features/UI/HUDPrimitives/reference_layers.json')).read_text())
master=unreal.load_asset('/Game/Ter/UI/Style/Materials/HUDPrimitives/M_UI_HUDPrimitives')
lib=unreal.MaterialEditingLibrary
assets=unreal.AssetToolsHelpers.get_asset_tools()
folder='/Game/Ter/UI/Style/Materials/HUDPrimitives/Instances'
start=globals().get('HUD_BATCH_START',0)
end=globals().get('HUD_BATCH_END',len(layers))
for index in range(start,min(end,len(layers))):
    spec=layers[index];name='MI_HUD_'+spec['name'];path=folder+'/'+name
    mi=unreal.find_object(None,path+'.'+name)
    if not mi and unreal.EditorAssetLibrary.does_asset_exist(path):mi=unreal.load_asset(path)
    if mi and not globals().get('HUD_UPDATE_SPEC',False):
        print('Preserved existing',name)
        continue
    if not mi: mi=assets.create_asset(name,folder,unreal.MaterialInstanceConstant,unreal.MaterialInstanceConstantFactoryNew())
    lib.set_material_instance_parent(mi,master)
    values=dict(spec['params']);values['Shape']=spec['shape'];values['LayerSize']=[spec['w'],spec['h'],0,0];values['Color']=spec['color']
    for parameter,value in values.items():
        if isinstance(value,list):lib.set_material_instance_vector_parameter_value(mi,parameter,unreal.LinearColor(*value))
        else:lib.set_material_instance_scalar_parameter_value(mi,parameter,float(value))
    lib.update_material_instance(mi)
    assert unreal.EditorAssetLibrary.save_loaded_asset(mi)
print('Created/preserved instances',start,'to',min(end,len(layers)))
