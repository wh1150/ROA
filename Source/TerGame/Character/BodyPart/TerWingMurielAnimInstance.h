#pragma once

#include "Character/BodyPart/TerWingAnimInstance.h"
#include "TerWingMurielAnimInstance.generated.h"

class UParticleSystem;
class UParticleSystemComponent;
class UTerWingMotionData;
struct FTerWingBodyClip;
class UTerWingFxPointComponent;

/**
 * 뮤리엘 날개(파라곤 Muriel에서 날개만 떼어 낸 외장 프레임 Wing3, 사용자 2026-11-30).
 * 블렌더 Ellie_Tool_MurielWing.py가 만든 새 날개 리그(wing_root + 뮤리엘 날개 뼈 16개 + 칼 좌석 4개)와 클립을 쓴다.
 * v004(사용자 2026-11-30 "Wing2 때처럼 기본상태에서는 초기 뮤리엘처럼 날개를 접고, 이동에 따라 펴지는 식"):
 * 목표(기본 층 목표·몸 동작·차지 단계)는 ATerWingActor가 플레이어 태그와 MotionData 규칙으로 정하고, 이 인스턴스는
 * 기본 층 상태 머신(BaseState: Folded/Opening/Hover/Sprint/HoldOpen/Closing)과 포즈·VFX·검 페이드로 표현한다.
 * 클립·속도·전환 시간·VFX·검 페이드 설정은 모두 MotionData(UTerWingMotionData). Actor가 없으면(에디터 프리뷰) Muriel|Debug 입력을 쓴다.
 * - 기본 층: Folded = 접힘 루프(Fold, 뮤리엘 지상 Idle), Hover = 호버 루프, Sprint = 호버에서 질주 루프로 StateBlendTime 동안 블렌드.
 *   목표가 접힘이 되면 HoldOpen(CloseDelay, 규칙의 bCloseImmediately면 생략) 뒤 Closing.
 *   열림 정도 o(0..1)로 Unfold 클립(접힘 -> LifeLock_Start 펼침 -> 호버)을 o * 길이에서 읽는다. 닫힘은 같은 클립을 거꾸로.
 *   o < EdgeBlend는 접힘 루프 쪽으로, o > 1 - EdgeBlend는 펼침 자세 쪽으로 섞는다. 클립이 없으면 호버만(v003 동작).
 * - 몸 클립 층(부모 규칙): 차지 Transform(LifeLock_Start 전체, 접힘에서 시작, 끝 프레임 유지), 해제 ReturnTransform(LifeLock_Fire,
 *   호버로 끝남: 끝나면 o = 1에서 기본 층이 이어받음), 대쉬 Dash. Transform 시작 = min(o * Unfold 길이, t_u)
 *   (t_u = Unfold 길이 - UnfoldBlendTime: Unfold 앞부분은 Transform과 같은 프레임이라 그 자리에서 이어짐).
 *   Dash가 관여할 때(지금/이전 클립) 몸 층 가중치에 smoothstep((o - 0.5) / 0.5)을 곱한다: 접힌 상태에서 대쉬하면 먼저
 *   Unfold로 펴지고 거의 펴졌을 때 대쉬 클립이 넘겨받는다(접힘에서 대쉬 자세로 뼈마다 180도 가까이 도는 섞기 방지).
 * - VFX(파라곤 Cascade): 블레이드 효과는 날개 BP의 UTerWingFxPointComponent 위치에, 궤적은 메시 소켓 <블레이드>_start/_tip에.
 *   충전 중(Charging) = ChargeUp(1회) + WingBlade_Charged 반복(흡입), 충전 완료(Charged, ATerWingActor::ChargePhase)
 *   = 충전 중 효과를 끄고 FortuneReverse_Charged_Wing(_Small) 반복, 해제 Fire(A·D)/Fire_Small(B·C),
 *   대쉬 TravelMode_Wing(_Small), 궤적(AnimTrail)은 대쉬 또는 질주 동안. 반복 효과는 상태가 끝날 때 Deactivate,
 *   애님 인스턴스가 내려갈 때(파츠 교체·해제) 남은 것을 모두 없앤다. 전용 서버·에디터 프리뷰에서는 만들지 않는다.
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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Muriel|Debug", meta=(ToolTip="확인용: 차지 입력을 강제로 켭니다(플레이어 태그와 OR)."))
	bool bDebugCharge = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Muriel|Debug", meta=(ToolTip="확인용: 차지 중이면 충전 완료로 강제합니다."))
	bool bDebugChargeComplete = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Muriel|Debug", meta=(ToolTip="확인용: 대시 입력을 강제로 켭니다(플레이어 태그와 OR)."))
	bool bDebugDash = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Muriel|Debug", meta=(ToolTip="확인용: 기본 층 목표를 태그 규칙 대신 Debug State로 고정합니다."))
	bool bDebugForceState = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Muriel|Debug", meta=(EditCondition="bDebugForceState", ToolTip="Debug Force State가 켜져 있을 때 쓰는 기본 층 목표입니다."))
	ETerWingPoseTarget DebugState = ETerWingPoseTarget::Folded;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Muriel|Debug", meta=(ToolTip="확인용: 열림 정도를 Debug Openness로 고정합니다(스크린샷용)."))
	bool bDebugFreezeOpenness = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Muriel|Debug", meta=(ClampMin="0.0", ClampMax="1.0", EditCondition="bDebugFreezeOpenness", ToolTip="고정할 열림 정도입니다(0 = 접힘, 1 = 펼침)."))
	float DebugOpenness = 0.5f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="날개 Actor가 정한 기본 층 목표입니다."))
	ETerWingPoseTarget PoseTarget = ETerWingPoseTarget::Folded;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="기본 층 상태 머신의 현재 상태입니다(Folded/Opening/Hover/Sprint/HoldOpen/Closing)."))
	ETerWingBaseState BaseState = ETerWingBaseState::Folded;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="HoldOpen에서 접기 시작까지 남은 시간(초)입니다."))
	float HoldTimeRemaining = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="현재 열림 정도입니다(0 = 접힘, 1 = 펼침)."))
	float MurielOpenness = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="호버 -> 질주 자세 블렌드 가중치입니다(0 = 호버, 1 = 질주)."))
	float SprintWeight = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="VFX가 따르는 차지 단계입니다."))
	ETerWingChargePhase ChargePhase = ETerWingChargePhase::None;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="블레이드 궤적 VFX가 켜져 있는지입니다."))
	bool bTrailsActive = false;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="날개 좌석 무기의 보임 정도입니다(1 = 보임, 0 = 디졸브로 사라짐)."))
	float WeaponVisibility = 1.f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="호버 루프의 현재 재생 시각(초)입니다."))
	float HoverTime = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="호버 클립이 움직이는 뼈 수입니다(-1 = 클립 없음)."))
	int32 HoverAffectedBones = -1;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="Fold·Unfold 클립이 모두 있어 접고 펼 수 있는지입니다. 없으면 호버로 계속 펼쳐 둡니다."))
	bool bFoldable = false;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="지금 살아 있는 VFX 컴포넌트 수입니다."))
	int32 ActiveFxCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="지금까지 만든 VFX 컴포넌트 수입니다."))
	int32 SpawnedFxTotal = 0;

protected:
	virtual void ReadControlState() override;
	virtual void NativeInitializeAnimation() override;
	virtual void OnSetupExtra() override;
	virtual void UpdateWingPose(float DeltaSeconds) override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeUninitializeAnimation() override;
	virtual float GetTransformStartTime() const override;
	virtual void OnBodyClipFinished(ETerWingBodyState State) override;
	virtual float GetBodyPlayRate(ETerWingClip Clip) const override;
	virtual float GetBodyFadeTime(ETerWingClip Clip) const override;

private:
	const FTerWingBodyClip* BodyClip(ETerWingClip Clip) const;
	void UpdateBaseState(float DeltaSeconds, ETerWingPoseTarget Target, bool bCloseImmediately, bool bFastOpen);
	void UpdateControlledBody(float DeltaSeconds);
	float UnfoldEndTime() const;
	void ComposeMuriel();
	void UpdateVfx();
	bool IsChargeCompleteNow();
	bool CanSpawnVfx() const;
	UParticleSystemComponent* SpawnAt(UParticleSystem* Template, FName Socket);
	UParticleSystemComponent* SpawnAtPoint(UParticleSystem* Template, UTerWingFxPointComponent* Point);
	void GatherFxPoints();
	void SpawnOnBlades(UParticleSystem* Large, UParticleSystem* Small, TArray<TObjectPtr<UParticleSystemComponent>>* Keep);
	void SpawnTrails();
	static void StopGroup(TArray<TObjectPtr<UParticleSystemComponent>>& Group, bool bTrails);
	void DestroyAllVfx();

	TArray<TWeakObjectPtr<UTerWingFxPointComponent>> FxPoints;  // blade VFX places on the wing actor (gathered lazily)
	bool bWarnedNoFxPoints = false;
	FTerWingClipTable HoverTable;
	FTerWingClipTable FoldTable;
	FTerWingClipTable UnfoldTable;
	FTerWingClipTable SprintTable;
	float FoldTime = 0.f;
	float SprintTime = 0.f;
	float Openness = 0.f;
	ETerWingBodyState VfxState = ETerWingBodyState::Idle;
	bool bWantOpen = false;        // base layer heading open (Opening, Hover, Sprint, HoldOpen)
	bool bTravelActive = false;    // dash aura spawned
	bool bFirePending = false;     // a bFireOnOpen rule started: Fire burst once the wing is open
	bool bWasFireRule = false;
	bool bWeaponFadeApplied = false;

	void ReadFireRule();
	void UpdateWeaponFade(float DeltaSeconds);
	void SetWeaponVisibility(float Visibility);

	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedChargeUp;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedCharging;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedCharged;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedChargedSmall;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedFire;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedFireSmall;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedTravel;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedTravelSmall;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedTrail;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UParticleSystemComponent>> ChargingComps;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UParticleSystemComponent>> ChargedComps;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UParticleSystemComponent>> TravelComps;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UParticleSystemComponent>> TrailComps;
	// 만든 모든 컴포넌트(1회성 포함): 인스턴스가 내려갈 때 남은 것을 없앤다.
	TArray<TWeakObjectPtr<UParticleSystemComponent>> AllComps;
};
