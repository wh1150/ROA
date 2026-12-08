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
class UMaterialInstanceDynamic;
class UTerScannableComponent;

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
	/** 뒤집힌 베티가 모체와 부딪히거나 모체에게 밟혔다: 모체에 베티 충돌 피해(HP + 장갑 1/3)를 준 뒤 터진다. */
	void DetonateIntoCarrier(ATerMuleCarrier* Mule, int32 ContactLeg = 0);
	void DetonateSlidingContact(ATerMuleCarrier* Mule);
	float GetPrimedContactRadius() const { return PrimedContactRadius; }
	bool IsSliding() const { return bSliding && IsPrimedForCarrier(); }
	/** 오류 베티: 처음부터 붉게 달아 있고, 쳐내면 뒤집힌 채 KnockFuseTime 동안 버티며 다시 쳐서 밀 수 있다(밀려가다 몬스터에 닿으면 폭발).
	 * 정상 베티는 튀어 오른 뒤에만 칠 수 있고, 맞으면 뒤집혀 떨어지자마자(NormalKnockFuseTime) 터진다. */
	void SetErrorBetty(bool bError);
	bool IsErrorBetty() const { return bErrorBetty; }
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="SilkTrap|Warning")
	TObjectPtr<UStaticMeshComponent> BellyWarningLED;

	/** 스겟 스캔에 적으로 잡힌다. 터지거나 죽으면(Shutdown) 꺼진다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Scan")
	TObjectPtr<UTerScannableComponent> ScannableComponent;

protected:
	virtual void BeginPlay() override;
	virtual void TickTrap(float DeltaSeconds, APawn* Player) override;
	virtual bool HandleCombatHit(const FVector& HitDirection, AActor* Attacker) override;
	virtual bool CanBeHitWhileBuried() const override { return bErrorBetty; }
	virtual void Landed(const FHitResult& Hit) override;
	virtual float GetKnockFuseTime() const override { return bErrorBetty ? KnockFuseTime : NormalKnockFuseTime; }
	virtual float GetKnockHeatDuration() const override { return FMath::Min(0.5f, GetKnockFuseTime()); }
	virtual bool PrepareTumblePose(FTransform& OutFinalMesh, FVector& OutPivot) override;
	virtual void LandTumbled() override;

	/** 오류 베티인지. 모체가 첫 살포에서 정한다. 단독 배치도 켜면 오류 베티가 된다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|ErrorBetty")
	bool bErrorBetty = false;
	/** 정상 베티가 맞고 뒤집혀 떨어진 뒤 터지기까지(과거 동작). 오류 베티는 KnockFuseTime을 쓴다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|ErrorBetty", meta=(ClampMin="0.01", Units="s"))
	float NormalKnockFuseTime = 0.5f;
	/** 오류 베티가 늘 띠는 발광 세기(열 오버레이를 이 단계에 멈춘다. 정상 베티의 터지기 직전 0→1 가열과 구분된다). */
	UPROPERTY(EditAnywhere, Category="SilkTrap|ErrorBetty", meta=(ClampMin="0.05", ClampMax="1"))
	float ErrorHeatLevel = 0.3f;
	/** 오류 발광의 밝기(오버레이 GlowStrength). 정상 가열은 머티리얼 기본값(0.07)을 쓴다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|ErrorBetty", meta=(ClampMin="0"))
	float ErrorGlowStrength = 1.2f;
	/** 밀려가던 오류 베티가 다른 몬스터에 닿아 터질 때 몬스터가 받는 피해. 장갑이 있으면 장갑 피해 감소를 받는다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|ErrorBetty", meta=(ClampMin="0"))
	float ErrorImpactDamage = 2000.0f;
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
	/** 캐릭터가 바라보는 방향에서 좌우 이 각도 안에 모체 앞발이 있으면 그쪽으로 보정한다. 밖이면 보정 없이 바라보는 방향으로 민다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|PrimedSlide", meta=(ClampMin="0", ClampMax="90", Units="deg"))
	float PrimedSlideAimHalfAngle = 22.5f;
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
	/** 뒤집힌 채 기다리는 상태로 들어간다(몸통 재중심, 허트박스). bStartFuse면 몸부림·배꼽 LED·퓨즈를 시작한다. */
	void EnterOverturned(bool bStartFuse);
	void StartOverturnedFuse();
	void ApplyErrorGlow();
	/** 밀려가는 오류 베티가 몬스터에 닿았는지 보고 닿았으면 터진다. */
	bool TryDetonateOnMonster(const FVector& Body);

	float ExplodeZ = 0.0f;
	float PopStartZ = 0.0f;
	float PopRise = 0.0f;
	float PopElapsed = 0.0f;
	bool bKnocked = false;
	bool bPrimedForCarrier = false;
	bool bSliding = false;
	bool bSlideContactPending = false;
	bool bOverturnedFuseStarted = false;
	double SlideHeatStartTime = 0.0;
	TWeakObjectPtr<UMaterialInterface> SlideHeatOverlay;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ErrorGlowMID;
	float SlideElapsed = 0.0f;
	float SlideProgress = 0.0f;
	FVector SlideDirection = FVector::ZeroVector;
	TArray<FOverlapResult> CarrierCandidates;
	FTimerHandle AirLoopTimer;
};
