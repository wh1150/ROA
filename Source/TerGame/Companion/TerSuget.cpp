// Copyright Epic Games, Inc. All Rights Reserved.

#include "Companion/TerSuget.h"

#include "Companion/TerCompanionInterestComponent.h"
#include "Companion/TerCompanionMovementComponent.h"
#include "Companion/TerCompanionPeekCoverComponent.h"
#include "Companion/TerCompanionTags.h"
#include "Companion/Scan/TerScanComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Character.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Player/TerPlayerController.h"

namespace TerSugetRequestIds
{
	const FName Follow(TEXT("Suget.Follow"));
	const FName Investigate(TEXT("Suget.Investigate"));
	const FName ReturnToOwner(TEXT("Suget.ReturnToOwner"));
	const FName Frightened(TEXT("Suget.Frightened"));
	const FName Startled(TEXT("Suget.Startled"));
	const FName CatchUp(TEXT("Suget.CatchUp"));
}

ATerSuget::ATerSuget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SugetMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SugetMesh"));
	SugetMesh->SetupAttachment(GetVisualRoot());
	SugetMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SugetMesh->SetGenerateOverlapEvents(false);

	// Match BP_EmoRobot02_demo's face parts, attached to the animated body bone.
	SugetEyes = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Eyes"));
	SugetEyes->SetupAttachment(SugetMesh, TEXT("Body"));
	SugetEyes->SetRelativeLocation(FVector(0.0f, 0.0f, 2.0f));
	SugetEyes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SugetEyes->SetGenerateOverlapEvents(false);

	SugetMouth = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mouth"));
	SugetMouth->SetupAttachment(SugetMesh, TEXT("Body"));
	SugetMouth->SetRelativeLocation(FVector(0.0f, 0.0f, 1.0f));
	SugetMouth->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SugetMouth->SetGenerateOverlapEvents(false);
	SugetMouth->SetVisibility(false);

	SugetSpeech = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Speach"));
	SugetSpeech->SetupAttachment(SugetMesh, TEXT("Body"));
	SugetSpeech->SetRelativeLocation(FVector(0.0f, 0.0f, 1.0f));
	SugetSpeech->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SugetSpeech->SetGenerateOverlapEvents(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> EyesAsset(
		TEXT("/Game/EmoRobot02/Meshes/SM_EmoRobot02_Eyes.SM_EmoRobot02_Eyes"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> MouthAsset(
		TEXT("/Game/EmoRobot02/Meshes/SM_EmoRobot02_Mouth.SM_EmoRobot02_Mouth"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SpeechAsset(
		TEXT("/Game/EmoRobot02/Meshes/SM_EmoRobot02_MouthSpeech.SM_EmoRobot02_MouthSpeech"));
	if (EyesAsset.Succeeded())
	{
		SugetEyes->SetStaticMesh(EyesAsset.Object);
	}
	if (MouthAsset.Succeeded())
	{
		SugetMouth->SetStaticMesh(MouthAsset.Object);
	}
	if (SpeechAsset.Succeeded())
	{
		SugetSpeech->SetStaticMesh(SpeechAsset.Object);
	}
	static ConstructorHelpers::FObjectFinder<UTexture2D> DecalsAsset(
		TEXT("/Game/EmoRobot02/Textures/T_EmoRobot02_DecalsMask00.T_EmoRobot02_DecalsMask00"));
	if (DecalsAsset.Succeeded())
	{
		Decals = DecalsAsset.Object;
	}
	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleAnimation(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_Idle.A_EmoRobot02_Idle"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Dance0Animation(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_Dance0.A_EmoRobot02_Dance0"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Dance1Animation(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_Dance1.A_EmoRobot02_Dance1"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> JumpAnimation(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_Jump.A_EmoRobot02_Jump"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> RunAnimation(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_Run.A_EmoRobot02_Run"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> TalkAnimation(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_EmoTalk.A_EmoRobot02_EmoTalk"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> HelloAnimation(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_EmoHello.A_EmoRobot02_EmoHello"));
	auto AddPresentation = [this](ETerSugetPresentationState State, UAnimSequence* Animation,
		int32 Emotion, UAnimSequence* AlternateAnimation = nullptr)
	{
		FTerSugetPresentation& Presentation = StatePresentations.Add(State);
		Presentation.Animation = Animation;
		Presentation.AlternateAnimation = AlternateAnimation;
		Presentation.Emotion = Emotion;
	};
	AddPresentation(ETerSugetPresentationState::Idle, IdleAnimation.Object, 1);
	AddPresentation(ETerSugetPresentationState::ApproachInterest, Dance0Animation.Object, 10);
	AddPresentation(ETerSugetPresentationState::OrbitInterest, Dance0Animation.Object, 10, Dance1Animation.Object);
	StatePresentations.FindChecked(ETerSugetPresentationState::OrbitInterest).ThirdAnimation = HelloAnimation.Object;
	AddPresentation(ETerSugetPresentationState::StartledByLeaderLeaving, JumpAnimation.Object, 5);
	AddPresentation(ETerSugetPresentationState::ReturnFromInterest, RunAnimation.Object, 7);
	AddPresentation(ETerSugetPresentationState::EncounterStart, JumpAnimation.Object, 5);
	AddPresentation(ETerSugetPresentationState::MoveToCover, TalkAnimation.Object, 7);
	AddPresentation(ETerSugetPresentationState::PeekFromCover, nullptr, 9);
	AddPresentation(ETerSugetPresentationState::ReturnFromCombat, Dance0Animation.Object, 10);

	PeekCoverFinder = CreateDefaultSubobject<UTerCompanionPeekCoverComponent>(TEXT("PeekCoverFinder"));
	ScanComponent = CreateDefaultSubobject<UTerScanComponent>(TEXT("ScanComponent"));

	auto AddBehaviorPolicy = [this](const FGameplayTag& BehaviorTag, float Priority, float MinimumActiveTime)
	{
		FTerCompanionBehaviorPolicy& Policy = BehaviorPolicies.AddDefaulted_GetRef();
		Policy.BehaviorTag = BehaviorTag;
		Policy.BasePriority = Priority;
		Policy.MinimumActiveTime = MinimumActiveTime;
		Policy.SwitchThreshold = 5.0f;
		Policy.bInterruptible = true;
	};
	AddBehaviorPolicy(TerCompanionTags::Behavior_Follow, 10.0f, 0.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_Investigate, 50.0f, 1.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_ReturnToOwner, 60.0f, 0.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_CatchUp, 70.0f, 0.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_Startled, 90.0f, 0.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_Frightened, 100.0f, 0.0f);

	IdleDialogueLines = {
		NSLOCTEXT("TerSuget", "IdleLine1", "어... 우리 어디 가는 거였지?"),
		NSLOCTEXT("TerSuget", "IdleLine2", "잠깐만... 너무 빠르잖아."),
		NSLOCTEXT("TerSuget", "IdleLine3", "이 근처엔 아무것도 없겠지...?"),
	};
}

bool ATerSuget::CanScan() const
{
	return GetActiveBehaviorTag() != TerCompanionTags::Behavior_Investigate;
}

void ATerSuget::SetCompanionLeader(AActor* NewLeader)
{
	if (ATerPlayerController* PreviousLeaderController = RegisteredLeaderController.Get())
	{
		PreviousLeaderController->UnregisterActiveSuget(this);
	}
	RegisteredLeaderController.Reset();

	Super::SetCompanionLeader(NewLeader);

	APawn* LeaderPawn = Cast<APawn>(NewLeader);
	ATerPlayerController* NewController = LeaderPawn ? LeaderPawn->GetController<ATerPlayerController>()
		: Cast<ATerPlayerController>(NewLeader);
	if (NewController)
	{
		NewController->RegisterActiveSuget(this);
		RegisteredLeaderController = NewController;
	}
}

void ATerSuget::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyAppearance();
}

void ATerSuget::ApplyAppearance()
{
	UpdateMeshVisibility();
	SugetMouth->SetVisibility(!bMouthSpeaking);
	SugetSpeech->SetVisibility(bMouthSpeaking);

	// Slot zero is the customizable material on each demo component; leave the visor alone.
	UMeshComponent* Meshes[] = { SugetMesh.Get(), SugetEyes.Get(), SugetMouth.Get(), SugetSpeech.Get() };
	for (UMeshComponent* Mesh : Meshes)
	{
		if (Mesh->GetNumMaterials() == 0)
		{
			continue;
		}
		// This reuses the component's existing MID on subsequent updates.
		UMaterialInstanceDynamic* Material = Mesh->CreateDynamicMaterialInstance(0);
		if (!Material)
		{
			continue;
		}
		Material->SetVectorParameterValue(TEXT("Emission Color"), GlowColor);
		Material->SetScalarParameterValue(TEXT("Emission Power"), EmissionPower);
		if (Mesh == SugetMesh.Get())
		{
			Material->SetVectorParameterValue(TEXT("Body Color"), BodyColor);
			Material->SetVectorParameterValue(TEXT("Decals Color"), DecalsColor);
			Material->SetScalarParameterValue(TEXT("Metallic"), Metallic);
			Material->SetScalarParameterValue(TEXT("RoughnessA"), Roughness);
			Material->SetTextureParameterValue(TEXT("Decals"), Decals);
			Material->SetScalarParameterValue(TEXT("Tiling X"), DecalTiling.X);
			Material->SetScalarParameterValue(TEXT("Tiling Y"), DecalTiling.Y);
		}
		else if (Mesh == SugetEyes.Get() || Mesh == SugetMouth.Get())
		{
			// Index 11 is a composed Suget expression, not an extra row in the shared face textures.
			const int32 FaceIndex = EmotionIndex == 11 ? (Mesh == SugetEyes.Get() ? 7 : 2) : EmotionIndex;
			Material->SetScalarParameterValue(TEXT("Emotion index"), FMath::Max(1, FaceIndex) - 1);
			Material->SetScalarParameterValue(TEXT("Face Vertical Offset"),
				Mesh == SugetEyes.Get() && EmotionIndex == 9 ? Emotion9EyeVerticalOffset : 0.0f);
		}
	}
}

void ATerSuget::SetEmotionIndex(int32 NewEmotionIndex)
{
	EmotionIndex = FMath::Max(1, NewEmotionIndex);
	ApplyAppearance();
}

void ATerSuget::SetMouthSpeaking(bool bNewMouthSpeaking)
{
	bMouthSpeaking = bNewMouthSpeaking;
	ApplyAppearance();
}

void ATerSuget::UpdateMeshVisibility()
{
	const bool bHasSkeletalMesh = SugetMesh->GetSkeletalMeshAsset() != nullptr;
	SugetMesh->SetVisibility(bHasSkeletalMesh);
	SugetEyes->SetHiddenInGame(!bHasSkeletalMesh);
	SugetMouth->SetHiddenInGame(!bHasSkeletalMesh);
	SugetSpeech->SetHiddenInGame(!bHasSkeletalMesh);
	PlaceholderMesh->SetVisibility(!bHasSkeletalMesh);
}

void ATerSuget::BeginPlay()
{
	Super::BeginPlay();
	ApplyAppearance();
	DefaultVisualRelativeRotation = GetVisualRoot()->GetRelativeRotation();
	DefaultVisualRelativeLocation = GetVisualRoot()->GetRelativeLocation();

	FTerCompanionBehaviorRequest FollowRequest;
	FollowRequest.RequestId = TerSugetRequestIds::Follow;
	FollowRequest.BehaviorTag = TerCompanionTags::Behavior_Follow;
	SubmitBehaviorRequest(FollowRequest);

	const float DialogueDelay = FMath::FRandRange(IdleDialogueDelayRange.X, IdleDialogueDelayRange.Y);
	NextIdleDialogueAt = GetWorld()->GetTimeSeconds() + DialogueDelay;
	SetPresentationState(ETerSugetPresentationState::Idle);
}

void ATerSuget::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ATerPlayerController* LeaderController = RegisteredLeaderController.Get())
	{
		LeaderController->UnregisterActiveSuget(this);
	}
	RegisteredLeaderController.Reset();

	Super::EndPlay(EndPlayReason);
}

void ATerSuget::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateCurrentBehavior(DeltaSeconds);
	UpdateFollowHover(DeltaSeconds);
	UpdateStatePresentation();
	UpdateIdleDialogue();
}

float ATerSuget::GetReactionDuration(ETerSugetPresentationState State) const
{
	const FTerSugetPresentation* Presentation = StatePresentations.Find(State);
	return FMath::Max(FMath::Max(0.01f, StartledDuration),
		Presentation && Presentation->Animation ? Presentation->Animation->GetPlayLength() : 0.0f);
}

void ATerSuget::SetPresentationState(ETerSugetPresentationState NewState)
{
	if (bPresentationInitialized && PresentationState == NewState)
	{
		return;
	}
	bPresentationInitialized = true;
	PresentationState = NewState;
	bPlayingAlternateAnimation = false;
	bInterestActionStarted = false;
	if (NewState == ETerSugetPresentationState::OrbitInterest)
	{
		InterestAnimationIndex = 0;
	}
	if (const FTerSugetPresentation* Presentation = StatePresentations.Find(NewState))
	{
		SetEmotionIndex(Presentation->Emotion);
	}
	PlayPresentationAnimation();
	OnPresentationStateChanged(NewState);
}

UAnimSequence* ATerSuget::GetInterestAnimation() const
{
	const FTerSugetPresentation* Presentation = StatePresentations.Find(ETerSugetPresentationState::OrbitInterest);
	if (!Presentation)
	{
		return nullptr;
	}
	return InterestAnimationIndex == 2 ? Presentation->ThirdAnimation.Get()
		: InterestAnimationIndex == 1 ? Presentation->AlternateAnimation.Get() : Presentation->Animation.Get();
}

bool ATerSuget::IsGreetingPlayer() const
{
	const UAnimSequence* Animation = GetInterestAnimation();
	return !bEncounterActive && GetActiveBehaviorTag() == TerCompanionTags::Behavior_Investigate &&
		bOrbitingInterest && bInterestActionStarted &&
		Animation && Animation->GetFName() == FName(TEXT("A_EmoRobot02_EmoHello"));
}

void ATerSuget::PlayPresentationAnimation()
{
	const FTerSugetPresentation* Presentation = StatePresentations.Find(PresentationState);
	UAnimSequence* Animation = Presentation
		? (bPlayingAlternateAnimation ? Presentation->AlternateAnimation.Get() : Presentation->Animation.Get())
		: nullptr;
	const bool bInspectingChest = PresentationState == ETerSugetPresentationState::OrbitInterest;
	if (bInspectingChest)
	{
		if (bMovingBetweenInterestPoints)
		{
			return;
		}
		Animation = GetInterestAnimation();
		bInterestActionStarted = true;
		if (Presentation)
		{
			SetEmotionIndex(IsGreetingPlayer() ? 11 : Presentation->Emotion);
		}
	}
	if (!Animation)
	{
		SugetMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		SugetMesh->Stop();
		SugetMesh->SetAnimation(nullptr);
		return;
	}
	const bool bOneShot = PresentationState == ETerSugetPresentationState::StartledByLeaderLeaving ||
		PresentationState == ETerSugetPresentationState::EncounterStart;
	const bool bAlternate = Presentation->Animation && Presentation->AlternateAnimation && !bOneShot;
	SugetMesh->PlayAnimation(Animation, !bOneShot && !bAlternate && !bInspectingChest);
}

void ATerSuget::UpdateStatePresentation()
{
	const FGameplayTag Behavior = GetActiveBehaviorTag();
	ETerSugetPresentationState NewState = ETerSugetPresentationState::Idle;
	if (bEncounterActive)
	{
		const UTerCompanionMovementComponent* Movement = GetCompanionMovement();
		const bool bAtCover = bUsingPeekCover && CoverWaypointIndex == ActiveCover.MoveWaypoints.Num() - 1 &&
			Movement && Movement->IsAtPreciseLocation(HideLocation);
		NewState = GetWorld()->GetTimeSeconds() < EncounterStartReactionUntil
			? ETerSugetPresentationState::EncounterStart
			: bAtCover ? ETerSugetPresentationState::PeekFromCover : ETerSugetPresentationState::MoveToCover;
	}
	else if (Behavior == TerCompanionTags::Behavior_Startled)
	{
		NewState = ETerSugetPresentationState::StartledByLeaderLeaving;
	}
	else if (Behavior == TerCompanionTags::Behavior_Investigate)
	{
		NewState = bOrbitingInterest ? ETerSugetPresentationState::OrbitInterest
			: ETerSugetPresentationState::ApproachInterest;
	}
	else if (bReturningFromCombat)
	{
		NewState = ETerSugetPresentationState::ReturnFromCombat;
	}
	else if (bReturningFromInterest)
	{
		NewState = ETerSugetPresentationState::ReturnFromInterest;
	}
	SetPresentationState(NewState);
	if (PresentationState == ETerSugetPresentationState::OrbitInterest)
	{
		// Arrival starts one stationary performance. Its completion schedules the next move, not another clip here.
		if (!bMovingBetweenInterestPoints && !bInterestActionStarted)
		{
			PlayPresentationAnimation();
		}
		return;
	}
	const FTerSugetPresentation* Presentation = StatePresentations.Find(PresentationState);
	if (Presentation && Presentation->Animation && Presentation->AlternateAnimation &&
		PresentationState != ETerSugetPresentationState::StartledByLeaderLeaving &&
		PresentationState != ETerSugetPresentationState::EncounterStart && !SugetMesh->IsPlaying())
	{
		bPlayingAlternateAnimation = !bPlayingAlternateAnimation;
		PlayPresentationAnimation();
	}
}

void ATerSuget::NoticeInteractable(AActor* Interactable, FVector InterestLocation)
{
	if (!IsValid(Interactable) || bEncounterActive)
	{
		return;
	}

	InterestTarget = Interactable;
	bReturningViaLastSeenLocation = false;
	UpdateLeaderSightMemory();
	CachedInterestLocation = InterestLocation;
	const FVector ToSuget = GetActorLocation() - GetCurrentInterestLocation();
	InterestOrbitAngle = ToSuget.Rotation().Yaw;
	CurrentInterestHeight = FMath::FRandRange(FMath::Min(InterestMinimumHeight, InterestHeight), InterestHeight);
	bOrbitingInterest = false;
	bMovingBetweenInterestPoints = false;
	bInterestActionStarted = false;
	InterestAnimationIndex = 0;
	bDistractionTimerActive = false;
	GetWorldTimerManager().ClearTimer(DistractionTimerHandle);

	FTerCompanionBehaviorRequest InterestRequest;
	InterestRequest.RequestId = TerSugetRequestIds::Investigate;
	InterestRequest.BehaviorTag = TerCompanionTags::Behavior_Investigate;
	InterestRequest.TargetActor = Interactable;
	InterestRequest.TargetLocation = InterestLocation;
	InterestRequest.bUseTargetLocation = true; 
	SubmitBehaviorRequest(InterestRequest);
}

void ATerSuget::NotifyEncounterStarted(AActor* ThreatActor, FVector SuggestedHideLocation, bool bHasSuggestedHideLocation)
{
	RegisterThreat(ThreatActor, SuggestedHideLocation, bHasSuggestedHideLocation);
}

void ATerSuget::NotifyEncounterEnded()
{
	ActiveThreats.Reset();
	if (!bEncounterActive)
	{
		return;
	}

	GetWorldTimerManager().SetTimer(EncounterRecoveryTimerHandle, this, &ThisClass::FinishEncounterRecovery,
		EncounterRecoveryDelay, false);
}

void ATerSuget::RegisterThreat(AActor* ThreatActor, FVector SuggestedHideLocation, bool bHasSuggestedHideLocation)
{
	if (!IsValid(ThreatActor))
	{
		return;
	}

	ActiveThreats.Add(ThreatActor);
	BeginFrightenedResponse(ThreatActor, SuggestedHideLocation, bHasSuggestedHideLocation);
}

void ATerSuget::UnregisterThreat(AActor* ThreatActor)
{
	ActiveThreats.Remove(ThreatActor);
	if (ActiveThreats.IsEmpty())
	{
		NotifyEncounterEnded();
		return;
	}

	if (CurrentThreat == ThreatActor)
	{
		AActor* ClosestThreat = nullptr;
		float ClosestDistanceSquared = BIG_NUMBER;
		for (AActor* ActiveThreat : ActiveThreats)
		{
			if (!IsValid(ActiveThreat))
			{
				continue;
			}

			const float DistanceSquared = FVector::DistSquared(GetActorLocation(), ActiveThreat->GetActorLocation());
			if (DistanceSquared < ClosestDistanceSquared)
			{
				ClosestDistanceSquared = DistanceSquared;
				ClosestThreat = ActiveThreat;
			}
		}

		if (ClosestThreat)
		{
			BeginFrightenedResponse(ClosestThreat, FVector::ZeroVector, false);
		}
	}
}

void ATerSuget::BeginFrightenedResponse(AActor* ThreatActor, const FVector& SuggestedHideLocation,
	bool bHasSuggestedHideLocation)
{
	const bool bStartingEncounter = !bEncounterActive;
	bEncounterActive = true;
	CurrentThreat = ThreatActor;
	GetWorldTimerManager().ClearTimer(EncounterRecoveryTimerHandle);
	if (bStartingEncounter)
	{
		bReturningViaLastSeenLocation = false;
		UpdateLeaderSightMemory();
		bReturningFromInterest = false;
		bReturningFromCombat = false;
		GetWorldTimerManager().ClearTimer(StartledTimerHandle);
		RemoveBehaviorRequest(TerSugetRequestIds::Startled);
		RemoveBehaviorRequest(TerSugetRequestIds::CatchUp);
		RemoveBehaviorRequest(TerSugetRequestIds::Investigate);
		EncounterStartReactionUntil = GetWorld()->GetTimeSeconds() +
			GetReactionDuration(ETerSugetPresentationState::EncounterStart);
		SetPresentationState(ETerSugetPresentationState::EncounterStart);
		OnStartled.Broadcast();
	}

	if (PendingService != ETerCompanionService::None)
	{
		GetWorldTimerManager().ClearTimer(ServiceReactionTimerHandle);
		RemoveBehaviorRequest(TerSugetRequestIds::ReturnToOwner);
		OnServiceResponse.Broadcast(PendingService, ETerCompanionServiceResponse::BlockedByCombat);
		PendingService = ETerCompanionService::None;
	}

	if (bStartingEncounter || bHasSuggestedHideLocation)
	{
		SelectFrightenedDestination(ThreatActor, SuggestedHideLocation, bHasSuggestedHideLocation);
	}
	else
	{
		// A new monster prompts validation, not an unconditional replacement of the current cover.
		NextCoverReevaluationAt = 0.0;
	}

	FTerCompanionBehaviorRequest FrightenedRequest;
	FrightenedRequest.RequestId = TerSugetRequestIds::Frightened;
	FrightenedRequest.BehaviorTag = TerCompanionTags::Behavior_Frightened;
	FrightenedRequest.TargetLocation = HideLocation;
	FrightenedRequest.bUseTargetLocation = true;
	SubmitBehaviorRequest(FrightenedRequest);
}

ETerCompanionServiceResponse ATerSuget::RequestService(ETerCompanionService Service)
{
	if (Service == ETerCompanionService::None || !IsValid(GetCompanionLeader()))
	{
		return ETerCompanionServiceResponse::Unavailable;
	}

	if (bEncounterActive)
	{
		OnServiceResponse.Broadcast(Service, ETerCompanionServiceResponse::BlockedByCombat);
		return ETerCompanionServiceResponse::BlockedByCombat;
	}

	if (FVector::DistSquared(GetActorLocation(), GetCompanionLeader()->GetActorLocation()) <= FMath::Square(ServiceUseDistance))
	{
		OnServiceResponse.Broadcast(Service, ETerCompanionServiceResponse::AvailableNow);
		return ETerCompanionServiceResponse::AvailableNow;
	}

	PendingService = Service;
	GetWorldTimerManager().SetTimer(ServiceReactionTimerHandle, this, &ThisClass::BeginServiceReturn,
		ServiceReactionDelay, false);

	const ETerCompanionServiceResponse Response =
		GetActiveBehaviorTag() == TerCompanionTags::Behavior_Investigate
		? ETerCompanionServiceResponse::Delayed
		: ETerCompanionServiceResponse::Returning;
	OnServiceResponse.Broadcast(Service, Response);
	return Response;
}

void ATerSuget::HandleActiveBehaviorChanged(const FTerCompanionBehaviorRequest& PreviousRequest,
	const FTerCompanionBehaviorRequest& NewRequest)
{
	Super::HandleActiveBehaviorChanged(PreviousRequest, NewRequest);
	if (NewRequest.BehaviorTag != TerCompanionTags::Behavior_Follow &&
		NewRequest.BehaviorTag != TerCompanionTags::Behavior_CatchUp)
	{
		FollowArrivalPhase = EFollowArrivalPhase::None;
	}

	if (NewRequest.BehaviorTag != TerCompanionTags::Behavior_Investigate)
	{
		bDistractionTimerActive = false;
		GetWorldTimerManager().ClearTimer(DistractionTimerHandle);
	}
}

void ATerSuget::HandleInterestSourceDetected(AActor* InterestActor, const FVector& InterestLocation)
{
	NoticeInteractable(InterestActor, InterestLocation);
}

void ATerSuget::UpdateCurrentBehavior(float DeltaSeconds)
{
	if (PeekCoverFinder)
	{
		PeekCoverFinder->SetDebugEnabled(bShowCoverDebug);
		PeekCoverFinder->SetPeekLeanAngle(SidePeekLeanAngle);
		PeekCoverFinder->SetArrivalTolerance(CoverArrivalRadius);
	}
	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	AActor* Leader = GetCompanionLeader();
	if (!Movement || !IsValid(Leader))
	{
		FollowArrivalPhase = EFollowArrivalPhase::None;
		return;
	}

	const FGameplayTag ActiveBehavior = GetActiveBehaviorTag();
	const bool bAtPeekCover = ActiveBehavior == TerCompanionTags::Behavior_Frightened && bUsingPeekCover &&
		CoverWaypointIndex == ActiveCover.MoveWaypoints.Num() - 1 && Movement->IsAtPreciseLocation(HideLocation);
	if (ActiveBehavior == TerCompanionTags::Behavior_Investigate || bAtPeekCover || bReturningViaLastSeenLocation)
	{
		LeaderSightCheckElapsed += DeltaSeconds;
		if (LeaderSightCheckElapsed >= 0.2f)
		{
			LeaderSightCheckElapsed = 0.0f;
			UpdateLeaderSightMemory();
		}
	}
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bShowCoverDebug && bEncounterActive && PeekCoverFinder)
	{
		DrawDebugSphere(GetWorld(), Leader->GetActorLocation(),
			PeekCoverFinder->SearchRadius, 32, FColor::Blue, false, 0.0f, 0, 2.0f);
	}
#endif
	if (ActiveBehavior == TerCompanionTags::Behavior_Frightened)
	{
		if (GetWorld()->GetTimeSeconds() < EncounterStartReactionUntil)
		{
			Movement->ClearMoveGoal();
			Movement->StopMovementImmediately();
			UpdateCoverPresentation(DeltaSeconds, false);
			return;
		}
		Movement->MaxSpeed = FrightenedSpeed;
		UpdateFrightenedCover();
		if (bUsingPeekCover && ActiveCover.MoveWaypoints.IsValidIndex(CoverWaypointIndex))
		{
			if (CoverWaypointIndex < ActiveCover.MoveWaypoints.Num() - 1 &&
				Movement->IsAtPreciseLocation(ActiveCover.MoveWaypoints[CoverWaypointIndex]))
			{
				++CoverWaypointIndex;
			}
			Movement->SetPreciseMoveGoal(ActiveCover.MoveWaypoints[CoverWaypointIndex], CoverArrivalRadius);
		}
		else
		{
			Movement->SetMoveGoal(HideLocation);
		}
	}
	else if (ActiveBehavior == TerCompanionTags::Behavior_Investigate)
	{
		UpdateInvestigateBehavior();
	}
	else if (ActiveBehavior == TerCompanionTags::Behavior_Startled)
	{
		Movement->ClearMoveGoal();
		Movement->StopMovementImmediately();
	}
	else if (ActiveBehavior == TerCompanionTags::Behavior_ReturnToOwner)
	{
		Movement->MaxSpeed = CatchUpSpeed;
		Movement->SetMoveGoal(GetReturnLocation());

		if ((!bReturningViaLastSeenLocation || bLeaderVisible) &&
			FVector::DistSquared(GetActorLocation(), Leader->GetActorLocation()) <= FMath::Square(ServiceUseDistance))
		{
			const ETerCompanionService CompletedService = PendingService;
			PendingService = ETerCompanionService::None;
			bReturningViaLastSeenLocation = false;
			RemoveBehaviorRequest(TerSugetRequestIds::ReturnToOwner);
			if (CompletedService != ETerCompanionService::None)
			{
				OnServiceResponse.Broadcast(CompletedService, ETerCompanionServiceResponse::AvailableNow);
			}
		}
	}
	else
	{
		const float DistanceToLeader = FVector::Dist(GetActorLocation(), Leader->GetActorLocation());
		const bool bCatchingUp = ActiveBehavior == TerCompanionTags::Behavior_CatchUp || DistanceToLeader > CatchUpDistance;
		Movement->MaxSpeed = bCatchingUp ? CatchUpSpeed : FollowSpeed;
		const FVector ReturnLocation = GetReturnLocation();
		if (bReturningViaLastSeenLocation)
		{
			FollowArrivalPhase = EFollowArrivalPhase::None;
			Movement->SetMoveGoal(ReturnLocation);
		}
		else
		{
			UpdateFollowArrival(DeltaSeconds, ReturnLocation);
		}

		if ((!bReturningViaLastSeenLocation || bLeaderVisible) && ActiveBehavior == TerCompanionTags::Behavior_CatchUp &&
			DistanceToLeader <= ResumeFollowDistance)
		{
			RemoveBehaviorRequest(TerSugetRequestIds::CatchUp);
			bReturningFromInterest = false;
			bReturningFromCombat = false;
			bReturningViaLastSeenLocation = false;
		}
	}
	UpdateCoverPresentation(DeltaSeconds, ActiveBehavior == TerCompanionTags::Behavior_Frightened);
}

void ATerSuget::UpdateLeaderSightMemory()
{
	AActor* Leader = GetCompanionLeader();
	bLeaderVisible = false;
	if (!IsValid(Leader) || !GetWorld())
	{
		return;
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SugetLeaderSightMemory), false, this);
	QueryParams.AddIgnoredActor(Leader);
	FHitResult Hit;
	bLeaderVisible = !GetWorld()->LineTraceSingleByChannel(
		Hit, GetActorLocation(), Leader->GetActorLocation(), ECC_Visibility, QueryParams);
	if (bLeaderVisible)
	{
		LastSeenLeaderLocation = Leader->GetActorLocation();
		// Return above the remembered player position rather than descending into their feet.
		LastSeenFlightHeightOffset = GetActorLocation().Z - LastSeenLeaderLocation.Z;
		bHasLastSeenLeaderLocation = true;
	}
}

void ATerSuget::BeginLastSeenReturn()
{
	UpdateLeaderSightMemory();
	LeaderSightCheckElapsed = 0.0f;
	bReturningViaLastSeenLocation = bHasLastSeenLeaderLocation;
}

FVector ATerSuget::GetReturnLocation()
{
	if (bReturningViaLastSeenLocation)
	{
		const FVector RememberedGoal = LastSeenLeaderLocation + FVector(0.0f, 0.0f, LastSeenFlightHeightOffset);
		// A visible moving player keeps updating this goal until the normal return completion distance.
		if (bLeaderVisible || !GetCompanionMovement()->IsAtLocation(RememberedGoal, GetCompanionMovement()->ArrivalRadius))
		{
			return RememberedGoal;
		}
		bReturningViaLastSeenLocation = false;
	}
	return GetFollowLocation();
}

void ATerSuget::UpdateInvestigateBehavior()
{
	if (!IsValid(InterestTarget))
	{
		RemoveBehaviorRequest(TerSugetRequestIds::Investigate);
		return;
	}

	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	if (bOrbitingInterest && !bMovingBetweenInterestPoints)
	{
		Movement->ClearMoveGoal();
		Movement->StopMovementImmediately();
		if (bInterestActionStarted && !SugetMesh->IsPlaying())
		{
			bMovingBetweenInterestPoints = true;
			InterestOrbitAngle = FMath::Fmod(InterestOrbitAngle + FMath::Clamp(InterestOrbitStepAngle, 1.0f, 90.0f), 360.0f);
			CurrentInterestHeight = FMath::FRandRange(FMath::Min(InterestMinimumHeight, InterestHeight), InterestHeight);
			// Keep dancing/greeting throughout the hop; the next clip starts only after arrival.
			if (UAnimSequence* Animation = GetInterestAnimation())
			{
				SugetMesh->PlayAnimation(Animation, true);
			}
		}
	}

	if (!bOrbitingInterest || bMovingBetweenInterestPoints)
	{
		Movement->MaxSpeed = bOrbitingInterest ? InterestRepositionSpeed : InvestigateSpeed;
		const FVector OrbitOffset = FVector(InterestOrbitRadius, 0.0f, CurrentInterestHeight)
			.RotateAngleAxis(InterestOrbitAngle, FVector::UpVector);
		if (bMovingBetweenInterestPoints)
		{
			Movement->SetBurstMoveGoal(GetCurrentInterestLocation() + OrbitOffset);
		}
		else
		{
			Movement->SetMoveGoal(GetCurrentInterestLocation() + OrbitOffset);
		}
		if (Movement->IsAtMoveGoal())
		{
			if (bMovingBetweenInterestPoints)
			{
				const FTerSugetPresentation* Presentation = StatePresentations.Find(ETerSugetPresentationState::OrbitInterest);
				// Keep the configured order, skipping optional empty second/third slots.
				InterestAnimationIndex = (InterestAnimationIndex + 1) % 3;
				if (InterestAnimationIndex == 1 && (!Presentation || !Presentation->AlternateAnimation))
				{
					InterestAnimationIndex = 2;
				}
				if (InterestAnimationIndex == 2 && (!Presentation || !Presentation->ThirdAnimation))
				{
					InterestAnimationIndex = 0;
				}
			}
			bOrbitingInterest = true;
			bMovingBetweenInterestPoints = false;
			bInterestActionStarted = false;
			Movement->ClearMoveGoal();
			Movement->StopMovementImmediately();
		}
	}

	if (IsValid(GetCompanionLeader()) &&
		FVector::DistSquared(GetActorLocation(), GetCompanionLeader()->GetActorLocation()) > FMath::Square(InterestAbandonDistance))
	{
		StartDelayedInterestBreak();
	}
	else if (bDistractionTimerActive)
	{
		bDistractionTimerActive = false;
		GetWorldTimerManager().ClearTimer(DistractionTimerHandle);
	}
}

void ATerSuget::UpdateIdleDialogue()
{
	if (!GetWorld() || GetWorld()->GetTimeSeconds() < NextIdleDialogueAt)
	{
		return;
	}

	if (GetActiveBehaviorTag() == TerCompanionTags::Behavior_Follow && IdleDialogueLines.Num() > 0 &&
		IsValid(GetCompanionLeader()) &&
		FVector::DistSquared(GetActorLocation(), GetCompanionLeader()->GetActorLocation()) <= FMath::Square(CatchUpDistance))
	{
		OnIdleDialogueRequested.Broadcast(IdleDialogueLines[FMath::RandRange(0, IdleDialogueLines.Num() - 1)]);
	}

	NextIdleDialogueAt = GetWorld()->GetTimeSeconds() +
		FMath::FRandRange(IdleDialogueDelayRange.X, IdleDialogueDelayRange.Y);
}

void ATerSuget::StartDelayedInterestBreak()
{
	if (bDistractionTimerActive)
	{
		return;
	}

	bDistractionTimerActive = true;
	const float Delay = FMath::FRandRange(DistractionDelayRange.X, DistractionDelayRange.Y);
	GetWorldTimerManager().SetTimer(DistractionTimerHandle, this, &ThisClass::RealizeLeaderIsGone, Delay, false);
}

void ATerSuget::RealizeLeaderIsGone()
{
	bDistractionTimerActive = false;
	if (bEncounterActive || GetActiveBehaviorTag() != TerCompanionTags::Behavior_Investigate ||
		!IsValid(GetCompanionLeader()) ||
		FVector::DistSquared(GetActorLocation(), GetCompanionLeader()->GetActorLocation()) <= FMath::Square(InterestAbandonDistance))
	{
		return;
	}

	RemoveBehaviorRequest(TerSugetRequestIds::Investigate);

	FTerCompanionBehaviorRequest StartledRequest;
	StartledRequest.RequestId = TerSugetRequestIds::Startled;
	StartledRequest.BehaviorTag = TerCompanionTags::Behavior_Startled;
	SubmitBehaviorRequest(StartledRequest);
	SetPresentationState(ETerSugetPresentationState::StartledByLeaderLeaving);
	OnStartled.Broadcast();
	GetWorldTimerManager().SetTimer(StartledTimerHandle, this, &ThisClass::FinishStartledReaction,
		GetReactionDuration(ETerSugetPresentationState::StartledByLeaderLeaving), false);
}

void ATerSuget::FinishStartledReaction()
{
	RemoveBehaviorRequest(TerSugetRequestIds::Startled);
	if (bEncounterActive)
	{
		return;
	}
	bReturningFromInterest = true;
	BeginLastSeenReturn();

	FTerCompanionBehaviorRequest CatchUpRequest;
	CatchUpRequest.RequestId = TerSugetRequestIds::CatchUp;
	CatchUpRequest.BehaviorTag = TerCompanionTags::Behavior_CatchUp;
	SubmitBehaviorRequest(CatchUpRequest);
}

void ATerSuget::BeginServiceReturn()
{
	if (PendingService == ETerCompanionService::None)
	{
		return;
	}

	if (bEncounterActive)
	{
		OnServiceResponse.Broadcast(PendingService, ETerCompanionServiceResponse::BlockedByCombat);
		PendingService = ETerCompanionService::None;
		return;
	}

	if (GetActiveBehaviorTag() == TerCompanionTags::Behavior_Investigate)
	{
		BeginLastSeenReturn();
	}
	FTerCompanionBehaviorRequest ReturnRequest;
	ReturnRequest.RequestId = TerSugetRequestIds::ReturnToOwner;
	ReturnRequest.BehaviorTag = TerCompanionTags::Behavior_ReturnToOwner;
	ReturnRequest.TargetActor = GetCompanionLeader();
	SubmitBehaviorRequest(ReturnRequest);
}

void ATerSuget::FinishEncounterRecovery()
{
	if (!ActiveThreats.IsEmpty())
	{
		return;
	}

	bEncounterActive = false;
	CurrentThreat = nullptr;
	bUsingPeekCover = false;
	CoverPeekSide = 0.0f;
	ActiveCover = FTerCompanionPeekCoverResult();
	CoverWaypointIndex = 0;
	CoverInvalidSince = -1.0;
	CoverValidationStatus = TEXT("NO COMBAT");
	RemoveBehaviorRequest(TerSugetRequestIds::Frightened);
	bReturningFromCombat = true;
	bReturningFromInterest = false;
	BeginLastSeenReturn();
	FTerCompanionBehaviorRequest CatchUpRequest;
	CatchUpRequest.RequestId = TerSugetRequestIds::CatchUp;
	CatchUpRequest.BehaviorTag = TerCompanionTags::Behavior_CatchUp;
	SubmitBehaviorRequest(CatchUpRequest);
}

void ATerSuget::SelectFrightenedDestination(AActor* ThreatActor, const FVector& SuggestedHideLocation,
	bool bHasSuggestedHideLocation)
{
	bUsingPeekCover = false;
	CoverPeekSide = 0.0f;
	ActiveCover = FTerCompanionPeekCoverResult();
	CoverWaypointIndex = 0;
	CoverInvalidSince = -1.0;
	NextCoverReevaluationAt = GetWorld() ? GetWorld()->GetTimeSeconds() + FMath::Max(0.05f, CoverReevaluationInterval) : 0.0;

	if (bHasSuggestedHideLocation)
	{
		HideLocation = SuggestedHideLocation;
		CoverValidationStatus = TEXT("EXPLICIT DESTINATION");
		return;
	}

	FTerCompanionPeekCoverResult CoverResult;
	if (PeekCoverFinder)
	{
		PeekCoverFinder->SetDebugEnabled(bShowCoverDebug);
		PeekCoverFinder->SetPeekLeanAngle(SidePeekLeanAngle);
		PeekCoverFinder->SetArrivalTolerance(CoverArrivalRadius);
	}
	if (PeekCoverFinder && PeekCoverFinder->FindBestPeekCover(GetCompanionLeader(), GetActiveThreatActors(), CoverResult))
	{
		ActiveCover = CoverResult;
		HideLocation = CoverResult.HideLocation;
		bUsingPeekCover = true;
		CoverValidationStatus = TEXT("MOVING TO COVER");
		CoverPeekSide = CoverResult.PeekDirection == ETerCompanionPeekDirection::Left ? -1.0f
			: CoverResult.PeekDirection == ETerCompanionPeekDirection::Right ? 1.0f : 0.0f;
		return;
	}

	const FVector ThreatLocation = IsValid(ThreatActor) ? ThreatActor->GetActorLocation() : GetActorLocation();
	FVector AwayDirection = GetActorLocation() - ThreatLocation;
	AwayDirection.Z = 0.0f;
	if (!AwayDirection.Normalize())
	{
		AwayDirection = -GetActorForwardVector();
		AwayDirection.Z = 0.0f;
		AwayDirection.Normalize();
	}

	const float CurrentThreatDistance = FVector::Dist2D(GetActorLocation(), ThreatLocation);
	const float MaximumFleeDistance = FMath::Max(FallbackFleeDistance, MaximumFallbackFleeDistance);
	const float TargetThreatDistance = FMath::Clamp(CurrentThreatDistance, FallbackFleeDistance,
		MaximumFleeDistance);
	HideLocation = ThreatLocation + AwayDirection * TargetThreatDistance;
	HideLocation.Z = GetActorLocation().Z;
	CoverValidationStatus = TEXT("NO COVER -> FLEE");
}

TArray<AActor*> ATerSuget::GetActiveThreatActors() const
{
	TArray<AActor*> Threats;
	for (AActor* Threat : ActiveThreats)
	{
		if (IsValid(Threat))
		{
			Threats.Add(Threat);
		}
	}
	return Threats;
}

void ATerSuget::UpdateFrightenedCover()
{
	if (!PeekCoverFinder || ActiveThreats.IsEmpty())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (bUsingPeekCover && (!IsValid(ActiveCover.CoverActor) || !IsValid(ActiveCover.CoverComponent)))
	{
		SelectFrightenedDestination(CurrentThreat, FVector::ZeroVector, false);
		return;
	}
	if (Now < NextCoverReevaluationAt)
	{
		return;
	}
	NextCoverReevaluationAt = Now + FMath::Max(0.05f, CoverReevaluationInterval);
	if (!bUsingPeekCover)
	{
		SelectFrightenedDestination(CurrentThreat, FVector::ZeroVector, false);
		return;
	}

	const UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	const bool bAtCover = CoverWaypointIndex == ActiveCover.MoveWaypoints.Num() - 1 &&
		Movement && Movement->IsAtPreciseLocation(HideLocation);
	bool bValid = PeekCoverFinder->IsCoverValid(ActiveCover, GetCompanionLeader(), GetActiveThreatActors(),
		bAtCover, CoverValidationStatus);
	if (bValid && !bAtCover && ActiveCover.MoveWaypoints.IsValidIndex(CoverWaypointIndex) &&
		!PeekCoverFinder->IsMoveSegmentClear(GetActorLocation(), ActiveCover.MoveWaypoints[CoverWaypointIndex]))
	{
		bValid = false;
		CoverValidationStatus = TEXT("MOVE ROUTE BLOCKED");
	}
	if (bValid)
	{
		CoverInvalidSince = -1.0;
		return;
	}
	if (CoverInvalidSince < 0.0)
	{
		CoverInvalidSince = Now;
	}
	if (Now - CoverInvalidSince >= CoverInvalidGracePeriod)
	{
		SelectFrightenedDestination(CurrentThreat, FVector::ZeroVector, false);
	}
}

void ATerSuget::UpdateCoverPresentation(float DeltaSeconds, bool bShouldPeek)
{
	USceneComponent* CompanionVisualRoot = GetVisualRoot();
	if (!CompanionVisualRoot)
	{
		return;
	}

	FRotator TargetRotation = DefaultVisualRelativeRotation;
	float RotationInterpSpeed = PeekRotationInterpSpeed;
	const UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	const bool bAtCover = bShouldPeek && bUsingPeekCover && CoverWaypointIndex == ActiveCover.MoveWaypoints.Num() - 1 &&
		Movement && Movement->IsAtPreciseLocation(HideLocation);
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bShowCoverDebug && bEncounterActive)
	{
		float CollisionRadius = 0.0f;
		float CollisionHalfHeight = 0.0f;
		GetSimpleCollisionCylinder(CollisionRadius, CollisionHalfHeight);
		DrawDebugSphere(GetWorld(), GetActorLocation(), CollisionRadius, 16, FColor::White, false, 0.0f);
		DrawDebugLine(GetWorld(), GetActorLocation(), HideLocation, FColor::Green, false, 0.0f);
		if (GEngine)
		{
			const FString Status = FString::Printf(
				TEXT("[Suget State] %s | %s | cover=%s waypoint=%d/%d atCover=%d | toHide=%.0f grace=%.1f/%.1f"),
				*GetActiveBehaviorTag().ToString(), *CoverValidationStatus, *GetNameSafe(ActiveCover.CoverActor),
				CoverWaypointIndex + 1, ActiveCover.MoveWaypoints.Num(), bAtCover,
				FVector::Dist(GetActorLocation(), HideLocation),
				CoverInvalidSince < 0.0 ? 0.0 : GetWorld()->GetTimeSeconds() - CoverInvalidSince, CoverInvalidGracePeriod);
			GEngine->AddOnScreenDebugMessage(reinterpret_cast<uint64>(this), 0.1f, FColor::Yellow, Status, false);
		}
	}
	else if (GEngine)
	{
		GEngine->RemoveOnScreenDebugMessage(reinterpret_cast<uint64>(this));
	}
#endif
	AActor* StartledLookTarget = nullptr;
	if (bEncounterActive && GetWorld()->GetTimeSeconds() < EncounterStartReactionUntil)
	{
		// CurrentThreat can be the last registered monster, so choose the nearest active one for the reaction.
		float ClosestDistanceSquared = BIG_NUMBER;
		for (AActor* Threat : ActiveThreats)
		{
			if (!IsValid(Threat))
			{
				continue;
			}
			const float DistanceSquared = FVector::DistSquared(GetActorLocation(), Threat->GetActorLocation());
			if (DistanceSquared < ClosestDistanceSquared)
			{
				ClosestDistanceSquared = DistanceSquared;
				StartledLookTarget = Threat;
			}
		}
	}
	else if (!bEncounterActive && GetActiveBehaviorTag() == TerCompanionTags::Behavior_Startled)
	{
		StartledLookTarget = GetCompanionLeader();
	}
	if (IsValid(StartledLookTarget))
	{
		const FRotator LocalLookRotation = GetActorTransform()
			.InverseTransformVectorNoScale(StartledLookTarget->GetActorLocation() - GetActorLocation()).Rotation();
		TargetRotation.Yaw += LocalLookRotation.Yaw;
		TargetRotation.Pitch += LocalLookRotation.Pitch;
	}
	else if (bAtCover && IsValid(GetCompanionLeader()))
	{
		const float PlayerYaw = (GetCompanionLeader()->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
		TargetRotation.Yaw = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, PlayerYaw);
		TargetRotation.Roll += CoverPeekSide * SidePeekLeanAngle;
	}
	else if (bShouldPeek && !bAtCover && Movement && Movement->HasMoveGoal() &&
		GetWorld()->GetTimeSeconds() >= EncounterStartReactionUntil)
	{
		// Match the active movement goal, including corners on the way to cover.
		const FVector MoveLookLocation = bUsingPeekCover && ActiveCover.MoveWaypoints.IsValidIndex(CoverWaypointIndex)
			? ActiveCover.MoveWaypoints[CoverWaypointIndex] : HideLocation;
		const FRotator LocalLookRotation = GetActorTransform()
			.InverseTransformVectorNoScale(MoveLookLocation - GetActorLocation()).Rotation();
		TargetRotation.Yaw += LocalLookRotation.Yaw;
		TargetRotation.Pitch += LocalLookRotation.Pitch;
	}
	else if (!bShouldPeek && GetActiveBehaviorTag() == TerCompanionTags::Behavior_Investigate && IsValid(InterestTarget))
	{
		const FVector LookLocation = IsGreetingPlayer() && IsValid(GetCompanionLeader())
			? GetCompanionLeader()->GetActorLocation() : GetCurrentInterestLocation();
		const FRotator LocalLookRotation = GetActorTransform()
			.InverseTransformVectorNoScale(LookLocation - GetActorLocation()).Rotation();
		TargetRotation.Yaw += LocalLookRotation.Yaw;
		TargetRotation.Pitch += LocalLookRotation.Pitch;
	}
	else if (!bShouldPeek && IsValid(GetCompanionLeader()))
	{
		const FGameplayTag Behavior = GetActiveBehaviorTag();
		if (Behavior == TerCompanionTags::Behavior_Follow || Behavior == TerCompanionTags::Behavior_CatchUp ||
			Behavior == TerCompanionTags::Behavior_ReturnToOwner)
		{
			// Nearby following should share the player's heading, not look at them on every small correction.
			const bool bNearPlayer = FVector::DistSquared2D(GetActorLocation(), GetCompanionLeader()->GetActorLocation()) <=
				FMath::Square(ShareLeaderFacingDistance);
			if (bNearPlayer)
			{
				RotationInterpSpeed = FollowFacingInterpSpeed;
			}
			const float FacingYaw = bNearPlayer ? GetLeaderFacingRotation().Yaw
				: (GetCompanionLeader()->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
			TargetRotation.Yaw += FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, FacingYaw);
		}
	}

	const FQuat SmoothedRotation = FMath::QInterpTo(CompanionVisualRoot->GetRelativeRotation().Quaternion(),
		TargetRotation.Quaternion(), DeltaSeconds, RotationInterpSpeed);
	CompanionVisualRoot->SetRelativeRotation(SmoothedRotation);
}

FRotator ATerSuget::GetLeaderFacingRotation() const
{
	const AActor* Leader = GetCompanionLeader();
	if (!IsValid(Leader))
	{
		return FRotator::ZeroRotator;
	}

	if (const ACharacter* Character = Cast<ACharacter>(Leader))
	{
		const USkeletalMeshComponent* Mesh = Character->GetMesh();
		if (Mesh && Mesh->GetSkinnedAsset() && Mesh->GetNumBones() > 0)
		{
			// GASP can rotate the capsule toward the controller while retaining a different animated heading.
			// Remove the root's reference-pose orientation and the mesh's model-axis correction.
			const FQuat ReferenceRoot = Mesh->GetSkinnedAsset()->GetRefSkeleton().GetRefBonePose()[0].GetRotation();
			const FQuat FacingRotation = Mesh->GetSocketQuaternion(Mesh->GetBoneName(0)) *
				ReferenceRoot.Inverse() * Mesh->GetRelativeRotation().Quaternion().Inverse();
			const FVector Forward = FacingRotation.RotateVector(FVector::ForwardVector).GetSafeNormal2D();
			if (!Forward.IsNearlyZero())
			{
				return FRotator(0.0f, Forward.Rotation().Yaw, 0.0f);
			}
		}
	}
	return FRotator(0.0f, Leader->GetActorRotation().Yaw, 0.0f);
}

FVector ATerSuget::GetFollowLocation() const
{
	const AActor* Leader = GetCompanionLeader();
	return IsValid(Leader) ? Leader->GetActorLocation() + GetLeaderFacingRotation().RotateVector(FollowOffset)
		: GetActorLocation();
}

bool ATerSuget::IsInsideFollowHoldArea() const
{
	const AActor* Leader = GetCompanionLeader();
	if (!IsValid(Leader))
	{
		return false;
	}

	const FVector LocalPosition = GetLeaderFacingRotation().UnrotateVector(GetActorLocation() - Leader->GetActorLocation());
	const FVector AreaOffset = LocalPosition - FVector(FollowOffset.X, 0.0f, FollowOffset.Z);
	return LocalPosition.X < 0.0f &&
		FMath::Abs(AreaOffset.X) <= FMath::Max(0.0f, FollowHoldHalfExtent.X) &&
		FMath::Abs(AreaOffset.Y) <= FMath::Max(0.0f, FollowHoldHalfExtent.Y) &&
		FMath::Abs(AreaOffset.Z) <= FMath::Max(0.0f, FollowHoldHalfExtent.Z);
}

void ATerSuget::UpdateFollowArrival(float DeltaSeconds, const FVector& FollowLocation)
{
	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	const FVector ToGoal = FollowLocation - GetActorLocation();
	// A moving/turning player cancels the old arrival performance and resumes normal pursuit.
	if (FollowArrivalPhase != EFollowArrivalPhase::None &&
		FVector::DistSquared(FollowLocation, FollowArrivalAnchor) > FMath::Square(100.0f))
	{
		FollowArrivalPhase = EFollowArrivalPhase::None;
		Movement->SetSoftMoveGoal(FollowLocation, FollowBrakingDistance);
		return;
	}

	if (FollowArrivalPhase == EFollowArrivalPhase::None)
	{
		// Keep the original waiting area, but never cut off a moving arrival at its boundary.
		if (IsInsideFollowHoldArea() && Movement->Velocity.SizeSquared() <= FMath::Square(5.0f))
		{
			Movement->ClearMoveGoal();
			Movement->StopMovementImmediately();
			return;
		}
		if (ToGoal.SizeSquared() <= FMath::Square(FollowBrakingDistance) &&
			Movement->Velocity.SizeSquared() > FMath::Square(5.0f) &&
			FVector::DotProduct(Movement->Velocity, ToGoal) > 0.0f)
		{
			FollowArrivalAnchor = FollowLocation;
			FollowOvershootGoal = FollowLocation + Movement->Velocity.GetSafeNormal() * FollowOvershootDistance;
			FollowArrivalElapsed = 0.0f;
			FollowArrivalPhase = EFollowArrivalPhase::Passing;
		}
		else
		{
			Movement->SetSoftMoveGoal(FollowLocation, FollowBrakingDistance);
			return;
		}
	}

	if (FollowArrivalPhase == EFollowArrivalPhase::Passing)
	{
		FollowArrivalElapsed += DeltaSeconds;
		// Do not keep pushing into a wall if collision prevents reaching the overshoot point.
		if (Movement->IsAtLocation(FollowOvershootGoal, 2.0f) || FollowArrivalElapsed >= 3.0f)
		{
			FollowArrivalPhase = EFollowArrivalPhase::Returning;
		}
		else
		{
			Movement->SetSoftMoveGoal(FollowOvershootGoal, FollowBrakingDistance);
			return;
		}
	}

	Movement->MaxSpeed = FMath::Min(Movement->MaxSpeed, 60.0f);
	Movement->SetSoftMoveGoal(FollowLocation, 60.0f, 60.0f);
	if (Movement->IsAtLocation(FollowLocation, 1.0f))
	{
		FollowArrivalPhase = EFollowArrivalPhase::None;
		Movement->ClearMoveGoal();
		Movement->StopMovementImmediately();
	}
}

void ATerSuget::UpdateFollowHover(float DeltaSeconds)
{
	const FGameplayTag Behavior = GetActiveBehaviorTag();
	const bool bFollowing = Behavior == TerCompanionTags::Behavior_Follow ||
		Behavior == TerCompanionTags::Behavior_CatchUp || Behavior == TerCompanionTags::Behavior_ReturnToOwner;
	// Keep interest performances and precise cover positioning unchanged.
	FollowHoverWeight = bFollowing ? FMath::FInterpTo(FollowHoverWeight, 1.0f, DeltaSeconds, 8.0f) : 0.0f;
	const float Phase = GetWorld()->GetTimeSeconds() * (2.0f * PI / 3.2f);
	const FVector Offset = FollowHoverAmplitude * FVector(
		FMath::Sin(Phase * 0.73f), FMath::Sin(Phase * 1.13f), FMath::Sin(Phase));
	const FVector WorldOffset = GetLeaderFacingRotation().RotateVector(Offset) * FollowHoverWeight;
	// Compensate actor scale so the configured amplitude is always measured in centimetres.
	GetVisualRoot()->SetRelativeLocation(DefaultVisualRelativeLocation + GetActorTransform().InverseTransformVector(WorldOffset));
}

FVector ATerSuget::GetCurrentInterestLocation() const
{
	if (IsValid(InterestTarget))
	{
		if (const UTerCompanionInterestComponent* InterestComponent =
			InterestTarget->FindComponentByClass<UTerCompanionInterestComponent>())
		{
			return InterestComponent->GetCompanionInterestLocation();
		}
	}

	return IsValid(InterestTarget) ? InterestTarget->GetActorLocation() : CachedInterestLocation;
}
