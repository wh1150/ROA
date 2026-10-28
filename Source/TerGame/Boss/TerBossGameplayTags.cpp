#include "Boss/TerBossGameplayTags.h"

namespace BossGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG(MeleeAttack, "MeleeAttack");
	UE_DEFINE_GAMEPLAY_TAG(State_Attacking, "Boss.State.Attacking");
	UE_DEFINE_GAMEPLAY_TAG(State_Staggered, "Boss.State.Staggered");
	UE_DEFINE_GAMEPLAY_TAG(State_Dead, "Boss.State.Dead");
	UE_DEFINE_GAMEPLAY_TAG(Event_Commit, "Boss.Event.Commit");
	UE_DEFINE_GAMEPLAY_TAG(Event_Prepare_LiftOff, "Boss.Event.Prepare.LiftOff");
	UE_DEFINE_GAMEPLAY_TAG(Event_Prepare_Land, "Boss.Event.Prepare.Land");
	UE_DEFINE_GAMEPLAY_TAG(Event_Tracking_Begin, "Boss.Event.Tracking.Begin");
	UE_DEFINE_GAMEPLAY_TAG(Event_Tracking_End, "Boss.Event.Tracking.End");
	UE_DEFINE_GAMEPLAY_TAG(Event_Movement_Begin, "Boss.Event.Movement.Begin");
	UE_DEFINE_GAMEPLAY_TAG(Event_Movement_End, "Boss.Event.Movement.End");
	UE_DEFINE_GAMEPLAY_TAG(Event_Slide_Begin, "Boss.Event.Slide.Begin");
	UE_DEFINE_GAMEPLAY_TAG(Event_Slide_End, "Boss.Event.Slide.End");
	UE_DEFINE_GAMEPLAY_TAG(Event_Dash_Begin, "Boss.Event.Dash.Begin");
	UE_DEFINE_GAMEPLAY_TAG(Event_Dash_End, "Boss.Event.Dash.End");
	UE_DEFINE_GAMEPLAY_TAG(Event_Recovery, "Boss.Event.Recovery");
	UE_DEFINE_GAMEPLAY_TAG(Event_Explosion, "Boss.Event.Explosion");
	UE_DEFINE_GAMEPLAY_TAG(Event_Missile_Left, "Boss.Event.Missile.Left");
	UE_DEFINE_GAMEPLAY_TAG(Event_Missile_Right, "Boss.Event.Missile.Right");
	UE_DEFINE_GAMEPLAY_TAG(Category_Basic, "Boss.Pattern.Category.Basic");
	UE_DEFINE_GAMEPLAY_TAG(Category_Heavy, "Boss.Pattern.Category.Heavy");
	UE_DEFINE_GAMEPLAY_TAG(Category_GapClose, "Boss.Pattern.Category.GapClose");
	UE_DEFINE_GAMEPLAY_TAG(Category_Reposition, "Boss.Pattern.Category.Reposition");
	UE_DEFINE_GAMEPLAY_TAG(Event_AttackWindow_Begin, "Ter.Combat.Event.AttackWindow.Begin");
	UE_DEFINE_GAMEPLAY_TAG(Event_AttackWindow_End, "Ter.Combat.Event.AttackWindow.End");
	UE_DEFINE_GAMEPLAY_TAG(Event_GuardableWindow_Begin, "Ter.Combat.Event.GuardableWindow.Begin");
	UE_DEFINE_GAMEPLAY_TAG(Event_GuardableWindow_End, "Ter.Combat.Event.GuardableWindow.End");
	UE_DEFINE_GAMEPLAY_TAG(Event_Flight_Begin, "Boss.Event.Flight.Begin");
	UE_DEFINE_GAMEPLAY_TAG(Event_Flight_End, "Boss.Event.Flight.End");
	
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_JumpAttack_Impact, "Ter.Sound.Boss.Crunch.JumpAttack.Impact");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Swing, "Ter.Sound.Boss.Crunch.Swing");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_SwingFast, "Ter.Sound.Boss.Crunch.SwingFast");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_EngineHumbleLoop, "Ter.Sound.Boss.Crunch.EngineHumbleLoop");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_EngineHumbleOn, "Ter.Sound.Boss.Crunch.EngineHumbleOn");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_EngineHumbleOff, "Ter.Sound.Boss.Crunch.EngineHumbleOff");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Footstep, "Ter.Sound.Boss.Crunch.Footstep");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Footstepsmall, "Ter.Sound.Boss.Crunch.FootstepSmall");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Hop, "Ter.Sound.Boss.Crunch.Hop");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Leap, "Ter.Sound.Boss.Crunch.Leap");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Turn, "Ter.Sound.Boss.Crunch.Turn");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_TurnFast, "Ter.Sound.Boss.Crunch.TurnFast");
}
