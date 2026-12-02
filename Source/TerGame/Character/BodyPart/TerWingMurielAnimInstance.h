#pragma once

#include "Character/BodyPart/TerWingAnimInstance.h"
#include "TerWingMurielAnimInstance.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;
class UTerWingMotionData;
class UTerWingFxPointComponent;

/**
 * 뮤리엘 날개(파라곤 Muriel에서 날개만 떼어 낸 외장 프레임 Wing3, 사용자 2026-11-30).
 * 목표(기본 층 목표·몽타주·차지 단계)는 ATerWingActor가 플레이어 태그와 MotionData 규칙으로 정한다.
 * 자세(사용자 2026-12-02): ABP AnimGraph가 만든다. 상태 머신이 Fold/Half/Full/Sprint 루프와 Opening/Closing 전환을,
 * Slot DefaultSlot이 규칙의 몽타주(대시·차지 등, 1회 재생)를 맡고, 이 인스턴스는 그 위에 흔들림만 더한다(부모 프록시).
 * 이 인스턴스의 C++ 기본 층 상태(BaseState·열림 정도)는 자세에 쓰이지 않고 VFX·검 페이드 시점에만 쓴다.
 * - VFX(Niagara): 블레이드 효과와 리본 궤적 모두 날개 BP의 UTerWingFxPointComponent 위치에. 충전 중(Charging) = ChargeUp(1회)
 *   + WingBlade_Charged 반복, 충전 완료(Charged) = FortuneReverse_Charged_Wing(_Small) 반복, 해제 Fire(A·D)/Fire_Small(B·C),
 *   대쉬 TravelMode_Wing(_Small), 궤적은 대쉬 또는 질주 동안. 몸 동작은 Actor의 BodyState(활성 규칙의 VFX 몸 동작)를 따른다.
 *   반복 효과는 상태가 끝날 때 Deactivate, 인스턴스가 내려갈 때 남은 것을 모두 없앤다. 전용 서버·에디터 프리뷰에서는 만들지 않는다.
 */
// 부모(기본형 날개)의 클립·속도·흔들림·IK 설정은 뮤리엘에서 쓰지 않거나 MotionData가 대신하므로 ABP에서 숨긴다.
UCLASS(Transient, Blueprintable, HideCategories=("Wing", "Wing|Body", "Wing|Sway", "Wing|IK"))
class TERGAME_API UTerWingMurielAnimInstance : public UTerWingAnimInstance
{
	GENERATED_BODY()

public:
	UTerWingMurielAnimInstance();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Muriel", meta=(ToolTip="뮤리엘 날개의 상태 규칙과 클립·시간·VFX·검 페이드 설정 DA입니다. 비우면 기본 규칙·시간만 쓰고 클립과 VFX가 없습니다."))
	TObjectPtr<UTerWingMotionData> MotionData;

