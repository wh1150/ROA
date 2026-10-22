#include "TerCooperativeAttackActor.h"

#include "AbilitySystemGlobals.h"
#include "Character/TerCharacter.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Physics/TerPhysics.h"
#include "Player/Combat/CooperativeAttack/TerCooperativeAttackPattern.h"
#include "Player/TerPlayerActionStateMessage.h"
#include "Player/TerPlayerAttackMessage.h"
#include "Player/TerPlayerTags.h"

ATerCooperativeAttackActor::ATerCooperativeAttackActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("SequenceOrigin"));
}

void ATerCooperativeAttackActor::BeginPlay()
{
	Super::BeginPlay();
	if (!GetOwner() || !BitMesh)
	{
		Destroy();
		return;
	}
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 Index = 0; Index < TerCooperativeAttack::BitCount; ++Index)
	{
		AStaticMeshActor* Bit = GetWorld()->SpawnActor<AStaticMeshActor>(Params);
		if (!Bit)
		{
			Destroy();
			return;
		}
		Bits.Add(Bit);
		Bit->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Bit->GetStaticMeshComponent()->SetStaticMesh(BitMesh);
		Bit->SetActorEnableCollision(false);
	}
	SequenceActor = GetWorld()->SpawnActor<ALevelSequenceActor>(Params);
	if (!SequenceActor)
	{
		Destroy();
		return;
	}
	SequenceActor->SetReplicates(false);
	SequenceActor->bOverrideInstanceData = true;
	CastChecked<UDefaultLevelSequenceInstanceData>(SequenceActor->DefaultInstanceData)->TransformOriginActor = this;
	FMovieSceneSequencePlaybackSettings Settings;
	Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceKeepState;
	SequenceActor->GetSequencePlayer()->SetPlaybackSettings(Settings);
	SequenceActor->GetSequencePlayer()->OnFinished.AddDynamic(this, &ThisClass::OnSequenceFinished);
	TransitionStarts.SetNum(TerCooperativeAttack::BitCount);
	Tick(0.0f);
	SetActorTickEnabled(true);
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(this);
		AttackStartedListener = Messages.RegisterListener(
			TerPlayerTags::Message_Player_AttackStarted, this, &ThisClass::OnPlayerAttackStarted);
		AttackTimingListener = Messages.RegisterListener(
			TerPlayerTags::Message_Player_AttackTiming, this, &ThisClass::OnPlayerAttackTiming);
		ActionStateListener = Messages.RegisterListener(
			TerPlayerTags::Message_Player_ActionStateChanged, this, &ThisClass::OnPlayerActionState);
	}
}

float ATerCooperativeAttackActor::GetCooldownRemaining() const
{
	return GetWorld() ? static_cast<float>(FMath::Max(0.0, NextAttackTime - GetWorld()->GetTimeSeconds())) : 0.0f;
}

bool ATerCooperativeAttackActor::CanAcceptRequest(bool bIgnoreCooldown) const
{
	return IsValid(GetOwner()) && IsValid(SequenceActor) && Bits.Num() == TerCooperativeAttack::BitCount &&
		State != ETerCooperativeAttackState::Attacking && (bIgnoreCooldown || GetCooldownRemaining() <= 0.0f);
}

FTransform ATerCooperativeAttackActor::GetPlayerFrame() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const float Yaw = Character ? TerCharacterFacing::GetVisibleFacingYaw(Character) : GetOwner()->GetActorRotation().Yaw;
	return FTransform(FRotator(0.0, Yaw, 0.0), GetOwner()->GetActorLocation());
}

FTransform ATerCooperativeAttackActor::GetAttackOrigin(const UTerCooperativeAttackPattern& Pattern) const
{
	const FTransform Frame = GetPlayerFrame();
	return FTransform(Frame.GetRotation(), Frame.TransformPosition(Pattern.OriginOffset));
}

void ATerCooperativeAttackActor::CaptureBitTransforms()
{
	for (int32 Index = 0; Index < Bits.Num(); ++Index)
	{
		TransitionStarts[Index] = Bits[Index]->GetActorTransform();
	}
	TransitionTime = 0.0f;
}

