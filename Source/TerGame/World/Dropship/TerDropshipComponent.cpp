#include "World/Dropship/TerDropshipComponent.h"

#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dialogue/TerDialogueActionResult.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "World/Event/TerEventDropshipPayload.h"
#include "World/Event/TerEventHostComponent.h"
#include "World/Event/TerEventTags.h"
#include "GameFramework/Pawn.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "TerLogChannels.h"
#include "World/Dropship/TerDropshipAnimInstance.h"

namespace TerDropshipPrivate
{
	const FName SetBoostSizeName(TEXT("SetBoostSize"));
	const FName NewSizeName(TEXT("NewSize"));
	const TCHAR* FrontSocketPrefix = TEXT("Boost_Front");

	struct FFrontBooster
	{
		FName Socket;
		FName Bone;
	};
	const FFrontBooster FrontBoosters[] = {
		{TEXT("Boost_Front_L"), TEXT("def_booster_L")},
		{TEXT("Boost_Front_R"), TEXT("def_booster_R")},
	};

	float SmoothStep01(float Alpha)
	{
		Alpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
		return Alpha * Alpha * (3.0f - 2.0f * Alpha);
	}

	FTransform BlendTransforms(const FTransform& From, const FTransform& To, float Alpha)
	{
		return FTransform(
			FQuat::Slerp(From.GetRotation(), To.GetRotation(), Alpha),
			FMath::Lerp(From.GetLocation(), To.GetLocation(), Alpha),
			From.GetScale3D());
	}
}

UTerDropshipComponent::UTerDropshipComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UTerDropshipComponent::BeginPlay()
{
	Super::BeginPlay();
	AActor* Owner = GetOwner();
	Mesh = Owner ? Owner->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	if (!IsValid(Mesh))
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: the owner has no skeletal mesh."), *GetPathName());
		SetComponentTickEnabled(false);
		return;
	}
	if (Mesh->GetAnimClass() != UTerDropshipAnimInstance::StaticClass())
	{
		Mesh->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		Mesh->SetAnimInstanceClass(UTerDropshipAnimInstance::StaticClass());
	}

	// Preload sequences and cargo so the dialogue trigger never stalls on first use.
	TArray<FSoftObjectPath> Paths;
	if (!ArriveSequence.IsNull()) { Paths.Add(ArriveSequence.ToSoftObjectPath()); }
	if (!DepartSequence.IsNull()) { Paths.Add(DepartSequence.ToSoftObjectPath()); }
	for (const FTerDropshipCargo& Entry : Cargo)
	{
		if (!Entry.EnemyClass.IsNull()) { Paths.AddUnique(Entry.EnemyClass.ToSoftObjectPath()); }
	}
	if (Paths.Num() > 0)
	{
		PreloadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate());
	}

	GatherRearFlames();
	SpawnFrontFlames();
	PreviousLocation = Mesh->GetComponentLocation();
	bHasMotionSample = true;
	BoosterAngle = BoosterHoverAngle;
	SetDropshipHidden(bHiddenUntilDelivery);
	RegisterDialogueRoute();
}

void UTerDropshipComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterDialogueRoute();
	ClearSequence();
	for (AActor* Flame : FrontFlames)
	{
		if (IsValid(Flame))
		{
			Flame->Destroy();
		}
	}
	FrontFlames.Reset();
	FrontFlameTargets.Reset();
	RearFlameTargets.Reset();
	if (PreloadHandle.IsValid())
	{
		PreloadHandle->CancelHandle();
		PreloadHandle.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

bool UTerDropshipComponent::StartDelivery()
{
	AActor* Owner = GetOwner();
	if (!IsValid(Mesh) || !IsValid(Owner) || !Owner->HasAuthority()
		|| (State != ETerDropshipState::Idle && State != ETerDropshipState::Finished))
	{
		return false;
	}
	PendingCargo.Reset();
	for (const FTerDropshipCargo& Entry : Cargo)
	{
		for (int32 Index = 0; Index < Entry.Count; ++Index)
		{
			if (!Entry.EnemyClass.IsNull())
			{
				PendingCargo.Add(Entry.EnemyClass);
			}
		}
	}
	DroppedEnemies.Reset();
	DropIndex = 0;
	DoorAngle = 0.0f;
	bStayedAtDrop = false;
	BobTime = 0.0f;
	SetDropshipHidden(false);
	BeginArrive();
	return true;
}

void UTerDropshipComponent::CancelDelivery()
{
	if (bCancelling)
	{
		return;
	}
	bCancelling = true;
	const bool bWasRunning = State != ETerDropshipState::Idle && State != ETerDropshipState::Finished;
	ClearSequence();
	PendingCargo.Reset();
	DoorAngle = 0.0f;
	bFlyingByPoints = false;
	SetState(ETerDropshipState::Idle);
	SetDropshipHidden(bHiddenUntilDelivery);
	if (bWasRunning)
	{
		// Cancelled from gameplay before the cargo dropped: the dialogue waiting on it fails.
		CompleteDialogueAction(false, FText::FromString(TEXT("The dropship delivery was cancelled before its cargo dropped.")));
		OnDeliveryEndedNative.Broadcast(this);
	}
	bCancelling = false;
}

void UTerDropshipComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsValid(Mesh) || DeltaTime <= UE_SMALL_NUMBER)
	{
		return;
	}
	UpdateDelivery(DeltaTime);
	UpdateMotion(DeltaTime);
	UpdateBoosterAndFlames(DeltaTime);
}

void UTerDropshipComponent::SetState(ETerDropshipState NewState)
{
	State = NewState;
	StateTime = 0.0f;
}

void UTerDropshipComponent::UpdateMotion(float DeltaTime)
{
	const FVector Location = Mesh->GetComponentLocation();
	const FVector Displacement = Location - PreviousLocation;
	PreviousLocation = Location;
	// A sequence cut or a teleport restarts the estimate instead of producing a huge spike.
	if (!bHasMotionSample || Displacement.SizeSquared() > FMath::Square(20000.0f * DeltaTime + 500.0f))
	{
		bHasMotionSample = true;
		SmoothedVelocity = PreviousVelocity = SmoothedAcceleration = FVector::ZeroVector;
		return;
	}
	const float Blend = 1.0f - FMath::Exp(-DeltaTime / 0.1f);
	SmoothedVelocity = FMath::Lerp(SmoothedVelocity, Displacement / DeltaTime, Blend);
	const FVector Acceleration = (SmoothedVelocity - PreviousVelocity) / DeltaTime;
	PreviousVelocity = SmoothedVelocity;
	SmoothedAcceleration = FMath::Lerp(SmoothedAcceleration, Acceleration, Blend);

	const FVector Nose = Mesh->GetComponentTransform().TransformVectorNoScale(FVector::YAxisVector).GetSafeNormal();
	ForwardSpeed = FVector::DotProduct(SmoothedVelocity, Nose);
	ForwardAcceleration = FVector::DotProduct(SmoothedAcceleration, Nose);
}

void UTerDropshipComponent::UpdateBoosterAndFlames(float DeltaTime)
{
	// Front boosters: forward -> exhaust back, hover -> straight down, reverse -> exhaust forward.
	float TargetAngle = BoosterHoverAngle;
	const float Speed = FMath::Abs(ForwardSpeed);
	if (Speed > HoverSpeed)
	{
		const float Alpha = FMath::Clamp((Speed - HoverSpeed) / FMath::Max(FullTiltSpeed - HoverSpeed, 1.0f), 0.0f, 1.0f);
		TargetAngle = FMath::Lerp(BoosterHoverAngle, ForwardSpeed > 0.0f ? BoosterForwardAngle : BoosterBackwardAngle, Alpha);
	}
	BoosterAngle = FMath::FInterpTo(BoosterAngle, TargetAngle, DeltaTime, BoosterTurnSpeed);

	// Rear flames: grow while accelerating forward, shrink while braking or reversing.
	float TargetSize = RearFlameCruiseSize;
	const float AccelAlpha = FMath::Clamp(ForwardAcceleration / FullFlameAcceleration, -1.0f, 1.0f);
	if (ForwardSpeed < -HoverSpeed)
	{
		TargetSize = RearFlameMinSize;
	}
	else if (AccelAlpha > 0.05f)
	{
		TargetSize = FMath::Lerp(RearFlameCruiseSize, RearFlameMaxSize, AccelAlpha);
	}
	else if (AccelAlpha < -0.05f)
	{
		TargetSize = FMath::Lerp(RearFlameCruiseSize, RearFlameMinSize, -AccelAlpha);
	}
	const float FlameBlend = FlameResponseTime > UE_SMALL_NUMBER ? 1.0f - FMath::Exp(-DeltaTime / FlameResponseTime) : 1.0f;
	RearFlameSize = FMath::Lerp(RearFlameSize, TargetSize, FlameBlend);
	if (FMath::Abs(RearFlameSize - AppliedRearFlameSize) > 0.01f)
	{
		AppliedRearFlameSize = RearFlameSize;
		for (const FFlameTarget& Target : RearFlameTargets)
		{
			ApplyFlameSize(Target, RearFlameSize);
		}
	}

	if (UTerDropshipAnimInstance* Anim = Cast<UTerDropshipAnimInstance>(Mesh->GetAnimInstance()))
	{
		Anim->BoosterAngle = BoosterAngle;
		Anim->DoorAngle = DoorAngle;
	}
}