	const UTerWingMotionData& GetMotionData() const;



	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Muriel|Debug", meta=(ToolTip="확인용: 차지 중이면 충전 완료로 강제합니다."))
	bool bDebugChargeComplete = false;


	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Muriel|Debug", meta=(ToolTip="확인용: 기본 층 목표를 태그 규칙 대신 Debug State로 고정합니다."))
	bool bDebugForceState = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Muriel|Debug", meta=(EditCondition="bDebugForceState", ToolTip="Debug Force State가 켜져 있을 때 쓰는 기본 층 목표입니다."))
	ETerWingPoseTarget DebugState = ETerWingPoseTarget::Fold;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Muriel|Debug", meta=(ToolTip="확인용: 열림 정도를 Debug Openness로 고정합니다(스크린샷용)."))
	bool bDebugFreezeOpenness = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Muriel|Debug", meta=(ClampMin="0.0", ClampMax="1.0", EditCondition="bDebugFreezeOpenness", ToolTip="고정할 열림 정도입니다(0 = 접힘, 1 = 펼침)."))
	float DebugOpenness = 0.5f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="날개 Actor가 정한 기본 층 목표입니다."))
	ETerWingPoseTarget PoseTarget = ETerWingPoseTarget::Fold;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="기본 층 상태 머신의 현재 상태입니다(Fold/Opening/Full/Sprint/HalfOpening/Half/HoldOpen/Closing)."))
	ETerWingBaseState BaseState = ETerWingBaseState::Fold;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="HoldOpen에서 접기 시작까지 남은 시간(초)입니다."))
	float HoldTimeRemaining = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="C++ 열림 정도입니다(0 = 접힘, 1 = 펼침). VFX·검 페이드 시점용입니다."))
	float MurielOpenness = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="Full -> 질주 자세 블렌드 가중치입니다(0 = Full, 1 = 질주)."))
	float SprintWeight = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="VFX가 따르는 차지 단계입니다."))
	ETerWingChargePhase ChargePhase = ETerWingChargePhase::None;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="블레이드 궤적 VFX가 켜져 있는지입니다."))
	bool bTrailsActive = false;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="날개 좌석 무기의 보임 정도입니다(1 = 보임, 0 = 디졸브로 사라짐)."))
	float WeaponVisibility = 1.f;



	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="C++ Fold -> Half 진행도입니다(0 = 접힘, 1 = Half). VFX·검 페이드 시점용입니다."))
	float HalfProgress = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="C++ Half 쪽과 Full 쪽 사이 가중치입니다(0 = Half 쪽, 1 = Full 쪽). VFX·검 페이드 시점용입니다."))
	float HalfFullWeight = 1.f;




	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="지금 살아 있는 VFX 컴포넌트 수입니다."))
	int32 ActiveFxCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="지금까지 만든 VFX 컴포넌트 수입니다."))
	int32 SpawnedFxTotal = 0;

protected:
	virtual void ReadControlState() override;
	virtual void OnSetupExtra() override;
	virtual bool UsesAnimGraph() const override { return true; }
	virtual void UpdateWingPose(float DeltaSeconds) override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeUninitializeAnimation() override;

private:
	void UpdateBaseState(float DeltaSeconds, ETerWingPoseTarget Target, bool bCloseImmediately);
	void UpdateVfx();
	bool IsChargeCompleteNow();
	bool CanSpawnVfx() const;
	UNiagaraComponent* SpawnAtPoint(UNiagaraSystem* Template, UTerWingFxPointComponent* Point);
	void GatherFxPoints();
	void SpawnOnBlades(UNiagaraSystem* Large, UNiagaraSystem* Small, TArray<TObjectPtr<UNiagaraComponent>>* Keep);
	void SpawnTrails();
	static void StopGroup(TArray<TObjectPtr<UNiagaraComponent>>& Group);
	void DestroyAllVfx();

	TArray<TWeakObjectPtr<UTerWingFxPointComponent>> FxPoints;  // blade VFX places on the wing actor (gathered lazily)
	bool bWarnedNoFxPoints = false;
	float Openness = 0.f;
	ETerWingPoseTarget LastOpenTarget = ETerWingPoseTarget::Full;  // the open target a close delay keeps
	bool bWasTargetOpen = false;
	ETerWingBodyState VfxState = ETerWingBodyState::Idle;
	bool bWantOpen = false;        // base layer heading open (any open target, or holding before a fold)
	bool bTravelActive = false;    // dash aura spawned
	bool bFirePending = false;     // a bFireOnOpen rule started: Fire burst once the wing is open
	bool bWasFireRule = false;
	bool bWeaponFadeApplied = false;

	void ReadFireRule();
	void UpdateWeaponFade(float DeltaSeconds);
	void SetWeaponVisibility(float Visibility);

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> LoadedChargeUp;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> LoadedCharging;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> LoadedCharged;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> LoadedChargedSmall;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> LoadedFire;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> LoadedFireSmall;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> LoadedTravel;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> LoadedTravelSmall;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> LoadedTrail;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> ChargingComps;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> ChargedComps;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> TravelComps;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> TrailComps;
	// 만든 모든 컴포넌트(1회성 포함): 인스턴스가 내려갈 때 남은 것을 없앤다.
	TArray<TWeakObjectPtr<UNiagaraComponent>> AllComps;
};
