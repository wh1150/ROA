#include "Interaction/TerInteractableActor.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Suget/Scan/TerScannableComponent.h"
#include "Interaction/Action/TerInteractionAction.h"
#include "Interaction/Action/TerInteractionAction_Rest.h"
#include "Interaction/TerInteractionPlacement.h"
#include "Character/TerCharacter.h"
#include "Physics/TerPhysics.h"
#include "Engine/World.h"

#if !UE_BUILD_SHIPPING
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"

namespace TerInteractableActorPrivate
{
	void DrawRejectedPoint(const UWorld* World, const FVector& Location, int32 PointIndex, const TCHAR* Reason)
	{
		DrawDebugSphere(World, Location, 8.0f, 8, FColor::Red, false, 2.0f);
		DrawDebugString(World, Location + FVector(0.0f, 0.0f, 15.0f),
			FString::Printf(TEXT("Point[%d] %s"), PointIndex, Reason), nullptr, FColor::Red, 2.0f);
	}
}
#endif

#if WITH_EDITOR
#include "Components/ArrowComponent.h"
#include "Components/DrawSphereComponent.h"
#include "Misc/DataValidation.h"
#include "PropertyPairsMap.h"
#endif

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
#if WITH_EDITOR
	RebuildApproachPreview();
#endif
}

void ATerInteractableActor::BeginPlay()
{
	Super::BeginPlay();
	SyncScannableInfo();

	for (UTerInteractionAction* Action : Actions)
	{
		if (IsValid(Action))
		{
			Action->OnTargetBeginPlay(this);
		}
	}
}

void ATerInteractableActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (UTerInteractionAction* Action : Actions)
	{
		if (IsValid(Action))
		{
			Action->OnTargetEndPlay();
		}
	}

	Super::EndPlay(EndPlayReason);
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

	OutPlan.Speeds = ApproachSpeeds;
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
	TArray<AActor*> IgnoredFurniture;
	UTerInteractionAction_Rest::GetRestCollisionActors(const_cast<ATerInteractableActor*>(this), IgnoredFurniture);
	const bool bRest = Actions.ContainsByPredicate([](const UTerInteractionAction* Action)
	{
		return IsValid(Action) && Action->IsA<UTerInteractionAction_Rest>();
	});
#if !UE_BUILD_SHIPPING
	static const IConsoleVariable* DebugDraw = IConsoleManager::Get().FindConsoleVariable(TEXT("ter.Interaction.DebugDraw"));
	const bool bDrawRejected = !bRest && Interactor->IsPlayerControlled() && Interactor->IsLocallyControlled()
		&& DebugDraw && DebugDraw->GetInt() != 0;
