#include "World/Spawn/TerEnemySpawner.h"

#include "AIController.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemInterface.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "Items/TerItemDefinition.h"
#include "TerLogChannels.h"
#include "World/Objective/TerObjectiveTargetComponent.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Progress/TerWorldProgressSubsystem.h"
#include "World/Progress/TerWorldProgressTags.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"
#include "World/Reset/TerWorldResetSubsystem.h"
#include "World/Event/TerEventPlayerDetection.h"
#include "World/Event/TerTransitionDitherComponent.h"
#include "World/Spawn/TerEnemySpawnPreviewComponent.h"
#include "World/Spawn/TerSelfDrivenEnemy.h"
#include "World/Spawn/TerSpawnAppearanceDefinition.h"
#include "World/DropPod/TerDropPod.h"
#include "World/Spawn/TerSpawnAppearance_SpawnAnim.h"
#include "World/Spawn/TerSummoningPawn.h"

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
	const bool bHasLimitedDrops = HasLimitedDropEntries();
	if (bNeverRespawnAfterDefeat || bHasLimitedDrops)
	{
		const TInlineComponentArray<UTerWorldProgressComponent*> Components(this);
		for (UTerWorldProgressComponent* Component : Components)
		{
			const bool bDefeatedProgress = Component->GetProgressKey().Kind == TerWorldProgressTags::Kind_Defeated;
			if ((bNeverRespawnAfterDefeat && bDefeatedProgress)
				|| (!bNeverRespawnAfterDefeat && Component->IsPersistentParticipant()))
			{
				ProgressComponent = Component;
				break;
			}
		}
	}

	if (bNeverRespawnAfterDefeat && !ProgressComponent)
	{
		UE_LOG(LogTer, Error, TEXT("Enemy spawner %s requires a Defeated world-progress component."), *GetPathName());
		FailSpawn();
		return;
	}

	if (bHasLimitedDrops && (!ProgressComponent || !ProgressComponent->IsPersistentParticipant()))
	{
		UE_LOG(LogTer, Warning, TEXT("Enemy spawner %s will skip limited drops without a persistent progress component."),
			*GetPathName());
	}

	if (ProgressComponent)
	{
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
	TArray<FSoftObjectPath> Assets;
	Assets.Add(EnemyClass.ToSoftObjectPath());
	if (!SpawnAppearance.IsNull())
	{
		Assets.AddUnique(SpawnAppearance.ToSoftObjectPath());
	}
	EnemyClassLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Assets,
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
			if (!SpawnAppearance.IsNull() && !SpawnAppearance.Get())
			{
				UE_LOG(LogTer, Warning, TEXT("Enemy spawner %s failed to load appearance %s; spawning without it."),
					*GetPathName(), *SpawnAppearance.ToString());
			}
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
	if (!HasAuthority() || bEndingPlay || bResetRequested || bDeathNotified || bCombatReady || bAppearanceInProgress
		|| !IsValid(Enemy) || Enemy != SpawnedEnemy || Enemy->IsActorBeingDestroyed())
	{
		return;
	}
	bCombatReady = true;
	OnSpawnedEnemyCombatReady.Broadcast(Enemy);
	NotifySpawnStateChanged();
}

