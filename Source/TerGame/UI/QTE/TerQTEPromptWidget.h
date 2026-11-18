#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "UI/TerUIUserWidget.h"
#include "TerQTEPromptWidget.generated.h"

class UCommonTextBlock;
class UImage;
class UInputAction;
class UTerKeyHintWidget;
struct FTerQTEPromptMessage;

/** QTE 프롬프트 한 종류의 표시 내용. RowName = FTerQTEPromptMessage::PromptId. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerQTEPromptRow : public FTableRowBase
{
	GENERATED_BODY()

	/** 키 아이콘으로 보여 줄 입력. 비우면 키 없이 문구만 표시한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|QTE")
	TObjectPtr<UInputAction> InputAction;

	/** 비우면 위젯의 DefaultLabel을 쓴다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|QTE")
	FText Label;

	/** 화면 중앙 기준 표시 위치(px, +X 오른쪽, +Y 아래). 등장·흔들림 연출은 이 위치를 기준으로 한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|QTE")
	FVector2D ScreenOffset = FVector2D::ZeroVector;
};

/**
 * HUD Extension으로 상주하는 임시 QTE 프롬프트. UTerQTEGate가 보내는 Ter.Player.UI.QTE.Prompt를 받아
 * 화면 중앙에 키와 문구를 띄운다. 입력은 받지 않는다(게이트가 플레이어 ASC 태그로 감지한다).
 * QTE 동안 월드는 0.01배로 느려지므로 움직임은 월드 시간이 아니라 Slate 실시간 델타로 진행한다.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerQTEPromptWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	UTerQTEPromptWidget(const FObjectInitializer& ObjectInitializer);

	/** 실시간 초만큼 현재 동작(등장·맥동·성공·취소)을 진행한다. NativeTick이 호출한다. */
	void AdvancePrompt(float DeltaSeconds);

	/** 표시 중이거나 사라지는 중이면 true. */
	UFUNCTION(BlueprintPure, Category="Ter|QTE")
	bool IsPromptVisible() const;

	/** 성공 또는 취소 동작으로 사라지는 중이면 true. */
	UFUNCTION(BlueprintPure, Category="Ter|QTE")
	bool IsHiding() const;

	UFUNCTION(BlueprintPure, Category="Ter|QTE")
	FGuid GetActiveGateId() const;

	UFUNCTION(BlueprintPure, Category="Ter|QTE")
	FText GetShownLabel() const;

	UFUNCTION(BlueprintPure, Category="Ter|QTE")
	UInputAction* GetShownInputAction() const;

	UFUNCTION(BlueprintPure, Category="Ter|QTE")
	FVector2D GetShownScreenOffset() const;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(EditDefaultsOnly, Category="Ter|QTE", meta=(RequiredAssetDataTags="RowStructure=/Script/TerGame.TerQTEPromptRow"))
	TObjectPtr<UDataTable> ContentTable;

	/** 행이 없거나 행의 문구가 비었을 때 쓰는 문구. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|QTE")
	FText DefaultLabel;

	// --- 등장: 크기 ShowStartScale → 1, 투명 → 불투명.
	UPROPERTY(EditDefaultsOnly, Category="Ter|QTE|Motion", meta=(ClampMin="0.0", Units="s"))
	float ShowDuration = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category="Ter|QTE|Motion", meta=(ClampMin="0.0"))
	float ShowStartScale = 1.4f;

	// --- 표시 중: 고리가 PulsePeriod마다 1 → PulseMaxScale로 커지며 옅어진다.
	UPROPERTY(EditDefaultsOnly, Category="Ter|QTE|Motion", meta=(ClampMin="0.0", Units="s"))
	float PulsePeriod = 0.8f;

	UPROPERTY(EditDefaultsOnly, Category="Ter|QTE|Motion", meta=(ClampMin="1.0"))
	float PulseMaxScale = 1.6f;

	UPROPERTY(EditDefaultsOnly, Category="Ter|QTE|Motion", meta=(ClampMin="0.0", ClampMax="1.0"))
	float PulseOpacity = 0.7f;

	// --- 입력 수락: 번쩍이며 SuccessEndScale까지 커지고 사라진다.
	UPROPERTY(EditDefaultsOnly, Category="Ter|QTE|Motion", meta=(ClampMin="0.0", Units="s"))
	float SuccessDuration = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category="Ter|QTE|Motion", meta=(ClampMin="0.0"))
	float SuccessEndScale = 1.35f;

	// --- 취소: CancelTint로 물든 뒤 좌우로 흔들리며 사라진다.
	UPROPERTY(EditDefaultsOnly, Category="Ter|QTE|Motion", meta=(ClampMin="0.0", Units="s"))
	float CancelDuration = 0.45f;

	UPROPERTY(EditDefaultsOnly, Category="Ter|QTE|Motion")
	FLinearColor CancelTint = FLinearColor(1.0f, 0.25f, 0.2f, 1.0f);

	/** 흔들림의 최대 좌우 이동(px). */
	UPROPERTY(EditDefaultsOnly, Category="Ter|QTE|Motion", meta=(ClampMin="0.0"))
	float CancelShakeDistance = 14.0f;

	/** 흔들림 속도(rad/s). */
	UPROPERTY(EditDefaultsOnly, Category="Ter|QTE|Motion", meta=(ClampMin="0.0"))
	float CancelShakeFrequency = 28.0f;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTerKeyHintWidget> KeyHint;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCommonTextBlock> PromptLabel;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UImage> PulseRing;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UImage> FlashImage;

private:
	enum class EPhase : uint8
	{
		Hidden,
		Shown,
		Success,
		Cancel
	};

	void HandlePromptMessage(FGameplayTag Channel, const FTerQTEPromptMessage& Message);
	void ShowPrompt(const FGuid& GateId, FName PromptId);
	void BeginHide(EPhase HidePhase);
	void FinishHide();
	FTerQTEPromptRow ResolveContent(FName PromptId) const;
	void ApplyPhaseVisuals();
	void ApplyNeutralVisuals();

	FGameplayMessageListenerHandle PromptListener;

	/** 표시 중인 행의 복사본. InputAction 참조를 GC가 볼 수 있도록 UPROPERTY로 둔다. */
	UPROPERTY(Transient)
	FTerQTEPromptRow ShownContent;
	FGuid ActiveGateId;
	EPhase Phase = EPhase::Hidden;
	float PhaseElapsed = 0.0f;
	float PulseElapsed = 0.0f;
};
