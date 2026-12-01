#pragma once

#include "AbilitySystem/TerGameplayAbility_EquipmentScript.h"
#include "Character/BodyPart/TerBodyPartComponent.h"
#include "TerGameplayAbility_EquipmentAppearance.generated.h"

class USkeletalMesh;
class USkeletalMeshComponent;

// 스켈레탈 외형: 캐릭터에 이미 있는 스켈레탈 메시 컴포넌트(이름)에 끼울 메시.
USTRUCT(BlueprintType)
struct FTerAppearanceSkeletalPart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Appearance")
	FName ComponentName;

	// 끼울 메시. 비우면 캐릭터 BP의 그 컴포넌트 메시(리그 루프 관리)를 쓴다 = 기본 외형.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Appearance")
	TSoftObjectPtr<USkeletalMesh> Mesh;

	// 해제하면 컴포넌트를 게임에서 숨긴다(헤어/의상). false면 해제 시 그대로 둔다(머리/몸통/팔/다리는 아이템 행에서 해제가 막혀 교체만 된다).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Appearance")
	bool bHideWhenRemoved = false;
};

/**
 * 외형 아이템(사용자 2026-11-25 "외형 UI, 스켈레탈/스태틱 탭"): 장비 패시브 스크립트로 캐릭터 외형을 바꾼다. 이전 외장 프레임 스크립트
 * (UTerGameplayAbility_EquipmentFrame, DefaultEngine.ini CoreRedirect로 이어짐)를 일반화했다.
 * - 스켈레탈: 행 이름 -> 기존 컴포넌트 + 메시. 장착 = 메시 교체 후 보이기, 해제 = (bHideWhenRemoved면) 숨기기.
 * - 스태틱: 행 이름 -> 바디 파츠 정의. 장착한 칸(Static.<Point>)의 포인트 이름이 바디 파츠 슬롯이다. 날개(Back)와 꼬리(Tailbone)도 여기.
 * - 해제는 이 스크립트가 적용한 상태가 그대로일 때만 되돌린다(같은 칸 교체에서 새 아이템을 지우지 않게).
 * - 사망으로 끝날 때는 되돌리지 않는다(쓰러진 몸의 외형 유지). 새 폰이면 OnAvatarSet에서 다시 시작한다.
 * - 정보 패널 일반효과 한 줄은 GetEquipmentInfoRows로 낸다(문구가 있는 행만).
 */
UCLASS()
class TERGAME_API UTerGameplayAbility_EquipmentAppearance : public UTerGameplayAbility_EquipmentScript
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_EquipmentAppearance();

	virtual bool ValidateEquipmentData(FName ItemRowName, FGameplayTag SetTag, FString& OutError) const override;
	virtual void GetEquipmentInfoRows(FName ItemRowName, FGameplayTag SetTag, TArray<struct FTerItemInfoRow>& OutRows) const override;

protected:
	virtual bool StartScript(FName ItemRowName, FGameplayTag SetTag) override;
	virtual void StopScript() override;

	// 아이템 공통 행 이름 -> 스켈레탈 외형.
	UPROPERTY(EditDefaultsOnly, Category="Appearance")
	TMap<FName, FTerAppearanceSkeletalPart> SkeletalParts;

	// 아이템 공통 행 이름 -> 스태틱 포인트에 붙일 바디 파츠 정의.
	UPROPERTY(EditDefaultsOnly, Category="Appearance")
	TMap<FName, TSoftObjectPtr<UTerBodyPartDefinition>> StaticParts;

	// 아이템 공통 행 이름 -> 정보 패널 일반효과 문구.
	UPROPERTY(EditDefaultsOnly, Category="Appearance")
	TMap<FName, FText> Descriptions;

private:
	bool StartSkeletal(FName ItemRowName, const FTerAppearanceSkeletalPart& Part);
	bool StartStatic(FName ItemRowName, const TSoftObjectPtr<UTerBodyPartDefinition>& Definition);
	USkeletalMeshComponent* FindComponent(FName ComponentName) const;
	bool IsDeadStop() const;

	// 스켈레탈 적용 상태
	TWeakObjectPtr<USkeletalMeshComponent> AppliedComponent;
	TWeakObjectPtr<USkeletalMesh> AppliedMesh;
	bool bAppliedHideWhenRemoved = false;

	// 스태틱 적용 상태
	TWeakObjectPtr<UTerBodyPartComponent> AppliedParts;
	FTerBodyPartSlot AppliedStatic;
};