void UTerDropshipComponent::UpdateDelivery(float DeltaTime)
{
	using namespace TerDropshipPrivate;
	AActor* Owner = GetOwner();
	StateTime += DeltaTime;
	const bool bBobbing = State == ETerDropshipState::Hovering || State == ETerDropshipState::DoorOpening
		|| State == ETerDropshipState::Dropping || State == ETerDropshipState::AfterDrop
		|| State == ETerDropshipState::DoorClosing || (State == ETerDropshipState::Finished && bStayedAtDrop);
	if (bBobbing && HoverBobAmplitude > 0.0f && HoverBobPeriod > UE_SMALL_NUMBER)
	{
		BobTime += DeltaTime;
		const float Offset = HoverBobAmplitude * FMath::Sin(UE_TWO_PI * BobTime / HoverBobPeriod);
		Owner->SetActorLocation(HoverBase.GetLocation() + FVector(0.0, 0.0, Offset));
	}

	switch (State)
	{
	case ETerDropshipState::Arriving:
		if (bFlyingByPoints)
		{
			const float Alpha = FMath::Clamp(StateTime / ArriveDuration, 0.0f, 1.0f);
			const float Eased = 1.0f - FMath::Pow(1.0f - Alpha, ArriveEaseExponent);
			Owner->SetActorTransform(BlendTransforms(FlightFrom, FlightTo, Eased));
			if (Alpha >= 1.0f)
			{
				bFlyingByPoints = false;
				HoverBase = Owner->GetActorTransform();
				SetState(ETerDropshipState::Hovering);
				OnArrived.Broadcast();
			}
		}
		else if (bSequenceFinished)
		{
			ClearSequence();
			Owner->SetActorTransform(SequenceFinalTransform);
			HoverBase = SequenceFinalTransform;
			SetState(ETerDropshipState::Hovering);
			OnArrived.Broadcast();
		}
		break;

	case ETerDropshipState::Hovering:
		if (StateTime >= HoverBeforeDoor)
		{
			SetState(ETerDropshipState::DoorOpening);
		}
		break;

	case ETerDropshipState::DoorOpening:
		DoorAngle = DoorOpenAngle * SmoothStep01(StateTime / DoorOpenTime);
		if (StateTime >= DoorOpenTime)
		{
			DoorAngle = DoorOpenAngle;
			DropTimer = 0.0f;
			SetState(ETerDropshipState::Dropping);
		}
		break;

	case ETerDropshipState::Dropping:
		DropTimer -= DeltaTime;
		if (PendingCargo.Num() > 0)
		{
			if (DropTimer <= 0.0f)
			{
				SpawnNextCargo();
				DropTimer = DropInterval;
			}
		}
		else
		{
			SetState(ETerDropshipState::AfterDrop);
			CompleteDialogueAction(true, FText());
			OnCargoDropped.Broadcast();
			OnCargoDroppedNative.Broadcast(this);
		}
		break;

	case ETerDropshipState::AfterDrop:
		if (StateTime >= DepartDelayAfterDrop)
		{
			SetState(ETerDropshipState::DoorClosing);
		}
		break;

	case ETerDropshipState::DoorClosing:
		DoorAngle = DoorOpenAngle * (1.0f - SmoothStep01(StateTime / DoorCloseTime));
		if (StateTime >= DoorCloseTime)
		{
			DoorAngle = 0.0f;
			BeginDepart();
		}
		break;

	case ETerDropshipState::Departing:
		if (bFlyingByPoints)
		{
			const float Alpha = FMath::Clamp(StateTime / DepartDuration, 0.0f, 1.0f);
			Owner->SetActorTransform(BlendTransforms(FlightFrom, FlightTo, FMath::Pow(Alpha, DepartEaseExponent)));
			if (Alpha >= 1.0f)
			{
				bFlyingByPoints = false;
				FinishDelivery();
			}
		}
		else if (bSequenceFinished)
		{
			ClearSequence();
			Owner->SetActorTransform(SequenceFinalTransform);
			FinishDelivery();
		}
		break;

	default:
		break;
	}
}

