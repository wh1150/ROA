#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "TerWalkerDamageCheatExtension.generated.h"

class APawn;
class UTerDamageReceiverComponent;
struct FTerGameplayEffectContext;
struct FTerCombatHitData;
struct FTerDamageResolution;

/** 개발용: Walker 종류별로 플레이어에게 실제로 가한 피해를 화면에 표시한다. */
UCLASS()
class TERENEMY_API UTerWalkerDamageCheatExtension : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** Ter.WalkerDamage: 켜면 누적을 0부터 시작해 화면 왼쪽 위에 표시하고, 다시 입력하면 끈다. */
	void TerWalkerDamage();

	/** Ter.WalkerDamage.Reset: 누적값을 0으로 되돌린다. */
	void TerWalkerDamageReset();

	virtual void BeginDestroy() override;

private:
	enum class ECategory : uint8
	{
		Sword,
		Spear,
		AssaultRifle,
		Sniper,
		ArmorA,
		ArmorB,
		Count
	};

	struct FDamageStats
	{
		float HealthDamage = 0.f;	// 체력 감소량
		float ArmorDamage = 0.f;	// 재생 장갑 흡수량
		int32 Hits = 0;				// 피해가 들어간 명중 수
	};

	static bool GetCategory(const AActor* Source, ECategory& OutCategory);

	void BindToPawn(APawn* Pawn);
	void UnbindFromPawn();
	void ResetStats();
	void RefreshDisplay() const;
	void ClearDisplay() const;

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	void HandleCombatResolved(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& HitData, const FTerDamageResolution& Resolution);

	FDamageStats Stats[static_cast<int32>(ECategory::Count)];
	TWeakObjectPtr<UTerDamageReceiverComponent> BoundReceiver;
	FDelegateHandle CombatResolvedHandle;
	bool bEnabled = false;
};