// 스포너 설정의 강제 인식 경로. 이벤트 Spawn Action 옵션과는 별개이며, 적 종류는 인식 인터페이스로만 구분한다.
bool ATerEnemySpawner::ForceDetectSpawnedEnemy(ATerCharacter* Player)
{
	if (!HasAuthority() || !bCombatReady || !IsValid(SpawnedEnemy) || SpawnedEnemy->IsActorBeingDestroyed() || !IsValid(Player))
	{
		return false;
	}

	ITerEventPlayerDetection* Detection = Cast<ITerEventPlayerDetection>(SpawnedEnemy);
	if (!Detection || !Detection->ForceDetectPlayer(Player))
	{
		UE_LOG(LogTer, Warning, TEXT("Enemy spawner %s: %s could not force-detect the player (%s)."), *GetPathName(),
			*GetNameSafe(SpawnedEnemy->GetClass()), Detection ? TEXT("request rejected") : TEXT("no ITerEventPlayerDetection"));
		return false;
	}
	return true;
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
	InvalidateSpawnAppearance();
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
	const bool bResetSpawn = bResetRequested;
	bResetRequested = false;
	bInitialized = true;
	DestroySpawnedEnemy();
	if (bEndingPlay || IsActorBeingDestroyed() || IsCompleted()) return;
	bDeathNotified = false;

	const bool bDropPodClass = Class->IsChildOf(ATerDropPod::StaticClass());
	const bool bSpawnAnim = SpawnAppearance.Get() && SpawnAppearance.Get()->IsA<UTerSpawnAppearance_SpawnAnim>();
	if (bDropPodClass != bSpawnAnim)
	{
		UE_LOG(LogTer, Error, TEXT("Enemy spawner %s must pair a DropPod class with a SpawnAnim definition."), *GetPathName());
		FailSpawn();
		return;
	}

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
	AssignDeathDrop(Enemy);

	TWeakObjectPtr<UTerObjectiveTargetComponent> DeferredObjectiveTarget;
	if (ITerSummoningPawn* Summoner = Cast<ITerSummoningPawn>(Enemy))
	{
		FTerSummoningContext Context;
		if (!ObjectiveTargetId.IsNone())
		{
			// Hand out the reference now and keep registration after FinishSpawning.
			UTerObjectiveTargetComponent* ObjectiveTarget = NewObject<UTerObjectiveTargetComponent>(Enemy);
			ObjectiveTarget->bAutoRegister = false;
			DeferredObjectiveTarget = ObjectiveTarget;
			Context.SpawnerObjective = DeferredObjectiveTarget;
		}

		const TWeakObjectPtr<APawn> SummonerReference(Enemy);
		Context.AssignDeathDrop = TDelegate<void(APawn&)>::CreateWeakLambda(
			this, [this, SummonerReference](APawn& Summon)
			{
				const APawn* CurrentSummoner = SummonerReference.Get();
				if (HasAuthority() && !bEndingPlay && !bResetRequested && CurrentSummoner &&
					SpawnedEnemy == CurrentSummoner && !CurrentSummoner->IsActorBeingDestroyed() &&
					IsValid(&Summon) && !Summon.IsActorBeingDestroyed())
				{
					AssignDeathDrop(&Summon);
				}
			});
		Context.ReleaseDropReservation = TDelegate<void(APawn&)>::CreateWeakLambda(
			this, [this](APawn& Summon)
			{
				TakeDeathDropReservation(&Summon);
			});

		Summoner->InitializeSummoningContext(Context);
		if (bEndingPlay || IsActorBeingDestroyed() || !IsValid(Enemy) || SpawnedEnemy != Enemy)
		{
			return;
		}
	}

	Enemy->FinishSpawning(WorldTransform);
	if (bEndingPlay || IsActorBeingDestroyed() || !IsValid(Enemy) || SpawnedEnemy != Enemy) return;
	if (AAIController* Controller = Cast<AAIController>(Enemy->GetController()))
	{
		SpawnedController = Controller;
	}

	const bool bSummoningPawn = Enemy->GetClass()->ImplementsInterface(UTerSummoningPawn::StaticClass());
	const bool bSelfDrivenEnemy = Enemy->GetClass()->ImplementsInterface(UTerSelfDrivenEnemy::StaticClass());
	if (!SpawnedController && !bSummoningPawn && !bSelfDrivenEnemy)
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
	// Attach before the death check: its observers may reset or destroy this spawn synchronously.
	if (!ObjectiveTargetId.IsNone())
	{
		UTerObjectiveTargetComponent* ObjectiveTarget = DeferredObjectiveTarget.Get();
		if (!ObjectiveTarget)
		{
			ObjectiveTarget = NewObject<UTerObjectiveTargetComponent>(Enemy);
		}

		ObjectiveTarget->bAutoRegister = true;
		ObjectiveTarget->TargetId = ObjectiveTargetId;
		ObjectiveTarget->bDetectReach = false;
		// Reach detection is off; a zero box keeps actor bounds (spawn dither reach) unchanged.
		ObjectiveTarget->InitBoxExtent(FVector::ZeroVector);
		ObjectiveTarget->SetupAttachment(Enemy->GetRootComponent());

		ObjectiveTarget->RegisterComponent();
		if (bEndingPlay || bResetRequested || !IsValid(Enemy) || SpawnedEnemy != Enemy)
		{
			return;
		}
	}
	EnemyAbilitySystem = ASC;
	EnemyDeathHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved)
		.AddUObject(this, &ThisClass::HandleEnemyDeath);
	HandleEnemyDeath(TerCombatGameplayTags::State_Dead, ASC->GetTagCount(TerCombatGameplayTags::State_Dead));
	BeginSpawnAppearance(Enemy, bSummoningPawn, bResetSpawn);
}

