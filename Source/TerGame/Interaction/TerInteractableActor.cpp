#include "Interaction/TerInteractableActor.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Suget/Scan/TerScannableComponent.h"
#include "Interaction/Action/TerInteractionAction.h"
#include "Interaction/Action/TerInteractionAction_Rest.h"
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
}

bool ATerInteractableActor::CanInteract_Implementation(const ATerCharacter* Interactor) const
{
	return ITerEventActivatable::Execute_IsEventActive(const_cast<ATerInteractableActor*>(this))
		&& IsValid(Interactor);
}

bool ATerInteractableActor::RequiresInteractionApproach_Implementation(const ATerCharacter* Interactor, const FTerInteractionOption& Option) const
{
	return ApproachMode != ETerInteractionApproachMode::None;
}

bool ATerInteractableActor::TryGetInteractionApproachTransform_Implementation(const ATerCharacter* Interactor, const FTerInteractionOption& Option, FTransform& OutTransform) const
{
	if (!IsValid(Interactor) || Option.Target != this) return false;
	if (ApproachMode == ETerInteractionApproachMode::FixedTransform)
	{
		OutTransform = ApproachTransform * GetActorTransform();
		return !OutTransform.ContainsNaN();
	}
	if (ApproachMode == ETerInteractionApproachMode::RestSeat)
	{
		if (const UTerInteractionAction_Rest* Rest = Cast<UTerInteractionAction_Rest>(Option.Action.Get()))
		{
			FTerRestPlacement Placement;
			if (!Rest->ResolvePlacement(Interactor, const_cast<ATerInteractableActor*>(this), false, Placement))
			{
				return false;
			}
			OutTransform = Placement.Approach;
			// Resolved placement uses capsule space; approach providers return floor space.
			OutTransform.AddToTranslation(FVector(0.0f, 0.0f, -Interactor->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
			return !OutTransform.ContainsNaN();
		}
	}
	return false;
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
