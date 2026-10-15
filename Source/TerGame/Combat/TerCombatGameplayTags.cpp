#include "Combat/TerCombatGameplayTags.h"

namespace TerCombatGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG(Data_Damage_Fixed, "Ter.Combat.Data.Damage.Fixed");
	UE_DEFINE_GAMEPLAY_TAG(Data_Damage_AttackPowerMultiplier, "Ter.Combat.Data.Damage.AttackPowerMultiplier");
	UE_DEFINE_GAMEPLAY_TAG(Data_PoiseDamage, "Ter.Combat.Data.PoiseDamage");
	UE_DEFINE_GAMEPLAY_TAG(Data_ArmorDamage_Weak, "Ter.Combat.Data.ArmorDamage.Weak");
	UE_DEFINE_GAMEPLAY_TAG(Data_ArmorDamage_Strong, "Ter.Combat.Data.ArmorDamage.Strong");
	UE_DEFINE_GAMEPLAY_TAG(Data_ArmorDamage_Special, "Ter.Combat.Data.ArmorDamage.Special");

	UE_DEFINE_GAMEPLAY_TAG(State_Guarding, "Ter.Combat.State.Guarding");
	UE_DEFINE_GAMEPLAY_TAG(State_PerfectGuard, "Ter.Combat.State.PerfectGuard");
	UE_DEFINE_GAMEPLAY_TAG(State_DodgeInvulnerable, "Ter.Combat.State.DodgeInvulnerable");
	UE_DEFINE_GAMEPLAY_TAG(State_GuardRecovery, "Ter.Combat.State.GuardRecovery");
	UE_DEFINE_GAMEPLAY_TAG(State_GuardStun, "Ter.Combat.State.GuardStun");
	UE_DEFINE_GAMEPLAY_TAG(State_Reacting, "Ter.Combat.State.Reacting");
	UE_DEFINE_GAMEPLAY_TAG(State_Staggered, "Ter.Combat.State.Staggered");
	UE_DEFINE_GAMEPLAY_TAG(State_Dead, "Ter.Combat.State.Dead");

	UE_DEFINE_GAMEPLAY_TAG(Event_PerfectGuard, "Ter.Combat.Event.PerfectGuard");

	UE_DEFINE_GAMEPLAY_TAG(Message_Defense, "Ter.Combat.Message.Defense");
}
