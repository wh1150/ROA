#pragma once

#include "Components/ActorComponent.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerBossArmorComponent.generated.h"

UENUM(BlueprintType)
enum class EBossArmorType : uint8
{
	Weak,
	Strong,
	Special
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBossArmorChangedDelegate, EBossArmorType, ArmorType, int32, Remaining);

// 약공/강공/버스트가 각각 자기 종류의 장갑만 부순다. 남은 장갑 수에 비례해 피해를 줄인다.
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UBossArmorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBossArmorComponent();

	// 페이즈 전환 시 다른 수치로 다시 호출해도 된다. 현재 장갑은 새 최대치로 채워진다.
	void InitArmor(int32 Weak, int32 Strong, int32 Special, float InMaxDamageReduction);

	// 페이즈 전환 등에서 모든 장갑을 최대치로 되돌린다.
	UFUNCTION(BlueprintCallable, Category="Combat|Armor")
	void RestoreArmor();

	// 콤보 마지막 타(버스트)는 특수 장갑, 그 외는 입력 종류의 장갑에 대응한다.
	UFUNCTION(BlueprintPure, Category="Combat|Armor")
	static EBossArmorType GetArmorTypeForAttack(ETerAttackInput Input, int32 ComboIndex);

	// 피격 전 장갑 기준으로 감소한 피해를 반환하고, 해당 종류의 장갑을 BreakCount만큼 부순다.
	UFUNCTION(BlueprintCallable, Category="Combat|Armor")
	float ResolveHit(EBossArmorType ArmorType, int32 BreakCount, float RawDamage);

	/** Returns damage reduced by the current pre-hit armor state without mutating armor. */
	float MitigateDamage(float RawDamage) const;

	/** Applies all armor break counts as one hit and reports whether any armor was actually removed. */
	bool ApplyArmorDamage(int32 Weak, int32 Strong, int32 Special);

	UFUNCTION(BlueprintPure, Category="Combat|Armor")
	bool HasAnyArmor() const;

	UFUNCTION(BlueprintPure, Category="Combat|Armor")
	int32 GetArmor(EBossArmorType ArmorType) const { return CurrentArmor[static_cast<uint8>(ArmorType)]; }

	UFUNCTION(BlueprintPure, Category="Combat|Armor")
	int32 GetMaxArmor(EBossArmorType ArmorType) const { return MaxArmor[static_cast<uint8>(ArmorType)]; }

	UFUNCTION(BlueprintPure, Category="Combat|Armor")
	float GetDamageReduction() const;

	UPROPERTY(BlueprintAssignable, Category="Combat|Armor")
	FBossArmorChangedDelegate OnArmorChanged;

private:
	int32 BreakArmor(EBossArmorType ArmorType, int32 BreakCount);

	static constexpr int32 ArmorTypeCount = 3;
	// 콤보 3타(인덱스 2)가 버스트다. UTerComboComponent는 3타 후 콤보를 리셋한다.
	static constexpr int32 BurstComboIndex = 2;

	int32 MaxArmor[ArmorTypeCount] = {};
	int32 CurrentArmor[ArmorTypeCount] = {};
	float MaxDamageReduction = 0.0f;
};
