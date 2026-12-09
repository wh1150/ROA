#include "TerEnemyNativeGameplayTags.h"

namespace TerEnemyNativeGameplayTags
{
	// State Tree
	UE_DEFINE_GAMEPLAY_TAG(Enemy_PlayerDetected, "Ter.Enemy.PlayerDetected");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_DrawFinished, "Ter.Enemy.DrawFinished");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_DrawFailed, "Ter.Enemy.DrawFailed");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_ApproachRequested, "Ter.Enemy.ApproachRequested");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_ApproachFinished, "Ter.Enemy.ApproachFinished");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_ApproachFailed, "Ter.Enemy.ApproachFailed");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_ChaseFinished, "Ter.Enemy.ChaseFinished");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_ChaseFailed, "Ter.Enemy.ChaseFailed");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_AttackFinished, "Ter.Enemy.AttackFinished");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_AttackFailed, "Ter.Enemy.AttackFailed");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_NextAttackComboStart, "Ter.Enemy.NextAttackComboStart");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_DodgeRequested, "Ter.Enemy.DodgeRequested");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_DodgeFinished, "Ter.Enemy.DodgeFinished");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_DodgeFailed, "Ter.Enemy.DodgeFailed");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_BackStepFinished, "Ter.Enemy.BackStepFinished");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_BackStepFailed, "Ter.Enemy.BackStepFailed");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_StrafeRequested, "Ter.Enemy.StrafeRequested");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_StrafeFinished, "Ter.Enemy.StrafeFinished");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_StrafeFailed, "Ter.Enemy.StrafeFailed");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_HitReactStarted, "Ter.Enemy.HitReactStarted");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_HitReactFinished, "Ter.Enemy.HitReactFinished");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_NeedChase, "Ter.Enemy.NeedChase");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_SheatheFinished, "Ter.Enemy.SheatheFinished");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_SheatheFailed, "Ter.Enemy.SheatheFailed");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_ReturnHomeRequested, "Ter.Enemy.ReturnHomeRequested");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_ReturnHomeFinished, "Ter.Enemy.ReturnHomeFinished");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_ReturnHomeFailed, "Ter.Enemy.ReturnHomeFailed");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_ChargeRequested, "Ter.Enemy.ChargeRequested");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_ChargeFinished, "Ter.Enemy.ChargeFinished");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_ChargeFailed, "Ter.Enemy.ChargeFailed");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_MoveToAttackPositionRequested, "Ter.Enemy.MoveToAttackPositionRequested");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_MoveToAttackPositionFinished, "Ter.Enemy.MoveToAttackPositionFinished");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_MoveToAttackPositionFailed, "Ter.Enemy.MoveToAttackPositionFailed");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_TargetSpotted, "Ter.Enemy.TargetSpotted");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_TargetLost, "Ter.Enemy.TargetLost");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_MinigunHeatVent, "Ter.Enemy.Minigun.HeatVent");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_MinigunOverheated, "Ter.Enemy.Minigun.Overheated");
	UE_DEFINE_GAMEPLAY_TAG(Enemy_MinigunShoveStarted, "Ter.Enemy.Minigun.ShoveStarted");
	// 기존 Sword/Spear Walker StateTree에 저장된 이벤트 태그의 로드 호환성.
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Enemy_FireLineDodgeRequested, "Ter.Enemy.FireLineDodgeRequested");
	
	// Sound
	UE_DEFINE_GAMEPLAY_TAG(Sound_Enemy_Walker_Footstep, "Ter.Sound.Enemy.Walker.Footstep");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Enemy_Walker_Hit, "Ter.Sound.Enemy.Walker.Hit");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Enemy_Mule_Steam, "Ter.Sound.Enemy.Mule.Steam");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Enemy_AssaultRifleWalker_Fire, "Ter.Sound.Enemy.AssaultRifleWalker.Fire");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Enemy_SniperWalker_Fire, "Ter.Sound.Enemy.SniperWalker.Fire");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Enemy_MinigunWalker_Fire, "Ter.Sound.Enemy.MinigunWalker.Fire");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Enemy_MinigunWalker_Overheat, "Ter.Sound.Enemy.MinigunWalker.Overheat");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Enemy_MinigunWalker_SpinUp, "Ter.Sound.Enemy.MinigunWalker.SpinUp");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Enemy_MinigunWalker_SpinDown, "Ter.Sound.Enemy.MinigunWalker.SpinDown");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Enemy_SwordWalker_WeakAttack, "Ter.Sound.Enemy.SwordWalker.WeakAttack");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Enemy_SwordWalker_StrongAttack, "Ter.Sound.Enemy.SwordWalker.StrongAttack");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Enemy_SpearWalker_WeakAttack, "Ter.Sound.Enemy.SpearWalker.WeakAttack");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Enemy_SpearWalker_StrongAttack, "Ter.Sound.Enemy.SpearWalker.StrongAttack");
	UE_DEFINE_GAMEPLAY_TAG(Sound_Enemy_SpearWalker_ChargeAttack, "Ter.Sound.Enemy.SpearWalker.ChargeAttack");
	
	UE_DEFINE_GAMEPLAY_TAG(Ability_AssaultRifleWalkerAttack, "Ter.Ability.Enemy.AssaultRifleWalker.Attack");
	UE_DEFINE_GAMEPLAY_TAG(Ability_SniperWalkerAttack, "Ter.Ability.Enemy.SniperWalker.Attack");
	UE_DEFINE_GAMEPLAY_TAG(Ability_MinigunWalkerAttack, "Ter.Ability.Enemy.MinigunWalker.Attack");
}
