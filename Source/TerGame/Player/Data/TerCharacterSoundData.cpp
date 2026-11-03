#include "Player/Data/TerCharacterSoundData.h"

#include "Combat/Data/TerCombatReactionTypes.h"
#include "Combat/TerCombatGameplayTags.h"

const TArray<FTerCharacterRandomSoundSettings>* UTerCharacterSoundData::ResolveReactionHitSounds(FGameplayTag ReactionStage) const
{
	while (ReactionStage.IsValid() && ReactionStage != TerCombatGameplayTags::Reaction_None)
	{
		if (const FTerCharacterHitSoundSet* Override = ReactionHitSounds.Find(ReactionStage)) return &Override->Sounds;
		if (ReactionStage == TerCombatGameplayTags::Reaction_Light) return &HitSmall;
		if (ReactionStage == TerCombatGameplayTags::Reaction_Medium) return &HitMiddle;
		if (ReactionStage == TerCombatGameplayTags::Reaction_Large || ReactionStage == TerCombatGameplayTags::Reaction_Falldown) return &HitLarge;
		ReactionStage = TerCombatReactionStages::GetLowerStage(ReactionStage);
	}
	return nullptr;
}
