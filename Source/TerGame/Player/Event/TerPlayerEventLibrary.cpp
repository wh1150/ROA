#include "Player/Event/TerPlayerEventLibrary.h"

#include "AbilitySystemComponent.h"
#include "Player/Event/TerPlayerBurstEvents.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Player/TerPlayerState.h"

bool UTerPlayerEventLibrary::SendPlayerGameplayEvent(AActor* PlayerContext, FGameplayTag EventTag, const FGameplayEventData& Payload)
{
	ATerPlayerState* Player = Cast<ATerPlayerState>(PlayerContext);
	if (const APawn* Pawn = Cast<APawn>(PlayerContext)) Player = Pawn->GetPlayerState<ATerPlayerState>();
	if (const AController* Controller = Cast<AController>(PlayerContext)) Player = Controller->GetPlayerState<ATerPlayerState>();
	UAbilitySystemComponent* ASC = Player ? Player->GetAbilitySystemComponent() : nullptr;
	if (!EventTag.IsValid() || !ASC || ASC->GetOwnerActor() != Player || !ASC->IsOwnerActorAuthoritative()) return false;
	FGameplayEventData Data = Payload;
	Data.EventTag = EventTag;
	ASC->HandleGameplayEvent(EventTag, &Data);
	return true;
}

namespace TerPlayerEventLibraryPrivate
{
	const FTerPlayerBurstEventData* FindBurstData(const FGameplayEventData& Payload)
	{
		for (int32 Index = 0; Index < Payload.TargetData.Num(); ++Index)
		{
			const FGameplayAbilityTargetData* Data = Payload.TargetData.Get(Index);
			if (Data && Data->GetScriptStruct() == FTerPlayerBurstEventData::StaticStruct())
				return static_cast<const FTerPlayerBurstEventData*>(Data);
		}
		return nullptr;
	}
}

int32 UTerPlayerEventLibrary::GetBurstFollowUpStage(const FGameplayEventData& Payload)
{
	const FTerPlayerBurstEventData* Data = TerPlayerEventLibraryPrivate::FindBurstData(Payload);
	return Data ? Data->FollowUpStage : 0;
}

float UTerPlayerEventLibrary::GetBurstHealthDamage(const FGameplayEventData& Payload)
{
	const FTerPlayerBurstEventData* Data = TerPlayerEventLibraryPrivate::FindBurstData(Payload);
	return Data ? Data->HealthDamage : 0.0f;
}
