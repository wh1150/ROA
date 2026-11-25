#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TerSettingsKeyBindingRow.generated.h"

class UImage;
class UTextBlock;
class UTexture2D;
class UWidgetAnimation;
class UTerSettingsKeyBindButton;

// --- 조작설정 키 목록의 한 행. 동작 이름과 주/보조 키 버튼을 표시하며, 리바인드 흐름은 설정 화면이 처리한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerSettingsKeyBindingRow : public UUserWidget
{
    GENERATED_BODY()

public:
    // --- 0은 주 입력, 1은 보조 입력이다.
    static constexpr int32 SlotCount = 2;

    UTerSettingsKeyBindButton* GetKeyButton(int32 SlotIndex) const;

    // --- 중복·미할당 행은 경고 색으로 표시한다.
    void SetActionLabel(const FText& Text, bool bWarning);

    // --- 키 아이콘(키보드·마우스 또는 패드 계열)을 표시하고, 아이콘이 없거나 미할당이면 텍스트로 표시한다.
    void SetKey(int32 SlotIndex, const FKey& Key, const FString& GamepadName);

    // --- 입력 대기 중인 칸은 호버가 끝나도 확장 상태를 유지한다.
    void SetKeyHeld(int32 SlotIndex, bool bHeld);

protected:
    virtual void NativePreConstruct() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeOnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath,
        const FFocusEvent& InFocusEvent) override;

    // --- 경고 행의 동작 이름 색이다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Key Binding")
    FLinearColor WarningColor = FLinearColor(1.0f, 0.8f, 0.1f);

    // --- 키 아이콘 표시 크기(Slate 단위).
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Key Binding")
    FVector2D KeyIconSize = FVector2D(36.0f, 36.0f);

    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UTextBlock> KeyBindingCategory;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UTerSettingsKeyBindButton> KeyBindingMainButton;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UTerSettingsKeyBindButton> KeyBindingSubButton;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UTextBlock> KeyBindingMain;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UTextBlock> KeyBindingSub;

    // --- 호버·포커스 시 확장되는 배경. 렌더 피벗과 크기 연출은 아래 애니메이션이 정한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> KeyBindingMainImage;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> KeyBindingSubImage;

    // --- 키 아이콘. 아이콘이 있으면 키 텍스트 대신 표시한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> KeyBindingMainIcon;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> KeyBindingSubIcon;

    // --- 0초는 접힌 상태, 끝은 펼친 상태다. 해제 시 역재생한다.
    UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
    TObjectPtr<UWidgetAnimation> WGA_MainHover;

    UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
    TObjectPtr<UWidgetAnimation> WGA_SubHover;

private:
    UFUNCTION()
    void HandleKeyHoverChanged();

    void RefreshSlot(int32 SlotIndex);
    UWidgetAnimation* GetHoverAnimation(int32 SlotIndex) const;
    UTextBlock* GetKeyText(int32 SlotIndex) const;
    UImage* GetKeyIcon(int32 SlotIndex) const;
    void ApplyKeyIcon(int32 SlotIndex, UTexture2D* Texture);

    // --- 공용 UI 번들에 없는 아이콘만 비동기로 불러온다. 새 키가 들어오면 이전 요청은 버린다.
    TSharedPtr<struct FStreamableHandle> IconLoadHandles[SlotCount];
    bool bFocused[SlotCount] = {};
    bool bHeld[SlotCount] = {};
    bool bExpanded[SlotCount] = {};
    TOptional<FSlateColor> NormalLabelColor;
};
