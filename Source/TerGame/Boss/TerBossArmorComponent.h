#pragma once

#include "Combat/Data/TerCombatReactionTypes.h"
#include "Components/ActorComponent.h"
#include "Containers/ArrayView.h"
#include "TerBossArmorComponent.generated.h"

class UAIHurtboxComponent;
class UTerHitEffectProfile;

USTRUCT(BlueprintType)
struct TERGAME_API FBossArmorEntryDefinition
{
	GENERATED_BODY()

	/** Stable identity used by events, runtime resolution, and later VM binding. Must be unique and non-None. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Armor")
	FName EntryId;

	/** Player-facing label. It is intentionally independent from the stable EntryId. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Armor")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Armor", meta=(ClampMin="0.0"))
	float MaxArmor = 0.0f;

	/** Empty means global armor. Non-empty entries apply only when one of these named owner HurtBoxes is hit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Armor", meta=(GetOptions="GetHurtBoxNameOptions"))
	TArray<FName> HurtBoxes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Armor",
		meta=(GetOptions="GetHUDLeaderSocketNameOptions",
			ToolTip="비우면 표시 박스 가장자리에서 자동 연결, 지정하면 이 소켓에서 연결선이 시작된다"))
	FName HUDLeaderSocketName;

	/** Maximum damage reduction as a 0-1 ratio while all armor in this entry remains. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Armor", meta=(ClampMin="0.0", ClampMax="1.0"))
	float MaxDamageReduction = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Armor", meta=(ClampMin="0.0"))
	float DestroyedDamageMultiplier = 1.0f;

	/** Optional one-shot ArmorDepleted reaction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Armor",
		meta=(ToolTip="Fallback이 있어야 엔트리 몽타주가 쓰인다. 방향 슬롯은 Fallback을 덮어쓰는 용도"))
	FTerCombatReactionMontages DepletionReactionMontages;

	/** 이 장갑의 피격 VFX DA입니다. 비워 두면 Armor 컴포넌트의 공통 프로필을 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Armor", meta=(DisplayName="Armor Hit VFX Override Profile"))
	TObjectPtr<UTerHitEffectProfile> HitVFXOverrideProfile;
};

USTRUCT(BlueprintType)
struct TERGAME_API FBossArmorEntryState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") FName EntryId;
	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") FText DisplayName;
	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") bool bGlobal = true;
	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") bool bValid = false;
	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") float CurrentArmor = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") float MaxArmor = 0.0f;
};

struct TERGAME_API FBossArmorHitResult
{
	float Damage = 0.0f;
	/** Selected from intact armor before this hit consumes it. */
	UTerHitEffectProfile* HitVFXOverrideProfile = nullptr;
	bool bHadApplicableArmor = false;
	bool bAnyEntryDepleted = false;
	bool bShouldReactToDepletion = false;
	bool bHasDepletionReactionMontages = false;
	FName DepletedEntryId;
	FTerCombatReactionMontages DepletionReactionMontages;
};

/** Read-only, synchronous view of the resolved presentation data for one valid armor entry. */
struct TERGAME_API FBossArmorEntryRuntimeView
{
	bool bGlobal = true;
	FName HUDLeaderSocketName;
	TConstArrayView<TWeakObjectPtr<UAIHurtboxComponent>> HurtBoxes;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FBossArmorEntryChangedDelegate,
	FName, EntryId,
	float, CurrentArmor,
	float, MaxArmor);

DECLARE_DELEGATE_OneParam(FBossArmorDepletionReactionOverride, FBossArmorHitResult&);

/** Owns authored armor definitions, per-entry runtime state, and one-hit armor resolution. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UBossArmorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBossArmorComponent();

	/** Optional interval-owned entry set deduplicates consumption; armor-only contacts exclude globals. */
	FBossArmorHitResult ResolveArmorHit(
		const UActorComponent* HitComponent,
		float RawDamage,
		TSet<FName>* AppliedEntries = nullptr,
		bool bIncludeGlobalArmor = true,
		float ArmorDamageScale = 1.0f);

	UFUNCTION(BlueprintCallable, Category="Combat|Armor")
	bool InitArmorEntry(FName EntryId);

	UFUNCTION(BlueprintCallable, Category="Combat|Armor")
	bool RestoreArmorEntry(FName EntryId);

	UFUNCTION(BlueprintCallable, Category="Combat|Armor")
	void RestoreArmor();

	UFUNCTION(BlueprintPure, Category="Combat|Armor")
	bool GetArmorEntryState(FName EntryId, FBossArmorEntryState& OutState) const;

	UFUNCTION(BlueprintPure, Category="Combat|Armor")
	TArray<FBossArmorEntryState> GetArmorEntryStates() const;

	/** Returns the current resolved cache. OutView remains valid only for the duration of the caller's synchronous use. */
	bool GetArmorEntryRuntimeView(FName EntryId, FBossArmorEntryRuntimeView& OutView) const;

	/** Returns HurtBox component names available on the owner, including Blueprint SCS components in editor builds. */
	UFUNCTION()
	TArray<FName> GetHurtBoxNameOptions() const;

	/** Returns socket and bone names from the owner's main skeletal mesh. */
	UFUNCTION()
	TArray<FName> GetHUDLeaderSocketNameOptions() const;

	UPROPERTY(BlueprintAssignable, Category="Combat|Armor")
	FBossArmorEntryChangedDelegate OnArmorEntryChanged;

	/** Native hook, called after a hit depleted any entry: may replace or suppress that hit's depletion reaction
	 *  (Stalker leg-break gimmicks). Entry states already reflect the hit. */
	FBossArmorDepletionReactionOverride DepletionReactionOverride;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Armor")
	TArray<FBossArmorEntryDefinition> ArmorEntries;

	/** 장갑 공통 피격 VFX DA입니다. 부위별 오버라이드가 우선하며, 미지정 시 기존 몬스터 피격 처리를 사용합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Armor", meta=(DisplayName="Armor Hit VFX Profile"))
	TObjectPtr<UTerHitEffectProfile> ArmorHitVFXProfile;

#if WITH_EDITORONLY_DATA
	/** Editor/PIE diagnostic only; stripped from cooked content. */
	UPROPERTY(EditAnywhere, Category="Combat|Armor|Debug")
	bool bShowArmorDebugText = false;
#endif

protected:
	virtual void BeginPlay() override;

#if !UE_BUILD_SHIPPING && WITH_EDITORONLY_DATA
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;
#endif

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
	struct FArmorEntryRuntimeState
	{
		float CurrentArmor = 0.0f;
		TArray<TWeakObjectPtr<UAIHurtboxComponent>> HurtBoxes;
		bool bReferencesResolved = true;
		bool bValid = false;
	};

	void InitializeArmorEntries();
	void InitializeEntryAtIndex(int32 EntryIndex);
	void BroadcastEntryAtIndex(int32 EntryIndex);
	void RebuildHurtBoxLookup();
	bool RestoreEntryAtIndex(int32 EntryIndex);
	int32 FindEntryIndex(FName EntryId) const;
	float GetArmorAtIndex(int32 EntryIndex) const;
	float GetMaxArmorAtIndex(int32 EntryIndex) const;
	void BreakArmorAtIndex(int32 EntryIndex, float Damage);
	float GetDamageMultiplierAtIndex(int32 EntryIndex) const;
	FBossArmorEntryState MakeEntryState(int32 EntryIndex) const;

	TArray<FArmorEntryRuntimeState> RuntimeStates;
	TMap<TWeakObjectPtr<UAIHurtboxComponent>, int32> HurtBoxToEntryIndex;
};
