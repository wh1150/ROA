#include "World/Event/TerEventTrigger.h"

#include "Components/BoxComponent.h"
#include "GameFramework/Pawn.h"
#include "Physics/TerPhysics.h"
#include "TerLogChannels.h"
#include "World/Event/TerEventAction.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"
#include "World/Spawn/TerEnemySpawner.h"

ATerEventTrigger::ATerEventTrigger()
{
	PrimaryActorTick.bCanEverTick = false;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	SetRootComponent(TriggerBox);
	TriggerBox->InitBoxExtent(FVector(100.0f));
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));
	TriggerBox->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Overlap);
	TriggerBox->SetGenerateOverlapEvents(true);
	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);
}

void ATerEventTrigger::BeginPlay()
{
	bTriggered = false;
	bEndingPlay = false;
	Super::BeginPlay();

	if (bEndingPlay || IsActorBeingDestroyed())
	{
		return;
	}

	if (HasAuthority() && UGameplayMessageSubsystem::HasInstance(this))
	{
		ResetListener = UGameplayMessageSubsystem::Get(this).RegisterListener<FTerWorldResetMessage>(
			TerWorldResetTags::Message_Reset, this, &ThisClass::HandleWorldReset);
	}
}

void ATerEventTrigger::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	ResetListener.Unregister();
	Super::EndPlay(EndPlayReason);
}

void ATerEventTrigger::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!HasAuthority() || bEndingPlay || IsActorBeingDestroyed() || bTriggered || bExecutingActions)
	{
		return;
	}

	APawn* PlayerPawn = Cast<APawn>(OtherActor);
	if (!IsValid(PlayerPawn) || PlayerPawn->IsActorBeingDestroyed() || !PlayerPawn->IsPlayerControlled())
	{
		return;
	}

	if (IsValid(CompletionSpawner) && CompletionSpawner->IsCompleted())
	{
		return;
	}

	// Claim before callbacks: actions may synchronously cause more overlaps.
	bTriggered = true;
	TGuardValue<bool> ExecutionGuard(bExecutingActions, true);

	FTerEventExecutionContext Context;
	Context.Trigger = this;
	Context.PlayerPawn = PlayerPawn;
	Context.World = GetWorld();

	for (UTerEventAction* Action : Actions)
	{
		if (bEndingPlay || IsActorBeingDestroyed())
		{
			break;
		}

		if (!IsValid(Action))
		{
			UE_LOG(LogTer, Warning, TEXT("Event trigger %s: null action; skipping."), *GetPathName());
			continue;
		}

		if (!Action->Execute(Context))
		{
			UE_LOG(LogTer, Warning, TEXT("Event trigger %s: action %s failed; continuing with remaining actions."),
				*GetPathName(), *GetPathNameSafe(Action));
		}
	}
}

void ATerEventTrigger::HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World != GetWorld() || !HasAuthority() || bEndingPlay || IsActorBeingDestroyed())
	{
		return;
	}

	// Only rearm. Do not inspect players already inside or restore target states here.
	bTriggered = false;
}
