"""TEST ONLY. Compact icon list -> authored socket widget and collection navigation."""
import json
from pathlib import Path
import unreal

BASE = '/Game/Ter/UI/FrontEnd/Inventory/'
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
assert world, 'Start L_HUDTest PIE before running this TEST.'
player = unreal.GameplayStatics.get_player_controller(world, 0)
if player.is_inventory_open():
    player.close_inventory()
player.open_inventory()
screen_class = unreal.load_class(None, BASE+'WBP_InventoryScreen.WBP_InventoryScreen_C')
state = {'step': 0, 'frames': 0, 'checks': []}


def check(condition, message):
    assert condition, message
    state['checks'].append(message)


def leader_material(screen):
    panel = screen.get_editor_property('PlayerPanel')
    camera = unreal.GameplayStatics.get_player_pawn(world, 0).get_component_by_class(unreal.TerCameraComponent)
    blendables = camera.get_editor_property('post_process_settings').weighted_blendables.array
    return next((b.object for b in blendables if isinstance(b.object, unreal.MaterialInstanceDynamic)
                 and b.object.get_outer() == panel), None)


def leader_count(screen):
    material = leader_material(screen)
    return material.get_scalar_parameter_value('LeaderCount') if material else 0


def groups(screen):
    return layout(screen, 'SocketCollectionsList').get_displayed_entry_widgets()


def layout(screen, name):
    return screen.get_editor_property('PlayerPanel').get_editor_property(name)


