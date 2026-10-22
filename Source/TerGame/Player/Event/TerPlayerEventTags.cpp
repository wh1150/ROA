#include "Player/Event/TerPlayerEventTags.h"

namespace TerPlayerEventTags
{
	UE_DEFINE_GAMEPLAY_TAG(Event, "Ter.Player.Event");
	UE_DEFINE_GAMEPLAY_TAG(Attack_Started, "Ter.Player.Event.Attack.Started");
	UE_DEFINE_GAMEPLAY_TAG(Attack_Hit, "Ter.Player.Event.Attack.Hit");
	UE_DEFINE_GAMEPLAY_TAG(Kill, "Ter.Player.Event.Kill");
	UE_DEFINE_GAMEPLAY_TAG(Burst_Used, "Ter.Player.Event.Burst.Used");
	UE_DEFINE_GAMEPLAY_TAG(Burst_Used_1, "Ter.Player.Event.Burst.Used.1");
	UE_DEFINE_GAMEPLAY_TAG(Burst_Used_2, "Ter.Player.Event.Burst.Used.2");
	UE_DEFINE_GAMEPLAY_TAG(Burst_Used_3, "Ter.Player.Event.Burst.Used.3");
	UE_DEFINE_GAMEPLAY_TAG(Burst_Used_4, "Ter.Player.Event.Burst.Used.4");
	UE_DEFINE_GAMEPLAY_TAG(Burst_ChargeCompleted, "Ter.Player.Event.Burst.ChargeCompleted");
	UE_DEFINE_GAMEPLAY_TAG(Guard_Blocked, "Ter.Player.Event.Guard.Blocked");
	UE_DEFINE_GAMEPLAY_TAG(Guard_Perfect, "Ter.Player.Event.Guard.Perfect");
	UE_DEFINE_GAMEPLAY_TAG(Damaged, "Ter.Player.Event.Damaged");
	UE_DEFINE_GAMEPLAY_TAG(PoiseBroken, "Ter.Player.Event.PoiseBroken");
	UE_DEFINE_GAMEPLAY_TAG(Dash_Started, "Ter.Player.Event.Dash.Started");
	UE_DEFINE_GAMEPLAY_TAG(Dash_Perfect, "Ter.Player.Event.Dash.Perfect");
	UE_DEFINE_GAMEPLAY_TAG(Item_Used, "Ter.Player.Event.Item.Used");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Activated, "Ter.Player.Event.Ability.Activated");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Committed, "Ter.Player.Event.Ability.Committed");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Ended, "Ter.Player.Event.Ability.Ended");
	UE_DEFINE_GAMEPLAY_TAG(Combat_Started, "Ter.Player.Event.Combat.Started");
	UE_DEFINE_GAMEPLAY_TAG(Combat_Ended, "Ter.Player.Event.Combat.Ended");
	UE_DEFINE_GAMEPLAY_TAG(AttackType_Weak, "Ter.Player.EventData.AttackType.Weak");
	UE_DEFINE_GAMEPLAY_TAG(AttackType_Strong, "Ter.Player.EventData.AttackType.Strong");
	UE_DEFINE_GAMEPLAY_TAG(AttackType_Burst, "Ter.Player.EventData.AttackType.Burst");
}
