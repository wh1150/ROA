#include "Player/Tutorial/TerTutorialComponent.h"

#include "CommonUISubsystemBase.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Interaction/TerRestTypes.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemMessages.h"
#include "Items/TerItemTags.h"
#include "Player/Component/TerPlayerDebugComponent.h"
#include "Player/Feature/TerFeatureAccessComponent.h"
#include "Player/Feature/TerMenuAccessTags.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPopupMessages.h"
#include "Player/TerPlayerTags.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveSectionSerialization.h"
#include "TerLogChannels.h"
#include "TimerManager.h"
#include "UI/FrontEnd/TerInventoryScreen.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerTutorialComponent)

namespace TerTutorialComponentPrivate
{
	const FName InventoryEntryInputReason(TEXT("Ter.Tutorial.InventoryEntry"));
	constexpr float InventoryEntryTimeoutSeconds = 15.0f;
}

UTerTutorialComponent::UTerTutorialComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerTutorialComponent::BeginPlay()
{
	Super::BeginPlay();
	bGuideEndingPlay = false;

	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
	if (!PlayerState || !PlayerState->HasAuthority())
	{
		return;
	}

	if (UGameInstance* GameInstance = GetWorld()->GetGameInstance())
	{
		if (UTerSaveGameSubsystem* Saves = GameInstance->GetSubsystem<UTerSaveGameSubsystem>())
		{
			Saves->RegisterSaveSectionParticipant(this);
		}
	}

	ATerPlayerController* Player = Cast<ATerPlayerController>(PlayerState->GetPlayerController());
	if (Player)
	{
		PlayerController = Player;
		RestMenuActivatedHandle = Player->OnRestMenuActivated().AddUObject(this, &ThisClass::HandleRestMenuActivated);
		Player->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandlePlayerEndPlay);
	}

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(this);
		ItemAcquiredListener = Messages.RegisterListener(
			TerItemTags::Message_Acquired, this, &ThisClass::HandleItemAcquired);
		RestPointActivatedListener = Messages.RegisterListener(
			TerPlayerTags::Message_Rest_PointActivated, this, &ThisClass::HandleRestPointActivated);
		PopupAckListener = Messages.RegisterListener(
			TerPlayerTags::Message_Popup_Acknowledged, this, &ThisClass::HandlePopupAcknowledged);
		PopupClosedListener = Messages.RegisterListener(
			TerPlayerTags::Message_Popup_Closed, this, &ThisClass::HandlePopupClosed);
	}
}

void UTerTutorialComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bGuideEndingPlay = true;
	FinishTutorial(ActiveTutorialRunId);

	if (ATerPlayerController* Player = PlayerController.Get())
	{
		Player->OnRestMenuActivated().Remove(RestMenuActivatedHandle);
		Player->OnEndPlay.RemoveDynamic(this, &ThisClass::HandlePlayerEndPlay);
	}
	RestMenuActivatedHandle.Reset();
	PlayerController.Reset();
	ItemAcquiredListener.Unregister();
	RestPointActivatedListener.Unregister();
	PopupAckListener.Unregister();
	PopupClosedListener.Unregister();

	const UWorld* World = GetWorld();
	if (UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr)
	{
		if (UTerSaveGameSubsystem* Saves = GameInstance->GetSubsystem<UTerSaveGameSubsystem>())
		{
			Saves->UnregisterSaveSectionParticipant(this);
		}
	}

	DiscardPreparedSaveData();
	Super::EndPlay(EndPlayReason);
}

void UTerTutorialComponent::HandlePlayerEndPlay(AActor* Actor, EEndPlayReason::Type Reason)
{
	FinishTutorial(ActiveTutorialRunId);
}

ATerPlayerController* UTerTutorialComponent::GetLocalAuthorityPlayer() const
{
	ATerPlayerController* Player = PlayerController.Get();
	if (!Player || Player->IsActorBeingDestroyed() || Player->GetPlayerState<ATerPlayerState>() != GetOwner()
		|| !Player->IsLocalController() || !Player->GetLocalPlayer() || !Player->HasAuthority()
		|| Player->IsTransitionInputBlocked() || Player->IsLeaveGamePending())
	{
		return nullptr;
	}

	return Player;
}

void UTerTutorialComponent::HandleItemAcquired(FGameplayTag, const FTerItemAcquiredMessage& Message)
{
	if (Message.PlayerState.Get() != GetOwner())
	{
		return;
	}

	for (const FTerItemGrant& Item : Message.Items)
	{
		if (Item.Definition && Item.Definition->FindFragment<UTerItemFragment_Equippable>())
		{
			QueueTutorial(ETerTutorialTrigger::EquipmentPickedUp);
			return;
		}
	}
}