bool ATerCooperativeAttackActor::PrepareAttack(UTerCooperativeAttackPattern* Pattern, bool bIgnoreCooldown)
{
	if (!CanAcceptRequest(bIgnoreCooldown) || !IsValid(Pattern) || !Pattern->IsUsable())
	{
		return false;
	}
	ActivePattern = Pattern;
	CaptureBitTransforms();
	State = ETerCooperativeAttackState::Preparing;
	return true;
}

bool ATerCooperativeAttackActor::RequestAttack(UTerCooperativeAttackPattern* Pattern, bool bIgnoreCooldown)
{
	if (!CanAcceptRequest(bIgnoreCooldown) || !IsValid(Pattern) || !Pattern->IsUsable())
	{
		return false;
	}
	ActivePattern = Pattern;
	bTestAttackPrepared = false;
	SetActorTransform(GetAttackOrigin(*Pattern));
	SequenceActor->SetSequence(Pattern->Sequence);
	SequenceActor->ResetBindings();
	for (int32 Index = 0; Index < Bits.Num(); ++Index)
	{
		SequenceActor->SetBindingByTag(TerCooperativeAttack::BitBindingTags[Index], {Bits[Index].Get()}, false);
	}
	ExecutedHits.Init(0, Pattern->Hits.Num());
	State = ETerCooperativeAttackState::Attacking;
	NextAttackTime = GetWorld()->GetTimeSeconds() + FMath::Max(0.0f, Cooldown);
	SequenceActor->GetSequencePlayer()->Play();
	return true;
}

void ATerCooperativeAttackActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsValid(GetOwner()))
	{
		Destroy();
		return;
	}
	if (State == ETerCooperativeAttackState::Attacking)
	{
		const ULevelSequencePlayer* Player = SequenceActor->GetSequencePlayer();
		ProcessHits(Player->GetCurrentTime().AsSeconds() - Player->GetStartTime().AsSeconds());
		return;
	}
	TransitionTime += DeltaSeconds;
	const FTransform Frame = GetPlayerFrame();
	const bool bPreparing = State == ETerCooperativeAttackState::Preparing;
	const float Duration = bPreparing ? ActivePattern->PreparationDuration : ReturnDuration;
	const float Alpha = Duration > 0.0f ? FMath::Clamp(TransitionTime / Duration, 0.0f, 1.0f) : 1.0f;
	const float SmoothAlpha = FMath::SmoothStep(0.0f, 1.0f, Alpha);
	if (bPreparing)
	{
		SetActorTransform(GetAttackOrigin(*ActivePattern));
	}
	const FVector BitScale(0.4, 0.12, 0.12);
	for (int32 Index = 0; Index < Bits.Num(); ++Index)
	{
		FTransform Target;
		if (bPreparing)
		{
			Target = ActivePattern->PreparationTransforms[Index] * GetActorTransform();
			Target.MultiplyScale3D(BitScale);
		}
		else
		{
			const FVector LocalPosition = IdleOffset + FVector((Index - 1) * 40.0, 0.0,
				FMath::Sin(GetWorld()->GetTimeSeconds() * 2.0) * HoverAmplitude);
			Target = FTransform(Frame.GetRotation(), Frame.TransformPosition(LocalPosition), BitScale);
		}
		FTransform Pose = Target;
		if (State != ETerCooperativeAttackState::Idle)
		{
			Pose.Blend(TransitionStarts[Index], Target, SmoothAlpha);
		}
		Bits[Index]->SetActorTransform(Pose);
	}
	if (State == ETerCooperativeAttackState::Returning && Alpha >= 1.0f)
	{
		State = ETerCooperativeAttackState::Idle;
		ActivePattern = nullptr;
	}
}

void ATerCooperativeAttackActor::ProcessHits(double SequenceTime)
{
	for (int32 Index = 0; Index < ActivePattern->Hits.Num(); ++Index)
	{
		if (!ExecutedHits[Index] && SequenceTime >= ActivePattern->Hits[Index].Time)
		{
			ExecutedHits[Index] = 1;
			ApplyHit(ActivePattern->Hits[Index]);
		}
	}
}

