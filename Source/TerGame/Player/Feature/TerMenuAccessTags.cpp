#include "Player/Feature/TerMenuAccessTags.h"

namespace TerMenuAccessTags
{
	UE_DEFINE_GAMEPLAY_TAG(Feature_Inventory, "Ter.Feature.Inventory");
	UE_DEFINE_GAMEPLAY_TAG(Feature_SkillTree, "Ter.Feature.SkillTree");
	UE_DEFINE_GAMEPLAY_TAG(Screen_Inventory, "Ter.UI.Screen.Inventory");
	UE_DEFINE_GAMEPLAY_TAG(Screen_SkillTree, "Ter.UI.Screen.SkillTree");
	UE_DEFINE_GAMEPLAY_TAG(Screen_RestMenu, "Ter.UI.Screen.RestMenu");
	UE_DEFINE_GAMEPLAY_TAG(Message_FeatureAccessChanged, "Ter.Player.Message.FeatureAccess.Changed");
	UE_DEFINE_GAMEPLAY_TAG(Message_UIGuideChanged, "Ter.Player.Message.UIGuide.Changed");
	UE_DEFINE_GAMEPLAY_TAG(Action_InventoryEquip, "Ter.UI.Action.Inventory.Equip");
	UE_DEFINE_GAMEPLAY_TAG(Action_InventoryUnequip, "Ter.UI.Action.Inventory.Unequip");
	UE_DEFINE_GAMEPLAY_TAG(Action_SkillLearn, "Ter.UI.Action.Skill.Learn");
}
