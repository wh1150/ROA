#include "Player/Event/TerPlayerEventLibrary.h"

#include "AbilitySystemComponent.h"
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