#endif
	float BestDistance = TNumericLimits<float>::Max();
	bool bFound = false;
	for (int32 PointIndex = 0; PointIndex < ApproachPoints.Num(); ++PointIndex)
	{
		const FTerInteractionApproachPoint& Point = ApproachPoints[PointIndex];
		FTransform Floor;
		if (!TerInteractionPlacement::ProjectApproachFloor(this, Point.ApproachTransform,
			bRest ? GetActorLocation().Z : FeetHeight, 30.0f, bRest ? 500.0f : 30.0f,
			Interactor->GetCapsuleComponent()->GetCollisionObjectType(), Interactor, Floor, IgnoredFurniture))
		{
#if !UE_BUILD_SHIPPING
			if (bDrawRejected)
			{
				FVector Location = GetActorLocation();
				const TCHAR* Reason = TEXT("[InvalidTransform] nonfinite approach transform");
				if (!Point.ApproachTransform.ContainsNaN())
				{
					FVector LocalLocation = Point.ApproachTransform.GetLocation();
					LocalLocation.Z = 0.0f;
					Location = GetActorTransform().TransformPosition(LocalLocation);
					Location.Z = FeetHeight;
					Reason = TEXT("[ApproachFloorMissing] no blocking floor within feet +/-30cm, or trace starts penetrating");
				}
				TerInteractableActorPrivate::DrawRejectedPoint(GetWorld(), Location, PointIndex, Reason);
			}
#endif
			continue;
		}
		const FTransform Standing(FRotator(0.0f, Floor.Rotator().Yaw, 0.0f), Floor.GetLocation() + CapsuleOffset);
		const float Distance = FVector::DistSquared2D(Interactor->GetActorLocation(), Standing.GetLocation());
		if (Floor.ContainsNaN() || (Point.bUseArrival && Point.ArrivalTransform.ContainsNaN()))
		{
#if !UE_BUILD_SHIPPING
			if (bDrawRejected)
			{
				TerInteractableActorPrivate::DrawRejectedPoint(GetWorld(), GetActorLocation(), PointIndex,
					TEXT("[InvalidTransform] nonfinite floor or arrival transform"));
			}
#endif
			continue;
		}
		if (Distance >= BestDistance)
		{
#if !UE_BUILD_SHIPPING
			if (bDrawRejected)
			{
				TerInteractableActorPrivate::DrawRejectedPoint(GetWorld(), Floor.GetLocation(), PointIndex,
					TEXT("[NotCloser] skipped before standing check: an earlier valid point is closer or tied"));
			}
#endif
			continue;
		}

		bool bStandingClear;
#if !UE_BUILD_SHIPPING
		if (bDrawRejected)
		{
			FString FailureReason;
			bStandingClear = TerInteractionPlacement::IsStandingPlacementClear(Interactor, Standing, &FailureReason, IgnoredFurniture);
			if (!bStandingClear)
			{
				TerInteractableActorPrivate::DrawRejectedPoint(GetWorld(), Floor.GetLocation(), PointIndex, *FailureReason);
			}
		}
		else
#endif
		{
			bStandingClear = TerInteractionPlacement::IsStandingPlacementClear(Interactor, Standing, nullptr, IgnoredFurniture);
		}
		if (!bStandingClear)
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
void ATerInteractableActor::GetActorDescProperties(FPropertyPairsMap& PropertyPairsMap) const
{
	PropertyPairsMap.AddProperty(TEXT("Ter.RestCatalog.Kind"), TEXT("Other"));
	// Super collects component properties; a progress component can replace Other with Rest.
	Super::GetActorDescProperties(PropertyPairsMap);
}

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
	const bool bRest = Actions.ContainsByPredicate([](const UTerInteractionAction* Action)
	{
		return IsValid(Action) && Action->IsA<UTerInteractionAction_Rest>();
	});
	if (bRest && ApproachMode != ETerInteractionApproachMode::Points)
	{
		Context.AddError(LOCTEXT("RestRequiresPoints", "Rest actions require Points approach mode."));
		Result = EDataValidationResult::Invalid;
	}
	if (bRest && ApproachPoints.ContainsByPredicate([](const FTerInteractionApproachPoint& Point)
	{
		return !Point.bUseArrival;
	}))
	{
		Context.AddError(LOCTEXT("RestRequiresArrival", "Every Rest approach point requires an arrival transform."));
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
	TArray<AActor*> IgnoredFurniture;
	UTerInteractionAction_Rest::GetRestCollisionActors(this, IgnoredFurniture);
	for (const FTerInteractionApproachPoint& Point : ApproachPoints)
	{
		FTransform ApproachPreview;
		// Rest uses this same origin-based range; ordinary Points use the player's feet at runtime.
		TerInteractionPlacement::ProjectApproachFloor(this, Point.ApproachTransform,
			GetActorLocation().Z, 30.0f, 500.0f, TerObjectType::Player, nullptr, ApproachPreview, IgnoredFurniture);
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
	if (!ITerInteractable::Execute_CanInteract(this, Interactor) || Option.Target != this
		|| !Actions.Contains(Action) || !IsValid(Action) || !Action->CanExecute(Interactor, this))
	{
		return false;
	}

	return Action->Execute(Interactor, this);
}

void ATerInteractableActor::SyncScannableInfo()
{
	CachedIdentity.Reset();
	StableIds.Reset();
	if (ScannableComponent) ScannableComponent->SetScannableInfo(DisplayNameText, DescriptionText);
}

#undef LOCTEXT_NAMESPACE
