#include "Player/TerPlayerTags.h"

namespace TerPlayerTags
{
	UE_DEFINE_GAMEPLAY_TAG(Message_Popup_Presentation, "Ter.Player.Message.Popup.Presentation");
	UE_DEFINE_GAMEPLAY_TAG(Message_Popup_Acknowledged, "Ter.Player.Message.Popup.Acknowledged");
	UE_DEFINE_GAMEPLAY_TAG(Message_Popup_Closed, "Ter.Player.Message.Popup.Closed");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(UI_ControlHint, "Ter.Player.UI.ControlHint", "Show or hide the non-pausing control hint (FTerControlHintMessage).");
	UE_DEFINE_GAMEPLAY_TAG(UI_Extension_HUD_Background, "Ter.UI.Extension.HUD.Background");
	UE_DEFINE_GAMEPLAY_TAG(Input_Respawn, "Ter.Player.Input.Respawn");
	UE_DEFINE_GAMEPLAY_TAG(Input_CinematicSkip, "Ter.Player.Input.CinematicSkip");
	UE_DEFINE_GAMEPLAY_TAG(Message_CinematicSkip_Changed, "Ter.Player.Message.CinematicSkip.Changed");
	UE_DEFINE_GAMEPLAY_TAG(Message_CinematicSkip_Request, "Ter.Player.Message.CinematicSkip.Request");
	UE_DEFINE_GAMEPLAY_TAG(Input_Katana, "Ter.Player.Input.Katana");
	UE_DEFINE_GAMEPLAY_TAG(Input_GreatSword, "Ter.Player.Input.GreatSword");
	UE_DEFINE_GAMEPLAY_TAG(Input_LockOn, "Ter.Player.Input.LockOn");
	UE_DEFINE_GAMEPLAY_TAG(Input_Look_Mouse, "Ter.Player.Input.Look.Mouse");
	UE_DEFINE_GAMEPLAY_TAG(Input_Look_Gamepad, "Ter.Player.Input.Look.Gamepad");
	UE_DEFINE_GAMEPLAY_TAG(Input_Scan, "Ter.Player.Input.Scan");
	UE_DEFINE_GAMEPLAY_TAG(Input_Inventory, "Ter.Player.Input.Inventory");
	UE_DEFINE_GAMEPLAY_TAG(Input_Dash, "Ter.Player.Input.Dash");
	UE_DEFINE_GAMEPLAY_TAG(Input_Jump, "Ter.Player.Input.Jump");
	UE_DEFINE_GAMEPLAY_TAG(Input_Guard, "Ter.Player.Input.Guard");
	UE_DEFINE_GAMEPLAY_TAG(Input_Interact, "Ter.Player.Input.Interact");
	UE_DEFINE_GAMEPLAY_TAG(Input_InteractionWheel, "Ter.Player.Input.InteractionWheel");
	UE_DEFINE_GAMEPLAY_TAG(Input_CameraWheel, "Ter.Player.Input.CameraWheel");
	UE_DEFINE_GAMEPLAY_TAG(Input_QuickBarSlot1, "Ter.Player.Input.QuickBarSlot1");
	UE_DEFINE_GAMEPLAY_TAG(Input_QuickBarSlot2, "Ter.Player.Input.QuickBarSlot2");
	UE_DEFINE_GAMEPLAY_TAG(Input_UI_Inventory, "Ter.Player.Input.UI.Inventory");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Input_UI_Navigate_Up, "Ter.Player.Input.UI.Navigate.Up", "Menu focus up.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Input_UI_Navigate_Down, "Ter.Player.Input.UI.Navigate.Down", "Menu focus down.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Input_UI_Navigate_Left, "Ter.Player.Input.UI.Navigate.Left", "Menu focus left.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Input_UI_Navigate_Right, "Ter.Player.Input.UI.Navigate.Right", "Menu focus right.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Input_UI_Confirm, "Ter.Player.Input.UI.Confirm", "Menu accept (Slate Accept action).");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Input_UI_Back, "Ter.Player.Input.UI.Back", "Menu back one step (Slate Back action).");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Input_UI_Menu, "Ter.Player.Input.UI.Menu", "Open the pause menu, or close every menu while it is open.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Input_UI_Scroll, "Ter.Player.Input.UI.Scroll", "Analog scroll of long menu pages.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Input_UI_InventoryModule_Previous, "Ter.Player.Input.UI.InventoryModule.Previous", "Inventory previous module phase.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Input_UI_InventoryModule_Next, "Ter.Player.Input.UI.InventoryModule.Next", "Inventory next module phase.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Input_UI_Skill_Learn, "Ter.Player.Input.UI.Skill.Learn", "Hold to learn the focused skill.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Input_UI_Option_Reset, "Ter.Player.Input.UI.Option.Reset", "Reset the focused option page.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Input_UI_Option_ResetAll, "Ter.Player.Input.UI.Option.ResetAll", "Reset every option.");

	UE_DEFINE_GAMEPLAY_TAG(Message_CombatState, "Ter.Player.Message.CombatState");
	UE_DEFINE_GAMEPLAY_TAG(Message_CombatOpponents, "Ter.Player.Message.CombatOpponents");
	UE_DEFINE_GAMEPLAY_TAG(State_InCombat, "Ter.Player.State.InCombat");
	
	UE_DEFINE_GAMEPLAY_TAG(State_Action_Attack, "Ter.Player.State.Action.Attack");
	UE_DEFINE_GAMEPLAY_TAG(State_Action_Attack_Strong, "Ter.Player.State.Action.Attack.Strong");
	UE_DEFINE_GAMEPLAY_TAG(State_Action_ChargeInput, "Ter.Player.State.Action.ChargeInput");
	UE_DEFINE_GAMEPLAY_TAG(State_Action_Charge, "Ter.Player.State.Action.Charge");
	UE_DEFINE_GAMEPLAY_TAG(State_Action_Charge_Complete, "Ter.Player.State.Action.Charge.Complete");
	UE_DEFINE_GAMEPLAY_TAG(State_Action_Dash, "Ter.Player.State.Action.Dash");
	UE_DEFINE_GAMEPLAY_TAG(State_Action_Guard, "Ter.Player.State.Action.Guard");
	UE_DEFINE_GAMEPLAY_TAG(State_Action_Interact, "Ter.Player.State.Action.Interact");
	UE_DEFINE_GAMEPLAY_TAG(State_Action_UseItem, "Ter.Player.State.Action.UseItem");
	
	UE_DEFINE_GAMEPLAY_TAG(State_Movement_Grounded, "Ter.Player.State.Movement.Grounded");
	UE_DEFINE_GAMEPLAY_TAG(State_Movement_InAir, "Ter.Player.State.Movement.InAir");
	
	UE_DEFINE_GAMEPLAY_TAG(State_Locomotion_Idle, "Ter.Player.State.Locomotion.Idle");
	UE_DEFINE_GAMEPLAY_TAG(State_Locomotion_Walk, "Ter.Player.State.Locomotion.Walk");
	UE_DEFINE_GAMEPLAY_TAG(State_Locomotion_Run, "Ter.Player.State.Locomotion.Run");
	UE_DEFINE_GAMEPLAY_TAG(State_Locomotion_Sprint, "Ter.Player.State.Locomotion.Sprint");
	
	UE_DEFINE_GAMEPLAY_TAG(State_Rotation_OrientToMovement, "Ter.Player.State.Rotation.OrientToMovement");
	UE_DEFINE_GAMEPLAY_TAG(State_Rotation_Strafe, "Ter.Player.State.Rotation.Strafe");
	UE_DEFINE_GAMEPLAY_TAG(State_Rotation_Aim, "Ter.Player.State.Rotation.Aim");
	
	UE_DEFINE_GAMEPLAY_TAG(Phase_Attack_PreInput, "Ter.Player.Phase.Attack.PreInput");
	UE_DEFINE_GAMEPLAY_TAG(Phase_Attack_Transition, "Ter.Player.Phase.Attack.Transition");
	UE_DEFINE_GAMEPLAY_TAG(Phase_Attack_CanMove, "Ter.Player.Phase.Attack.CanMove");
	UE_DEFINE_GAMEPLAY_TAG(Phase_Attack_CanDash, "Ter.Player.Phase.Attack.CanDash");
	
	UE_DEFINE_GAMEPLAY_TAG(Message_Player_ActionStateChanged, "Ter.Player.Message.ActionStateChanged");
	UE_DEFINE_GAMEPLAY_TAG(Message_Player_AttackStarted, "Ter.Player.Message.AttackStarted");
	UE_DEFINE_GAMEPLAY_TAG(Message_Player_WeaponStow, "Ter.Player.Message.WeaponStow");
	UE_DEFINE_GAMEPLAY_TAG(UI_AttackStack_Changed, "Ter.Player.UI.AttackStack.Changed");
	UE_DEFINE_GAMEPLAY_TAG(UI_AttackStack_Reset, "Ter.Player.UI.AttackStack.Reset");
	UE_DEFINE_GAMEPLAY_TAG(UI_Burst_ChargeStarted, "Ter.Player.UI.Burst.ChargeStarted");
	UE_DEFINE_GAMEPLAY_TAG(UI_Burst_ProgressChanged, "Ter.Player.UI.Burst.ProgressChanged");
	UE_DEFINE_GAMEPLAY_TAG(UI_Burst_ChargeEnded, "Ter.Player.UI.Burst.ChargeEnded");
	UE_DEFINE_GAMEPLAY_TAG(UI_Health_Changed, "Ter.Player.UI.Health.Changed");
	UE_DEFINE_GAMEPLAY_TAG(UI_Health_Request, "Ter.Player.UI.Health.Request");
	UE_DEFINE_GAMEPLAY_TAG(UI_LowHealth_Changed, "Ter.Player.UI.LowHealth.Changed");
	UE_DEFINE_GAMEPLAY_TAG(UI_Dash_Changed, "Ter.Player.UI.Dash.Changed");
	UE_DEFINE_GAMEPLAY_TAG(UI_Dash_Request, "Ter.Player.UI.Dash.Request");
	UE_DEFINE_GAMEPLAY_TAG(UI_HUD_Noise, "Ter.Player.UI.HUD.Noise");
	UE_DEFINE_GAMEPLAY_TAG(UI_HUD_Motion, "Ter.Player.UI.HUD.Motion");
	UE_DEFINE_GAMEPLAY_TAG(UI_HUD_Motion_Request, "Ter.Player.UI.HUD.Motion.Request");
	UE_DEFINE_GAMEPLAY_TAG(Message_Interaction_PromptChanged, "Ter.Interaction.Message.PromptChanged");
	UE_DEFINE_GAMEPLAY_TAG(Message_Interaction_PromptRequest, "Ter.Interaction.Message.PromptRequest");
	UE_DEFINE_GAMEPLAY_TAG(Event_Interaction_Apply, "Ter.Interaction.Event.Apply");
	UE_DEFINE_GAMEPLAY_TAG(Message_Rest_Presentation, "Ter.Player.Message.Rest.Presentation");
	UE_DEFINE_GAMEPLAY_TAG(Message_Rest_PointActivated, "Ter.Player.Message.Rest.PointActivated");
	UE_DEFINE_GAMEPLAY_TAG(Message_Portal_Presentation, "Ter.Player.Message.Portal.Presentation");
	UE_DEFINE_GAMEPLAY_TAG(State_Action_Portal, "Ter.Player.State.Action.Portal");
	UE_DEFINE_GAMEPLAY_TAG(Message_LeaveGame_StateChanged, "Ter.Player.Message.LeaveGame.StateChanged");
	UE_DEFINE_GAMEPLAY_TAG(State_Action_Rest, "Ter.Player.State.Action.Rest");
	UE_DEFINE_GAMEPLAY_TAG(State_Action_Ride, "Ter.Player.State.Action.Ride");
	UE_DEFINE_GAMEPLAY_TAG(State_Grabbed, "Ter.Player.State.Grabbed");
	UE_DEFINE_GAMEPLAY_TAG(State_Action_Execution, "Ter.Player.State.Action.Execution");
	UE_DEFINE_GAMEPLAY_TAG(State_Invulnerable, "Ter.Player.State.Invulnerable");
	UE_DEFINE_GAMEPLAY_TAG(Event_Ride_ThrowRelease, "Ter.Player.Event.Ride.ThrowRelease");
}