void UTerTutorialComponent::HandleRestPointActivated(FGameplayTag, const FTerRestPointActivatedMessage& Message)
{
	if (Message.PlayerState.Get() == GetOwner())
	{
		QueueTutorial(ETerTutorialTrigger::RestPointActivated);
	}
}

void UTerTutorialComponent::HandleRestMenuActivated()
{
	QueueTutorial(ETerTutorialTrigger::RestMenuActivated);
}

void UTerTutorialComponent::QueueTutorial(ETerTutorialTrigger Trigger)
{
	UWorld* World = GetWorld();
	if (bGuideEndingPlay || !ActiveTutorialId.IsNone() || !TutorialTable || !World || !GetLocalAuthorityPlayer())
	{
		return;
	}
	// --- 디버그 Disable Tutorials: 시작하지 않고 완료로도 기록하지 않는다.
	const APlayerState* OwnerState = GetOwner<APlayerState>();
	if (UTerPlayerDebugComponent::AreTutorialsDisabled(OwnerState ? OwnerState->GetPawn() : nullptr))
	{
		return;
	}

	for (const FName TutorialId : TutorialTable->GetRowNames())
	{
		if (IsTutorialCompleted(TutorialId))
		{
			continue;
		}

		const FTerTutorialRow* Row = TutorialTable->FindRow<FTerTutorialRow>(TutorialId, TEXT("Tutorial"));
		if (Row && Row->Trigger == Trigger)
		{
			ActiveTutorialId = TutorialId;
			ActiveTutorialRunId = FGuid::NewGuid();
			ActiveTutorialRow = *Row;

			const float DelaySeconds = Row->TriggerDelaySeconds;
			if (FMath::IsFinite(DelaySeconds) && DelaySeconds > 0.0f)
			{
				const FTimerDelegate Start = FTimerDelegate::CreateUObject(
					this, &ThisClass::StartTutorial, ActiveTutorialRunId);
				World->GetTimerManager().SetTimer(StartDelayTimer, Start, DelaySeconds, false);
			}
			else
			{
				StartTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(
					this, &ThisClass::StartQueuedTutorial, GFrameCounter, ActiveTutorialRunId));
			}
			return;
		}
	}
}

bool UTerTutorialComponent::StartQueuedTutorial(float, uint64 QueuedFrame, FGuid RunId)
{
	if (RunId != ActiveTutorialRunId)
	{
		return false;
	}

	// The core ticker can run after the world tick in the same frame.
	if (GFrameCounter == QueuedFrame)
	{
		return true;
	}

	StartTicker.Reset();
	StartTutorial(RunId);
	return false;
}

void UTerTutorialComponent::StartTutorial(FGuid RunId)
{
	if (!RunId.IsValid() || ActiveTutorialRunId != RunId)
	{
		return;
	}

	const bool bDelayed = StartDelayTimer.IsValid();
	StartDelayTimer.Invalidate();
	ATerPlayerController* Player = GetLocalAuthorityPlayer();
	if (!Player || bGuideEndingPlay)
	{
		FinishTutorial(RunId);
		return;
	}

	if (bDelayed && ActiveTutorialRow.Trigger == ETerTutorialTrigger::RestMenuActivated
		&& !Player->IsRestMenuOpen())
	{
		FinishTutorial(RunId);
		return;
	}

	// The row is recorded once execution starts, even if presentation fails.
	CompletedTutorials.AddUnique(ActiveTutorialId);

	if (!ActiveTutorialRow.UnlockFeatures.IsEmpty())
	{
		UTerFeatureAccessComponent* Access = GetOwner()->FindComponentByClass<UTerFeatureAccessComponent>();
		if (!Access)
		{
			FinishTutorial(RunId);
			return;
		}

		const FGameplayTagContainer UnlockFeatures = ActiveTutorialRow.UnlockFeatures;
		Access->UnlockFeatures(UnlockFeatures);
		if (ActiveTutorialRunId != RunId)
		{
			return;
		}
	}

	if (ActiveTutorialRow.PopupId.IsNone())
	{
		ContinueTutorial(RunId);
	}
	else
	{
		ShowTutorialPopup(RunId, *Player);
	}
}

