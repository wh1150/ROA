#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "UI/TerUIUserWidget.h"
#include "TerControlHintWidget.generated.h"

class UCommonRichTextBlock;
struct FTerControlHintMessage;

/** One control hint. RowName = FTerControlHintMessage::HintId. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerControlHintRow : public FTableRowBase
{
	GENERATED_BODY()

	/** Rich text; may span several lines. <key id="Guard"/> shows the key bound to that id (see the decorator's Actions). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|ControlHint", meta=(MultiLine="true"))
	FText Text;

	/** Seconds to keep the hint shown when the message gives no duration. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|ControlHint", meta=(ClampMin="0.1", Units="s"))
	float Duration = 5.0f;
};

/**
 * Non-pausing control hint in HUD.Full (design doc 2026-11-16-design-control-hint-ui.md).
 * Listens to Ter.Player.UI.ControlHint for its own player, shows the row's text for a while and fades out.
 * A new hint first fades the current one out; the same hint only restarts its time; HintId None fades it out.
 * Time is Slate real time but stops while the world is paused. The hint box position is authored in the WBP.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerControlHintWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	UTerControlHintWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(EditDefaultsOnly, Category="Ter|ControlHint", meta=(RequiredAssetDataTags="RowStructure=/Script/TerGame.TerControlHintRow"))
	TObjectPtr<UDataTable> ContentTable;

	UPROPERTY(EditDefaultsOnly, Category="Ter|ControlHint", meta=(ClampMin="0.0", Units="s"))
	float FadeInTime = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category="Ter|ControlHint", meta=(ClampMin="0.0", Units="s"))
	float FadeOutTime = 0.35f;

	/** The box that fades. Place it with its canvas slot (anchor and offset). */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UWidget> HintBox;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCommonRichTextBlock> HintText;

private:
	enum class EPhase : uint8
	{
		Hidden,
		FadingIn,
		Shown,
		FadingOut
	};

	void HandleHintMessage(FGameplayTag Channel, const FTerControlHintMessage& Message);
	const FTerControlHintRow* FindRow(FName HintId) const;
	float ResolveDuration(const FTerControlHintRow& Row, float MessageDuration) const;
	void ShowNow(FName HintId, const FTerControlHintRow& Row, float Duration);
	void ResetToHidden();
	void AdvanceHint(float DeltaSeconds);
	void ApplyOpacity();

	FGameplayMessageListenerHandle HintListener;
	EPhase Phase = EPhase::Hidden;
	float Opacity = 0.0f;
	float Remaining = 0.0f;
	FName ShownHintId;

	bool bHasPending = false;
	FName PendingHintId;
	float PendingDuration = 0.0f;
};
