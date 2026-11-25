#include "Player/Feature/TerFeatureAccessComponent.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/Feature/TerMenuAccessTags.h"
#include "Player/TerPlayerState.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveSectionSerialization.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerFeatureAccessComponent)

UTerFeatureAccessComponent::UTerFeatureAccessComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerFeatureAccessComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!GetOwner()->HasAuthority())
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
}

void UTerFeatureAccessComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bGuideEndingPlay = true;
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
	CancelGuide(GuideOwnerId);
}

void UTerFeatureAccessComponent::LockFeatures(const FGameplayTagContainer& Features)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	FGameplayTagContainer Updated = LockedFeatures;
	Updated.AppendTags(Features);
	SetLockedFeatures(MoveTemp(Updated));
}

void UTerFeatureAccessComponent::UnlockFeatures(const FGameplayTagContainer& Features)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	FGameplayTagContainer Updated = LockedFeatures;
	Updated.RemoveTags(Features);
	SetLockedFeatures(MoveTemp(Updated));
}

bool UTerFeatureAccessComponent::IsFeatureLocked(FGameplayTag Feature) const
{
	return LockedFeatures.HasTagExact(Feature);
}

void UTerFeatureAccessComponent::SetLockedFeatures(FGameplayTagContainer NewLockedFeatures)
{
	if (LockedFeatures == NewLockedFeatures)
	{
		return;
	}

	LockedFeatures = MoveTemp(NewLockedFeatures);
	if (ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
		PlayerState && UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerFeatureAccessChangedMessage Message;
		Message.PlayerState = PlayerState;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(
			TerMenuAccessTags::Message_FeatureAccessChanged, Message);
	}
}

FName UTerFeatureAccessComponent::GetSaveCategory() const
{
	return FName(TEXT("Player"));
}

FName UTerFeatureAccessComponent::GetSaveSectionName() const
{
	return FName(TEXT("FeatureAccess"));
}

int32 UTerFeatureAccessComponent::GetSaveSectionVersion() const
{
	return 1;
}

bool UTerFeatureAccessComponent::CaptureSaveData(FString& OutDataJson, FString& OutError) const
{
	FTerFeatureAccessSaveData Data;
	Data.LockedFeatures = LockedFeatures;
	return FTerSaveSectionSerialization::StructToJson(
		FTerFeatureAccessSaveData::StaticStruct(), &Data, OutDataJson, OutError);
}

bool UTerFeatureAccessComponent::CollectSaveAssets(const FString& DataJson, const bool bResetToDefault,
	const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const
{
	return true;
}

bool UTerFeatureAccessComponent::PrepareSaveData(const FString& DataJson, const bool bResetToDefault, FString& OutError)
{
	DiscardPreparedSaveData();
	OutError.Reset();

	FTerFeatureAccessSaveData Data;
	if (!bResetToDefault && !FTerSaveSectionSerialization::JsonToStruct(
		DataJson, FTerFeatureAccessSaveData::StaticStruct(), &Data, OutError))
	{
		return false;
	}

	PreparedSaveData.Emplace(MoveTemp(Data));
	return true;
}

bool UTerFeatureAccessComponent::ValidatePreparedSaveData(FString& OutError) const
{
	if (!PreparedSaveData.IsSet())
	{
		OutError = TEXT("Feature access data has not been prepared.");
		return false;
	}

	return true;
}

void UTerFeatureAccessComponent::ApplyPreparedSaveData()
{
	if (!PreparedSaveData.IsSet())
	{
		return;
	}

	FGameplayTagContainer NewLockedFeatures = MoveTemp(PreparedSaveData->LockedFeatures);
	DiscardPreparedSaveData();
	SetLockedFeatures(MoveTemp(NewLockedFeatures));
}

void UTerFeatureAccessComponent::DiscardPreparedSaveData()
{
	PreparedSaveData.Reset();
}
