#include "World/Spawn/TerEnemySpawner.h"

#include "AIController.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemInterface.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "TerLogChannels.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Progress/TerWorldProgressTags.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"
#include "World/Reset/TerWorldResetSubsystem.h"
#include "World/Event/TerTransitionDitherComponent.h"
#include "World/Spawn/TerEnemySpawnPreviewComponent.h"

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
	++PlayGeneration;
	bEndingPlay = false;
	bInitialized = false;
	bResetRequested = false;
	bProcessingSpawn = false;
	bDeathNotified = false;
	bExperienceReady = false;
	bProgressResolved = false;
	bEnemyClassReady = false;
	bEnemyClassLoadFailed = false;
	bEventSpawnRequested = false;
	bCombatReady = false;
	bSpawnFailed = false;
	ProgressComponent = nullptr;
	RuntimeSpawnerKey = FName(*GetPathName());
	Super::BeginPlay();
	if (!HasAuthority() || bEndingPlay || IsActorBeingDestroyed()) return;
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
			FailSpawn();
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
		UE_LOG(LogTer, Error, TEXT("Enemy spawner %s requires an Experience manager before loading its enemy class."), *GetPathName());
		FailSpawn();
		return;
	}
	const uint64 Generation = PlayGeneration;
	ExperienceManager->CallOrRegister_OnExperienceLoaded_LowPriority(
		FOnTerExperienceLoaded::FDelegate::CreateWeakLambda(this, [this, Generation](const UTerExperienceDefinition* Experience)
		{
			HandleExperienceReady(Experience, Generation);
		}));
}

void ATerEnemySpawner::HandleExperienceReady(const UTerExperienceDefinition* Experience, uint64 Generation)
{
	if (Generation != PlayGeneration || bEndingPlay || IsActorBeingDestroyed()) return;
	bExperienceReady = true;
	ProcessSpawnRequest();
}

void ATerEnemySpawner::BeginEnemyClassLoad()
{
	if (EnemyClassLoad || bEnemyClassLoadFailed) return;
	if (EnemyClass.IsNull())
	{
		bEnemyClassLoadFailed = true;
		UE_LOG(LogTer, Error, TEXT("Enemy spawner %s has no EnemyClass."), *GetPathName());
		FailSpawn();
		return;
	}
	const uint64 Generation = PlayGeneration;
	EnemyClassLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(EnemyClass.ToSoftObjectPath(),
		FStreamableDelegate::CreateWeakLambda(this, [this, Generation]()
		{
			if (Generation != PlayGeneration || bEndingPlay || IsActorBeingDestroyed()) return;
			const UClass* Class = EnemyClass.Get();
			if (!Class || !Class->IsChildOf(APawn::StaticClass()) ||
				Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated) ||
				!Class->ImplementsInterface(UAbilitySystemInterface::StaticClass()))
			{
				bEnemyClassLoadFailed = true;
				UE_LOG(LogTer, Error, TEXT("Enemy spawner %s failed to load %s: expected a concrete Pawn with AbilitySystemInterface."),
					*GetPathName(), *EnemyClass.ToString());
				FailSpawn();
				return;
			}
			bEnemyClassReady = true;
			ProcessSpawnRequest();
			// A held-release appearance only applies to the spawn this load completes.
			AppearanceMaterial.Reset();
		}),FStreamableManager::DefaultAsyncLoadPriority, false, true, TEXT("Enemy Spawner Load"));
	if (EnemyClassLoad)
	{
		EnemyClassLoad->StartStalledHandle();
	}
	else
	{
		bEnemyClassLoadFailed = true;
		UE_LOG(LogTer, Error, TEXT("Enemy spawner %s could not request %s."), *GetPathName(), *EnemyClass.ToString());
		FailSpawn();
	}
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

ETerEnemySpawnResult ATerEnemySpawner::GetSpawnResult() const
{
	if (!HasAuthority() || bEndingPlay || IsActorBeingDestroyed() || bResetRequested)
	{
		return ETerEnemySpawnResult::Failed;
	}
	const UTerWorldResetSubsystem* Reset = GetWorld() ? GetWorld()->GetSubsystem<UTerWorldResetSubsystem>() : nullptr;
	if (bDeathNotified || IsCompleted()
		|| (!bNeverRespawnAfterDefeat && Reset && Reset->IsEnemyDefeated(RuntimeSpawnerKey)))
	{
		return ETerEnemySpawnResult::AlreadyDefeated;
	}
	if ((!HasActorBegunPlay() && !IsActorBeginningPlay()) || bSpawnFailed || bEnemyClassLoadFailed)
	{
		return ETerEnemySpawnResult::Failed;
	}
	if (bCombatReady && IsValid(SpawnedEnemy))
	{
		return ETerEnemySpawnResult::CombatReady;
	}
	return ETerEnemySpawnResult::Pending;
}

