#pragma once

#include "Character/BodyPart/TerWingAnimInstance.h"
#include "TerWingMurielAnimInstance.generated.h"

class UTerWingMotionData;

/**
 * 뮤리엘 날개(파라곤 Muriel에서 날개만 떼어 낸 외장 프레임 Wing3, 사용자 2026-11-30).
 * 목표(기본 층 목표·몽타주·VFX)는 ATerWingActor가 플레이어 태그와 MotionData 규칙으로 정한다.
 * 자세(사용자 2026-12-02): ABP AnimGraph가 만든다. 상태 머신이 Fold/Half/Full/Sprint 루프와 Opening/Closing 전환을,
 * Slot DefaultSlot이 규칙의 몽타주(1회 재생)를 맡고, 이 인스턴스는 그 위에 흔들림만 더한다(부모 프록시).
 * 날개 좌석 무기는 목표가 펼침이거나, 상태 머신이 Fold 상태가 아니거나, 몽타주가 재생되는 동안 숨긴다.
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

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="날개 Actor가 정한 기본 층 목표입니다."))
	ETerWingPoseTarget PoseTarget = ETerWingPoseTarget::Fold;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="ABP 상태 머신(Wing State Machine)의 지금 상태 이름입니다. 검은 Fold 상태일 때만 다시 보입니다."))
	FName WingState;

	UPROPERTY(BlueprintReadOnly, Category="Muriel|Status", meta=(ToolTip="날개 좌석 무기의 보임 정도입니다(1 = 보임, 0 = 디졸브로 사라짐)."))
	float WeaponVisibility = 1.f;

protected:
	// the wing actor reads the player tags: no weapon draw state here
	virtual void ReadControlState() override {}
	virtual void OnSetupExtra() override;
	virtual bool UsesAnimGraph() const override { return true; }
	virtual void UpdateWingPose(float DeltaSeconds) override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeUninitializeAnimation() override;

private:
	void UpdateWeaponFade(float DeltaSeconds);
	void SetWeaponVisibility(float Visibility);

	bool bWantOpen = false;  // base layer target is open (not Fold)
	bool bWeaponFadeApplied = false;
};
