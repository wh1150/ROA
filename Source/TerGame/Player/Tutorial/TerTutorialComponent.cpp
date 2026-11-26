#include "Player/Tutorial/TerTutorialComponent.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemMessages.h"
#include "Items/TerItemTags.h"
#include "Player/Feature/TerFeatureAccessComponent.h"
#include "Player/Feature/TerMenuAccessTags.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPopupMessages.h"
#include "Player/TerPlayerTags.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveSectionSerialization.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerTutorialComponent)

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
		PopupAckListener = Messages.RegisterListener(
			TerPlayerTags::Message_Popup_Acknowledged, this, &ThisClass::HandlePopupAcknowledged);
		PopupClosedListener = Messages.RegisterListener(
			TerPlayerTags::Message_Popup_Closed, this, &ThisClass::HandlePopupClosed);
	}
}

void UTerTutorialComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bGuideEndingPlay = true;
	FinishTutorial(ActiveTutorialRunId, false);

	if (ATerPlayerController* Player = PlayerController.Get())
	{
		Player->OnRestMenuActivated().Remove(RestMenuActivatedHandle);
		Player->OnEndPlay.RemoveDynamic(this, &ThisClass::HandlePlayerEndPlay);
	}
	RestMenuActivatedHandle.Reset();
	PlayerController.Reset();
	ItemAcquiredListener.Unregister();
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
	FinishTutorial(ActiveTutorialRunId, false);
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

void UTerTutorialComponent::HandleRestMenuActivated()
{
	QueueTutorial(ETerTutorialTrigger::RestMenuActivated);
}

void UTerTutorialComponent::QueueTutorial(ETerTutorialTrigger Trigger)
{
	if (bGuideEndingPlay || !ActiveTutorialId.IsNone() || !TutorialTable || !GetLocalAuthorityPlayer())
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
			StartTicker = FTSTicker::GetCoreTicker().AddTicker(
				FTickerDelegate::CreateUObject(this, &ThisClass::StartQueuedTutorial, GFrameCounter));
			return;
		}
	}
}

bool UTerTutorialComponent::StartQueuedTutorial(float, uint64 QueuedFrame)
{
	// The core ticker can run after the world tick in the same frame.
	if (GFrameCounter == QueuedFrame)
	{
		return true;
	}

	StartTicker.Reset();
	const FGuid RunId = ActiveTutorialRunId;
	ATerPlayerController* Player = GetLocalAuthorityPlayer();
	if (!Player || bGuideEndingPlay)
	{
		FinishTutorial(RunId, false);
		return false;
	}

	if (!ActiveTutorialRow.UnlockFeatures.IsEmpty())
	{
		UTerFeatureAccessComponent* Access = GetOwner()->FindComponentByClass<UTerFeatureAccessComponent>();
		if (!Access)
		{
			FinishTutorial(RunId, false);
			return false;
		}

		const FGameplayTagContainer UnlockFeatures = ActiveTutorialRow.UnlockFeatures;
		Access->UnlockFeatures(UnlockFeatures);
		if (ActiveTutorialRunId != RunId)
		{
			return false;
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

	return false;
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
		FinishTutorial(RunId, false);
		return;
	}

	const FGameplayTag Screen = ActiveTutorialRow.Screen;
	if (Screen.IsValid())
	{
		ETerMenuOpenSource Source = ETerMenuOpenSource::Event;
		if (Screen == TerMenuAccessTags::Screen_SkillTree)
		{
			if (Player->IsRestMenuOpen())
			{
				Source = ETerMenuOpenSource::RestMenu;
			}
			else if (ActiveTutorialRow.Trigger == ETerTutorialTrigger::RestMenuActivated)
			{
				FinishTutorial(RunId, false);
				return;
			}
		}

		if (!Player->TryOpenMenuScreen(Screen, Source))
		{
			FinishTutorial(RunId, false);
			return;
		}
		if (ActiveTutorialRunId != RunId)
		{
			return;
		}
	}

	const FName GuideId = ActiveTutorialRow.GuideId;
	if (GuideId.IsNone())
	{
		FinishTutorial(RunId, true);
		return;
	}

	const bool bStarted = StartGuide(RunId, GuideId, Screen,
		FTerUIGuideFinished::CreateWeakLambda(this, [this, RunId](bool bCancelled)
		{
			FinishTutorial(RunId, !bCancelled);
		}));
	if (!bStarted)
	{
		FinishTutorial(RunId, false);
	}
}

void UTerTutorialComponent::FinishTutorial(FGuid RunId, bool bCompleted)
{
	if (!RunId.IsValid() || ActiveTutorialRunId != RunId)
	{
		return;
	}

	ActiveTutorialRunId.Invalidate();
	if (StartTicker.IsValid())
	{
		FTSTicker::RemoveTicker(StartTicker);
		StartTicker.Reset();
	}

	ClearTutorialPopup(RunId, true);
	CancelGuide();
	if (bCompleted)
	{
		CompletedTutorials.AddUnique(ActiveTutorialId);
	}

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
	FinishTutorial(ActiveTutorialRunId, false);
}

void UTerTutorialComponent::DiscardPreparedSaveData()
{
	PreparedSaveData.Reset();
}
