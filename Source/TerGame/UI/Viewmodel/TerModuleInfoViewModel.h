#pragma once

#include "MVVMViewModelBase.h"
#include "Styling/SlateColor.h"
#include "Components/SlateWrapperTypes.h"
#include "TerModuleInfoViewModel.generated.h"

// --- 분리된 모듈 정보 본문을 View Binding에 전달한다. -----------------------------
UCLASS(BlueprintType)
class TERGAME_API UTerModuleInfoViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    void UpdateDescription(const FText& Value);
    void UpdatePower(const FText& Value);
    void UpdateSetHeading(const FText& Value);
    void UpdateSpecialHeading(const FText& Value);
    void UpdateHeaderColors(const FLinearColor& Normal, const FLinearColor& Set,
        const FLinearColor& Special, const FLinearColor& Power);

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Inventory|Module Info")
    FText SpecialHeading;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Inventory|Module Info")
    FSlateColor NormalHeaderColor;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Inventory|Module Info")
    FSlateColor SetHeaderColor;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Inventory|Module Info")
    FSlateColor SpecialHeaderColor;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Inventory|Module Info")
    FSlateColor PowerColor;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Inventory|Module Info")
    FText Description;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Inventory|Module Info")
    FText PowerText;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Inventory|Module Info")
    FText SetHeading;
};

// --- 공통 효과 행은 문구와 상태색을 독립적으로 전달받는다. -----------------------------
UCLASS(BlueprintType)
class TERGAME_API UTerModuleEffectLineViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    void UpdateText(const FText& Value);
    void UpdateAppearance(const FLinearColor& TextColor, const FLinearColor& ImageColor, bool bShowIcon);

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Inventory|Module Info")
    FLinearColor IconColor = FLinearColor::White;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Inventory|Module Info")
    ESlateVisibility IconVisibility = ESlateVisibility::SelfHitTestInvisible;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Inventory|Module Info")
    FText EffectText;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Inventory|Module Info")
    FSlateColor EffectColor = FSlateColor(FLinearColor::White);
};
