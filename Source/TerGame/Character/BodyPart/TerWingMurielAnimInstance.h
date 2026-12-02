#pragma once

#include "Character/BodyPart/TerWingAnimInstance.h"
#include "TerWingMurielAnimInstance.generated.h"

class UTerWingMotionData;

/**
 * 뮤리엘 날개(파라곤 Muriel에서 날개만 떼어 낸 외장 프레임 Wing3, 사용자 2026-11-30).
 * 목표(기본 층 목표·몽타주·VFX)는 ATerWingActor가 플레이어 태그와 MotionData 규칙으로 정한다.
 * 자세(사용자 2026-12-02): ABP AnimGraph가 만든다. 상태 머신이 Fold/Half/Full/Sprint 루프와 Opening/Closing 전환을,
 * Slot DefaultSlot이 규칙의 몽타주(1회 재생)를 맡고, 이 인스턴스는 그 위에 흔들림만 더한다(부모 프록시).
 * 이 인스턴스의 C++ 기본 층 상태(BaseState·열림 정도)는 자세에 쓰이지 않고 날개 좌석 무기 페이드 시점에만 쓴다.
 */
// 부모(기본형 날개)의 클립·속도·흔들림·IK 설정은 뮤리엘에서 쓰지 않거나 MotionData가 대신하므로 ABP에서 숨긴다.
UCLASS(Transient, Blueprintable, HideCategories=("Wing", "Wing|Body", "Wing|Sway", "Wing|IK"))
class TERGAME_API UTerWingMurielAnimInstance : public UTerWingAnimInstance
{
	GENERATED_BODY()

public:
	UTerWingMurielAnimInstance();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Muriel", meta=(ToolTip="뮤리엘 날개의 상태 규칙과 몽타주·VFX·검 페이드 설정 DA입니다. 비우면 기본 규칙·시간만 쓰고 몽타주와 VFX가 없습니다."))
	TObjectPtr<UTerWingMotionData> MotionData;

	const UTerWingMotionData& GetMotionData() const;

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

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="C++ 기본 층 상태입니다(Fold/Opening/Full/Sprint/HalfOpening/Half/HoldOpen/Closing). 검 페이드 시점용입니다."))
	ETerWingBaseState BaseState = ETerWingBaseState::Fold;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="HoldOpen에서 접기 시작까지 남은 시간(초)입니다."))
	float HoldTimeRemaining = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="C++ 열림 정도입니다(0 = 접힘, 1 = 펼침). 검 페이드 시점용입니다."))
	float MurielOpenness = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="Full -> 질주 가중치입니다(0 = Full, 1 = 질주)."))
	float SprintWeight = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="날개 좌석 무기의 보임 정도입니다(1 = 보임, 0 = 디졸브로 사라짐)."))
	float WeaponVisibility = 1.f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="C++ Fold -> Half 진행도입니다(0 = 접힘, 1 = Half). 검 페이드 시점용입니다."))
	float HalfProgress = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="C++ Half 쪽과 Full 쪽 사이 가중치입니다(0 = Half 쪽, 1 = Full 쪽). 검 페이드 시점용입니다."))
	float HalfFullWeight = 1.f;

protected:
	// the wing actor reads the player tags: no weapon draw state here
	virtual void ReadControlState() override {}
	virtual void OnSetupExtra() override;
	virtual bool UsesAnimGraph() const override { return true; }
	virtual void UpdateWingPose(float DeltaSeconds) override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeUninitializeAnimation() override;

private:
	void UpdateBaseState(float DeltaSeconds, ETerWingPoseTarget Target, bool bCloseImmediately);
	void UpdateWeaponFade(float DeltaSeconds);
	void SetWeaponVisibility(float Visibility);

	float Openness = 0.f;
	ETerWingPoseTarget LastOpenTarget = ETerWingPoseTarget::Full;  // the open target a close delay keeps
	bool bWasTargetOpen = false;
	bool bWantOpen = false;  // base layer heading open (any open target, or holding before a fold)
	bool bWeaponFadeApplied = false;
};
