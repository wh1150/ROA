#pragma once

#include "AbilitySystem/TerGameplayAbility_EquipmentScript.h"
#include "Character/BodyPart/TerBodyPartComponent.h"
#include "TerGameplayAbility_EquipmentFrame.generated.h"

/**
 * 외장 프레임 모듈(사용자 2026-11-21 "인벤토리 ... 5번째 버튼으로 프레임 ... Wing1, Wing2, Tail1 모듈"): 장비 패시브 스크립트로
 * 장착한 프레임 모듈의 바디 파츠를 끼운다. 한 번에 프레임 하나(다른 프레임 슬롯은 비움), 해제하면 바디 파츠 기본값으로 되돌린다.
 * - 키는 아이템 공통 행 이름(ResolveSourceKeys: 장비 인스턴스의 정의 RowName).
 * - 해제 복원은 이 스크립트가 끼운 상태가 그대로일 때만 한다(다른 프레임 모듈이 먼저 장착됐으면 건드리지 않음).
 * - 사망으로 끝날 때는 복원하지 않는다(쓰러진 몸의 외형이 바뀌지 않게). 새 폰이면 OnAvatarSet에서 다시 시작한다.
 * - 정보 패널의 일반효과 한 줄은 GetEquipmentInfoRows(장비 패시브의 기존 정보 훅)로 낸다.
 */
UCLASS()
class TERGAME_API UTerGameplayAbility_EquipmentFrame : public UTerGameplayAbility_EquipmentScript
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_EquipmentFrame();

	virtual bool ValidateEquipmentData(FName ItemRowName, FGameplayTag SetTag, FString& OutError) const override;
	virtual void GetEquipmentInfoRows(FName ItemRowName, FGameplayTag SetTag, TArray<struct FTerItemInfoRow>& OutRows) const override;

protected:
	virtual bool StartScript(FName ItemRowName, FGameplayTag SetTag) override;
	virtual void StopScript() override;

	// 아이템 공통 행 이름 -> 끼울 바디 파츠(슬롯, 정의).
	UPROPERTY(EditDefaultsOnly, Category="Frame")
	TMap<FName, FTerBodyPartSlot> Frames;

	// 아이템 공통 행 이름 -> 정보 패널 일반효과 문구.
	UPROPERTY(EditDefaultsOnly, Category="Frame")
	TMap<FName, FText> Descriptions;

private:
	UTerBodyPartComponent* FindParts() const;
	TArray<FName> FrameSlots() const;

	TWeakObjectPtr<UTerBodyPartComponent> AppliedParts;
	FTerBodyPartSlot Applied;
};
