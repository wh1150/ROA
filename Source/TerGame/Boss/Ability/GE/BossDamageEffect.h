#pragma once

#include "GameplayEffect.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "NativeGameplayTags.h"
#include "BossDamageEffect.generated.h"

TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Ter_Combat_Data_Damage);
TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Ter_Combat_State_PerfectGuard);

// Boss GE spec carries positive SetByCaller damage. Receiver attributes are player-owned.
UCLASS(Blueprintable)
class TERGAME_API UBossDamageEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UBossDamageEffect();

	// Both the sender and debug receiver read this GE-owned setting.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Damage",
		meta=(DisplayName="Damage SetByCaller Tag", ToolTip="패턴 Damage를 전달할 SetByCaller 태그. 플레이어 GE Modifier/Execution도 같은 태그를 사용해야 합니다."))
	FGameplayTag DamageSetByCallerTag;
};

UCLASS()
class TERGAME_API UBossDamageLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	// Server only. Perfect Guard state is supplied by the receiver's ASC, not a second trace.
	UFUNCTION(BlueprintCallable, Category="Combat")
	static bool ApplyDamage(UAbilitySystemComponent* SourceASC, AActor* Target, const FHitResult& Hit,
		float Damage, bool bCanBeGuarded, TSubclassOf<UGameplayEffect> DamageEffect);
};
