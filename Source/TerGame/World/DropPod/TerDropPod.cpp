#include "World/DropPod/TerDropPod.h"

#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "AIController.h"
#include "Combat/TerCombatGameplayTags.h"
#include "GameFramework/Character.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "TerLogChannels.h"
#include "World/DropPod/TerDropPodTags.h"
#include "World/Spawn/TerSpawnAppearance_SpawnAnim.h"

ATerDropPod::ATerDropPod()
{
	PrimaryActorTick.bCanEverTick = false;
	AutoPossessPlayer = EAutoReceiveInput::Disabled;
	AutoPossessAI = EAutoPossessAI::Disabled;
	AIControllerClass = nullptr;
	AbilitySystem = CreateDefaultSubobject<UTerAbilitySystemComponent>(TEXT("AbilitySystem"));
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

		if (ACharacter* Enemy = SpawnedSummons[Index].Get())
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

		if (ACharacter* Enemy = SpawnedSummons[Index].Get())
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
	const FTransform Origin(FRotator(0.0, SpawnTransform.Rotator().Yaw, 0.0), SpawnTransform.GetLocation());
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
		SetActorHiddenInGame(false);
		if (IsCurrent(Generation) && IsValid(SequenceActor))
		{
			SequenceActor->GetSequencePlayer()->Play();
		}
	}

	return true;
}

bool ATerDropPod::IsCurrent(uint64 Generation) const
{
	return Generation == AppearanceGeneration && Phase != EAppearancePhase::Ending && !IsActorBeingDestroyed();
}

bool ATerDropPod::IsCurrentSummon(uint64 Generation, int32 Index, const ACharacter* Enemy) const
{
	return IsCurrent(Generation) && SpawnedSummons.IsValidIndex(Index) && IsValid(Enemy) &&
		!Enemy->IsActorBeingDestroyed() && SpawnedSummons[Index].Get() == Enemy;
}

void ATerDropPod::FailAppearance(const TCHAR* Reason)
{
	UE_LOG(LogTer, Error, TEXT("Drop pod %s: %s"), *GetPathName(), Reason);
	Destroy();
}

void ATerDropPod::HandleLanded(const FGameplayEventData* Payload)
{
	if (Phase == EAppearancePhase::Playing)
	{
		SetActorEnableCollision(true);
	}
}

void ATerDropPod::HandleDoorBlast(const FGameplayEventData* Payload)
{
	if (Phase != EAppearancePhase::Playing)
	{
		return;
	}

	// Door hit gameplay belongs to the door blast event.
}
