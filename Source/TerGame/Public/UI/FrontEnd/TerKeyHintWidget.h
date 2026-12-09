#pragma once

#include "CoreMinimal.h"
#include "CommonInputTypeEnum.h"
#include "CommonUserWidget.h"
#include "Engine/DeveloperSettings.h"
#include "Types/SlateEnums.h"
#include "TerKeyHintWidget.generated.h"

class UBorder;
class UImage;
class UButton;
class UCommonTextBlock;
class UCommonTextStyle;
class UTexture2D;
class ULocalPlayer;
class UInputAction;
class UCurveFloat;
class UProgressBar;
struct FStreamableHandle;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerKeyHintClicked);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerKeyHintDirectionClicked, EUINavigation, Direction);

/** Logical UI input whose glyph changes with the active input device. */
UENUM(BlueprintType)
enum class ETerUIKeyHint : uint8
{
	Back,
	Confirm,
	Reset,
	ResetAll,
	TabPrevious,
	TabNext,
	Respawn,
	DirectionVertical UMETA(DisplayName="상하"),
	DirectionHorizontal UMETA(DisplayName="좌우"),
	DirectionAll UMETA(DisplayName="전체"),
	DirectionUp UMETA(DisplayName="상"),
	DirectionDown UMETA(DisplayName="하"),
	DirectionLeft UMETA(DisplayName="좌"),
	DirectionRight UMETA(DisplayName="우"),
	// --- 상호작용·길게 눌러 실행(키보드 F, 패드 확인 버튼).
	Interact UMETA(DisplayName="상호작용(F)"),
	AuxiliaryInteract UMETA(DisplayName="보조상호작용 (E)")
};

USTRUCT()
struct FTerDirectionHintIcons
{
	GENERATED_BODY()

	UPROPERTY()
	ETerUIKeyHint Hint = ETerUIKeyHint::DirectionAll;

	UPROPERTY()
	TSoftObjectPtr<UTexture2D> Keyboard;

	UPROPERTY()
	TSoftObjectPtr<UTexture2D> Xbox;

	UPROPERTY()
	TSoftObjectPtr<UTexture2D> PlayStation;

	UPROPERTY()
	TSoftObjectPtr<UTexture2D> Nintendo;
};

USTRUCT(BlueprintType)
struct FTerKeyHintKeyIcons
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Icons")
    FName KeyName;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Icons")
    TSoftObjectPtr<UTexture2D> Keyboard;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Icons")
    TSoftObjectPtr<UTexture2D> Xbox;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Icons")
    TSoftObjectPtr<UTexture2D> PlayStation;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Icons")
    TSoftObjectPtr<UTexture2D> Nintendo;
};

USTRUCT()
struct FTerKeyHintActionIcons
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Icons")
	TSoftObjectPtr<UInputAction> Action;

	UPROPERTY(EditAnywhere, Category="Icons")
	TSoftObjectPtr<UTexture2D> Keyboard;

	UPROPERTY(EditAnywhere, Category="Icons")
	TSoftObjectPtr<UTexture2D> Xbox;

	UPROPERTY(EditAnywhere, Category="Icons")
	TSoftObjectPtr<UTexture2D> PlayStation;

	UPROPERTY(EditAnywhere, Category="Icons")
	TSoftObjectPtr<UTexture2D> Nintendo;
};

UCLASS(Config=Game, defaultconfig, meta=(DisplayName="Ter Key Icons"))
class TERGAME_API UTerKeyIconSettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:

	UPROPERTY(Config, EditAnywhere, Category="Ter|KeyHint|Icons", meta=(ToolTip="실제 키 이름과 장치별 아이콘의 연결입니다. 공용 UI 번들에서 비동기로 미리 로드합니다."))
	TArray<FTerKeyHintKeyIcons> KeyIcons;

	UPROPERTY(Config, EditAnywhere, Category="Ter|KeyHint|Icons", meta=(ToolTip="지정한 장치에서는 이 액션의 키를 나눠 보여 주지 않고 이 그림 하나를 보여 준다. 비운 장치는 기존 키 표시"))
	TArray<FTerKeyHintActionIcons> ActionIcons;

	UPROPERTY(Config, EditAnywhere, Category="Ter|KeyHint|Icons")
	TMap<ETerUIKeyHint, FName> KeyboardHintKeys;

	UPROPERTY(Config, EditAnywhere, Category="Ter|KeyHint|Icons")
	TMap<ETerUIKeyHint, FName> GamepadHintKeys;

};

namespace TerUIKeyIcons
{
	/** Foundation Controller_Icon texture for the hint on the given device. */
	TERGAME_API FSoftObjectPath ResolveIconPath(ETerUIKeyHint Hint, ECommonInputType InputType, const FString& GamepadName);
	/** Every icon path required by keyboard and the supported gamepad families. */
	TERGAME_API void GetPreloadPaths(TArray<FSoftObjectPath>& OutPaths);
	TERGAME_API bool IsPlayStationGamepad(const FString& GamepadName);
	TERGAME_API bool IsNintendoGamepad(const FString& GamepadName);
	/**
	 * Keys of one device in mapping order, without duplicates or touch keys. Stick and mouse axes collapse into one
	 * 2D key each (Gamepad_Left2D, Gamepad_Right2D, Mouse2D) so a 2D action shows one stick, not one icon per axis.
	 */
	TERGAME_API void GetActionKeys(const TArray<FKey>& MappedKeys, bool bGamepad, TArray<FKey>& OutKeys);
	/** Current input type and gamepad name of a local player (Mouse & Keyboard when unknown). */
	TERGAME_API ECommonInputType GetInputType(const ULocalPlayer* LocalPlayer, FString* OutGamepadName = nullptr);
}