void ATerEnemySpawner::BeginSpawnAppearance(APawn* Enemy, bool bSummoningPawn, bool bResetSpawn)
{
	if (bEndingPlay || bResetRequested || bDeathNotified || !IsValid(Enemy) || Enemy != SpawnedEnemy)
	{
		return;
	}
	if (bSummoningPawn)
	{
		AppearanceMaterial.Reset();
	}

	const bool bReleaseAppearance = AppearanceMaterial.IsValid();
	const UTerSpawnAppearanceDefinition* Definition = SpawnAppearance.Get();
	const bool bSkipAppearance = bResetSpawn && !bReplayAppearanceOnReset;
	const bool bInvalidDuration = Definition &&
		(!FMath::IsFinite(Definition->MaxDuration) || Definition->MaxDuration <= 0.0f);
	if (!bReleaseAppearance && (!Definition || bSkipAppearance || (bSummoningPawn && bInvalidDuration)))
	{
		if (Definition)
		{
			if (!bSkipAppearance)
			{
				UE_LOG(LogTer, Warning, TEXT("Enemy spawner %s: appearance has invalid MaxDuration."), *GetPathName());
			}
			Definition->SkipAppearance(Enemy);
		}

		NotifyCombatReady(Enemy);
		return;
	}

	const uint64 Generation = ++AppearanceGeneration;
	bAppearanceInProgress = true;
	const auto GetController = [this]()
	{
		return SpawnedController.Get();
	};
	const auto IsCurrent = [this, Generation, Enemy]()
	{
		return IsCurrentAppearance(Generation, Enemy);
	};
	if (!AppearanceLock.Begin(*EnemyAbilitySystem.Get(), GetController, IsCurrent))
	{
		return;
	}

	if (bReleaseAppearance)
	{
		UTerTransitionDitherComponent* Dither = ApplyReleaseAppearance(Enemy);
		if (!IsCurrent())
		{
			return;
		}

		const double Remaining = Dither ? Dither->GetEndTime() - GetWorld()->GetTimeSeconds() : 0.0;
		if (Remaining <= 0.0)
		{
			FinishSpawnAppearance(Generation);
			return;
		}

		const FTimerDelegate Finish = FTimerDelegate::CreateWeakLambda(this, [this, Generation]()
		{
			FinishSpawnAppearance(Generation);
		});
		GetWorldTimerManager().SetTimer(AppearanceTimer, Finish, static_cast<float>(Remaining), false);
		return;
	}

	if (bInvalidDuration)
	{
		UE_LOG(LogTer, Warning, TEXT("Enemy spawner %s: appearance has invalid MaxDuration."), *GetPathName());
		FinishSpawnAppearance(Generation);
		return;
	}

	const FSimpleDelegate Finished = FSimpleDelegate::CreateWeakLambda(this, [this, Generation]()
	{
		FinishSpawnAppearance(Generation);
	});
	const TWeakObjectPtr<APawn> WeakEnemy = Enemy;
	const TWeakObjectPtr<const UTerSpawnAppearanceDefinition> WeakDefinition = Definition;
	const FTimerDelegate Timeout = FTimerDelegate::CreateUObject(this, &ThisClass::HandleAppearanceTimeout,
		Generation, WeakEnemy, WeakDefinition);

	GetWorldTimerManager().SetTimer(AppearanceTimer, Timeout, Definition->MaxDuration, false);
	if (!Definition->StartAppearance(Enemy, Finished))
	{
		FinishSpawnAppearance(Generation);
	}
}

bool ATerEnemySpawner::IsCurrentAppearance(uint64 Generation, const APawn* Enemy) const
{
	return bAppearanceInProgress && Generation == AppearanceGeneration && Enemy == SpawnedEnemy && IsValid(Enemy);
}

void ATerEnemySpawner::HandleAppearanceTimeout(uint64 Generation, TWeakObjectPtr<APawn> Enemy,
	TWeakObjectPtr<const UTerSpawnAppearanceDefinition> Definition)
{
	APawn* CurrentEnemy = Enemy.Get();
	if (!IsCurrentAppearance(Generation, CurrentEnemy))
	{
		return;
	}

	// The one-shot timer is already expiring. A synchronous completion must not clear its running delegate.
	AppearanceTimer.Invalidate();
	const UTerSpawnAppearanceDefinition* TimedOutDefinition = Definition.Get();
	if (TimedOutDefinition && !bEndingPlay && !bResetRequested && !bDeathNotified &&
		!CurrentEnemy->IsActorBeingDestroyed())
	{
		TimedOutDefinition->OnAppearanceTimedOut(CurrentEnemy);
	}
	if (IsCurrentAppearance(Generation, Enemy.Get()))
	{
		FinishSpawnAppearance(Generation);
	}
}