void UTerDropshipComponent::BeginArrive()
{
	AActor* Owner = GetOwner();
	SetState(ETerDropshipState::Arriving);
	bSequenceFinished = false;
	bFlyingByPoints = false;
	if (!ArriveSequence.IsNull())
	{
		ULevelSequence* Sequence = ArriveSequence.Get();
		if (!Sequence)
		{
			UE_LOG(LogTer, Warning, TEXT("Dropship %s: arrive sequence was not preloaded; loading synchronously."), *GetPathName());
			Sequence = ArriveSequence.LoadSynchronous();
		}
		if (PlaySequence(Sequence, true))
		{
			return;
		}
	}
	bool bHasStart = false;
	bool bHasDrop = false;
	const FTransform Start = GetPointTransform(StartPoint, TEXT("Start"), bHasStart);
	const FTransform Drop = GetPointTransform(DropPoint, TEXT("Drop"), bHasDrop);
	if (bHasStart != bHasDrop)
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: both Start and Drop points are needed to fly; delivering in place."), *GetPathName());
	}
	if (bHasStart && bHasDrop)
	{
		FlightFrom = Start;
		FlightTo = Drop;
		bFlyingByPoints = true;
		Owner->SetActorTransform(FlightFrom);
		bHasMotionSample = false;
		return;
	}
	// Nothing to fly: deliver from where the dropship already is.
	HoverBase = Owner->GetActorTransform();
	SetState(ETerDropshipState::Hovering);
	OnArrived.Broadcast();
}

void UTerDropshipComponent::BeginDepart()
{
	AActor* Owner = GetOwner();
	SetState(ETerDropshipState::Departing);
	bSequenceFinished = false;
	bFlyingByPoints = false;
	Owner->SetActorLocation(HoverBase.GetLocation());
	if (!DepartSequence.IsNull())
	{
		ULevelSequence* Sequence = DepartSequence.Get();
		if (!Sequence)
		{
			UE_LOG(LogTer, Warning, TEXT("Dropship %s: depart sequence was not preloaded; loading synchronously."), *GetPathName());
			Sequence = DepartSequence.LoadSynchronous();
		}
		if (PlaySequence(Sequence, false))
		{
			return;
		}
	}
	bool bHasExit = false;
	const FTransform Exit = GetPointTransform(ExitPoint, TEXT("Exit"), bHasExit);
	if (bHasExit)
	{
		FlightFrom = Owner->GetActorTransform();
		FlightTo = Exit;
		bFlyingByPoints = true;
		return;
	}
	bStayedAtDrop = true;
	FinishDelivery();
}

bool UTerDropshipComponent::PlaySequence(ULevelSequence* Sequence, bool bArrive)
{
	if (!Sequence)
	{
		return false;
	}
	ClearSequence();
	FMovieSceneSequencePlaybackSettings Settings;
	ALevelSequenceActor* OutActor = nullptr;
	ULevelSequencePlayer* Player = ULevelSequencePlayer::CreateLevelSequencePlayer(this, Sequence, Settings, OutActor);
	if (!Player || !OutActor)
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: could not create a player for %s."), *GetPathName(), *Sequence->GetPathName());
		return false;
	}
	SequenceActor = OutActor;
	if (!SequenceBindingTag.IsNone())
	{
		OutActor->SetBindingByTag(SequenceBindingTag, {GetOwner()});
	}
	bSequenceIsArrive = bArrive;
	bSequenceFinished = false;
	Player->OnFinished.AddDynamic(this, &ThisClass::HandleSequenceFinished);
	bHasMotionSample = false;
	Player->Play();
	return true;
}