/**
 * 하단 안내와 탐색에 사용하는 키 그림과 문구. 내부 구조와 배치는 WBP에서 구성한다.
 */
USTRUCT(BlueprintType)
struct FTerKeyHintElementTint
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tint")
	FLinearColor Normal = FLinearColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tint")
	FLinearColor Hovered = FLinearColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tint")
	FLinearColor Pressed = FLinearColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tint")
	FLinearColor Disabled = FLinearColor::White;
};

UCLASS(Blueprintable, Config=Game)
class TERGAME_API UTerKeyHintWidget : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	UTerKeyHintWidget(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category="Ter|KeyHint")
	void SetLabel(const FText& InLabel);

	UFUNCTION(BlueprintCallable, Category="Ter|KeyHint")
	void SetHint(ETerUIKeyHint InHint);

	UFUNCTION(BlueprintCallable, Category="Ter|KeyHint")
	void RefreshIcon();

	// --- 길게 누르기 등 진행도(0~1)를 표시한다. Progress Curve가 있으면 그 커브를 거친 값으로 진행 바를 채운다.
	UFUNCTION(BlueprintCallable, Category="Ter|KeyHint")
	void SetProgress(float InProgress);

	// --- 진행 바를 별도로 숨기는 디자인에서 홀드가 시작될 때 표시한다.
	void RevealProgressBar();

	UFUNCTION(BlueprintPure, Category="Ter|KeyHint")
	float GetProgress() const { return Progress; }

	// --- 선택 사항. 진행도 0~1(가로)을 진행 바 값(세로)으로 바꾼다. 비우면 그대로 쓴다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|KeyHint")
	TObjectPtr<UCurveFloat> ProgressCurve;

	// --- 진행도가 바뀌었다. Curved = 커브를 거친 값. 추가 연출은 BP에서 처리한다.
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|KeyHint")
	void OnProgressChanged(float Linear, float Curved);

	// --- 호출부가 이미 준비한 아이콘을 표시한다. nullptr이면 기본 키 아이콘으로 복귀한다.
	UFUNCTION(BlueprintCallable, Category="Ter|KeyHint")
	void SetIconOverride(UTexture2D* Texture);

	// --- 버튼 동작은 사용처가 연결한다. 대상 버튼이 있으면 기존 클릭 경로를 재사용한다.
	UFUNCTION(BlueprintCallable, Category="Ter|KeyHint")
	void SetClickTarget(UButton* Button);

	UButton* GetKeyHintButton() const { return KeyHintButton.Get(); }

	UPROPERTY(BlueprintAssignable, Category="Ter|KeyHint")
	FTerKeyHintClicked OnClicked;

	UPROPERTY(BlueprintAssignable, Category="Ter|KeyHint", meta=(ToolTip="방향 유형일 때 실제로 선택한 방향을 전달합니다."))
	FTerKeyHintDirectionClicked OnDirectionClicked;

	// --- 키보드와 패드 방향 아이콘을 공용 UI 번들에서 미리 로드한다.
	UPROPERTY(Config)
	TArray<FTerDirectionHintIcons> DirectionIcons;

	// --- 선택 사항. 지정하면 고정 UI 키 대신 현재 Enhanced Input 매핑·입력 장치를 표시한다.
	UPROPERTY(EditAnywhere, BlueprintSetter=SetInputAction, Category="Ter|KeyHint")
	TObjectPtr<UInputAction> InputAction;

	UFUNCTION(BlueprintCallable, Category="Ter|KeyHint")
	void SetInputAction(UInputAction* Action);

	/**
	 * Shows the KeyIndex-th key the action is bound to on the current device (see TerUIKeyIcons::GetActionKeys).
	 * Index 0 behaves like SetInputAction; a higher index collapses the widget while the device has no such key.
	 */
	UFUNCTION(BlueprintCallable, Category="Ter|KeyHint")
	void SetInputActionKey(UInputAction* Action, int32 KeyIndex);

	// --- 활성 IMC와 별개로 사용자 프로필에 등록된 메뉴 입력을 표시한다.
	void SetPlayerMappingName(FName InMappingName);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint", meta=(ToolTip="표시할 키 또는 방향 묶음을 선택합니다."))
	ETerUIKeyHint Hint = ETerUIKeyHint::Back;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint")
	FText Label;

	UPROPERTY(EditAnywhere, Category="Ter|KeyHint")
	FVector2D IconSize = FVector2D(36.f, 36.f);

	/** Label font settings come only from this CommonTextStyle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint")
	TSubclassOf<UCommonTextStyle> LabelTextStyle;

	// --- 위젯 외형 오버라이드 -----------------------------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint|Appearance", meta=(ToolTip="키보드와 패드의 기본 아이콘 대신 표시할 텍스처입니다. 비워 두면 기존 키 매핑을 사용합니다."))
	TSoftObjectPtr<UTexture2D> KeyIconOverride;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint|Appearance", meta=(ToolTip="키 아이콘에 지정한 색을 적용합니다. 기본값은 꺼짐입니다."))
	bool bOverrideIconColor = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint|Appearance", meta=(EditCondition="bOverrideIconColor", ToolTip="키 아이콘에 적용할 색과 투명도입니다. 기본 색은 흰색입니다."))
	FLinearColor IconColorOverride = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint|Appearance", meta=(ToolTip="배경 브러시에 지정한 색을 적용합니다. 기본값은 꺼짐입니다."))
	bool bOverrideBackgroundColor = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint|Appearance", meta=(EditCondition="bOverrideBackgroundColor", ToolTip="배경 브러시에 적용할 색과 투명도입니다. 기본 색은 흰색입니다."))
	FLinearColor BackgroundColorOverride = FLinearColor::White;

	// --- 버튼 상태와 진행 바의 곱셈 색상 -----------------------------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint|Appearance|State Tint|Background", meta=(ToolTip="기본 상태에서 버튼의 기존 색에 곱할 색입니다."))
	FLinearColor NormalTint = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint|Appearance|State Tint|Background", meta=(ToolTip="커서가 버튼 위에 있을 때 기존 색에 곱할 색입니다."))
	FLinearColor HoveredTint = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint|Appearance|State Tint|Background", meta=(ToolTip="버튼을 누르고 있는 동안 기존 색에 곱할 색입니다."))
	FLinearColor PressedTint = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint|Appearance|State Tint|Background", meta=(ToolTip="키 힌트나 버튼이 비활성화됐을 때 기존 색에 곱할 색입니다."))
	FLinearColor DisabledTint = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint|Appearance|State Tint|Progress", meta=(DisplayName="Normal Tint", ToolTip="진행 바 채움 색에 곱할 색입니다."))
	FLinearColor ProgressFillTint = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint|Appearance|State Tint|Icon")
	FTerKeyHintElementTint IconStateTint;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint|Appearance|State Tint|Text")
	FTerKeyHintElementTint TextStateTint;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint|Appearance|State Tint|Progress")
	FLinearColor ProgressHoveredTint = FLinearColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint|Appearance|State Tint|Progress")
	FLinearColor ProgressPressedTint = FLinearColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint|Appearance|State Tint|Progress")
	FLinearColor ProgressDisabledTint = FLinearColor::White;

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UImage> KeyIcon;
	// --- WBP_KeyHint에 배치된 배경 테두리를 연결한다.
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UBorder> Border_102;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UWidget> KeyFrame;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UCommonTextBlock> KeyLabel;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UCommonTextBlock> KeyText;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UButton> KeyHintButton;
	// --- 진행 바. 이 이름이 없으면 위젯 안의 첫 진행 바를 쓴다.
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UProgressBar> KeyProgress;

private:
	float Progress = 0.0f;
	// --- KeyProgress가 없으면 위젯 트리에서 첫 진행 바를 찾는다.
	UProgressBar* FindProgressBar();
	void ApplyProgress();
	void ApplyAppearance();
	UFUNCTION()
	void RefreshButtonTint();
	void HandleEnabledChanged(UObject* Object, UE::FieldNotification::FFieldId FieldId);
	TOptional<FLinearColor> OriginalIconColor;
	TOptional<FLinearColor> OriginalBackgroundColor;
	TOptional<FSlateColor> OriginalLabelColor;
	TOptional<FSlateColor> OriginalKeyTextColor;
	TOptional<FLinearColor> OriginalProgressFillColor;
	FDelegateHandle HintEnabledChangedHandle;
	FDelegateHandle ButtonEnabledChangedHandle;
	UFUNCTION()
	void HandleClicked();
	EUINavigation ResolveClickDirection() const;
	void RequestIcon(const FSoftObjectPath& Path);
	TWeakObjectPtr<UButton> ClickTarget;
	TWeakObjectPtr<UTexture2D> IconOverride;
	void HandleInputMethodChanged(ECommonInputType NewInputType);
	void ApplyIcon(ECommonInputType InputType, const FString& GamepadName);
	void ApplyActionIcon(ECommonInputType InputType, const FString& GamepadName);
public:
	// --- 키보드·마우스 키 또는 연결된 패드 계열의 버튼 아이콘 경로. 아이콘이 없는 키는 빈 경로다.
	static FSoftObjectPath ResolveActionIcon(const FKey& Key, const FString& GamepadName);
private:
	UFUNCTION()
	void HandleMappingsRebuilt();
	FName PlayerMappingName;
	int32 ActionKeyIndex = 0;
	FSoftObjectPath RequestedIcon;
	TSharedPtr<FStreamableHandle> IconLoadHandle;
};
