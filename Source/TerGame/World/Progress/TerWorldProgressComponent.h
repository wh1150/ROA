#pragma once

#include "Components/ActorComponent.h"
#include "Containers/Ticker.h"
#include "World/Progress/TerWorldProgressTypes.h"
#include "TerWorldProgressComponent.generated.h"

class UTerWorldProgressSubsystem;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerWorldProgressResolved, bool, bCompleted);

/** Opt-in placed-actor identity. Blueprint owns the actor-specific completion and restoration behavior. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerWorldProgressComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerWorldProgressComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnRegister() override;
	virtual void PostDuplicate(EDuplicateMode::Type DuplicateMode) override;

	UFUNCTION(BlueprintPure, Category="Ter|World Progress")
	FGuid GetPersistentId() const { return PersistentId; }

	UFUNCTION(BlueprintPure, Category="Ter|World Progress")
	FTerWorldProgressKey GetProgressKey() const;

	UFUNCTION(BlueprintPure, Category="Ter|World Progress")
	bool IsPersistentParticipant() const { return bRegistered; }

	UFUNCTION(BlueprintPure, Category="Ter|World Progress")
	bool IsProgressReady() const;

	UFUNCTION(BlueprintPure, Category="Ter|World Progress")
	bool IsCompleted() const;

	UFUNCTION(BlueprintCallable, Category="Ter|World Progress")
	bool RecordCompleted();

	/** Reusable rest points record their identity, without marking themselves completed. */
	UFUNCTION(BlueprintCallable, Category="Ter|World Progress")
	bool RecordAsLastRest();

	/** Initial state and each applied save/ignore-setting snapshot, after the owning Actor's BeginPlay. */
	UPROPERTY(BlueprintAssignable, Category="Ter|World Progress")
	FTerWorldProgressResolved OnProgressResolved;

#if WITH_EDITOR
	virtual void GetActorDescProperties(FPropertyPairsMap& PropertyPairsMap) const override;
	virtual void PreSave(FObjectPreSaveContext SaveContext) override;
	virtual void PostEditImport() override;
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

private:
	void TryResolveProgress();
	bool TickInitialResolution(float DeltaTime);
#if WITH_EDITOR
	void SyncEditorIdentity();
#endif

	/** Editor copy of the owning ActorGuid; serialized normally so cooked builds retain it. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Ter|World Progress", meta=(AllowPrivateAccess="true"))
	FGuid PersistentId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|World Progress", meta=(AllowPrivateAccess="true", Categories="Ter.World.Progress.Kind"))
	FGameplayTag CompletionKind;

	TWeakObjectPtr<UTerWorldProgressSubsystem> ProgressSubsystem;
	FDelegateHandle SnapshotHandle;
	FTSTicker::FDelegateHandle InitialResolutionTicker;
	uint64 LastResolvedGeneration = 0;
	bool bRegistered = false;
	bool bRuntimeSpawned = false;
	bool bDuplicatedForPIE = false;
};
