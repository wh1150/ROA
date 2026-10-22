"""TEST ONLY: run in L_HUDTest PIE with the inventory open. Does not equip or save items."""
import unreal

BASE = '/Game/Ter/UI/FrontEnd/Inventory/'
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
assert world, 'Start PIE before running this TEST.'
screen_class = unreal.load_class(None, BASE + 'WBP_InventoryScreen.WBP_InventoryScreen_C')
screens = unreal.WidgetLibrary.get_all_widgets_of_class(world, screen_class, False)
screen = next(s for s in screens if s.is_activated())
groups = screen.get_editor_property('SocketCollections')
lists = screen.get_editor_property('SocketLists')
assert len(groups) == 4 and len(lists) == 4
assert all(len(g.get_editor_property('sockets')) == 2 for g in groups)
assert all(str(g.get_editor_property('display_name')).startswith('TEST ') for g in groups)

head = groups[0].get_editor_property('sockets')[1]
arm = groups[2].get_editor_property('sockets')[0]
screen.call_method('SelectInventorySocket', (head,))
assert screen.get_editor_property('SelectedSocket') == head
assert screen.get_editor_property('ActiveSocketIndex') == 1
screen.call_method('SelectInventorySocket', (arm,))
assert screen.get_editor_property('ActiveCollectionIndex') == 2
assert screen.get_editor_property('ActiveSocketIndex') == 0
assert sum(view.bp_get_num_items_selected() for view in lists) == 1
screen.call_method('SelectInventorySocket', (arm,))
screen.call_method('SelectInventorySocket', (None,))
assert screen.get_editor_property('SelectedSocket') == arm
assert sum(view.bp_get_num_items_selected() for view in lists) == 1

screen.call_method('NavigateCollection', (-2,))
assert screen.get_editor_property('ActiveCollectionIndex') == 0
assert screen.get_editor_property('ActiveSocketIndex') == 1
screen.call_method('NavigateSocket', (-100,))
assert screen.get_editor_property('ActiveSocketIndex') == 0
screen.call_method('NavigateSocket', (100,))
assert screen.get_editor_property('ActiveSocketIndex') == 1
screen.call_method('NavigateCollection', (100,))
assert screen.get_editor_property('ActiveCollectionIndex') == 3
screen.call_method('NavigateCollection', (-100,))
assert screen.get_editor_property('ActiveCollectionIndex') == 0
assert screen.get_editor_property('ActiveSocketIndex') == 1
assert screen.get_editor_property('SelectedSocket') == arm, 'Navigation must not confirm selection.'

item = arm.get_editor_property('equipped_item')
assert item and str(item.get_definition().get_display_name()).startswith('TEST ')
screen.call_method('SelectInventorySocket', (head,))
screen.call_method('SetSocketEquippedItem', (head, item))
assert head.get_editor_property('equipped_item') == item
assert str(item.get_definition().get_display_name()) in str(
    screen.get_editor_property('PlayerPanel').get_editor_property('SelectedSocketText').get_text())
screen.call_method('SetSocketEquippedItem', (head, None))
assert head.get_editor_property('equipped_item') is None
assert 'EMPTY' in str(screen.get_editor_property('PlayerPanel').get_editor_property('SelectedSocketText').get_text())
screen.call_method('SelectInventoryCandidate', (item,))
assert screen.get_editor_property('CandidateItem') == item
assert head.get_editor_property('equipped_item') is None, 'Candidate selection must not equip.'

player = unreal.GameplayStatics.get_player_controller(world, 0)
definitions = [unreal.load_asset(BASE + 'SocketCollections/TEST/DA_TEST_Inventory_' + name)
               for name in ['HeadModule', 'ArmModule', 'LegModule']]
assert unreal.TerInventoryBlueprintLibrary.grant_inventory_test_items(player, definitions, 1) == 0
print('TEST PASS: 4 collections / 8 sockets / single selection / navigation memory / runtime update')
print('TEST PASS: candidate is separate from equipment / duplicate grant = 0')
