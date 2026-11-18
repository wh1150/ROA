#include "Interaction/TerInteractableActor.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Suget/Scan/TerScannableComponent.h"
#include "Interaction/Action/TerInteractionAction.h"
#include "Interaction/TerInteractionPlacement.h"
#include "Character/TerCharacter.h"
#include "Physics/TerPhysics.h"
#include "Engine/World.h"

#if WITH_EDITOR
#include "Components/ArrowComponent.h"
#include "Components/DrawSphereComponent.h"
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "Ter.Interaction"

namespace TerInteractableActorPrivate
{
	bool ProjectApproachFloor(const AActor* Target, const FTransform& LocalTransform,
		float ReferenceHeight, float TraceAbove, float TraceBelow, ECollisionChannel Channel,
		const AActor* Interactor, FTransform& OutFloor)
	{
		FVector LocalLocation = LocalTransform.GetLocation();
		LocalLocation.Z = 0.0f;
		const FVector WorldLocation = Target->GetActorTransform().TransformPosition(LocalLocation);
		const FTransform WorldTransform = LocalTransform * Target->GetActorTransform();
		OutFloor = FTransform(FRotator(0.0f, WorldTransform.Rotator().Yaw, 0.0f),
			FVector(WorldLocation.X, WorldLocation.Y, ReferenceHeight));

		FCollisionQueryParams Params(SCENE_QUERY_STAT(TerInteractionApproachFloor), false, Interactor);
		if (Interactor)
		{
			TArray<AActor*> Attached;
			Interactor->GetAttachedActors(Attached, false, true);
			Params.AddIgnoredActors(Attached);
		}
		const FVector Start(WorldLocation.X, WorldLocation.Y, ReferenceHeight + TraceAbove);
		const FVector End(WorldLocation.X, WorldLocation.Y, ReferenceHeight - TraceBelow);
		FHitResult Hit;
		if (!Target->GetWorld()->LineTraceSingleByChannel(Hit, Start, End, Channel, Params)
			|| Hit.bStartPenetrating)
		{
			return false;
		}
		OutFloor.SetLocation(FVector(WorldLocation.X, WorldLocation.Y, Hit.ImpactPoint.Z));
		return true;
	}
}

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
#if WITH_EDITOR
	RebuildApproachPreview();
#endif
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

bool ATerInteractableActor::TryGetInteractionApproachPlan_Implementation(const ATerCharacter* Interactor,
	const FTerInteractionOption& Option, FTerInteractionApproachPlan& OutPlan) const
{
	OutPlan = FTerInteractionApproachPlan();
	if (!IsValid(Interactor) || Option.Target != this)
	{
		return false;
	}
	if (ApproachMode == ETerInteractionApproachMode::Radius)
	{
		OutPlan.Mode = ETerInteractionApproachMode::Radius;
		OutPlan.Radius = FMath::Max(1.0f, ApproachRadius);
		return true;
	}
	if (ApproachMode != ETerInteractionApproachMode::Points)
	{
		return true;
	}

	const FVector CapsuleOffset(0.0f, 0.0f, Interactor->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const float FeetHeight = Interactor->GetActorLocation().Z - CapsuleOffset.Z;
	float BestDistance = TNumericLimits<float>::Max();
	bool bFound = false;
	for (const FTerInteractionApproachPoint& Point : ApproachPoints)
	{
		FTransform Floor;
		if (!TerInteractableActorPrivate::ProjectApproachFloor(this, Point.ApproachTransform,
			FeetHeight, 30.0f, 30.0f, Interactor->GetCapsuleComponent()->GetCollisionObjectType(), Interactor, Floor))
		{
			continue;
		}
		const FTransform Standing(FRotator(0.0f, Floor.Rotator().Yaw, 0.0f), Floor.GetLocation() + CapsuleOffset);
		const float Distance = FVector::DistSquared2D(Interactor->GetActorLocation(), Standing.GetLocation());
		if (Floor.ContainsNaN() || (Point.bUseArrival && Point.ArrivalTransform.ContainsNaN())
			|| Distance >= BestDistance || !TerInteractionPlacement::IsStandingPlacementClear(Interactor, Standing))
		{
			continue;
		}
		BestDistance = Distance;
		bFound = true;
		OutPlan.Mode = ETerInteractionApproachMode::Points;
		OutPlan.ApproachFloor = Floor;
		OutPlan.bHasArrival = Point.bUseArrival;
		OutPlan.ArrivalFloor = Point.ArrivalTransform * GetActorTransform();
		OutPlan.AcceptanceRadius = FMath::Max(1.0f, PointAcceptanceRadius);
	}
	return bFound;
}

#if WITH_EDITOR
EDataValidationResult ATerInteractableActor::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	if (ApproachMode != ETerInteractionApproachMode::Instant
		&& ApproachMode != ETerInteractionApproachMode::Radius
		&& ApproachMode != ETerInteractionApproachMode::Points)
	{
		Context.AddError(LOCTEXT("InvalidApproachMode", "Select the interaction approach mode again."));
		Result = EDataValidationResult::Invalid;
	}
	if (ApproachMode == ETerInteractionApproachMode::Points && ApproachPoints.IsEmpty())
	{
		Context.AddError(LOCTEXT("EmptyApproachPoints", "Points mode requires at least one approach point."));
		Result = EDataValidationResult::Invalid;
	}
	return Result;
}

