#include "Combat/TerTimeControlSettings.h"

#include "Combat/TerCombatGameplayTags.h"

UTerTimeControlSettings::UTerTimeControlSettings()
{
	HitStopAttackSources.AddTag(TerCombatGameplayTags::AttackSource_Player_Direct);
}
