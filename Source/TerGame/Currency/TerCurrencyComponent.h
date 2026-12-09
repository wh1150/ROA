#pragma once

#include "Components/ActorComponent.h"
#include "Currency/TerNuxGainSource.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Save/TerSaveSectionParticipant.h"
#include "TerCurrencyComponent.generated.h"

class UTerSaveGameSubsystem;
struct FGameplayTag;
struct FTerEnemyDeathMessage;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerNuxChanged, int32, OldNux, int32, NewNux);

USTRUCT()
struct FTerCurrencySaveData
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Nux = 0;
};

/**
 * PlayerState-owned N.U.X. Gains from enemy deaths automatically.
 * Changing the amount never saves by itself; the value is written whenever the game saves (manual, rest, skill learn...).
 * Anywhere: UTerCurrencyComponent::GetCurrency(this) or the "Get Currency" Blueprint node.
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCurrencyComponent : public UActorComponent, public ITerSaveSectionParticipant
{
	GENERATED_BODY()

public:
	UTerCurrencyComponent();

	/** The first local player's currency, or null before its PlayerState exists. */
	UFUNCTION(BlueprintPure, Category="Ter|Currency", meta=(WorldContext="WorldContextObject"))
	static UTerCurrencyComponent* GetCurrency(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category="Ter|Currency")
	int32 GetNux() const { return Nux; }

	UFUNCTION(BlueprintPure, Category="Ter|Currency")
	bool CanAffordNux(int32 Amount) const { return Amount <= 0 || Nux >= Amount; }

	/** Negative or zero amounts are ignored. Clamped to int32 max. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Currency")
	void AddNux(int32 Amount);

	/** Grants currency immediately and reports the amount actually added for presentation. */
	void GrantNux(int32 Amount, const FTerNuxGainSource& Source);

	/** Spends only when the full amount is available; returns false and changes nothing otherwise. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Currency")
	bool TrySpendNux(int32 Amount);

	UPROPERTY(BlueprintAssignable, Category="Ter|Currency")
	FTerNuxChanged OnNuxChanged;

	virtual FName GetSaveCategory() const override;
	virtual FName GetSaveSectionName() const override;
	virtual int32 GetSaveSectionVersion() const override { return 1; }
	virtual bool CaptureSaveData(FString& OutDataJson, FString& OutError) const override;
	virtual bool CollectSaveAssets(const FString& DataJson, bool bResetToDefault,
		const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const override;
	virtual bool PrepareSaveData(const FString& DataJson, bool bResetToDefault, FString& OutError) override;
	virtual bool ValidatePreparedSaveData(FString& OutError) const override;
	virtual void ApplyPreparedSaveData() override;
	virtual void DiscardPreparedSaveData() override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	void SetNux(int32 NewNux);
	void HandleEnemyDeath(FGameplayTag Channel, const FTerEnemyDeathMessage& Message);
	UTerSaveGameSubsystem* GetSaveSubsystem() const;

	UFUNCTION()
	void OnRep_Nux(int32 OldNux);

	UPROPERTY(ReplicatedUsing=OnRep_Nux, BlueprintReadOnly, Category="Ter|Currency", meta=(AllowPrivateAccess="true"))
	int32 Nux = 0;

	TOptional<int32> PreparedNux;
	FGameplayMessageListenerHandle EnemyDeathListener;
};
