#include "Boss/TerBossGameplayTags.h"

namespace BossGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG(Event_Grab_QTE, "Boss.Event.Grab.QTE");
	UE_DEFINE_GAMEPLAY_TAG(Event_Grab_Release, "Boss.Event.Grab.Release");
	UE_DEFINE_GAMEPLAY_TAG(Event_Hook_Fire, "Boss.Event.Hook.Fire");
	UE_DEFINE_GAMEPLAY_TAG(MeleeAttack, "MeleeAttack");
	UE_DEFINE_GAMEPLAY_TAG(State_Attacking, "Boss.State.Attacking");
	UE_DEFINE_GAMEPLAY_TAG(State_Staggered, "Boss.State.Staggered");
	UE_DEFINE_GAMEPLAY_TAG(State_Dead, "Boss.State.Dead");
	UE_DEFINE_GAMEPLAY_TAG(State_Anchored, "Boss.State.Anchored");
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
	UE_DEFINE_GAMEPLAY_TAG(Cue_Crunch_PunchExplosion, "GameplayCue.Ter.Boss.Crunch.PunchExplosion");
	UE_DEFINE_GAMEPLAY_TAG(Cue_Crunch_JumpLanding, "GameplayCue.Ter.Boss.Crunch.JumpLanding");
	UE_DEFINE_GAMEPLAY_TAG(Cue_Crunch_Groggy, "GameplayCue.Ter.Boss.Crunch.Groggy");
	// Existing catalog/animation key; register it for the landing cue and network tag map.
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Crunch_JumpAttack_Impact, "Ter.Sound.Boss.Crunch.JumpAttack.Impact");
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
	
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_GroundImpact, "Ter.Sound.Boss.Crunch.GroundImpact");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_GroundImpactSmall, "Ter.Sound.Boss.Crunch.GroundImpactSmall");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Clap, "Ter.Sound.Boss.Crunch.Clap");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_FistAttach, "Ter.Sound.Boss.Crunch.FistAttach");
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
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_EngineCharging, "Ter.Sound.Boss.Crunch.EngineCharging");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Explode, "Ter.Sound.Boss.Crunch.Explode");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Steam, "Ter.Sound.Boss.Crunch.Steam");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Dizzy, "Ter.Sound.Boss.Crunch.Dizzy");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Jet1sc, "Ter.Sound.Boss.Crunch.Jet1sc");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_JetShort, "Ter.Sound.Boss.Crunch.JetShort");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Spark, "Ter.Sound.Boss.Crunch.Spark");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Missile_Launcher, "Ter.Sound.Boss.Crunch.Missile.Launcher");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Missile_Explode, "Ter.Sound.Boss.Crunch.Missile.Explode");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Missile_Warning, "Ter.Sound.Boss.Crunch.Missile.Warning");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Crunch_Hit, "Ter.Sound.Boss.Crunch.Hit");
	
	
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Boss_GroundImpact, "Ter.ScreenEffect.Boss.GroundImpact");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Boss_GroundImpactSmall, "Ter.ScreenEffect.Boss.GroundImpactSmall");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Boss_ExplodePunch, "Ter.ScreenEffect.Boss.ExplodePunch");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Boss_Swing, "Ter.ScreenEffect.Boss.Swing");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Boss_Missile, "Ter.ScreenEffect.Boss.Missile");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Boss_Dash, "Ter.ScreenEffect.Boss.Dash");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Boss_Stalker_Grab_Capture, "Ter.ScreenEffect.Boss.Stalker.Grab.Capture");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Boss_Stalker_Grab_Mash, "Ter.ScreenEffect.Boss.Stalker.Grab.Mash");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Boss_Stalker_Grab_Escape, "Ter.ScreenEffect.Boss.Stalker.Grab.Escape");
	UE_DEFINE_GAMEPLAY_TAG(ScreenEffect_Boss_Stalker_Grab_Throw, "Ter.ScreenEffect.Boss.Stalker.Grab.Throw");

	// 스토커 사운드 (DA_StalkerSound 카탈로그 키). 몽타주의 Ter Sound notify가 태그로 고른다.
	// 지금은 C++에서 쓰는 곳이 없어 STATIC으로 등록만 한다(C++에서 쓰게 되면 헤더에 선언으로 옮긴다).
	UE_DEFINE_GAMEPLAY_TAG(Sound_Stalker_Footstep, "Ter.Sound.Boss.Stalker.Footstep");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Stalker_Hit, "Ter.Sound.Boss.Stalker.Hit");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_Turn, "Ter.Sound.Boss.Stalker.Turn");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_EngineLoop, "Ter.Sound.Boss.Stalker.EngineLoop");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_Dash, "Ter.Sound.Boss.Stalker.Dash");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_Slide, "Ter.Sound.Boss.Stalker.Slide");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_Land, "Ter.Sound.Boss.Stalker.Land");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_Windup, "Ter.Sound.Boss.Stalker.Windup");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_ClawOpen, "Ter.Sound.Boss.Stalker.ClawOpen");
	// 눈 반짝 전조: 빨강 = 피해야 함(가드 불가), 노랑 = 쳐낼 수 있음.
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_EyeGlint, "Ter.Sound.Boss.Stalker.EyeGlint");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_EyeGlintParry, "Ter.Sound.Boss.Stalker.EyeGlintParry");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_ClawSwing, "Ter.Sound.Boss.Stalker.ClawSwing");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_ClawSwingFast, "Ter.Sound.Boss.Stalker.ClawSwingFast");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_ClawSnap, "Ter.Sound.Boss.Stalker.ClawSnap");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_Stab, "Ter.Sound.Boss.Stalker.Stab");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_LegSwing, "Ter.Sound.Boss.Stalker.LegSwing");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_GroundImpact, "Ter.Sound.Boss.Stalker.GroundImpact");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_GroundImpactSmall, "Ter.Sound.Boss.Stalker.GroundImpactSmall");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_ClawImpact, "Ter.Sound.Boss.Stalker.ClawImpact");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_LegImpact, "Ter.Sound.Boss.Stalker.LegImpact");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_LegScrape, "Ter.Sound.Boss.Stalker.LegScrape");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_GroundRupture, "Ter.Sound.Boss.Stalker.GroundRupture");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Stalker_MachineGun_SpinUp,"Ter.Sound.Boss.Stalker.MachineGun.SpinUp");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_MachineGun_Fire, "Ter.Sound.Boss.Stalker.MachineGun.Fire");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_MachineGun_SpinDown, "Ter.Sound.Boss.Stalker.MachineGun.SpinDown");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_MachineGun_Impact, "Ter.Sound.Boss.Stalker.MachineGun.Impact");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_MachineGun_Overheat, "Ter.Sound.Boss.Stalker.MachineGun.Overheat");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Stalker_Missile_Launcher, "Ter.Sound.Boss.Stalker.Missile.Launcher");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Stalker_Missile_Warning, "Ter.Sound.Boss.Stalker.Missile.Warning");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Stalker_Missile_Explode, "Ter.Sound.Boss.Stalker.Missile.Explode");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_Hook_Launch, "Ter.Sound.Boss.Stalker.Hook.Launch");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Stalker_Hook_Reel, "Ter.Sound.Boss.Stalker.Hook.Reel");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_Hook_Retract, "Ter.Sound.Boss.Stalker.Hook.Retract");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Stalker_Hook_Hit, "Ter.Sound.Boss.Stalker.Hook.Hit");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_ArmorHit, "Ter.Sound.Boss.Stalker.ArmorHit");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_ArmorBreak, "Ter.Sound.Boss.Stalker.ArmorBreak");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_LegBreak, "Ter.Sound.Boss.Stalker.LegBreak");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_Fall, "Ter.Sound.Boss.Stalker.Fall");
	// 넘어진 채 버둥거림. SideFall_L/R의 Struggle 구간(반복)마다 한 번.
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_Struggle, "Ter.Sound.Boss.Stalker.Struggle");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_Death, "Ter.Sound.Boss.Stalker.Death");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_Desperate, "Ter.Sound.Boss.Stalker.Desperate");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Sound_Stalker_BGM, "Ter.Sound.Boss.Stalker.BGM");
}