ETerEnemySpawnResult ATerEnemySpawner::RequestSpawn()
{
	const ETerEnemySpawnResult Result = GetSpawnResult();
	if (Result != ETerEnemySpawnResult::Pending)
	{
		return Result;
	}
	if (bWaitForEventSpawn && !bEventSpawnRequested)
	{
		bEventSpawnRequested = true;
		bInitialized = false;
	}
	ProcessSpawnRequest();
	return GetSpawnResult();
}

void ATerEnemySpawner::NotifyCombatReady(APawn* Enemy)
{
	if (!HasAuthority() || bEndingPlay || bResetRequested || bDeathNotified || bCombatReady
		|| !IsValid(Enemy) || Enemy != SpawnedEnemy || Enemy->IsActorBeingDestroyed())
	{
		return;
	}
	bCombatReady = true;
	OnSpawnedEnemyCombatReady.Broadcast(Enemy);
	NotifySpawnStateChanged();
}

void ATerEnemySpawner::FailSpawn()
{
	bSpawnFailed = true;
	NotifySpawnStateChanged();
}

void ATerEnemySpawner::NotifySpawnStateChanged()
{
	// The host cancels on the same reset message. Do not run an Action failure branch first.
	if (!bDispatchingReset)
	{
		OnSpawnStateChanged.Broadcast(this);
	}
}

void ATerEnemySpawner::HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World != GetWorld() || !HasAuthority() || bEndingPlay)
	{
		return;
	}
	TGuardValue<bool> ResetNotificationGuard(bDispatchingReset, true);
	GetWorldTimerManager().ClearTimer(DeferredDefeatTimer);
	bEventSpawnRequested = false;
	bCombatReady = false;
	bSpawnFailed = false;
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
	if (bResetRequested)
	{
		bDeathNotified = false;
	}
	const UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>();
	if (bEndingPlay || IsActorBeingDestroyed() || (Reset && Reset->IsEnemySpawnHeld()) ||
		!bExperienceReady || !bProgressResolved || (bInitialized && !bResetRequested)) return;
	if (bNeverRespawnAfterDefeat && (!ProgressComponent || !ProgressComponent->IsProgressReady())) return;
	const bool bDefeated = IsCompleted() ||
		(!bNeverRespawnAfterDefeat && Reset && Reset->IsEnemyDefeated(RuntimeSpawnerKey));
	if (bDefeated)
	{
		bResetRequested = false;
		bInitialized = true;
		NotifySpawnStateChanged();
		return;
	}
	if (!bEnemyClassReady)
	{
		BeginEnemyClassLoad();
		return;
	}
	if (bWaitForEventSpawn && !bEventSpawnRequested)
	{
		bResetRequested = false;
		bInitialized = true;
		return;
	}
	UClass* Class = EnemyClass.Get();
	if (!Class) return;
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
		FailSpawn();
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
		FailSpawn();
		return;
	}
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Enemy);
	if (!ASC)
	{
		UE_LOG(LogTer, Error, TEXT("Enemy spawner %s: spawned enemy has no ASC for death notifications."), *GetPathName());
		DestroySpawnedEnemy();
		FailSpawn();
		return;
	}
	EnemyAbilitySystem = ASC;
	EnemyDeathHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved)
		.AddUObject(this, &ThisClass::HandleEnemyDeath);
	HandleEnemyDeath(TerCombatGameplayTags::State_Dead, ASC->GetTagCount(TerCombatGameplayTags::State_Dead));
	NotifyCombatReady(Enemy);
	ApplyReleaseAppearance(Enemy);
}

