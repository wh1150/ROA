#pragma once

#include "Combat/Data/TerCombatReactionTypes.h"
#include "Components/ActorComponent.h"
#include "Containers/ArrayView.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerBossArmorComponent.generated.h"

class UAIHurtboxComponent;

UENUM(BlueprintType)
enum class EBossArmorType : uint8
{
	Weak,
	Strong,
	Special
};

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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Armor", meta=(ClampMin="0"))
	int32 WeakArmor = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Armor", meta=(ClampMin="0"))
	int32 StrongArmor = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Armor", meta=(ClampMin="0"))
	int32 SpecialArmor = 0;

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
};

USTRUCT(BlueprintType)
struct TERGAME_API FBossArmorEntryState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") FName EntryId;
	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") FText DisplayName;
	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") bool bGlobal = true;
	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") bool bValid = false;
	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") int32 WeakArmor = 0;
	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") int32 StrongArmor = 0;
	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") int32 SpecialArmor = 0;
	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") int32 MaxWeakArmor = 0;
	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") int32 MaxStrongArmor = 0;
	UPROPERTY(BlueprintReadOnly, Category="Combat|Armor") int32 MaxSpecialArmor = 0;
};

struct TERGAME_API FBossArmorHitResult
{
	float Damage = 0.0f;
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
	EBossArmorType, ArmorType,
	int32, Remaining);

/** Owns authored armor definitions, per-entry runtime state, and one-hit armor resolution. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UBossArmorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBossArmorComponent();

	FBossArmorHitResult ResolveArmorHit(
		const UActorComponent* HitComponent,
		int32 WeakDamage,
		int32 StrongDamage,
		int32 SpecialDamage,
		float RawDamage);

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

	/** Maps normal weak/strong attacks and burst finishers to the armor channel they can break. */
	UFUNCTION(BlueprintPure, Category="Combat|Armor")
	static EBossArmorType GetArmorTypeForAttack(ETerAttackInput Input, int32 ComboIndex);

	UPROPERTY(BlueprintAssignable, Category="Combat|Armor")
	FBossArmorEntryChangedDelegate OnArmorEntryChanged;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Armor")
	TArray<FBossArmorEntryDefinition> ArmorEntries;

protected:
	virtual void BeginPlay() override;

private:
	struct FArmorEntryRuntimeState
	{
		int32 CurrentArmor[3] = {};
		TArray<TWeakObjectPtr<UAIHurtboxComponent>> HurtBoxes;
		bool bReferencesResolved = true;
		bool bValid = false;
	};

	void InitializeArmorEntries();
	void InitializeEntryAtIndex(int32 EntryIndex, bool bBroadcast);
	void RebuildHurtBoxLookup();
	bool RestoreEntryAtIndex(int32 EntryIndex);
	int32 FindEntryIndex(FName EntryId) const;
	int32 GetArmorAtIndex(int32 EntryIndex, EBossArmorType ArmorType) const;
	int32 GetMaxArmorAtIndex(int32 EntryIndex, EBossArmorType ArmorType) const;
	int32 GetTotalArmorAtIndex(int32 EntryIndex) const;
	int32 GetTotalMaxArmorAtIndex(int32 EntryIndex) const;
	int32 BreakArmorAtIndex(int32 EntryIndex, EBossArmorType ArmorType, int32 BreakCount);
	float GetDamageMultiplierAtIndex(int32 EntryIndex) const;
	FBossArmorEntryState MakeEntryState(int32 EntryIndex) const;

	static constexpr int32 ArmorTypeCount = 3;
	/** Combo indices at or above this value are treated as burst finishers. */
	static constexpr int32 BurstComboIndex = 2;

	TArray<FArmorEntryRuntimeState> RuntimeStates;
	TMap<TWeakObjectPtr<UAIHurtboxComponent>, int32> HurtBoxToEntryIndex;
};