void UTerTutorialComponent::ContinueTutorial(FGuid RunId)
{
	if (!RunId.IsValid() || ActiveTutorialRunId != RunId)
	{
		return;
	}

	ATerPlayerController* Player = GetLocalAuthorityPlayer();
	if (!Player)
	{
		FinishTutorial(RunId);
		return;
	}

	const FGameplayTag Screen = ActiveTutorialRow.Screen;
	if (Screen.IsValid())
	{
		const bool bHasInventoryEntrySlot = Screen == TerMenuAccessTags::Screen_Inventory
			&& ActiveTutorialRow.InventoryEntrySlot.IsValid();
		if (bHasInventoryEntrySlot)
		{
			if (!BeginInventoryEntry(*Player))
			{
				FinishTutorial(RunId);
				return;
			}
			Player->SetPendingInventoryEntrySlot(ActiveTutorialRow.InventoryEntrySlot);
		}

		FText BlockedReason;
		if (!TryOpenTutorialScreen(*Player, Screen, BlockedReason))
		{
			UE_LOG(LogTer, Warning, TEXT("Tutorial '%s' could not open screen '%s': %s"),
				*ActiveTutorialId.ToString(), *Screen.ToString(), *BlockedReason.ToString());
			FinishTutorial(RunId);
			return;
		}
		if (bHasInventoryEntrySlot)
		{
			return;
		}
	}

	ContinueAfterOpeningScreen(RunId);
}

bool UTerTutorialComponent::TryOpenTutorialScreen(
	ATerPlayerController& Player, FGameplayTag Screen, FText& OutBlockedReason) const
{
	if (Screen == TerMenuAccessTags::Screen_SkillTree
		&& (ActiveTutorialRow.Trigger == ETerTutorialTrigger::RestMenuActivated || Player.IsRestMenuOpen()))
	{
		return Player.TryOpenTutorialRestSkillTree(&OutBlockedReason);
	}

	return Player.TryOpenMenuScreen(Screen, ETerMenuOpenSource::Event, &OutBlockedReason);
}

void UTerTutorialComponent::ContinueAfterOpeningScreen(FGuid RunId)
{
	if (!RunId.IsValid() || ActiveTutorialRunId != RunId)
	{
		return;
	}

	const FName GuideId = ActiveTutorialRow.GuideId;
	if (GuideId.IsNone())
	{
		const FName PopupId = ActiveTutorialRow.PopupId;
		if (!PopupId.IsNone() && GuideTable && GuideTable->FindRow<FTerUIGuideRow>(PopupId, TEXT("UI Guide"), false))
		{
			UE_LOG(LogTer, Warning, TEXT("Tutorial '%s' has no GuideId. '%s' matches a row in GuideTable but is assigned to PopupId."),
				*ActiveTutorialId.ToString(), *PopupId.ToString());
		}
		FinishTutorial(RunId);
		return;
	}

	const bool bStarted = StartGuide(RunId, GuideId, ActiveTutorialRow.Screen,
		FTerUIGuideFinished::CreateWeakLambda(this, [this, RunId]()
		{
			FinishTutorial(RunId);
		}));
	if (!bStarted)
	{
		FinishTutorial(RunId);
	}
}

bool UTerTutorialComponent::BeginInventoryEntry(ATerPlayerController& Player)
{
	ULocalPlayer* LocalPlayer = Player.GetLocalPlayer();
	UGameInstance* GameInstance = Player.GetGameInstance();
	UCommonUISubsystemBase* UI = GameInstance ? GameInstance->GetSubsystem<UCommonUISubsystemBase>() : nullptr;
	UWorld* World = GetWorld();
	if (!LocalPlayer || !UI || !World)
	{
		return false;
	}

	bWaitingForInventoryEntry = true;
	InventoryEntryInputPlayer = LocalPlayer;
	World->GetTimerManager().SetTimer(InventoryEntryTimeout, this, &ThisClass::HandleInventoryEntryTimeout,
		TerTutorialComponentPrivate::InventoryEntryTimeoutSeconds, false);
	UI->SetInputAllowed(false, TerTutorialComponentPrivate::InventoryEntryInputReason, *LocalPlayer);
	return true;
}

FGuid UTerTutorialComponent::GetPendingInventoryEntryRunId() const
{
	if (bWaitingForInventoryEntry)
	{
		return ActiveTutorialRunId;
	}

	return FGuid();
}

void UTerTutorialComponent::NotifyInventoryEntryResult(FGuid RunId, bool bEntered)
{
	if (!RunId.IsValid() || RunId != GetPendingInventoryEntryRunId())
	{
		return;
	}

	ClearInventoryEntry();
	if (bEntered)
	{
		ContinueAfterOpeningScreen(RunId);
	}
	else
	{
		FinishTutorial(RunId);
	}
}

