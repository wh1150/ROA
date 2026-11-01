#include "Camera/TerCameraTags.h"

namespace TerCameraTags
{
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect, "Ter.ScreenEffect");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Player_Dash_Start, "Ter.ScreenEffect.Player.Dash.Start");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Player_Dodge_Just, "Ter.ScreenEffect.Player.Dodge.Just");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Player_Hit_Light, "Ter.ScreenEffect.Player.Hit.Light");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Player_Hit_Medium, "Ter.ScreenEffect.Player.Hit.Medium");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Player_Hit_Heavy, "Ter.ScreenEffect.Player.Hit.Heavy");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Player_Hit_Heavy_GuardKnockback, "Ter.ScreenEffect.Player.Hit.Heavy.GuardKnockback");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Player_Guard_Perfect, "Ter.ScreenEffect.Player.Guard.Perfect");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Player_Guard_Blocked, "Ter.ScreenEffect.Player.Guard.Blocked");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Player_Guard_HeavyKnockback, "Ter.ScreenEffect.Player.Guard.HeavyKnockback");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Player_Attack_Hit, "Ter.ScreenEffect.Player.Attack.Hit");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Player_Death_ScreenShown, "Ter.ScreenEffect.Player.Death.ScreenShown");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Player_Attack_Emphasis, "Ter.ScreenEffect.Player.Attack.Emphasis");
	UE_DEFINE_GAMEPLAY_TAG(Profile_Death, "Ter.Camera.Profile.Death");
	UE_DEFINE_GAMEPLAY_TAG(Request_Exploration, "Ter.Camera.Request.Exploration");
	UE_DEFINE_GAMEPLAY_TAG(Request_Combat, "Ter.Camera.Request.Combat");
	UE_DEFINE_GAMEPLAY_TAG(Request_LockOn, "Ter.Camera.Request.LockOn");
	UE_DEFINE_GAMEPLAY_TAG(Request_BossPattern, "Ter.Camera.Request.BossPattern");
	UE_DEFINE_GAMEPLAY_TAG(Request_Rest, "Ter.Camera.Request.Rest");
	UE_DEFINE_GAMEPLAY_TAG(Request_Fixed, "Ter.Camera.Request.Fixed");
	UE_DEFINE_GAMEPLAY_TAG(Request_Death, "Ter.Camera.Request.Death");
	UE_DEFINE_GAMEPLAY_TAG(Request_UI, "Ter.Camera.Request.UI");
	UE_DEFINE_GAMEPLAY_TAG(Request_QTE, "Ter.Camera.Request.QTE");
	UE_DEFINE_GAMEPLAY_TAG(Request_Execution, "Ter.Camera.Request.Execution");
	UE_DEFINE_GAMEPLAY_TAG(Request_CompanionAim, "Ter.Camera.Request.CompanionAim");
	UE_DEFINE_GAMEPLAY_TAG(EffectType_Offset, "Ter.Camera.EffectType.Offset");
	UE_DEFINE_GAMEPLAY_TAG(EffectType_Align, "Ter.Camera.EffectType.Align");

	UE_DEFINE_GAMEPLAY_TAG(Message_Request_Push, "Ter.Camera.Message.Request.Push");
	UE_DEFINE_GAMEPLAY_TAG(Message_Request_Remove, "Ter.Camera.Message.Request.Remove");
	UE_DEFINE_GAMEPLAY_TAG(Message_Request_SetProfile, "Ter.Camera.Message.Request.SetProfile");
	UE_DEFINE_GAMEPLAY_TAG(Message_Effect_Play, "Ter.Camera.Message.Effect.Play");
	UE_DEFINE_GAMEPLAY_TAG(Message_Effect_ScreenNoise, "Ter.Camera.Message.Effect.ScreenNoise");
	UE_DEFINE_GAMEPLAY_TAG(Message_Effect_Stop, "Ter.Camera.Message.Effect.Stop");

	UE_DEFINE_GAMEPLAY_TAG(Effect_FOV, "Ter.Camera.Effect.FOV");
	UE_DEFINE_GAMEPLAY_TAG(Effect_FOV_Player_LightAction, "Ter.Camera.Effect.FOV.Player.LightAction");
	UE_DEFINE_GAMEPLAY_TAG(Effect_FOV_Player_PerfectGuard, "Ter.Camera.Effect.FOV.Player.PerfectGuard");
	UE_DEFINE_GAMEPLAY_TAG(Effect_FOV_Player_Slow, "Ter.Camera.Effect.FOV.Player.Slow");
	UE_DEFINE_GAMEPLAY_TAG(Effect_FOV_Player_GuardHeavyKnockback, "Ter.Camera.Effect.FOV.Player.GuardHeavyKnockback");
	UE_DEFINE_GAMEPLAY_TAG(Effect_Zoom, "Ter.Camera.Effect.Zoom");
	UE_DEFINE_GAMEPLAY_TAG(Effect_Shake, "Ter.Camera.Effect.Shake");
	UE_DEFINE_GAMEPLAY_TAG(Effect_Offset, "Ter.Camera.Effect.Offset");
	UE_DEFINE_GAMEPLAY_TAG(Effect_Offset_Player_GuardHeavyKnockback, "Ter.Camera.Effect.Offset.Player.GuardHeavyKnockback");
	UE_DEFINE_GAMEPLAY_TAG(Effect_Align, "Ter.Camera.Effect.Align");
	UE_DEFINE_GAMEPLAY_TAG(Effect_Align_Player_GuardHeavyKnockback, "Ter.Camera.Effect.Align.Player.GuardHeavyKnockback");
	UE_DEFINE_GAMEPLAY_TAG(Effect_Shake_Player_Attack, "Ter.Camera.Effect.Shake.Player.Attack");
	UE_DEFINE_GAMEPLAY_TAG(Effect_Shake_Player_Hit, "Ter.Camera.Effect.Shake.Player.Hit");
	UE_DEFINE_GAMEPLAY_TAG(Effect_Shake_Player_Hit_Guard, "Ter.Camera.Effect.Shake.Player.Hit.Guard");

	UE_DEFINE_GAMEPLAY_TAG(Profile_NonCombat, "Ter.Camera.Profile.NonCombat");
	UE_DEFINE_GAMEPLAY_TAG(Profile_NonCombat_Player_Sprint, "Ter.Camera.Profile.NonCombat.Player.Sprint");
	UE_DEFINE_GAMEPLAY_TAG(Profile_NonCombat_Player_Rest, "Ter.Camera.Profile.NonCombat.Player.Rest");
	UE_DEFINE_GAMEPLAY_TAG(Profile_Combat, "Ter.Camera.Profile.Combat");
	UE_DEFINE_GAMEPLAY_TAG(Profile_Combat_Player_Charge, "Ter.Camera.Profile.Combat.Player.Charge");
	
	UE_DEFINE_GAMEPLAY_TAG(Profile_UI_Inventory1, "Ter.Camera.Profile.UI.Inventory1");
	UE_DEFINE_GAMEPLAY_TAG(Profile_UI_Inventory2, "Ter.Camera.Profile.UI.Inventory2");
	UE_DEFINE_GAMEPLAY_TAG(Profile_UI_Inventory3, "Ter.Camera.Profile.UI.Inventory3");

	UE_DEFINE_GAMEPLAY_TAG(Profile_UI_Inventory_Equipment_Head1, "Ter.Camera.Profile.UI.Inventory.Equipment.Head1");
	UE_DEFINE_GAMEPLAY_TAG(Profile_UI_Inventory_Equipment_Head2, "Ter.Camera.Profile.UI.Inventory.Equipment.Head2");
	UE_DEFINE_GAMEPLAY_TAG(Profile_UI_Inventory_Equipment_Torso1, "Ter.Camera.Profile.UI.Inventory.Equipment.Torso1");
	UE_DEFINE_GAMEPLAY_TAG(Profile_UI_Inventory_Equipment_Torso2, "Ter.Camera.Profile.UI.Inventory.Equipment.Torso2");
	UE_DEFINE_GAMEPLAY_TAG(Profile_UI_Inventory_Equipment_Arm1, "Ter.Camera.Profile.UI.Inventory.Equipment.Arm1");
	UE_DEFINE_GAMEPLAY_TAG(Profile_UI_Inventory_Equipment_Arm2, "Ter.Camera.Profile.UI.Inventory.Equipment.Arm2");
	UE_DEFINE_GAMEPLAY_TAG(Profile_UI_Inventory_Equipment_Leg1, "Ter.Camera.Profile.UI.Inventory.Equipment.Leg1");
	UE_DEFINE_GAMEPLAY_TAG(Profile_UI_Inventory_Equipment_Leg2, "Ter.Camera.Profile.UI.Inventory.Equipment.Leg2");
	UE_DEFINE_GAMEPLAY_TAG(Profile_UI_Inventory_Equipment_Katana, "Ter.Camera.Profile.UI.Inventory.Equipment.Katana");
	UE_DEFINE_GAMEPLAY_TAG(Profile_UI_Inventory_Equipment_GreatSword, "Ter.Camera.Profile.UI.Inventory.Equipment.GreatSword");
}