void UTerDropshipComponent::HandleSequenceFinished()
{
	// Keep the last evaluated transform; stopping the player may restore the pre-play state.
	if (const AActor* Owner = GetOwner())
	{
		SequenceFinalTransform = Owner->GetActorTransform();
	}
	bSequenceFinished = true;
}

void UTerDropshipComponent::ClearSequence()
{
	ALevelSequenceActor* Actor = SequenceActor;
	SequenceActor = nullptr;
	if (!IsValid(Actor))
	{
		return;
	}
	if (ULevelSequencePlayer* Player = Actor->GetSequencePlayer())
	{
		Player->OnFinished.RemoveDynamic(this, &ThisClass::HandleSequenceFinished);
		Player->Stop();
	}
	Actor->Destroy();
}

void UTerDropshipComponent::SpawnNextCargo()
{
	const TSoftClassPtr<APawn> SoftClass = PendingCargo[0];
	PendingCargo.RemoveAt(0);
	UClass* EnemyClass = SoftClass.Get();
	if (!EnemyClass)
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: cargo %s was not preloaded; loading synchronously."), *GetPathName(), *SoftClass.ToString());
		EnemyClass = SoftClass.LoadSynchronous();
	}
	if (!EnemyClass)
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: cargo class %s is missing."), *GetPathName(), *SoftClass.ToString());
		return;
	}
	// Consecutive enemies use different points at the door; a point is reused only after the earlier enemy has fallen away.
	const int32 Index = DropIndex++;
	FVector Offset;
	if (DropOffsets.Num() > 0)
	{
		Offset = DropOffsets[Index % DropOffsets.Num()];
	}
	else
	{
		// Five lanes across the door: center, both sides, then in between.
		static constexpr double LaneFactors[] = { 0.0, -1.0, 1.0, -0.5, 0.5 };
		Offset = DropOffset + FVector(LaneFactors[Index % UE_ARRAY_COUNT(LaneFactors)] * DropSpacing, 0.0, 0.0);
	}
	Offset += FVector(FMath::FRandRange(-DropSpread, DropSpread), FMath::FRandRange(-DropSpread, DropSpread), 0.0);

	const FTransform MeshTransform = Mesh->GetComponentTransform();
	const FVector Location = MeshTransform.TransformPosition(Offset);
	const FVector Nose = MeshTransform.TransformVectorNoScale(FVector::YAxisVector);
	const FRotator Rotation(0.0, Nose.Rotation().Yaw, 0.0);

	FActorSpawnParameters Params;
	// Nudge out of anything already there (including an earlier enemy) instead of overlapping it.
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	APawn* Enemy = GetWorld()->SpawnActor<APawn>(EnemyClass, Location, Rotation, Params);
	if (!IsValid(Enemy))
	{
		return;
	}
	if (!Enemy->GetController())
	{
		Enemy->SpawnDefaultController();
	}
	DroppedEnemies.Add(Enemy);
}

void UTerDropshipComponent::FinishDelivery()
{
	SetState(ETerDropshipState::Finished);
	if (bHideAfterDeparture && !bStayedAtDrop)
	{
		SetDropshipHidden(true);
	}
	OnDeliveryFinished.Broadcast();
	OnDeliveryEndedNative.Broadcast(this);
}

FTransform UTerDropshipComponent::GetPointTransform(const AActor* Point, const TCHAR* Label, bool& bOutValid) const
{
	bOutValid = IsValid(Point) && !Point->IsActorBeingDestroyed();
	if (!bOutValid)
	{
		if (Point)
		{
			UE_LOG(LogTer, Warning, TEXT("Dropship %s: %s point is set but no longer valid."), *GetPathName(), Label);
		}
		return FTransform::Identity;
	}
	return FTransform(Point->GetActorQuat(), Point->GetActorLocation(), GetOwner()->GetActorScale3D());
}

