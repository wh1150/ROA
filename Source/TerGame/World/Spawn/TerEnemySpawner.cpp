#include "World/Spawn/TerEnemySpawner.h"

#include "AIController.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameModes/TerExperienceActionSet.h"
#include "GameModes/TerExperienceDefinition.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "GameModes/TerGameFeatureAction_PreloadEnemyClasses.h"
#include "TerLogChannels.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Progress/TerWorldProgressTags.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"
#include "World/Reset/TerWorldResetSubsystem.h"
#include "World/Spawn/TerEnemySpawnPreviewComponent.h"

namespace TerEnemySpawnerPrivate
{
	bool HasEnemyPreload(const UTerExperienceDefinition* Experience, const TSoftClassPtr<APawn>& Class)
	{
		if (!Experience) return false;
		auto IncludesClass = [&Class](const TArray<TObjectPtr<UGameFeatureAction>>& Actions)
		{
			for (const UGameFeatureAction* Action : Actions)
			{
				const UTerGameFeatureAction_PreloadEnemyClasses* Preload = Cast<UTerGameFeatureAction_PreloadEnemyClasses>(Action);
				if (Preload && Preload->IncludesEnemyClass(Class)) return true;
			}
			return false;
		};
		if (IncludesClass(Experience->Actions)) return true;
		for (const UTerExperienceActionSet* Set : Experience->ActionSets)
		{
			if (Set && IncludesClass(Set->Actions)) return true;
		}
		return false;
	}
}

ATerEnemySpawner::ATerEnemySpawner()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
#if WITH_EDITORONLY_DATA
	SpawnPreview = CreateEditorOnlyDefaultSubobject<UTerEnemySpawnPreviewComponent>(TEXT("SpawnPreview"));
	if (SpawnPreview) SpawnPreview->SetupAttachment(RootComponent);
#endif
}

void ATerEnemySpawner::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority()) return;
	if (UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>())
	{
		Reset->OnEnemySpawnHoldReleased.AddUObject(this, &ThisClass::HandleSpawnHoldReleased);
	}
	ResetListener = UGameplayMessageSubsystem::Get(this).RegisterListener<FTerWorldResetMessage>(
		TerWorldResetTags::Message_Reset, this, &ThisClass::HandleWorldReset);
	if (bNeverRespawnAfterDefeat)
	{
		TInlineComponentArray<UTerWorldProgressComponent*> Components(this);
		for (UTerWorldProgressComponent* Component : Components)
		{
			if (Component->GetProgressKey().Kind == TerWorldProgressTags::Kind_Defeated)
			{
				ProgressComponent = Component;
				break;
			}
		}
		if (!ProgressComponent)
		{
			UE_LOG(LogTer, Error, TEXT("Enemy spawner %s requires a Defeated world-progress component."), *GetPathName());
			return;
		}
		ProgressComponent->OnProgressResolved.AddUniqueDynamic(this, &ThisClass::HandleProgressResolved);
	}
	else
	{
		bProgressResolved = true;
	}
	AGameStateBase* GameState = GetWorld()->GetGameState();
	UTerExperienceManagerComponent* ExperienceManager = GameState ? GameState->FindComponentByClass<UTerExperienceManagerComponent>() : nullptr;
	if (!ExperienceManager)
	{
		UE_LOG(LogTer, Error, TEXT("Enemy spawner %s requires an Experience manager for preloaded enemy classes."), *GetPathName());
		return;
	}
	ExperienceManager->CallOrRegister_OnExperienceLoaded_LowPriority(
		FOnTerExperienceLoaded::FDelegate::CreateUObject(this, &ThisClass::HandleExperienceReady));
}

void ATerEnemySpawner::HandleExperienceReady(const UTerExperienceDefinition* Experience)
{
	if (bEndingPlay || IsActorBeingDestroyed()) return;
	if (!TerEnemySpawnerPrivate::HasEnemyPreload(Experience, EnemyClass))
	{
		UE_LOG(LogTer, Error, TEXT("Enemy spawner %s: %s is missing from this Experience's Preload Enemy Classes actions."), *GetPathName(), *EnemyClass.ToString());
		return;
	}
	bExperienceReady = true;
	ProcessSpawnRequest();
}

void ATerEnemySpawner::HandleProgressResolved(bool bCompleted)
{
	bProgressResolved = true;
	// Subsequent load/ignore snapshots update eligibility; R5 explicitly requests the covered-screen reset.
	ProcessSpawnRequest();
}