void ATerCooperativeAttackActor::ApplyHit(const FTerCooperativeAttackHit& Hit)
{
	UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	if (!AbilitySystem)
	{
		return;
	}
	const FVector Center = GetActorTransform().TransformPosition(Hit.Location);
	const FQuat Rotation = GetActorQuat() * Hit.Rotation.Quaternion();
	const FCollisionShape Shape = Hit.Shape == ETerAttackAreaShape::Sphere
		? FCollisionShape::MakeSphere(Hit.Radius) : FCollisionShape::MakeBox(Hit.BoxSize * 0.5);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerCooperativeAttack), false, GetOwner());
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Center, Rotation,
		FCollisionObjectQueryParams(TerObjectType::Enemy), Shape, QueryParams);
	TSet<AActor*> HitActors;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		if (!IsValid(Target) || HitActors.Contains(Target))
		{
			continue;
		}
		HitActors.Add(Target);
		FTerCombatHitDispatchParams Params;
		Params.SourceAbilitySystem = AbilitySystem;
		Params.Target = Target;
		Params.HitResult = FHitResult(Target, Overlap.GetComponent(), Target->GetActorLocation(),
			(Center - Target->GetActorLocation()).GetSafeNormal());
		Params.AttackDirection = GetActorForwardVector();
		Params.FixedDamage = ActivePattern->FixedDamage;
		Params.AttackType = ETerAttackType::Weak;
		Params.bCanBeGuarded = true;
		FTerCombatHitDispatcher::Dispatch(Params);
	}
}

void ATerCooperativeAttackActor::BeginReturn()
{
	CaptureBitTransforms();
	State = ETerCooperativeAttackState::Returning;
	bTestAttackPrepared = false;
}

void ATerCooperativeAttackActor::OnSequenceFinished()
{
	if (State == ETerCooperativeAttackState::Attacking)
	{
		ProcessHits(SequenceActor->GetSequencePlayer()->GetDuration().AsSeconds());
		BeginReturn();
	}
}

void ATerCooperativeAttackActor::OnPlayerAttackStarted(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message)
{
	if (bTestAllPlayerAttacks && Message.Character == GetOwner())
	{
		if (TestPatterns.IsEmpty())
		{
			bTestAttackPrepared = false;
			return;
		}
		NextTestPatternIndex %= TestPatterns.Num();
		bTestAttackPrepared = PrepareAttack(TestPatterns[NextTestPatternIndex], bTestIgnoreCooldown);
	}
}

void ATerCooperativeAttackActor::OnPlayerAttackTiming(FGameplayTag Channel, const FTerPlayerAttackTimingMessage& Message)
{
	if (bTestAllPlayerAttacks && Message.Character == GetOwner() && bTestAttackPrepared)
	{
		bTestAttackPrepared = false;
		if (RequestAttack(ActivePattern, bTestIgnoreCooldown) && !TestPatterns.IsEmpty())
		{
			NextTestPatternIndex = (NextTestPatternIndex + 1) % TestPatterns.Num();
		}
	}
}

void ATerCooperativeAttackActor::OnPlayerActionState(FGameplayTag Channel, const FTerPlayerActionStateMessage& Message)
{
	if (bTestAttackPrepared && Message.Character == GetOwner() && Message.State != TerPlayerTags::State_Action_Attack &&
		State == ETerCooperativeAttackState::Preparing)
	{
		BeginReturn();
	}
}

void ATerCooperativeAttackActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	AttackStartedListener.Unregister();
	AttackTimingListener.Unregister();
	ActionStateListener.Unregister();
	if (IsValid(SequenceActor))
	{
		SequenceActor->GetSequencePlayer()->OnFinished.RemoveDynamic(this, &ThisClass::OnSequenceFinished);
		SequenceActor->GetSequencePlayer()->Stop();
		SequenceActor->Destroy();
	}
	for (AStaticMeshActor* Bit : Bits)
	{
		if (IsValid(Bit))
		{
			Bit->Destroy();
		}
	}
	Super::EndPlay(EndPlayReason);
}
