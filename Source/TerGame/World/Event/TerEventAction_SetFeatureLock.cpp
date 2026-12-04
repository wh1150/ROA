#include "World/Event/TerEventAction_SetFeatureLock.h"

#include "GameFramework/Pawn.h"
#include "Player/Feature/TerFeatureAccessComponent.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"
#include "World/Event/TerEventTrigger.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerEventAction_SetFeatureLock)

bool UTerEventAction_SetFeatureLock::Execute_Implementation(const FTerEventExecutionContext& Context)
{
	const APawn* Pawn = Context.PlayerPawn;
	ATerPlayerState* PlayerState = IsValid(Pawn) && Pawn->GetWorld() == Context.World
		? Pawn->GetPlayerState<ATerPlayerState>()
		: nullptr;
	UTerFeatureAccessComponent* FeatureAccess = IsValid(PlayerState) && PlayerState->HasAuthority()
		? PlayerState->FindComponentByClass<UTerFeatureAccessComponent>()
		: nullptr;
	if (!FeatureAccess || Features.IsEmpty())
	{
		UE_LOG(LogTer, Warning, TEXT("Set Feature Lock Action %s requires an authority PlayerState and Features."), *GetPathName());
		return false;
	}

	if (bLock)
	{
		FeatureAccess->LockFeatures(Features);
	}
	else
	{
		FeatureAccess->UnlockFeatures(Features);
	}

	return true;
}