bool ATerEnemySpawner::IsCompleted() const
{
	return bNeverRespawnAfterDefeat && ProgressComponent && ProgressComponent->IsCompleted();
}

void ATerEnemySpawner::HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World != GetWorld() || !HasAuthority() || bEndingPlay) return;
	GetWorldTimerManager().ClearTimer(DeferredDefeatTimer);
	bResetRequested = true;
	if (bProcessingSpawn)
	{
		DeferredResetTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::ProcessSpawnRequest);
		return;
	}
	ProcessSpawnRequest();
}

void ATerEnemySpawner::ProcessSpawnRequest()
{
	if (bEndingPlay || IsActorBeingDestroyed() || bProcessingSpawn || !HasAuthority())
	{
		return;
	}
	// Reset teardown cannot wait for progress/Experience or the new player. Only creation is held.
	if (bResetRequested && SpawnedEnemy)
	{
		TGuardValue<bool> CleanupGuard(bProcessingSpawn, true);
		DestroySpawnedEnemy();
	}
	const UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>();
	if (bEndingPlay || IsActorBeingDestroyed() || (Reset && Reset->IsEnemySpawnHeld()) ||
		!bExperienceReady || !bProgressResolved || (bInitialized && !bResetRequested)) return;
	if (bNeverRespawnAfterDefeat && (!ProgressComponent || !ProgressComponent->IsProgressReady())) return;
	UClass* Class = EnemyClass.Get();
	if (!IsCompleted() && (!Class || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated)))
	{
		UE_LOG(LogTer, Error, TEXT("Enemy spawner %s: %s is not preloaded/usable. Add it to Preload Enemy Classes in the Experience. No synchronous load attempted."),
			*GetPathName(), *EnemyClass.ToString());
		return;
	}
	TGuardValue<bool> SpawnGuard(bProcessingSpawn, true);
	bResetRequested = false;
	bInitialized = true;
	DestroySpawnedEnemy();
	if (bEndingPlay || IsActorBeingDestroyed() || IsCompleted()) return;
	bDeathNotified = false;
	const FTransform WorldTransform = SpawnTransform * GetActorTransform();
	APawn* Enemy = GetWorld()->SpawnActorDeferred<APawn>(Class, WorldTransform, this, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Enemy)
	{
		UE_LOG(LogTer, Error, TEXT("Enemy spawner %s failed to spawn %s."), *GetPathName(), *EnemyClass.ToString());
		return;
	}
	SpawnedEnemy = Enemy;
	Enemy->OnDestroyed.AddDynamic(this, &ThisClass::HandleSpawnedEnemyDestroyed);
	Enemy->ReceiveControllerChangedDelegate.AddDynamic(this, &ThisClass::HandleEnemyControllerChanged);
	Enemy->FinishSpawning(WorldTransform);
	if (bEndingPlay || IsActorBeingDestroyed() || !IsValid(Enemy) || SpawnedEnemy != Enemy) return;
	if (AAIController* Controller = Cast<AAIController>(Enemy->GetController())) SpawnedController = Controller;
	if (!SpawnedController)
	{
		UE_LOG(LogTer, Error, TEXT("Enemy spawner %s: spawned enemy has no AI controller. Check AutoPossessAI and AIControllerClass in its Blueprint."), *GetPathName());
		DestroySpawnedEnemy();
		return;
	}
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Enemy);
	if (!ASC)
	{
		UE_LOG(LogTer, Error, TEXT("Enemy spawner %s: spawned enemy has no ASC for death notifications."), *GetPathName());
		DestroySpawnedEnemy();
		return;
	}
	EnemyAbilitySystem = ASC;
	EnemyDeathHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved)
		.AddUObject(this, &ThisClass::HandleEnemyDeath);
	HandleEnemyDeath(TerCombatGameplayTags::State_Dead, ASC->GetTagCount(TerCombatGameplayTags::State_Dead));
}

void ATerEnemySpawner::HandleSpawnHoldReleased(bool bResumeSpawning)
{
	if (bResumeSpawning)
	{
		ProcessSpawnRequest();
	}
	else
	{
		// Failed player replacement must not activate pending enemies against an absent avatar.
		bResetRequested = false;
		bInitialized = true;
	}
}

