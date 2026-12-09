#include "Currency/TerCurrencyComponent.h"

#include "Combat/Message/TerEnemyDeathMessage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Currency/TerCurrencyMessages.h"
#include "Currency/TerCurrencyTags.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Player/TerPlayerState.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveSectionSerialization.h"
#include "VFX/TerArmorVFXComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerCurrencyComponent)

UTerCurrencyComponent::UTerCurrencyComponent()
{
	SetIsReplicatedByDefault(true);
}

UTerCurrencyComponent* UTerCurrencyComponent::GetCurrency(const UObject* WorldContextObject)
{
	const APlayerController* Controller = UGameplayStatics::GetPlayerController(WorldContextObject, 0);
	const APlayerState* PlayerState = Controller ? Controller->PlayerState.Get() : nullptr;
	return PlayerState ? PlayerState->FindComponentByClass<UTerCurrencyComponent>() : nullptr;
}

void UTerCurrencyComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	if (UTerSaveGameSubsystem* Saves = GetSaveSubsystem())
	{
		Saves->RegisterSaveSectionParticipant(this);
	}
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		EnemyDeathListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerCombatGameplayTags::Event_EnemyDeath, this, &ThisClass::HandleEnemyDeath);
	}
}

void UTerCurrencyComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EnemyDeathListener.Unregister();
	if (UTerSaveGameSubsystem* Saves = GetSaveSubsystem())
	{
		Saves->UnregisterSaveSectionParticipant(this);
	}
	DiscardPreparedSaveData();
	Super::EndPlay(EndPlayReason);
}

void UTerCurrencyComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UTerCurrencyComponent, Nux);
}

UTerSaveGameSubsystem* UTerCurrencyComponent::GetSaveSubsystem() const
{
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
}

void UTerCurrencyComponent::AddNux(const int32 Amount)
{
	if (Amount <= 0 || !GetOwner()->HasAuthority())
	{
		return;
	}
	SetNux(static_cast<int32>(FMath::Min<int64>(static_cast<int64>(Nux) + Amount, MAX_int32)));
}

bool UTerCurrencyComponent::TrySpendNux(const int32 Amount)
{
	if (!GetOwner()->HasAuthority() || !CanAffordNux(Amount))
	{
		return false;
	}
	if (Amount > 0)
	{
		SetNux(Nux - Amount);
	}
	return true;
}

void UTerCurrencyComponent::SetNux(const int32 NewNux)
{
	const int32 OldNux = Nux;
	Nux = FMath::Max(0, NewNux);
	if (OldNux != Nux)
	{
		OnNuxChanged.Broadcast(OldNux, Nux);
	}
}

void UTerCurrencyComponent::OnRep_Nux(const int32 OldNux)
{
	OnNuxChanged.Broadcast(OldNux, Nux);
}

void UTerCurrencyComponent::HandleEnemyDeath(FGameplayTag Channel, const FTerEnemyDeathMessage& Message)
{
	FTerNuxGainSource Source;
	if (IsValid(Message.Instigator))
	{
		Source.DeathSource = Message.Instigator;
		Source.SourceLocation = Message.Instigator->GetActorLocation();
		Source.Presentation = ETerNuxGainPresentation::Absorb;
	}

	GrantNux(FMath::RoundToInt(Message.NUX), Source);
}

void UTerCurrencyComponent::GrantNux(const int32 Amount, const FTerNuxGainSource& Source)
{
	const int32 PreviousNux = Nux;
	AddNux(Amount);

	const int32 GrantedNux = Nux - PreviousNux;
	if (GrantedNux <= 0)
	{
		return;
	}

	ATerPlayerState* PlayerState = GetOwner<ATerPlayerState>();
	if (!PlayerState)
	{
		return;
	}

	FTerNuxGainedMessage Message;
	Message.PlayerState = PlayerState;
	Message.Amount = GrantedNux;
	Message.SourceLocation = Source.SourceLocation;
	Message.Presentation = Source.Presentation;
	AActor* DeathSource = Source.DeathSource.Get();
	UTerArmorVFXComponent* DeathVFX = DeathSource ? DeathSource->FindComponentByClass<UTerArmorVFXComponent>() : nullptr;
	if (DeathVFX && DeathVFX->IsWaitingForDeathAbsorption())
	{
		// Credit the reward immediately; the death presentation cues absorption just before toppling.
		DeathVFX->OnDeathAbsorption.AddWeakLambda(this, [this, Message](const FVector Location) mutable
		{
			Message.SourceLocation = Location;
			UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerCurrencyTags::Message_NuxGained, Message);
		});
		return;
	}
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerCurrencyTags::Message_NuxGained, Message);
}

FName UTerCurrencyComponent::GetSaveCategory() const { return FName(TEXT("Player")); }
FName UTerCurrencyComponent::GetSaveSectionName() const { return FName(TEXT("Currency")); }

bool UTerCurrencyComponent::CaptureSaveData(FString& OutDataJson, FString& OutError) const
{
	FTerCurrencySaveData Data;
	Data.Nux = Nux;
	return FTerSaveSectionSerialization::StructToJson(FTerCurrencySaveData::StaticStruct(), &Data, OutDataJson, OutError);
}

bool UTerCurrencyComponent::CollectSaveAssets(const FString& DataJson, const bool bResetToDefault,
	const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const
{
	return true;
}

bool UTerCurrencyComponent::PrepareSaveData(const FString& DataJson, const bool bResetToDefault, FString& OutError)
{
	OutError.Reset();
	DiscardPreparedSaveData();
	FTerCurrencySaveData Data;
	if (!bResetToDefault && !FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerCurrencySaveData::StaticStruct(), &Data, OutError))
	{
		return false;
	}
	if (Data.Nux < 0)
	{
		OutError = FString::Printf(TEXT("Saved N.U.X %d is negative."), Data.Nux);
		return false;
	}
	PreparedNux = Data.Nux;
	return true;
}

bool UTerCurrencyComponent::ValidatePreparedSaveData(FString& OutError) const
{
	OutError.Reset();
	if (!PreparedNux.IsSet() || !GetOwner() || !GetOwner()->HasAuthority())
	{
		OutError = TEXT("Currency load requires prepared data on the authority.");
		return false;
	}
	return true;
}

void UTerCurrencyComponent::ApplyPreparedSaveData()
{
	check(PreparedNux.IsSet());
	SetNux(PreparedNux.GetValue());
}

void UTerCurrencyComponent::DiscardPreparedSaveData()
{
	PreparedNux.Reset();
}