void ATerInteractableActor::RebuildApproachPreview()
{
	if (!GetWorld() || GetWorld()->IsGameWorld() || IsTemplate())
	{
		return;
	}

	const FName PreviewTag(TEXT("Ter.Interaction.ApproachPreview"));
	TInlineComponentArray<USceneComponent*> Components(this);
	for (USceneComponent* Component : Components)
	{
		if (Component->ComponentHasTag(PreviewTag))
		{
			Component->DestroyComponent();
		}
	}

	if (ApproachMode == ETerInteractionApproachMode::Radius)
	{
		UDrawSphereComponent* Sphere = NewObject<UDrawSphereComponent>(this, NAME_None, RF_Transient);
		Sphere->bIsEditorOnly = true;
		Sphere->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		Sphere->ComponentTags.Add(PreviewTag);
		Sphere->SetupAttachment(GetRootComponent());
		Sphere->SetAbsolute(false, false, true);
		Sphere->SetSphereRadius(FMath::Max(1.0f, ApproachRadius));
		Sphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Sphere->SetGenerateOverlapEvents(false);
		Sphere->SetHiddenInGame(true);
		Sphere->ShapeColor = FColor::Blue;
		Sphere->RegisterComponent();
		return;
	}
	if (ApproachMode != ETerInteractionApproachMode::Points)
	{
		return;
	}
	for (const FTerInteractionApproachPoint& Point : ApproachPoints)
	{
		FTransform ApproachPreview;
		// No interactor exists during construction. Preview from the actor's origin; runtime uses the player's feet.
		TerInteractableActorPrivate::ProjectApproachFloor(this, Point.ApproachTransform,
			GetActorLocation().Z, 30.0f, 500.0f, ECC_Pawn, nullptr, ApproachPreview);
		const int32 ArrowCount = Point.bUseArrival ? 2 : 1;
		for (int32 Index = 0; Index < ArrowCount; ++Index)
		{
			UArrowComponent* Arrow = NewObject<UArrowComponent>(this, NAME_None, RF_Transient);
			Arrow->bIsEditorOnly = true;
			Arrow->CreationMethod = EComponentCreationMethod::UserConstructionScript;
			Arrow->ComponentTags.Add(PreviewTag);
			Arrow->SetupAttachment(GetRootComponent());
			const FTransform PreviewTransform = Index == 0
				? ApproachPreview : Point.ArrivalTransform * GetActorTransform();
			Arrow->SetWorldTransform(PreviewTransform);
			Arrow->SetArrowColor(Index == 0 ? FLinearColor::Blue : FLinearColor(1.0f, 0.35f, 0.0f));
			Arrow->SetHiddenInGame(true);
			Arrow->RegisterComponent();
		}
	}
}
#endif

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