void UTerDropshipComponent::GatherRearFlames()
{
	using namespace TerDropshipPrivate;
	RearFlameTargets.Reset();
	TArray<UChildActorComponent*> Children;
	GetOwner()->GetComponents<UChildActorComponent>(Children);
	for (UChildActorComponent* Child : Children)
	{
		AActor* Flame = Child ? Child->GetChildActor() : nullptr;
		if (!IsValid(Flame) || Child->GetAttachSocketName().ToString().StartsWith(FrontSocketPrefix))
		{
			continue;
		}
		if (UFunction* Function = Flame->FindFunction(SetBoostSizeName))
		{
			RearFlameTargets.Add({Flame, Function});
		}
	}
}

void UTerDropshipComponent::SpawnFrontFlames()
{
	using namespace TerDropshipPrivate;
	// Flames already placed on the front sockets (child actors named or attached Boost_Front_*) are moved onto the
	// booster bones, keeping their authored world transform, so they turn with the boosters.
	TArray<UChildActorComponent*> Children;
	GetOwner()->GetComponents<UChildActorComponent>(Children);
	for (UChildActorComponent* Child : Children)
	{
		if (!Child)
		{
			continue;
		}
		const FString Socket = Child->GetAttachSocketName().ToString();
		const FString Name = Child->GetName();
		const bool bFront = Socket.StartsWith(FrontSocketPrefix) || Name.StartsWith(FrontSocketPrefix);
		if (!bFront)
		{
			continue;
		}
		const bool bLeft = Socket.EndsWith(TEXT("_L")) || (!Socket.EndsWith(TEXT("_R")) && Name.EndsWith(TEXT("_L")));
		const FName Bone = bLeft ? FrontBoosters[0].Bone : FrontBoosters[1].Bone;
		if (Mesh->GetBoneIndex(Bone) != INDEX_NONE)
		{
			Child->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform, Bone);
		}
	}
	if (!FrontFlameClass)
	{
		return;
	}
	for (const FFrontBooster& Booster : FrontBoosters)
	{
		if (!Mesh->DoesSocketExist(Booster.Socket) || Mesh->GetBoneIndex(Booster.Bone) == INDEX_NONE)
		{
			continue;
		}
		// The mesh is still in its rest pose here, so the socket offset from the booster bone is the authored one.
		const FTransform Socket = Mesh->GetSocketTransform(Booster.Socket);
		const FTransform Desired(Socket.GetRotation() * FrontFlameRotation.Quaternion(), Socket.GetLocation(),
			Mesh->GetComponentScale() * FrontFlameScale);
		FActorSpawnParameters Params;
		Params.Owner = GetOwner();
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Flame = GetWorld()->SpawnActor<AActor>(FrontFlameClass, Desired, Params);
		if (!IsValid(Flame))
		{
			continue;
		}
		Flame->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform, Booster.Bone);
		FrontFlames.Add(Flame);
		if (UFunction* Function = Flame->FindFunction(SetBoostSizeName))
		{
			const FFlameTarget Target{Flame, Function};
			FrontFlameTargets.Add(Target);
			ApplyFlameSize(Target, FrontFlameSize);
		}
	}
}

void UTerDropshipComponent::ApplyFlameSize(const FFlameTarget& Target, float Size) const
{
	AActor* Flame = Target.Actor.Get();
	if (!IsValid(Flame) || !Target.Function)
	{
		return;
	}
	uint8* Params = static_cast<uint8*>(FMemory_Alloca(FMath::Max<int32>(Target.Function->ParmsSize, 1)));
	FMemory::Memzero(Params, Target.Function->ParmsSize);
	const FProperty* Property = Target.Function->FindPropertyByName(TerDropshipPrivate::NewSizeName);
	if (const FDoubleProperty* DoubleProperty = CastField<FDoubleProperty>(Property))
	{
		DoubleProperty->SetPropertyValue_InContainer(Params, Size);
	}
	else if (const FFloatProperty* FloatProperty = CastField<FFloatProperty>(Property))
	{
		FloatProperty->SetPropertyValue_InContainer(Params, Size);
	}
	else
	{
		return;
	}
	Flame->ProcessEvent(Target.Function, Params);
}