void ATerEnemySpawner::FinishSpawnAppearance(uint64 Generation)
{
	if (!bAppearanceInProgress || Generation != AppearanceGeneration)
	{
		return;
	}
	// Invalidate before any delegate, ResumeLogic or readiness observer can reenter.
	bAppearanceInProgress = false;
	GetWorldTimerManager().ClearTimer(AppearanceTimer);

	const TWeakObjectPtr<APawn> Enemy = SpawnedEnemy;
	if (bEndingPlay || bResetRequested || bDeathNotified || !Enemy.IsValid() || Enemy->IsActorBeingDestroyed())
	{
		AppearanceLock.Reset();
		return;
	}

	const auto IsCurrent = [this, Generation, Enemy]()
	{
		return Generation == AppearanceGeneration && Enemy.IsValid() && Enemy.Get() == SpawnedEnemy;
	};
	if (AppearanceLock.End(EnemyAbilitySystem.Get(), IsCurrent))
	{
		NotifyCombatReady(Enemy.Get());
	}
}

void ATerEnemySpawner::InvalidateSpawnAppearance()
{
	++AppearanceGeneration;
	bAppearanceInProgress = false;
	GetWorldTimerManager().ClearTimer(AppearanceTimer);
	AppearanceLock.Reset();
}

UTerTransitionDitherComponent* ATerEnemySpawner::ApplyReleaseAppearance(APawn* Enemy)
{
	UMaterialInterface* Material = AppearanceMaterial.Get();
	AppearanceMaterial.Reset();
	if (!Material || !IsValid(Enemy) || AppearanceSpeed <= 0.0f)
	{
		return nullptr;
	}
	// The front starts at the enemy's near side so the dither begins at once, sweeping away from the origin (the player).
	FVector Center;
	FVector Extent;
	Enemy->GetActorBounds(false, Center, Extent);
	const double Near = FMath::Max(FVector::Dist(Center, AppearanceOrigin) - Extent.Size(), 0.0);
	return UTerTransitionDitherComponent::Begin(Enemy, Material, AppearanceOrigin, GetWorld()->GetTimeSeconds() - Near / AppearanceSpeed,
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
	ClearDeathDropReservations();
	InvalidateSpawnAppearance();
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
	if (Actor != SpawnedEnemy)
	{
		return;
	}

	ClearDeathDropReservations();
	InvalidateSpawnAppearance();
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

bool ATerEnemySpawner::HasLimitedDropEntries() const
{
	return DropEntries.ContainsByPredicate([](const FTerEnemyDropEntry& Entry)
	{
		return Entry.MaxTotalCount > 0;
	});
}

void ATerEnemySpawner::AssignDeathDrop(APawn* Enemy)
{
	ITerDeathDropSource* Source = Cast<ITerDeathDropSource>(Enemy);
	if (!Source || DropEntries.IsEmpty())
	{
		return;
	}

	const UTerWorldProgressSubsystem* Progress = nullptr;
	FGuid SpawnerId;
	if (ProgressComponent && ProgressComponent->IsPersistentParticipant())
	{
		Progress = GetWorld()->GetSubsystem<UTerWorldProgressSubsystem>();
		SpawnerId = ProgressComponent->GetPersistentId();
	}

	FTerPendingDrop Drop;
	Drop.PickupClass = DropPickupClass;
	Drop.Spawner = this;
	TSet<FPrimaryAssetId> ReservedItems;
	for (const FTerEnemyDropEntry& Entry : DropEntries)
	{
		if (MaxItemsPerKill > 0 && Drop.Items.Num() >= MaxItemsPerKill)
		{
			break;
		}

		if (!IsValid(Entry.Item) || Entry.Quantity <= 0 || Entry.Probability <= 0.0f)
		{
			continue;
		}

		FPrimaryAssetId ItemId;
		if (Entry.MaxTotalCount > 0)
		{
			ItemId = Entry.Item->GetPrimaryAssetId();
			if (!Progress || !Progress->IsProgressReady() || !ItemId.IsValid() || ReservedItems.Contains(ItemId))
			{
				continue;
			}

			int64 Count = Progress->GetDropCount(SpawnerId, ItemId);
			Count += ReleasingDropItems.FindRef(ItemId);
			for (const auto& Reservation : ReservedDropItemsByEnemy)
			{
				if (Reservation.Value.Contains(ItemId))
				{
					++Count;
				}
			}

			if (Count >= Entry.MaxTotalCount)
			{
				continue;
			}
		}

		if (Entry.Probability < 1.0f && FMath::FRand() >= Entry.Probability)
		{
			continue;
		}

		FTerItemGrant& Grant = Drop.Items.AddDefaulted_GetRef();
		Grant.Definition = Entry.Item;
		Grant.Quantity = Entry.Quantity;
		if (ItemId.IsValid())
		{
			ReservedItems.Add(ItemId);
		}
	}

	if (!ReservedItems.IsEmpty())
	{
		ReservedDropItemsByEnemy.Add(TWeakObjectPtr<AActor>(Enemy), MoveTemp(ReservedItems));
		Enemy->OnDestroyed.AddUniqueDynamic(this, &ThisClass::HandleDropSourceDestroyed);
		Enemy->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleDropSourceEndPlay);
	}

	Source->SetPendingDrop(Drop);
}

void ATerEnemySpawner::ClearDeathDropReservations()
{
	for (const auto& Reservation : ReservedDropItemsByEnemy)
	{
		if (AActor* Enemy = Reservation.Key.Get())
		{
			Enemy->OnDestroyed.RemoveDynamic(this, &ThisClass::HandleDropSourceDestroyed);
			Enemy->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleDropSourceEndPlay);
		}
	}

	ReservedDropItemsByEnemy.Reset();
}

