import unreal,json
from pathlib import Path
PATH='/Game/Ter/UI/FrontEnd/Common/WBP_HUDLoadingReference'
bp=unreal.load_asset(PATH)
tree=unreal.find_object(None,bp.get_path_name()+':WidgetTree')
root=unreal.find_object(None,tree.get_path_name()+'.PlaceholderPage')
if not root: raise RuntimeError('New reference WBP root missing; refusing to overwrite an existing layout')
root.clear_children()
root.rename('HUDRoot')

def new(kind,name):
    return unreal.new_object(kind,outer=tree,name=name)

def center(slot):
    slot.set_horizontal_alignment(unreal.HorizontalAlignment.H_ALIGN_CENTER)
    slot.set_vertical_alignment(unreal.VerticalAlignment.V_ALIGN_CENTER)

def fill(slot):
    slot.set_horizontal_alignment(unreal.HorizontalAlignment.H_ALIGN_FILL)
    slot.set_vertical_alignment(unreal.VerticalAlignment.V_ALIGN_FILL)

scale=new(unreal.ScaleBox,'ReferenceScale')
scale.set_stretch(unreal.Stretch.SCALE_TO_FIT)
vslot=root.add_child_to_vertical_box(scale)
size=unreal.SlateChildSize();size.set_editor_property('size_rule',unreal.SlateSizeRule.FILL)
vslot.set_size(size)
fill(vslot)
frame=new(unreal.SizeBox,'ReferenceSize_1920x1080')
frame.set_width_override(1920);frame.set_height_override(1080)
scale.add_child(frame)
overlay=new(unreal.Overlay,'ArtworkLayers')
frame.add_child(overlay)
layers=json.loads((Path(unreal.Paths.project_dir())/'Documentation/Features/UI/HUDPrimitives/reference_layers.json').read_text())
for index,spec in enumerate(layers):
    bounds=new(unreal.SizeBox,spec['name']+'_Bounds')
    bounds.set_width_override(spec['w']);bounds.set_height_override(spec['h'])
    bounds.set_render_translation(unreal.Vector2D(spec['x'],spec['y']))
    center(overlay.add_child_to_overlay(bounds))
    image=new(unreal.Image,spec['name'])
    image.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    mi=unreal.load_asset('/Game/Ter/UI/Style/Materials/HUDPrimitives/Instances/MI_HUD_'+spec['name'])
    assert mi,spec['name']
    image.set_brush_from_material(mi)
    fill(bounds.add_child(image))
label=new(unreal.TextBlock,'LoadingLabel')
label.set_text('LOADING...')
font=label.get_editor_property('font');font.set_editor_property('size',17);font.set_editor_property('typeface_font_name','Bold');label.set_font(font)
ink=unreal.SlateColor();ink.set_editor_property('specified_color',unreal.LinearColor(.025,.001,.008,1))
label.set_color_and_opacity(ink)
label.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
center(overlay.add_child_to_overlay(label))
# Generic UserWidget is deliberate: visual authoring, no new C++ dependency or bindings.
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
assert unreal.EditorAssetLibrary.save_loaded_asset(bp)
print('Saved WBP',PATH,'Image layers',len(layers),'text labels',1)
