#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "MVVMViewModelBase.h"
#include "UI/Skill/TerSkillTreeTypes.h"
#include "TerSkillDetailViewModel.generated.h"

class UTerSkillDefinition;
class UTexture2D;

// --- 스킬 설명창 표시 모델. 설명창 위젯이 소유하고 선택·재화·습득 상태가 바뀔 때 갱신한다.
// --- 문구 형식과 색 같은 표시 설정은 View(설명창 위젯)가 정해서 넘긴다.
UCLASS(BlueprintType)
class TERGAME_API UTerSkillDetailViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    // --- 속성 --------------------------------------------------------------------------------------
    // --- 표시 중인 스킬이 있는지. 없으면 다른 값은 모두 비어 있다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Skill Detail")
    bool bHasSkill = false;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Skill Detail")
    FGameplayTag SkillTag;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Skill Detail")
    TSoftObjectPtr<UTexture2D> Icon;

    // --- 아이콘 색(스킬 카테고리 색).
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Skill Detail")
    FLinearColor IconTint = FLinearColor::White;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Skill Detail")
    FText DisplayName;

    // --- 파라미터 값을 채운 설명.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Skill Detail")
    FText Description;

    // --- 설명 위 입력 안내(리치 텍스트 마크업). 비어 있으면 표시하지 않는다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Skill Detail")
    FText KeyHintText;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Skill Detail")
    ETerSkillNodeState State = ETerSkillNodeState::Locked;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Skill Detail|Cost")
    int32 Price = 0;

    // --- 버튼 위 가격 문구. bShowPrice가 false면 표시하지 않는다(이미 배운 스킬).
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Skill Detail|Cost")
    FText PriceText;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Skill Detail|Cost")
    bool bShowPrice = false;

    // --- 지금 가진 N.U.X로 가격을 낼 수 있는지. 가격이 0이면 true.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Skill Detail|Cost")
    bool bAffordable = true;

    // --- 배우기 버튼 문구: 습득하기 / 습득 완료 / 잠김 / 준비 중.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Skill Detail|Learn")
    FText ButtonText;

    // --- 배울 수 있음 상태이고 효과(GE)가 연결됐으며 N.U.X가 충분하다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Skill Detail|Learn")
    bool bCanLearn = false;

    // --- 길게 누르기 진행도(0~1). 0은 취소·초기화다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Skill Detail|Learn")
    float HoldProgress = 0.0f;

    // --- 함수 --------------------------------------------------------------------------------------
    // --- Definition이 null이면 비운다. 문구는 View가 정한 형식으로 만들어 넘긴다.
    void SetSkill(const UTerSkillDefinition* Definition, ETerSkillNodeState InState, const FLinearColor& InIconTint,
        bool bInAffordable, const FText& InButtonText, const FText& InPriceText);

    void SetHoldProgress(float InProgress);

private:
    void SetTextField(FText& Field, const FText& Value, const UE::FieldNotification::FFieldId& FieldId);
};