void UTerDropshipComponent::SetDropshipHidden(bool bHidden)
{
	AActor* Owner = GetOwner();
	TArray<AActor*> Attached;
	Owner->GetAttachedActors(Attached, true, true);
	Owner->SetActorHiddenInGame(bHidden);
	Owner->SetActorEnableCollision(!bHidden);
	for (AActor* Actor : Attached)
	{
		if (IsValid(Actor))
		{
			Actor->SetActorHiddenInGame(bHidden);
		}
	}
	// Nothing moves while hidden and idle; tick resumes with the next delivery.
	SetComponentTickEnabled(!bHidden);
	bHasMotionSample = false;
}

// ---- Dialogue route ----------------------------------------------------------
// The host's event receiver stays receive-only. This dropship subscribes to the DropshipDelivery channel
// on the message router and is the registered completion owner for that Action on its host.

void UTerDropshipComponent::RegisterDialogueRoute()
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (bDialogueRegistered || !IsValid(Owner) || !Owner->HasAuthority() || !World
		|| (World->WorldType != EWorldType::Game && World->WorldType != EWorldType::PIE))
	{
		return;
	}
	UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(World->GetGameInstance());
	UTerDialoguePlaybackSubsystem* Playback = World->GetSubsystem<UTerDialoguePlaybackSubsystem>();
	if (!IsValid(Messages) || !IsValid(Playback))
	{
		return;
	}

	UTerEventHostComponent* Host = nullptr;
	for (const TSoftObjectPtr<AActor>& HostActor : EventHosts)
	{
		const AActor* HostOwner = HostActor.Get();
		Host = IsValid(HostOwner) ? UTerEventHostComponent::FindHostComponent(HostOwner) : nullptr;
		if (IsValid(Host))
		{
			break;
		}
	}
	if (!IsValid(Host) && EventHosts.IsEmpty())
	{
		// One-time scan for a host that binds this dropship in any role.
		for (TActorIterator<AActor> It(World); It && !IsValid(Host); ++It)
		{
			UTerEventHostComponent* Candidate = UTerEventHostComponent::FindHostComponent(*It);
			if (!IsValid(Candidate))
			{
				continue;
			}
			for (const TPair<FName, FTerEventRoleBinding>& Pair : Candidate->GetRoleBindings())
			{
				if (Pair.Value.Actors.Contains(Owner))
				{
					Host = Candidate;
					break;
				}
			}
		}
	}
	if (!IsValid(Host))
	{
		// The host may stream in later; retry for a while before giving up.
		if (++DialogueRouteAttempts <= 30)
		{
			World->GetTimerManager().SetTimer(DialogueRouteRetry, this, &ThisClass::RegisterDialogueRoute, 1.0f, false);
		}
		return;
	}

	FGameplayTagContainer Actions;
	Actions.AddTag(TerEventTags::Action_DropshipDelivery);
	if (!Playback->RegisterReadyReceiver(this, Host->GetOwner(), Actions))
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: could not register on host %s."), *GetPathName(), *Host->GetPathName());
		return;
	}
	DialogueListener = Messages->RegisterListener<FTerDialogueActionRequest>(
		TerEventTags::Action_DropshipDelivery, this, &ThisClass::HandleDialogueAction);
	RoutedHosts = {Host};
	bDialogueRegistered = true;
	Host->NotifyReceiverReady();
}

void UTerDropshipComponent::UnregisterDialogueRoute()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DialogueRouteRetry);
		if (bDialogueRegistered)
		{
			if (UTerDialoguePlaybackSubsystem* Playback = World->GetSubsystem<UTerDialoguePlaybackSubsystem>())
			{
				Playback->UnregisterReceiver(this);
			}
		}
	}
	DialogueListener.Unregister();
	RoutedHosts.Reset();
	bDialogueRegistered = false;
	bHasDialogueRequest = false;
}

