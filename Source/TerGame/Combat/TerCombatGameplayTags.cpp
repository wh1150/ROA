#include "Combat/TerCombatGameplayTags.h"

namespace TerCombatGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG(VFX_Hit_Default, "Ter.VFX.Hit.Default");
	UE_DEFINE_GAMEPLAY_TAG(VFX_Hit_None, "Ter.VFX.Hit.None");

	UE_DEFINE_GAMEPLAY_TAG(Event_PlayerDetected, "Ter.Event.PlayerDetected");
	UE_DEFINE_GAMEPLAY_TAG(Event_EnemyDeath, "Ter.Event.EnemyDeath");
	UE_DEFINE_GAMEPLAY_TAG(Event_PlayerLost, "Ter.Event.PlayerLost");
	UE_DEFINE_GAMEPLAY_TAG(Ability_EquipmentPassive, "Ter.Ability.Type.EquipmentPassive");
	UE_DEFINE_GAMEPLAY_TAG(Attack_PerfectGuardCounter, "Ter.Combat.Attack.PerfectGuardCounter");
	UE_DEFINE_GAMEPLAY_TAG(Attack_MuleJumpSlam, "Ter.Combat.Attack.MuleJumpSlam");

	UE_DEFINE_GAMEPLAY_TAG(Character_Type_Enemy_Normal, "Ter.Character.Type.Enemy.Normal");
	UE_DEFINE_GAMEPLAY_TAG(Character_Type_Enemy_Elite, "Ter.Character.Type.Enemy.Elite");
	UE_DEFINE_GAMEPLAY_TAG(Character_Type_Enemy_Boss, "Ter.Character.Type.Enemy.Boss");

	UE_DEFINE_GAMEPLAY_TAG(AttackSource_Player, "Ter.Combat.AttackSource.Player");
	
	UE_DEFINE_GAMEPLAY_TAG(Reaction_None, "Ter.Combat.Reaction.None");
	UE_DEFINE_GAMEPLAY_TAG(Reaction_Light, "Ter.Combat.Reaction.Light");
	UE_DEFINE_GAMEPLAY_TAG(Reaction_Medium, "Ter.Combat.Reaction.Medium");
	UE_DEFINE_GAMEPLAY_TAG(Reaction_Large, "Ter.Combat.Reaction.Large");
	UE_DEFINE_GAMEPLAY_TAG(Reaction_Falldown, "Ter.Combat.Reaction.Falldown");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Reaction_Falldown_GuardKnockback, "Ter.Combat.Reaction.Falldown.GuardKnockback", "Falldown when unguarded; a normal guard is knocked back with the heavy guard motion.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Reaction_Falldown_GuardKnockback_Forced, "Ter.Combat.Reaction.Falldown.GuardKnockback.Forced", "Guard knockback applies even on a successful perfect guard.");

	UE_DEFINE_GAMEPLAY_TAG(Data_Damage_Fixed, "Ter.Combat.Data.Damage.Fixed");
	UE_DEFINE_GAMEPLAY_TAG(Data_Damage_AttackPowerMultiplier, "Ter.Combat.Data.Damage.AttackPowerMultiplier");
	UE_DEFINE_GAMEPLAY_TAG(Data_PoiseDamage, "Ter.Combat.Data.PoiseDamage");
	UE_DEFINE_GAMEPLAY_TAG(Data_AdaptivePoiseBonus, "Ter.Combat.Data.AdaptivePoiseBonus");
	UE_DEFINE_GAMEPLAY_TAG(Data_ArmorDamage, "Ter.Combat.Data.ArmorDamage");

	UE_DEFINE_GAMEPLAY_TAG(State_Guarding, "Ter.Combat.State.Guarding");
	UE_DEFINE_GAMEPLAY_TAG(State_PerfectGuard, "Ter.Combat.State.PerfectGuard");
	UE_DEFINE_GAMEPLAY_TAG(State_DodgeInvulnerable, "Ter.Combat.State.DodgeInvulnerable");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_JustDodge, "Ter.Combat.State.JustDodge", "Just dodge slow-motion reward window is active.");
	UE_DEFINE_GAMEPLAY_TAG(State_GuardRecovery, "Ter.Combat.State.GuardRecovery");
	UE_DEFINE_GAMEPLAY_TAG(State_GuardStun, "Ter.Combat.State.GuardStun");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_HeavyGuard, "Ter.Combat.State.HeavyGuard", "A normal guard is playing the Heavy guard hit montage.");
	UE_DEFINE_GAMEPLAY_TAG(State_Reacting, "Ter.Combat.State.Reacting");
	UE_DEFINE_GAMEPLAY_TAG(State_Staggered, "Ter.Combat.State.Staggered");
	UE_DEFINE_GAMEPLAY_TAG(State_Dead, "Ter.Combat.State.Dead");
	UE_DEFINE_GAMEPLAY_TAG(State_Appearing, "Ter.Combat.State.Appearing");

	UE_DEFINE_GAMEPLAY_TAG(Event_PerfectGuard, "Ter.Combat.Event.PerfectGuard");

	UE_DEFINE_GAMEPLAY_TAG(Message_Defense, "Ter.Combat.Message.Defense");
}