void ATerEnemySpawner::ApplyReleaseAppearance(APawn* Enemy)
{
	UMaterialInterface* Material = AppearanceMaterial.Get();
	AppearanceMaterial.Reset();
	if (!Material || !IsValid(Enemy) || AppearanceSpeed <= 0.0f)
	{
		return;
	}
	// The front starts at the enemy's near side so the dither begins at once, sweeping away from the origin (the player).
	FVector Center;
	FVector Extent;
	Enemy->GetActorBounds(false, Center, Extent);
	const double Near = FMath::Max(FVector::Dist(Center, AppearanceOrigin) - Extent.Size(), 0.0);
	UTerTransitionDitherComponent::Begin(Enemy, Material, AppearanceOrigin, GetWorld()->GetTimeSeconds() - Near / AppearanceSpeed,
		AppearanceSpeed, AppearanceBand, true);
}

void ATerEnemySpawner::HandleSpawnHoldReleased(bool bResumeSpawning)
{
	if (bResumeSpawning)
	{
		const UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>();
		const FTerEnemySpawnAppearance* Appearance = Reset ? Reset->GetReleaseAppearance() : nullptr;
		AppearanceMaterial = Appearance ? Appearance->Material : nullptr;
		AppearanceOrigin = Appearance ? Appearance->Origin : FVector::ZeroVector;
		AppearanceSpeed = Appearance ? Appearance->Speed : 0.0f;
		AppearanceBand = Appearance ? Appearance->Band : 0.0f;
		ProcessSpawnRequest();
		// Keep it only for the spawn this release started and that still waits for its class; never for a later, unrelated spawn.
		if (!(EnemyClassLoad && !bEnemyClassReady))
		{
			AppearanceMaterial.Reset();
		}
	}
	else
	{
		// Failed player replacement must not activate pending enemies against an absent avatar.
		bResetRequested = false;
		bInitialized = true;
		FailSpawn();
	}
}

void ATerEnemySpawner::HandleEnemyDeath(FGameplayTag Tag, int32 NewCount)
{
	if (NewCount <= 0 || bDeathNotified || bEndingPlay || !IsValid(SpawnedEnemy)) return;
	TGuardValue<bool> DeathGuard(bProcessingSpawn, true);
	bDeathNotified = true;
	TWeakObjectPtr<APawn> Enemy = SpawnedEnemy;
	if (bNeverRespawnAfterDefeat && ProgressComponent)
	{
		ProgressComponent->RecordCompleted();
	}
	else if (UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>())
	{
		Reset->RecordEnemyDefeated(RuntimeSpawnerKey);
	}
	// Leave the death call stack before BP AutoSave; the completed record is already visible.
	if (!bEndingPlay && !IsActorBeingDestroyed() && !bResetRequested && Enemy.IsValid())
	{
		DeferredDefeatTimer = GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, Enemy]()
		{
			if (bEndingPlay || IsActorBeingDestroyed() || !Enemy.IsValid() || SpawnedEnemy != Enemy.Get()) return;
			TGuardValue<bool> NotificationGuard(bProcessingSpawn, true);
			OnSpawnedEnemyDefeated.Broadcast(Enemy.Get());
			NotifySpawnStateChanged();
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
	bCombatReady = false;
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
	if (!bDeathNotified)
	{
		bSpawnFailed = true;
	}
	GetWorldTimerManager().ClearTimer(DeferredDefeatTimer);
	UnbindEnemyDeath();
	SpawnedEnemy = nullptr;
	AAIController* Controller = SpawnedController;
	SpawnedController = nullptr;
	bCombatReady = false;
	if (IsValid(Controller)) Controller->Destroy();
	NotifySpawnStateChanged();
}

void ATerEnemySpawner::HandleEnemyControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
	if (Pawn != SpawnedEnemy) return;
	// Capture possession before Pawn BeginPlay; retain the controller through automatic unpossession on Destroy.
	if (AAIController* Controller = Cast<AAIController>(NewController)) SpawnedController = Controller;
}

void ATerEnemySpawner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	if (EndPlayReason == EEndPlayReason::Destroyed || EndPlayReason == EEndPlayReason::RemovedFromWorld)
	{
		NotifySpawnStateChanged();
	}

	++PlayGeneration;
	if (EnemyClassLoad)
	{
		EnemyClassLoad->CancelHandle();
		EnemyClassLoad->ReleaseHandle();
		EnemyClassLoad.Reset();
	}
	if (UTerWorldResetSubsystem* Reset = GetWorld()->GetSubsystem<UTerWorldResetSubsystem>())
	{
		Reset->OnEnemySpawnHoldReleased.RemoveAll(this);
	}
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
		// Authoring-only load. Gameplay uses only the spawner-owned async load.
		SpawnPreview->SetChildActorClass(EnemyClass.LoadSynchronous());
	}
#endif
}
