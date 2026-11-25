#pragma once

#include "CoreMinimal.h"
#include "Engine/OverlapResult.h"
#include "Curves/CurveFloat.h"
#include "Character/SilkTrap/TerSilkTrap.h"
#include "TerSilkTrapBouncingBetty.generated.h"

class UCurveFloat;
class UStaticMeshComponent;
class ATerMuleCarrier;
class UMaterialInterface;

/**
 * 바운싱 베티: 묻혀 있다가 좁은 범위에 플레이어가 들어오면 플레이어 키의 1.3배까지 튀어 오르고,
 * 떨어지면서 가슴·허리 높이에서 폭발한다. 공중에서 플레이어 공격에 맞으면 맞은 방향으로 포물선을 그리며 날아가
 * 바닥에 떨어진 뒤 잠시 후 폭발한다.
 */
UCLASS()
class TERENEMY_API ATerSilkTrapBouncingBetty : public ATerSilkTrap
{
	GENERATED_BODY()
	friend class FTerMuleCarrierTest;

public:
	ATerSilkTrapBouncingBetty(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	/** 폭발과 뒤집힌 몸체의 접촉 범위만 키운다. 플레이어 감지·쳐냈을 때 떨어지는 거리는 그대로 둔다. */
	virtual void ApplyCarrierScale(float Scale) override;
	virtual float GetCarrierCrushRadius() const override { return TriggerRadius; }
	bool IsPrimedForCarrier() const { return bPrimedForCarrier && GetTrapState() != ETerSilkTrapState::Dead; }
	FVector GetPrimedLocation() const;
	void DetonatePrimed();
	void DetonateSlidingContact(ATerMuleCarrier* Mule);
	float GetPrimedContactRadius() const { return PrimedContactRadius; }
	bool IsSliding() const { return bSliding && IsPrimedForCarrier(); }
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="SilkTrap|Warning")
	TObjectPtr<UStaticMeshComponent> BellyWarningLED;

protected:
	virtual void BeginPlay() override;
	virtual void TickTrap(float DeltaSeconds, APawn* Player) override;
	virtual bool HandleCombatHit(const FVector& HitDirection, AActor* Attacker) override;
	virtual bool CanBeHitWhileBuried() const override { return true; }
	virtual void Landed(const FHitResult& Hit) override;
	virtual float GetKnockHeatDuration() const override { return 0.5f; }
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> OverturnedStruggleAnim;

	/** 이 수평 거리 안에 플레이어가 들어오면 튀어 오른다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0"))
	float TriggerRadius = 180.0f;
	/** 뒤집혀 착지한 몸통과 앞발의 실제 접촉 반경. 캐릭터 감지 범위와는 별개다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="1", Units="cm"))
	float PrimedContactRadius = 70.0f;
	/** 뒤집힌 베티를 다시 쳤을 때의 이동 거리. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|PrimedSlide", meta=(ClampMin="0", Units="cm"))
	float PrimedSlideDistance = 700.0f;
	UPROPERTY(EditAnywhere, Category="SilkTrap|PrimedSlide", meta=(ClampMin="0.05", Units="s"))
	float PrimedSlideDuration = 1.0f;
	/** X=시간 비율(0~1), Y=이동 거리 비율(0~1). 빠르게 출발해 감속하는 Float Curve. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|PrimedSlide")
	FRuntimeFloatCurve PrimedSlideCurve;

	/** 튀어 오르는 최고점: 플레이어 발 기준, 플레이어 키의 배수. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0"))
	float PopHeightScale = 1.3f;

	/** 폭발 높이: 플레이어 중심(허리)에서 캡슐 반높이 비율만큼 위. 0=허리, 0.5=가슴 부근. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty")
	float ExplodeHeightRatio = 0.3f;

	/** 쳐냈을 때 떨어지는 지점: 때린 캐릭터로부터 폭발 반경(ExplosionRadius)의 이 배수만큼 떨어진 곳. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0"))
	float KnockDistanceScale = 1.8f;

	/** 쳐냈을 때 포물선 모양(0~1, 클수록 낮고 빠르게). SuggestProjectileVelocity_CustomArc의 ArcParam. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0.05", ClampMax="0.95"))
	float KnockArc = 0.5f;

	/** 쳐냈을 때 중력 배수. 클수록 같은 지점에 더 빠르고 묵직하게 떨어진다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0.1"))
	float KnockGravityScale = 1.69f;

	/** 튀어 오르고 떨어지는 높이 커브. X=발동 후 시간(초), Y=정점 대비 높이 비율(0=시작 높이, 1=정점). 비우면 중력 포물선을 쓴다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|BouncingBetty")
	TObjectPtr<UCurveFloat> PopCurve;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> PopAnim;

	/** 튀어 오르는 애니메이션 재생 속도. 몸체가 위아래로 움직이는 타이밍을 실제 상승 속도에 맞춘다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation", meta=(ClampMin="0.05"))
	float PopPlayRate = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> AirLoopAnim;

	/** KnockAnim에서 몸통이 뒤로 굴러가는 거리. 보이는 몸통이 목표 지점에 떨어지도록 그만큼 덜 날린다. KnockAnim에 맞춘 값이다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation", meta=(ClampMin="0"))
	float KnockAnimTravel = 146.0f;

private:
	void Pop(const APawn* Player);
	void TickPopCurve(float DeltaSeconds);
	void TickPrimedSlide(float DeltaSeconds);
	void AimPrimedSlide();
	void BeginSlideHeat();
	void ClearSlideHeat();

	float ExplodeZ = 0.0f;
	float PopStartZ = 0.0f;
	float PopRise = 0.0f;
	float PopElapsed = 0.0f;
	bool bKnocked = false;
	bool bPrimedForCarrier = false;
	bool bSliding = false;
	bool bSlideContactPending = false;
	double SlideHeatStartTime = 0.0;
	TWeakObjectPtr<UMaterialInterface> SlideHeatOverlay;
	float SlideElapsed = 0.0f;
	float SlideProgress = 0.0f;
	FVector SlideDirection = FVector::ZeroVector;
	TArray<FOverlapResult> CarrierCandidates;
	FTimerHandle AirLoopTimer;
};
