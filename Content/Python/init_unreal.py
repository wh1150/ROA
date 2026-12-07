"""Runs once at editor startup (Content/Python is on the Python path). Registers project editor menu entries."""
import sys
from pathlib import Path

import unreal

_EDITOR_SCRIPTS = str(Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())) / "Scripts" / "Editor")
if _EDITOR_SCRIPTS not in sys.path:
    sys.path.append(_EDITOR_SCRIPTS)


def _register_light_rebuild_select():
    menus = unreal.ToolMenus.get()
    entry = unreal.ToolMenuEntry(name="TerLightRebuildSelect", type=unreal.MultiBlockType.MENU_ENTRY)
    entry.set_label("라이트 영향 범위 선택 (부분 라이트 빌드용)")
    entry.set_tool_tip("선택한 Static/Stationary 라이트와 그 반경 안의 Static 메시·랜드스케이프를 선택합니다. "
                       "이후 'Only Build Selected Actors'로 Build Lighting 하세요.")
    entry.set_string_command(unreal.ToolMenuStringCommandType.PYTHON, "",
                             "import TerLightRebuildSelect; TerLightRebuildSelect.run()")
    for menu_name, section in (("LevelEditor.MainMenu.Build", "LevelEditorLighting"),
                               ("LevelEditor.ActorContextMenu", "ActorOptions")):
        menu = menus.extend_menu(menu_name)
        if menu:
            menu.add_menu_entry(section, entry)
    menus.refresh_all_widgets()


_register_light_rebuild_select()
