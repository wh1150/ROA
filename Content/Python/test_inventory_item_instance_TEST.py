"""TEST ONLY: verify socket UI reads the actual TerItemInstance; no equipment/equip operation."""
import json
from pathlib import Path
import unreal

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
assert world, 'Start L_HUDTest PIE first.'
player = unreal.GameplayStatics.get_player_controller(world, 0)
player.close_inventory()
player.open_inventory()
cls = unreal.load_class(None, '/Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryScreen.WBP_InventoryScreen_C')
state = {'step': 0, 'elapsed': 0, 'checks': []}


def check(condition, label):
    assert condition, label
    state['checks'].append(label)


def selected_entry():
    groups = state['screen'].get_editor_property('PlayerPanel').get_editor_property(
        'SocketCollectionsList').get_displayed_entry_widgets()
    assert len(groups) == 1
    group = groups[0]
    assert group.get_editor_property('SocketView').get_active_widget_index() == 1
    return group.get_editor_property('SocketDetail')


def text(info, name):
    tree = next(t for t in unreal.ObjectIterator(unreal.WidgetTree) if t.get_outer() == info)
    return str(unreal.find_object(tree, name).get_text())


def tick(delta):
    state['elapsed'] += delta
    if state['elapsed'] < 1.3:
        return
    state['elapsed'] = 0
    try:
        step = state['step']
        if step == 0:
            screen = next(w for w in unreal.WidgetLibrary.get_all_widgets_of_class(world, cls, False)
                          if w.is_activated())
            state['screen'] = screen
            groups = screen.get_editor_property('SocketCollections')
            state['slot'] = groups[3].get_editor_property('sockets')[0]
            state['original'] = state['slot'].get_editor_property('equipped_item')
            state['replacement'] = groups[0].get_editor_property('sockets')[0].get_editor_property('equipped_item')
            state['inventory_count'] = len(unreal.TerInventoryBlueprintLibrary.get_inventory_list_items(player))
            screen.call_method('SelectInventorySocket', (state['slot'],))
        elif step in (1, 2):
            expected = state['original'] if step == 1 else state['replacement']
            entry = selected_entry()
            definition = expected.get_definition()
            info = entry.get_editor_property('ModuleScanInfo')
            check(entry.get_editor_property('ItemInstance') == expected, 'UI retains actual instance reference '+str(step))
            check(str(entry.get_editor_property('SocketName').get_text()) == str(definition.get_display_name()),
                  'header comes from instance Definition '+str(step))
            check(text(info, 'ModuleName') == str(definition.get_display_name()), 'info name comes from instance '+str(step))
            check(text(info, 'Description_1') == str(definition.get_description()), 'description comes from instance '+str(step))
            check(text(info, 'Description_2') == 'Quantity: '+str(expected.get_stack_count()),
                  'quantity comes from instance '+str(step))
            fragment = definition.find_fragment_by_class(unreal.TerItemFragment_UI)
            actual_icon = entry.get_editor_property('SocketIcon').get_editor_property('brush').get_editor_property('resource_object')
            icon = fragment.get_editor_property('icon') if fragment else None
            check(actual_icon == (icon or entry.get_editor_property('FallbackIconMaterial')),
                  'icon uses UI fragment or placeholder '+str(step))
            replacement = state['replacement'] if step == 1 else None
            entry.call_method('SetItemInstance', (replacement,))
            check(state['slot'].get_editor_property('equipped_item') == state['original'],
                  'presentation input does not write the socket model '+str(step))
        elif step == 3:
            entry = selected_entry()
            info = entry.get_editor_property('ModuleScanInfo')
            check(entry.get_editor_property('ItemInstance') is None, 'empty socket holds no item instance')
            check(text(info, 'ModuleName') == 'EMPTY', 'empty socket clears prior item name')
            check(text(info, 'Description_1') == '' and text(info, 'Description_2') == '',
                  'empty socket clears description and quantity')
            check(entry.get_editor_property('SocketIcon').get_editor_property('brush').get_editor_property('resource_object')
                  == entry.get_editor_property('FallbackIconMaterial'), 'empty socket restores placeholder icon')
            check(len(unreal.TerInventoryBlueprintLibrary.get_inventory_list_items(player)) == state['inventory_count'],
                  'UI binding never creates or consumes inventory instances')
            entry.call_method('SetItemInstance', (state['original'],))
            state['screen'].call_method('RequestInventoryBack', ())
            report = {'status': 'PASS', 'checks': state['checks']}
            path = Path(unreal.Paths.project_saved_dir())/'Logs'/'InventoryItemInstance-TEST.json'
            path.write_text(json.dumps(report, indent=2), encoding='utf-8')
            unreal.unregister_slate_post_tick_callback(state['handle'])
            print('ITEM INSTANCE TEST PASS: '+str(len(state['checks']))+' checks; '+str(path))
        state['step'] += 1
    except Exception:
        unreal.unregister_slate_post_tick_callback(state['handle'])
        unreal.log_error('ITEM INSTANCE TEST FAILED at phase '+str(state['step']))
        raise


state['handle'] = unreal.register_slate_post_tick_callback(tick)
print('ITEM INSTANCE TEST scheduled. Wait for ITEM INSTANCE TEST PASS.')
