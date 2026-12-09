#include "World/DropPod/TerDropPod.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "World/Objective/TerObjectiveTargetComponent.h"

void ATerDropPod::InitializeSummoningContext(const FTerSummoningContext& Context)
{
	SummoningContext = Context;
}

bool ATerDropPod::ForceDetectPlayer(ATerCharacter* Player)
{
	const uint64 Generation = AppearanceGeneration;
	if (!HasAuthority() || Phase != EAppearancePhase::Finished || !IsCurrent(Generation) ||
		!IsValid(Player) || Player->IsActorBeingDestroyed() || Player->GetWorld() != GetWorld())
	{
		return false;
	}

	for (int32 Index = 0; Index < SpawnedSummons.Num(); ++Index)
	{
		if (!IsCurrent(Generation) || !IsValid(Player) || Player->IsActorBeingDestroyed())
		{
			break;
		}

		APawn* Summon = SpawnedSummons[Index].Get();
		if (!Summon || Summon->IsActorBeingDestroyed() || DeadSummons.Contains(Index))
		{
			continue;
		}

		if (ITerEventPlayerDetection* Detection = Cast<ITerEventPlayerDetection>(Summon))
		{
			Detection->ForceDetectPlayer(Player);
		}
	}

	// The pod handled the request even if individual summons could not detect the player.
	return true;
}

bool ATerDropPod::SpawnSummons(const FTransform& SpawnTransform, bool bLock, uint64 Generation)
{
	const int32 NumSummons = Summons.Num();
	if (NumSummons == 0)
	{
		return false;
	}

	SpawnedSummons.SetNum(NumSummons);
	SummonControllers.SetNum(NumSummons);
	SummonAbilitySystems.SetNum(NumSummons);
	SummonDeathHandles.SetNum(NumSummons);
	if (bLock)
	{
		SummonLocks.SetNum(NumSummons);
	}

	for (int32 Index = 0; Index < NumSummons; ++Index)
	{
		const TSubclassOf<APawn> EnemyClass = Summons[Index].EnemyClass;
		if (!EnemyClass)
		{
			return false;
		}

		APawn* Enemy = GetWorld()->SpawnActorDeferred<APawn>(
			EnemyClass, SpawnTransform, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!IsValid(Enemy))
		{
			return false;
		}

		SpawnedSummons[Index] = Enemy;
		Enemy->OnDestroyed.AddDynamic(this, &ThisClass::HandleSummonDestroyed);
		Enemy->ReceiveControllerChangedDelegate.AddDynamic(this, &ThisClass::HandleSummonControllerChanged);

		UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Enemy);
		if (!ASC)
		{
			return false;
		}

		if (bLock)
		{
			ASC->AddLooseGameplayTag(TerCombatGameplayTags::State_Appearing);
			if (!IsCurrentSummon(Generation, Index, Enemy))
			{
				return false;
			}
		}

		// Pending drop assignment can end the appearance and clear the stored context.
		const TDelegate<void(APawn&)> AssignDeathDrop = SummoningContext.AssignDeathDrop;
		AssignDeathDrop.ExecuteIfBound(*Enemy);
		if (!IsCurrentSummon(Generation, Index, Enemy))
		{
			return false;
		}

		const TWeakObjectPtr<UTerObjectiveTargetComponent> Objective(SummoningContext.SpawnerObjective.Get());
		Enemy->FinishSpawning(SpawnTransform);
		if (!IsCurrentSummon(Generation, Index, Enemy))
		{
			return false;
		}

		SummonAbilitySystems[Index] = ASC;
		SummonDeathHandles[Index] = ASC->RegisterGameplayTagEvent(
			TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ThisClass::HandleSummonDead, Index, Generation);
		HandleSummonDead(TerCombatGameplayTags::State_Dead, ASC->GetTagCount(TerCombatGameplayTags::State_Dead),
			Index, Generation);

		if (bLock)
		{
			const auto GetController = [this, Index]()
			{
				return SummonControllers[Index].Get();
			};
			const auto IsCurrentEnemy = [this, Generation, Index, Enemy]()
			{
				return IsCurrentSummon(Generation, Index, Enemy);
			};

			if (!SummonLocks[Index].Begin(*ASC, GetController, IsCurrentEnemy))
			{
				return false;
			}

			ASC->RemoveLooseGameplayTag(TerCombatGameplayTags::State_Appearing);
			if (!IsCurrentEnemy())
			{
				return false;
			}
		}

		Enemy->SetActorHiddenInGame(true);
		Enemy->SetActorEnableCollision(false);
		if (!IsCurrentSummon(Generation, Index, Enemy))
		{
			return false;
		}

		if (ACharacter* Character = Cast<ACharacter>(Enemy))
		{
			Character->GetCharacterMovement()->SetMovementMode(MOVE_None);
			if (!IsCurrentSummon(Generation, Index, Enemy))
			{
				return false;
			}
		}

		if (const UTerObjectiveTargetComponent* Source = Objective.Get())
		{
			UTerObjectiveTargetComponent* Target = NewObject<UTerObjectiveTargetComponent>(Enemy);
			Target->TargetId = Source->TargetId;
			Target->bDetectReach = false;
			Target->InitBoxExtent(FVector::ZeroVector);
			Target->SetupAttachment(Enemy->GetRootComponent());
			Target->RegisterComponent();
			if (!IsCurrentSummon(Generation, Index, Enemy))
			{
				return false;
			}
		}
	}

	bSummonsRegistered = true;
	TryReportDead();
	return IsCurrent(Generation);
}

void ATerDropPod::HandleSummonControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
	if (Phase == EAppearancePhase::Ending)
	{
		return;
	}

	const int32 Index = SpawnedSummons.IndexOfByPredicate([Pawn](const TWeakObjectPtr<APawn>& Enemy)
	{
		return Enemy.Get() == Pawn;
	});
	if (Index != INDEX_NONE)
	{
		if (AAIController* SummonController = Cast<AAIController>(NewController))
		{
			SummonControllers[Index] = SummonController;
		}
	}
}

void ATerDropPod::HandleSummonDead(const FGameplayTag Tag, int32 Count, int32 Index, uint64 Generation)
{
	if (Count > 0 && IsCurrent(Generation))
	{
		DeadSummons.Add(Index);
		TryReportDead();
	}
}

void ATerDropPod::TryReportDead()
{
	if (bSummonsRegistered && !bReportedDead && DeadSummons.Num() == SpawnedSummons.Num())
	{
		bReportedDead = true;
		AbilitySystem->AddLooseGameplayTag(TerCombatGameplayTags::State_Dead);
	}
}

void ATerDropPod::HandleSummonDestroyed(AActor* Actor)
{
	if (Phase == EAppearancePhase::Ending || IsActorBeingDestroyed())
	{
		return;
	}

	const int32 Index = SpawnedSummons.IndexOfByPredicate([Actor](const TWeakObjectPtr<APawn>& Enemy)
	{
		return Enemy.GetEvenIfUnreachable() == Actor;
	});
	if (Index != INDEX_NONE && !DeadSummons.Contains(Index))
	{
		FailAppearance(TEXT("A live summon was destroyed."));
	}
}
