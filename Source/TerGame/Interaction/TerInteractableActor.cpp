#include "Interaction/TerInteractableActor.h"

#include "Components/BoxComponent.h"
#include "Suget/Scan/TerScannableComponent.h"
#include "Interaction/Action/TerInteractionAction.h"
#include "Character/TerCharacter.h"
#include "Physics/TerPhysics.h"

#define LOCTEXT_NAMESPACE "Ter.Interaction"

ATerInteractableActor::ATerInteractableActor()
{
	InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
	SetRootComponent(InteractionBounds);
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionBounds->SetCollisionObjectType(TerObjectType::Interactable);
	InteractionBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionBounds->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	ScannableComponent = CreateDefaultSubobject<UTerScannableComponent>(TEXT("ScannableComponent"));
}

void ATerInteractableActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	SyncScannableInfo();
}

void ATerInteractableActor::BeginPlay()
{
	Super::BeginPlay();
	SyncScannableInfo();
	if (InteractionId.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("Interactable '%s' has no InteractionId; its path is used as a temporary identity."), *GetPathName());
	}
}

bool ATerInteractableActor::CanInteract_Implementation(const ATerCharacter* Interactor) const
{
	return IsValid(Interactor);
}

void ATerInteractableActor::GetInteractionOptions_Implementation(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const
{
	OutOptions.Reset();
	if (!ITerInteractable::Execute_CanInteract(const_cast<ATerInteractableActor*>(this), Interactor)) return;
	if (CachedIdentity.IsEmpty() || CachedInteractionId != InteractionId)
	{
		CachedInteractionId = InteractionId;
		CachedIdentity = InteractionId.IsNone() ? GetPathName() : InteractionId.ToString();
		StableIds.Reset();
	}
	for (auto It = StableIds.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || !Actions.Contains(It.Key().Get())) { It.RemoveCurrent(); }
	}
	for (UTerInteractionAction* Action : Actions)
	{
		if (!IsValid(Action) || !Action->CanExecute(Interactor, this)) continue;
		FTerInteractionOption& Option = OutOptions.AddDefaulted_GetRef();
		Option.Target = const_cast<ATerInteractableActor*>(this);
		Option.Action = Action;
		Option.Priority = Action->GetPriority();
		Option.HoldDuration = Action->GetHoldDuration();
		Option.Montage = Action->GetMontage();
		auto& CachedId = StableIds.FindOrAdd(Action);
		if (CachedId.Value.IsNone() || CachedId.Key != Action->GetFName())
		{
			CachedId.Key = Action->GetFName();
			CachedId.Value = FName(*FString::Printf(TEXT("%s:%s"), *CachedIdentity, *Action->GetName()));
		}
		Option.StableId = CachedId.Value;
		Option.Prompt = FText::Format(LOCTEXT("PromptFormat", "{0} {1}"), DisplayNameText, Action->GetVerb());
	}
}

bool ATerInteractableActor::ExecuteInteractionOption_Implementation(ATerCharacter* Interactor, const FTerInteractionOption& Option)
{
	UTerInteractionAction* Action = Option.Action.Get();
	if (!ITerInteractable::Execute_CanInteract(this, Interactor) || Option.Target != this || !Actions.Contains(Action) || !IsValid(Action) || !Action->CanExecute(Interactor, this)) return false;
	Action->Execute(Interactor, this);
	return true;
}

void ATerInteractableActor::SyncScannableInfo()
{
	CachedIdentity.Reset();
	StableIds.Reset();
	if (ScannableComponent) ScannableComponent->SetScannableInfo(DisplayNameText, DescriptionText);
}

#undef LOCTEXT_NAMESPACE
