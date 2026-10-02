#include "Boss/BossGameplayTags.h"

namespace BossGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG(MeleeAttack, "MeleeAttack");
	UE_DEFINE_GAMEPLAY_TAG(State_Attacking, "Boss.State.Attacking");
	UE_DEFINE_GAMEPLAY_TAG(State_Staggered, "Boss.State.Staggered");
	UE_DEFINE_GAMEPLAY_TAG(State_Dead, "Boss.State.Dead");
	UE_DEFINE_GAMEPLAY_TAG(Event_Commit, "Boss.Event.Commit");
	UE_DEFINE_GAMEPLAY_TAG(Event_AttackWindow_Begin, "Boss.Event.AttackWindow.Begin");
	UE_DEFINE_GAMEPLAY_TAG(Event_AttackWindow_End, "Boss.Event.AttackWindow.End");
	UE_DEFINE_GAMEPLAY_TAG(Event_ParryWindow_Begin, "Boss.Event.ParryWindow.Begin");
	UE_DEFINE_GAMEPLAY_TAG(Event_ParryWindow_End, "Boss.Event.ParryWindow.End");
	UE_DEFINE_GAMEPLAY_TAG(Event_Flight_Begin, "Boss.Event.Flight.Begin");
	UE_DEFINE_GAMEPLAY_TAG(Event_Flight_End, "Boss.Event.Flight.End");
}
