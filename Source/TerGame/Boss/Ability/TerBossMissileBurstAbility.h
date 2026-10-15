#pragma once

#include "Boss/Ability/TerBossAttackAbility.h"
#include "TerBossMissileBurstAbility.generated.h"

class ABossMissileActor;

// Charge -> Fire(왼쪽 2발, 오른쪽 2발 반복) -> End.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UBossMissileBurstAbility : public UBossAttackAbility
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="1"))
	int32 MissileCount = 12;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile")
	TSubclassOf<ABossMissileActor> MissileClass;

	// 발사 노티파이마다 착탄 영역을 현재 타깃 위치로 갱신한다. 이미 발사한 미사일은 유지한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile")
	bool bTrackTargetPerVolley = true;

	// Crunch 메시의 FX_BackJet_r이 보스 왼쪽 어깨, FX_BackJet_l이 오른쪽 어깨에 붙어 있다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile")
	FName LeftLaunchSocket = TEXT("FX_BackJet_r");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile")
	FName RightLaunchSocket = TEXT("FX_BackJet_l");

	// 착탄 중심점들을 배치할 직사각형의 전체 가로/세로 길이(cm).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="1", Units="cm"))
	FVector2D ImpactAreaSize = FVector2D(1200.0f, 800.0f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="1", Units="cm"))
	float ExplosionRadius = 200.0f;

	UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Boss|Missile")
	int32 FiredMissileCount = 0;

	// Commit 시 저장하며 추적 옵션을 켜면 발사마다 갱신하는 착탄 중심과 수평 방향.
	UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Boss|Missile")
	FVector ImpactCenter = FVector::ZeroVector;

	UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Boss|Missile")
	FRotator ImpactRotation = FRotator::ZeroRotator;

	UFUNCTION(BlueprintPure, Category="Boss|Missile")
	int32 GetFireSetCount() const;

	// Count는 보통 2, 마지막 부분 발사는 1. FirstMissileIndex는 0부터 시작한다.
	// 기본 구현은 직사각형 안의 지면으로 발사한다. BP 재정의 시 부모 호출로 기본 발사를 유지한다.
	UFUNCTION(BlueprintNativeEvent, Category="Boss|Missile")
	void OnMissileVolley(FName LaunchSocket, FTransform LaunchTransform, int32 Count, int32 FirstMissileIndex);
	virtual void OnMissileVolley_Implementation(FName LaunchSocket, FTransform LaunchTransform, int32 Count, int32 FirstMissileIndex);

protected:
	virtual void HandleBossEvent(const FGameplayEventData& EventData) override;

private:
	bool HasValidMissileMontage() const;
	bool bImpactAreaCommitted = false;
};