void UTerTutorialComponent::HandleInventoryEntryTimeout()
{
	UE_LOG(LogTer, Warning, TEXT("Inventory tutorial '%s' did not finish entry for slot '%s'."),
		*ActiveTutorialId.ToString(), *ActiveTutorialRow.InventoryEntrySlot.ToString());
	NotifyInventoryEntryResult(GetPendingInventoryEntryRunId(), false);
}

void UTerTutorialComponent::ClearInventoryEntry()
{
	if (!bWaitingForInventoryEntry)
	{
		return;
	}

	bWaitingForInventoryEntry = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(InventoryEntryTimeout);
	}
	if (UTerInventoryScreen* Screen = InventoryEntryScreen.Get())
	{
		Screen->ClearTutorialInventoryEntry();
	}
	InventoryEntryScreen.Reset();
	if (ATerPlayerController* Player = PlayerController.Get())
	{
		Player->SetPendingInventoryEntrySlot(FGameplayTag());
	}
	if (const ULocalPlayer* LocalPlayer = InventoryEntryInputPlayer.Get())
	{
		UGameInstance* GameInstance = LocalPlayer->GetGameInstance();
		if (UCommonUISubsystemBase* UI = GameInstance ? GameInstance->GetSubsystem<UCommonUISubsystemBase>() : nullptr)
		{
			UI->SetInputAllowed(true, TerTutorialComponentPrivate::InventoryEntryInputReason, *LocalPlayer);
		}
	}
	InventoryEntryInputPlayer.Reset();
}

void UTerTutorialComponent::FinishTutorial(FGuid RunId)
{
	if (!RunId.IsValid() || ActiveTutorialRunId != RunId)
	{
		return;
	}

	ActiveTutorialRunId.Invalidate();
	ClearInventoryEntry();
	if (StartTicker.IsValid())
	{
		FTSTicker::RemoveTicker(StartTicker);
		StartTicker.Reset();
	}
	if (StartDelayTimer.IsValid())
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(StartDelayTimer);
		}
		StartDelayTimer.Invalidate();
	}

	ClearTutorialPopup(RunId, true);
	CancelGuide();

	ActiveTutorialId = NAME_None;
	ActiveTutorialRow = FTerTutorialRow();
}

bool UTerTutorialComponent::IsTutorialCompleted(FName TutorialId) const
{
	return CompletedTutorials.Contains(TutorialId);
}

FName UTerTutorialComponent::GetSaveCategory() const
{
	return FName(TEXT("Player"));
}

FName UTerTutorialComponent::GetSaveSectionName() const
{
	return FName(TEXT("Tutorial"));
}

int32 UTerTutorialComponent::GetSaveSectionVersion() const
{
	return 1;
}

bool UTerTutorialComponent::CaptureSaveData(FString& OutDataJson, FString& OutError) const
{
	FTerTutorialSaveData Data;
	Data.CompletedTutorials = CompletedTutorials;
	return FTerSaveSectionSerialization::StructToJson(
		FTerTutorialSaveData::StaticStruct(), &Data, OutDataJson, OutError);
}

bool UTerTutorialComponent::CollectSaveAssets(const FString& DataJson, bool bResetToDefault,
	const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const
{
	return true;
}

bool UTerTutorialComponent::PrepareSaveData(const FString& DataJson, bool bResetToDefault, FString& OutError)
{
	DiscardPreparedSaveData();
	OutError.Reset();

	FTerTutorialSaveData Data;
	if (!bResetToDefault && !FTerSaveSectionSerialization::JsonToStruct(
		DataJson, FTerTutorialSaveData::StaticStruct(), &Data, OutError))
	{
		return false;
	}

	PreparedSaveData.Emplace(MoveTemp(Data));
	return true;
}

bool UTerTutorialComponent::ValidatePreparedSaveData(FString& OutError) const
{
	if (!PreparedSaveData.IsSet())
	{
		OutError = TEXT("Tutorial data has not been prepared.");
		return false;
	}

	return true;
}

void UTerTutorialComponent::ApplyPreparedSaveData()
{
	if (!PreparedSaveData.IsSet())
	{
		return;
	}

	CompletedTutorials = MoveTemp(PreparedSaveData->CompletedTutorials);
	DiscardPreparedSaveData();
	FinishTutorial(ActiveTutorialRunId);
}

void UTerTutorialComponent::DiscardPreparedSaveData()
{
	PreparedSaveData.Reset();
}