TSet<FPrimaryAssetId> ATerEnemySpawner::TakeDeathDropReservation(AActor* Enemy)
{
	TSet<FPrimaryAssetId> ReservedItems;
	if (ReservedDropItemsByEnemy.RemoveAndCopyValue(TWeakObjectPtr<AActor>(Enemy), ReservedItems))
	{
		Enemy->OnDestroyed.RemoveDynamic(this, &ThisClass::HandleDropSourceDestroyed);
		Enemy->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleDropSourceEndPlay);
	}

	return ReservedItems;
}

void ATerEnemySpawner::HandleDropSourceDestroyed(AActor* Actor)
{
	TakeDeathDropReservation(Actor);
}

void ATerEnemySpawner::HandleDropSourceEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason)
{
	TakeDeathDropReservation(Actor);
}

TSet<FPrimaryAssetId> ATerEnemySpawner::BeginDeathDropRelease(AActor* Enemy, FGuid& OutSpawnerId,
	uint64& OutSnapshotGeneration)
{
	TSet<FPrimaryAssetId> ReservedItems = TakeDeathDropReservation(Enemy);
	if (ReservedItems.IsEmpty() || !ProgressComponent)
	{
		return {};
	}

	const UTerWorldProgressSubsystem* Progress = GetWorld()->GetSubsystem<UTerWorldProgressSubsystem>();
	if (!Progress)
	{
		return {};
	}

	OutSpawnerId = ProgressComponent->GetPersistentId();
	OutSnapshotGeneration = Progress->GetDropSnapshotGeneration();
	for (const FPrimaryAssetId& ItemId : ReservedItems)
	{
		++ReleasingDropItems.FindOrAdd(ItemId);
	}

	return ReservedItems;
}

void ATerEnemySpawner::FinishDeathDropRelease(const TSet<FPrimaryAssetId>& ReleasedItems, FGuid SpawnerId,
	uint64 DropSnapshotGeneration, bool bPickupSpawned)
{
	UTerWorldProgressSubsystem* Progress = GetWorld()->GetSubsystem<UTerWorldProgressSubsystem>();
	for (const FPrimaryAssetId& ItemId : ReleasedItems)
	{
		int32& InFlightCount = ReleasingDropItems.FindChecked(ItemId);
		--InFlightCount;
		if (InFlightCount == 0)
		{
			ReleasingDropItems.Remove(ItemId);
		}

		if (bPickupSpawned && Progress)
		{
			Progress->RecordDrop(SpawnerId, ItemId, DropSnapshotGeneration);
		}
	}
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
	InvalidateSpawnAppearance();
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
