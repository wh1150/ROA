#include "World/DropPod/TerDropPod.h"

#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "AIController.h"
#include "Combat/TerCombatGameplayTags.h"
#include "GameFramework/Character.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "TerLogChannels.h"
#include "TimerManager.h"
#include "World/DropPod/TerDropPodTags.h"
#include "World/DropPod/TerDropPodDoor.h"
#include "World/Spawn/TerEnemySpawner.h"
#include "World/Spawn/TerSpawnAppearance_SpawnAnim.h"

ATerDropPod::ATerDropPod()
{
	PrimaryActorTick.bCanEverTick = false;
	AutoPossessPlayer = EAutoReceiveInput::Disabled;
	AutoPossessAI = EAutoPossessAI::Disabled;
	AIControllerClass = nullptr;
	AbilitySystem = CreateDefaultSubobject<UTerAbilitySystemComponent>(TEXT("AbilitySystem"));
	DoorReactionStage = TerCombatGameplayTags::Reaction_Falldown_GuardKnockback;
}

UAbilitySystemComponent* ATerDropPod::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void ATerDropPod::BeginPlay()
{
	Super::BeginPlay();

	if (Phase == EAppearancePhase::Idle)
	{
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
	}

	AbilitySystem->InitAbilityActorInfo(this, this);
	if (HasAuthority() && Phase != EAppearancePhase::Ending && !IsActorBeingDestroyed())
	{
		LandedHandle = AbilitySystem->GenericGameplayEventCallbacks.FindOrAdd(TerDropPodTags::Event_Landed)
			.AddUObject(this, &ThisClass::HandleLanded);
		DoorBlastHandle = AbilitySystem->GenericGameplayEventCallbacks.FindOrAdd(TerDropPodTags::Event_DoorBlast)
			.AddUObject(this, &ThisClass::HandleDoorBlast);
	}
}

void ATerDropPod::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Phase = EAppearancePhase::Ending;
	++AppearanceGeneration;
	AppearanceFinished.Unbind();
	if (ATerEnemySpawner* Spawner = DropSpawner.Get())
	{
		for (const TWeakObjectPtr<APawn>& Summon : SpawnedSummons)
		{
			if (APawn* Enemy = Summon.Get())
			{
				Spawner->TakeDeathDropReservation(Enemy);
			}
		}
	}

	DropSpawner.Reset();
	GetWorldTimerManager().ClearTimer(StartDelayTimer);
	if (ATerDropPodDoor* Door = LaunchedDoor.Get())
	{
		Door->Destroy();
	}
	
	if (AActor* Debris = ExplosionDebris.Get())
	{
		Debris->Destroy();
	}

	if (auto* Landed = AbilitySystem->GenericGameplayEventCallbacks.Find(TerDropPodTags::Event_Landed))
	{
		Landed->Remove(LandedHandle);
	}

	if (auto* DoorBlast = AbilitySystem->GenericGameplayEventCallbacks.Find(TerDropPodTags::Event_DoorBlast))
	{
		DoorBlast->Remove(DoorBlastHandle);
	}

	for (int32 Index = 0; Index < SpawnedSummons.Num(); ++Index)
	{
		if (UAbilitySystemComponent* ASC = SummonAbilitySystems[Index].Get())
		{
			ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved)
				.Remove(SummonDeathHandles[Index]);
		}

		if (APawn* Enemy = SpawnedSummons[Index].Get())
		{
			Enemy->OnDestroyed.RemoveDynamic(this, &ThisClass::HandleSummonDestroyed);
			Enemy->ReceiveControllerChangedDelegate.RemoveDynamic(this, &ThisClass::HandleSummonControllerChanged);
		}

		StopReadyMontage(Index);
	}

	StopSequence();

	for (int32 Index = 0; Index < SpawnedSummons.Num(); ++Index)
	{
		if (SummonLocks.IsValidIndex(Index))
		{
			SummonLocks[Index].Reset();
		}

		if (APawn* Enemy = SpawnedSummons[Index].Get())
		{
			Enemy->Destroy();
		}

		if (AAIController* SummonController = SummonControllers[Index].Get())
		{
			SummonController->Destroy();
		}
	}

	Super::EndPlay(EndPlayReason);
}

bool ATerDropPod::BeginAppearance(const UTerSpawnAppearance_SpawnAnim& Definition, FSimpleDelegate OnFinished, bool bSkip)
{
	if (!HasAuthority() || Phase != EAppearancePhase::Idle || IsActorBeingDestroyed())
	{
		return false;
	}

	const uint64 Generation = ++AppearanceGeneration;
	Phase = EAppearancePhase::Playing;
	AppearanceFinished = MoveTemp(OnFinished);

	const FTransform SpawnTransform = GetActorTransform();
	FRotator PickRotation = Definition.PickRotationOffset();
	const FTransform Origin(FRotator(PickRotation.Pitch, SpawnTransform.Rotator().Yaw + PickRotation.Yaw, PickRotation.Roll), SpawnTransform.GetLocation());
	if (!SpawnSummons(SpawnTransform, !bSkip, Generation) || !CreateSequence(Definition, Origin, Generation))
	{
		if (IsCurrent(Generation))
		{
			FailAppearance(TEXT("Could not spawn and bind the summons to a playable Level Sequence."));
		}

		return false;
	}

	if (bSkip)
	{
		Phase = EAppearancePhase::Readying;
		FinishSequence(true, Generation);
		if (IsCurrent(Generation))
		{
			ReleaseSummons(false, Generation);
		}
	}
	else
	{
		// The pod and its summons stay hidden and locked while waiting; the wait counts toward MaxDuration.
		const float StartDelay = Definition.PickStartDelay();
		if (StartDelay > 0.0f)
		{
			SetActorHiddenInGame(true);
			SetActorEnableCollision(false);
			GetWorldTimerManager().SetTimer(StartDelayTimer,
				FTimerDelegate::CreateUObject(this, &ThisClass::PlaySequence, Generation), StartDelay, false);
		}
		else
		{
			PlaySequence(Generation);
		}
	}

	return true;
}

void ATerDropPod::PlaySequence(uint64 Generation)
{
	if (Phase != EAppearancePhase::Playing || !IsCurrent(Generation))
	{
		return;
	}

	SetActorHiddenInGame(false);
	if (IsValid(SequenceActor))
	{
		SequenceActor->GetSequencePlayer()->Play();
	}
}

bool ATerDropPod::IsCurrent(uint64 Generation) const
{
	return Generation == AppearanceGeneration && Phase != EAppearancePhase::Ending && !IsActorBeingDestroyed();
}

bool ATerDropPod::IsCurrentSummon(uint64 Generation, int32 Index, const APawn* Enemy) const
{
	return IsCurrent(Generation) && SpawnedSummons.IsValidIndex(Index) && IsValid(Enemy) &&
		!Enemy->IsActorBeingDestroyed() && SpawnedSummons[Index].Get() == Enemy;
}

void ATerDropPod::FailAppearance(const TCHAR* Reason)
{
	UE_LOG(LogTer, Error, TEXT("Drop pod %s: %s"), *GetPathName(), Reason);
	Destroy();
}