void UTerDropshipComponent::HandleDialogueAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request)
{
	UTerEventHostComponent* Host = RoutedHosts.Num() > 0 ? RoutedHosts[0].Get() : nullptr;
	if (!bDialogueRegistered || !IsValid(Host) || Request.CompletionOwner != this || Channel != Request.ActionTag
		|| Request.TargetActor != Host->GetOwner() || !IsValid(Request.Runner) || Request.Runner->GetWorld() != GetWorld()
		|| !Host->OwnsRunningSession(Request.SessionId)
		|| (bHasDialogueRequest && DialogueRequest.RequestId == Request.RequestId))
	{
		return;
	}
	// Dispatch data is borrowed; keep a copy across completion reentrancy.
	const FTerDialogueActionRequest RequestCopy = Request;
	const FTerEventDropshipPayload* Payload = RequestCopy.Payload.GetPtr<FTerEventDropshipPayload>();
	if (!Payload || RequestCopy.PayloadVersion != 1)
	{
		RejectDialogueAction(RequestCopy, FText::FromString(TEXT("DropshipDelivery requires FTerEventDropshipPayload version 1.")));
		return;
	}
	TArray<AActor*> Actors;
	FText Error;
	if (!Host->ResolveRole(Payload->DropshipRole, Actors, Error))
	{
		RejectDialogueAction(RequestCopy, Error);
		return;
	}
	if (Actors.Num() != 1 || Actors[0] != GetOwner())
	{
		RejectDialogueAction(RequestCopy, FText::FromString(FString::Printf(
			TEXT("Role '%s' must resolve to exactly this dropship (%s)."), *Payload->DropshipRole.Key.ToString(), *GetOwner()->GetName())));
		return;
	}
	if (bHasDialogueRequest)
	{
		RejectDialogueAction(RequestCopy, FText::FromString(TEXT("This dropship is already delivering for another dialogue request.")));
		return;
	}
	DialogueRequest = RequestCopy;
	bHasDialogueRequest = true;
	if (!StartDelivery())
	{
		bHasDialogueRequest = false;
		RejectDialogueAction(RequestCopy, FText::FromString(TEXT("The dropship could not start a delivery (already flying or missing its mesh).")));
	}
}

void UTerDropshipComponent::CompleteDialogueAction(bool bSucceeded, FText Error)
{
	if (!bHasDialogueRequest)
	{
		return;
	}
	bHasDialogueRequest = false;
	FTerDialogueActionCompletion Completion;
	Completion.SessionId = DialogueRequest.SessionId;
	Completion.RequestId = DialogueRequest.RequestId;
	Completion.Status = bSucceeded ? ETerDialogueActionStatus::Completed : ETerDialogueActionStatus::Failed;
	Completion.Error = MoveTemp(Error);
	if (UTerDialoguePlaybackSubsystem* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>())
	{
		if (!Playback->CompleteReceiverActionWithResult(this, Completion))
		{
			UE_LOG(LogTer, Verbose, TEXT("Dropship %s: completion was no longer tracked (%s)."), *GetPathName(), *Completion.RequestId.ToString());
		}
	}
}

void UTerDropshipComponent::RejectDialogueAction(const FTerDialogueActionRequest& Request, FText Error)
{
	FTerDialogueActionCompletion Completion;
	Completion.SessionId = Request.SessionId;
	Completion.RequestId = Request.RequestId;
	Completion.Status = ETerDialogueActionStatus::Failed;
	Completion.Error = MoveTemp(Error);
	UE_LOG(LogTer, Warning, TEXT("Dropship %s: %s"), *GetPathName(), *Completion.Error.ToString());
	if (UTerDialoguePlaybackSubsystem* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>())
	{
		Playback->CompleteReceiverActionWithResult(this, Completion);
	}
}

void UTerDropshipComponent::CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request)
{
	if (bHasDialogueRequest && DialogueRequest.RequestId == Request.RequestId && DialogueRequest.SessionId == Request.SessionId)
	{
		// Cancellation is acknowledged by stopping the work, not by a completion.
		bHasDialogueRequest = false;
		CancelDelivery();
	}
}

void UTerDropshipComponent::ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled)
{
	if (!bHasDialogueRequest || DialogueRequest.SessionId != SessionId)
	{
		return;
	}
	bHasDialogueRequest = false;
	// A normal end must not stop fire-and-forget work; a cancelled session stops the flight.
	if (bCancelled)
	{
		CancelDelivery();
	}
}