void ATerEnemySpawner::HandleEnemyDeath(FGameplayTag Tag, int32 NewCount)
{
	if (NewCount <= 0 || bDeathNotified || bEndingPlay || !IsValid(SpawnedEnemy)) return;
	TGuardValue<bool> DeathGuard(bProcessingSpawn, true);
	bDeathNotified = true;
	TWeakObjectPtr<APawn> Enemy = SpawnedEnemy;
	if (bNeverRespawnAfterDefeat && ProgressComponent) ProgressComponent->RecordCompleted();
	// Leave the death call stack before BP AutoSave; the completed record is already visible.
	if (!bEndingPlay && !IsActorBeingDestroyed() && !bResetRequested && Enemy.IsValid())
	{
		DeferredDefeatTimer = GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, Enemy]()
		{
			if (bEndingPlay || IsActorBeingDestroyed() || !Enemy.IsValid() || SpawnedEnemy != Enemy.Get()) return;
			TGuardValue<bool> NotificationGuard(bProcessingSpawn, true);
			OnSpawnedEnemyDefeated.Broadcast(Enemy.Get());
		}));
	}
}

void ATerEnemySpawner::UnbindEnemyDeath()
{
	if (UAbilitySystemComponent* ASC = EnemyAbilitySystem.Get())
	{
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved).Remove(EnemyDeathHandle);
	}
	EnemyDeathHandle.Reset();
	EnemyAbilitySystem.Reset();
}

void ATerEnemySpawner::DestroySpawnedEnemy()
{
	GetWorldTimerManager().ClearTimer(DeferredDefeatTimer);
	UnbindEnemyDeath();
	APawn* Enemy = SpawnedEnemy;
	AAIController* Controller = IsValid(Enemy) ? Cast<AAIController>(Enemy->GetController()) : nullptr;
	if (!Controller) Controller = SpawnedController;
	SpawnedEnemy = nullptr;
	SpawnedController = nullptr;
	if (IsValid(Enemy))
	{
		Enemy->OnDestroyed.RemoveDynamic(this, &ThisClass::HandleSpawnedEnemyDestroyed);
		Enemy->ReceiveControllerChangedDelegate.RemoveDynamic(this, &ThisClass::HandleEnemyControllerChanged);
		Enemy->Destroy();
	}
	if (IsValid(Controller)) Controller->Destroy();
}

void ATerEnemySpawner::HandleSpawnedEnemyDestroyed(AActor* Actor)
{
	if (Actor != SpawnedEnemy) return;
	GetWorldTimerManager().ClearTimer(DeferredDefeatTimer);
	UnbindEnemyDeath();
	SpawnedEnemy = nullptr;
	AAIController* Controller = SpawnedController;
	SpawnedController = nullptr;
	if (IsValid(Controller)) Controller->Destroy();
}

void ATerEnemySpawner::HandleEnemyControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
	if (Pawn != SpawnedEnemy) return;
	// Capture possession before Pawn BeginPlay; retain the controller through automatic unpossession on Destroy.
	if (AAIController* Controller = Cast<AAIController>(NewController)) SpawnedController = Controller;
}

void ATerEnemySpawner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>())
	{
		Reset->OnEnemySpawnHoldReleased.RemoveAll(this);
	}
	bEndingPlay = true;
	GetWorldTimerManager().ClearTimer(DeferredResetTimer);
	GetWorldTimerManager().ClearTimer(DeferredDefeatTimer);
	ResetListener.Unregister();
	if (ProgressComponent) ProgressComponent->OnProgressResolved.RemoveDynamic(this, &ThisClass::HandleProgressResolved);
	DestroySpawnedEnemy();
	Super::EndPlay(EndPlayReason);
}

void ATerEnemySpawner::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateEditorPreview();
}

void ATerEnemySpawner::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	UpdateEditorPreview();
}

void ATerEnemySpawner::UpdateEditorPreview()
{
#if WITH_EDITORONLY_DATA
	if (GetWorld() && (GetWorld()->WorldType == EWorldType::Editor || GetWorld()->WorldType == EWorldType::EditorPreview))
	{
		if (!SpawnPreview)
		{
			SpawnPreview = FindComponentByClass<UTerEnemySpawnPreviewComponent>();
		}
		if (!SpawnPreview) return;

		SpawnPreview->SetRelativeTransform(SpawnTransform);
		// Authoring-only load. Gameplay uses only the Experience-resident class.
		SpawnPreview->SetChildActorClass(EnemyClass.LoadSynchronous());
	}
#endif
}