def tick(delta):
    state['frames'] += 1
    if state['frames'] % 4:
        return
    try:
        step = state['step']
        if step == 0:
            screen = next(s for s in unreal.WidgetLibrary.get_all_widgets_of_class(
                world, screen_class, False) if s.is_activated())
            state['screen'] = screen
            state['groups'] = list(screen.get_editor_property('SocketCollections'))
            state['slot'] = state['groups'][0].get_editor_property('sockets')[1]
            check(len(state['groups']) == 4, 'TEST collections = 4')
            check(len(screen.get_editor_property('SocketLists')) == 4, 'registered socket lists = 4')
            lists = screen.get_editor_property('SocketLists')
            entries = [e for view in lists for e in view.get_displayed_entry_widgets()]
            check(all(view.get_editor_property('orientation') == unreal.Orientation.ORIENT_HORIZONTAL
                      for view in lists), 'each collection is one horizontal icon list')
            check(len(entries) == 8 and all(g.get_editor_property('SocketView').get_active_widget_index() == 0
                  for g in groups(screen)), 'eight socket icons start in collection list view')
            check(all(0 < e.get_desired_size().x <= 80 for e in entries),
                  'compact icon widths remain within authored 64 to 80 pixel design')
            check(leader_count(screen) == 4, 'collection leaders = 4')
            panel = screen.get_editor_property('PlayerPanel')
            material = leader_material(screen)
            ends = [material.get_vector_parameter_value('Leader'+str(i)) for i in range(4)]
            check(all(0 <= e.b <= 1 and abs(e.b-ends[0].b) < .0001 for e in ends),
                  'leader endpoints share the PlayerWidget collection left edge')
            check(all(ends[i].a < ends[i+1].a for i in range(3)), 'leader endpoints follow list order')
            state['items'] = panel.get_editor_property('CommonListView_88')
            check(not state['items'].is_visible(), 'candidates hidden in Collections')
            screen.call_method('SelectInventorySocket', (state['slot'],))
            detail = next(g.get_editor_property('SocketDetail') for g in groups(screen)
                          if g.get_editor_property('SocketView').get_active_widget_index() == 1)
            check(detail.get_class().get_name() == 'WBP_InventoryPlayerSocketWidget_C'
                  and detail.is_animation_playing(detail.get_editor_property('WGA_Selected')),
                  'actual socket widget starts its authored BP expansion animation')
        elif step == 1:
            screen = state['screen']
            check(screen.get_editor_property('Presentation') == unreal.TerInventoryPresentation.SOCKET_SELECTION,
                  'socket selection enters detail')
            check(layout(screen, 'SocketCollectionsList').get_num_items() == 1,
                  'detail keeps only the selected collection')
            displayed = groups(screen)
            check(len(displayed) == 1 and displayed[0].get_editor_property('SocketView').get_active_widget_index() == 1,
                  'only selected collection displays its socket detail widget')
            detail = displayed[0].get_editor_property('SocketDetail')
            check(abs(detail.get_desired_size().x-500) < .1, 'actual socket uses authored BP header width')
            check(not layout(screen, 'SelectedSocketPanel').is_visible(),
                  'separate text detail panel stays unused')
            check(state['items'].is_visible() and state['items'].get_num_items() >= 3, 'candidate item list visible')
            check('EMPTY' in str(layout(screen, 'SelectedSocketText').get_text()), 'empty slot displays EMPTY')
            check(leader_count(screen) == 0, 'leaders hidden after detail transition')
            screen.call_method('SelectInventorySocket', (state['slot'],))
            screen.call_method('SelectInventorySocket', (None,))
            check(screen.get_editor_property('SelectedSocket') == state['slot'], 'same/null selection preserves slot')
            # call_method dispatches the BP override; Python's native descriptor bypasses it.
            screen.call_method('RequestInventoryBack', ())
        elif step == 2:
            screen = state['screen']
            check(player.is_inventory_open(), 'Back from detail keeps menu open')
            check(screen.get_editor_property('Presentation') == unreal.TerInventoryPresentation.COLLECTIONS,
                  'Back restores Collections mode')
            check(layout(screen, 'TESTSocketCollectionsPanel').is_visible(), 'Back restores all collections')
            check(not layout(screen, 'SelectedSocketPanel').is_visible(), 'Back hides detail info')
            entries = [e for view in screen.get_editor_property('SocketLists')
                       for e in view.get_displayed_entry_widgets()]
            check(len(entries) == 8 and all(g.get_editor_property('SocketView').get_active_widget_index() == 0
                  for g in groups(screen)), 'Back restores all eight compact socket icons')
            check(screen.get_editor_property('SelectedSocket') == state['slot'], 'Back preserves selected socket')
            check(sum(v.bp_get_num_items_selected() for v in screen.get_editor_property('SocketLists')) == 1,
                  'Back preserves one selected row')
            check(leader_count(screen) == 4, 'Back restores four leaders')
            screen.call_method('SelectInventorySocket', (state['slot'],))
        elif step == 3:
            screen = state['screen']
            check(screen.get_editor_property('Presentation') == unreal.TerInventoryPresentation.SOCKET_SELECTION,
                  'same socket can reenter detail after Back')
            candidate = state['groups'][2].get_editor_property('sockets')[0].get_editor_property('equipped_item')
            screen.call_method('SelectInventoryCandidate', (candidate,))
            check(screen.get_editor_property('CandidateItem') == candidate, 'candidate selection stores actual instance')
            check(state['slot'].get_editor_property('equipped_item') is None, 'candidate selection does not equip')
            screen.call_method('RequestInventoryBack', ())
            screen.call_method('SelectInventorySocket', (state['slot'],))
            check(screen.get_editor_property('CandidateItem') is None, 'new detail entry resets previous candidate')
            player.close_inventory()
        elif step == 4:
            check(not player.is_inventory_open(), 'toggle close deactivates menu')
            check(state['screen'].get_editor_property('Presentation') == unreal.TerInventoryPresentation.CLOSED,
                  'deactivation records Closed mode')
            check(leader_count(state['screen']) == 0, 'close removes leader material')
            player.open_inventory()
        elif step == 5:
            screen = next(s for s in unreal.WidgetLibrary.get_all_widgets_of_class(
                world, screen_class, False) if s.is_activated())
            state['screen'] = screen
            check(screen.get_editor_property('SelectedSocket') is None, 'reopen resets selected slot')
            check(len(screen.get_editor_property('SocketLists')) == 4, 'reopen has no duplicate list registration')
            check(leader_count(screen) == 4, 'reopen restores leaders')
            state['groups'] = list(screen.get_editor_property('SocketCollections'))
            layout(screen, 'SocketCollectionsList').clear_list_items()
        elif step == 6:
            screen = state['screen']
            check(len(screen.get_editor_property('SocketLists')) == 0, 'released entries unregister socket lists')
            check(leader_count(screen) == 0, 'released entries unregister leaders')
            layout(screen, 'SocketCollectionsList').bp_set_list_items(state['groups'])
        elif step == 7:
            screen = state['screen']
            check(len(screen.get_editor_property('SocketLists')) == 4, 'recycled entries register socket lists')
            check(leader_count(screen) == 4, 'recycled entries register leaders')
            size = unreal.WidgetLayoutLibrary.get_viewport_size(world)
            report = {'status': 'PASS', 'checks': state['checks'], 'viewport': [size.x, size.y],
                      'dpi': unreal.WidgetLayoutLibrary.get_viewport_scale(world)}
            destination = Path(unreal.Paths.project_saved_dir())/'Logs'/f'InventoryCollections-P3P4-TEST-{int(size.x)}.json'
            destination.write_text(json.dumps(report, indent=2), encoding='utf-8')
            unreal.unregister_slate_post_tick_callback(state['handle'])
            print(f'P3P4 TEST PASS: {len(state["checks"])} checks; report: {destination}')
        state['step'] += 1
    except Exception:
        unreal.unregister_slate_post_tick_callback(state['handle'])
        unreal.log_error('P3P4 TEST FAILED at phase '+str(state['step']))
        raise


state['handle'] = unreal.register_slate_post_tick_callback(tick)
print('P3P4 TEST scheduled across frames. Wait for P3P4 TEST PASS in Output Log.')

