#include "Interaction/Action/TerInteractionAction_Rest.h"

#include "Character/TerCharacter.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Items/Fragment/TerItemFragment_Rechargeable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "Save/TerSaveGameSubsystem.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerInteractionAction_Rest)

#define LOCTEXT_NAMESPACE "TerInteractionAction_Rest"

UWorld* UTerRestEffect::GetWorld() const
{
	return HasAnyFlags(RF_ClassDefaultObject) || !GetOuter() ? nullptr : GetOuter()->GetWorld();
}

void UTerRestEffect::Apply_Implementation(ATerCharacter* Interactor, AActor* Target)
{
}

void UTerRestEffect_AutoSave::Apply_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	UWorld* World = IsValid(Target) ? Target->GetWorld() : GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	UTerSaveGameSubsystem* SaveSubsystem = GameInstance ? GameInstance->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
	if (!SaveSubsystem)
	{
		UE_LOG(LogTer, Warning, TEXT("Rest interaction '%s' failed: save subsystem is unavailable."), *GetNameSafe(Target));
		return;
	}

	if (!SaveSubsystem->RequestAutoSave())
	{
		UE_LOG(LogTer, Warning, TEXT("Rest interaction '%s' AutoSave request was rejected; see the save failure message for details."),
			*GetNameSafe(Target));
	}
}

void UTerRestEffect_RefillItemCharges::Apply_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	ATerPlayerState* PlayerState = IsValid(Interactor) ? Interactor->GetPlayerState<ATerPlayerState>() : nullptr;
	UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	if (!Inventory || !PlayerState->HasAuthority())
	{
		return;
	}
	for (const FTerInventoryEntry& Entry : Inventory->GetInventoryEntries())
	{
		UTerItemInstance* Item = Entry.GetItemInstance();
		const UTerItemDefinition* Definition = Item ? Item->GetDefinition() : nullptr;
		const UTerItemFragment_Rechargeable* Rechargeable = Definition ? Definition->FindFragment<UTerItemFragment_Rechargeable>() : nullptr;
		if (Rechargeable && !Rechargeable->RefillCharges(Inventory, Item))
		{
			UE_LOG(LogTer, Warning, TEXT("Rest could not refill item '%s': check its charge declaration and stage table/rows; stage lookup failures are logged above."), *GetNameSafe(Definition));
		}
	}
}

UTerInteractionAction_Rest::UTerInteractionAction_Rest()
{
	Verb = LOCTEXT("RestVerb", "휴식");
}

bool UTerInteractionAction_Rest::CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const
{
	return IsValid(Interactor) && IsValid(Target) && !Effects.IsEmpty();
}

void UTerInteractionAction_Rest::Execute_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	if (!CanExecute(Interactor, Target))
	{
		return;
	}

	ApplyEffects(ETerRestEffectTiming::Enter, Interactor, Target);
	ApplyEffects(ETerRestEffectTiming::Exit, Interactor, Target);
}

void UTerInteractionAction_Rest::ApplyEffects(const ETerRestEffectTiming Timing, ATerCharacter* Interactor, AActor* Target)
{
	for (UTerRestEffect* Effect : Effects)
	{
		if (IsValid(Effect) && Effect->GetTiming() == Timing)
		{
			Effect->Apply(Interactor, Target);
		}
	}
}

#undef LOCTEXT_NAMESPACE
