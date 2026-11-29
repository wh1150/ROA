#include "UI/TerUITagList.h"

namespace UITags
{
	// UI Layer
	UE_DEFINE_GAMEPLAY_TAG(UI_Layer_HUD, "Ter.UI.Layer.HUD");
	UE_DEFINE_GAMEPLAY_TAG(UI_Layer_Menu, "Ter.UI.Layer.Menu");
	UE_DEFINE_GAMEPLAY_TAG(UI_Layer_Modal, "Ter.UI.Layer.Modal");
	UE_DEFINE_GAMEPLAY_TAG(UI_Layer_GuideOverlay, "Ter.UI.Layer.GuideOverlay");

	// UI Extension point
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_Menu_Inventory, "Ter.UI.Extension.Menu.Inventory");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_Menu_Pause, "Ter.UI.Extension.Menu.Pause");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_Menu_Rest, "Ter.UI.Extension.Menu.Rest");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_Menu_Skill, "Ter.UI.Extension.Menu.Skill");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_Menu_Appearance, "Ter.UI.Extension.Menu.Appearance");
	// Modal
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_Modal_Popup, "Ter.UI.Extension.Modal.Popup");
	// HUD
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_Full, "Ter.UI.Extension.HUD.Full");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_BottomLeft, "Ter.UI.Extension.HUD.BottomLeft");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_BottomRight, "Ter.UI.Extension.HUD.BottomRight");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_BottomCenter, "Ter.UI.Extension.HUD.BottomCenter");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_MiddleLeft, "Ter.UI.Extension.HUD.MiddleLeft");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_MiddleRight, "Ter.UI.Extension.HUD.MiddleRight");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_MiddleCenter, "Ter.UI.Extension.HUD.MiddleCenter");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_TopLeft, "Ter.UI.Extension.HUD.TopLeft");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_TopRight, "Ter.UI.Extension.HUD.TopRight");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_TopCenter, "Ter.UI.Extension.HUD.TopCenter");
	// HUD Combat: 전투 HUD 자동 페이드(HUDOpacity)를 받는 슬롯. 일반 HUD 슬롯은 페이드하지 않는다.
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_Combat_BottomLeft, "Ter.UI.Extension.HUD.Combat.BottomLeft");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_Combat_BottomRight, "Ter.UI.Extension.HUD.Combat.BottomRight");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_Combat_BottomCenter, "Ter.UI.Extension.HUD.Combat.BottomCenter");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_Combat_MiddleLeft, "Ter.UI.Extension.HUD.Combat.MiddleLeft");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_Combat_MiddleRight, "Ter.UI.Extension.HUD.Combat.MiddleRight");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_Combat_MiddleCenter, "Ter.UI.Extension.HUD.Combat.MiddleCenter");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_Combat_TopLeft, "Ter.UI.Extension.HUD.Combat.TopLeft");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_Combat_TopRight, "Ter.UI.Extension.HUD.Combat.TopRight");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_Combat_TopCenter, "Ter.UI.Extension.HUD.Combat.TopCenter");

	// Main Menu (Front End)
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_MainMenu_Full, "Ter.UI.Extension.MainMenu.Full");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_MainMenu_BottomLeft, "Ter.UI.Extension.MainMenu.BottomLeft");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_MainMenu_BottomRight, "Ter.UI.Extension.MainMenu.BottomRight");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_MainMenu_BottomCenter, "Ter.UI.Extension.MainMenu.BottomCenter");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_MainMenu_MiddleLeft, "Ter.UI.Extension.MainMenu.MiddleLeft");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_MainMenu_MiddleRight, "Ter.UI.Extension.MainMenu.MiddleRight");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_MainMenu_MiddleCenter, "Ter.UI.Extension.MainMenu.MiddleCenter");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_MainMenu_TopLeft, "Ter.UI.Extension.MainMenu.TopLeft");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_MainMenu_TopRight, "Ter.UI.Extension.MainMenu.TopRight");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_MainMenu_TopCenter, "Ter.UI.Extension.MainMenu.TopCenter");

	// Guide
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_Guide_Text, "Ter.UI.Extension.Guide.Text");
}
