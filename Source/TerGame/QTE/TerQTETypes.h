#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "TerQTETypes.generated.h"

class AActor;
class ACharacter;
class APlayerController;
class UAnimSequenceBase;

/** Broadcast on TerQTETags::Message_Cue. Consumers filter by actor and cue tag; unconsumed cues do nothing. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerQTECueMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|QTE")
	TObjectPtr<AActor> Actor = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|QTE")
	FGameplayTag CueTag;

	UPROPERTY(BlueprintReadOnly, Category="Ter|QTE")
	TObjectPtr<UAnimSequenceBase> Animation = nullptr;
};

/** Why a QTE gate stopped showing its prompt. */
UENUM(BlueprintType)
enum class ETerQTEPromptEndReason : uint8
{
	/** The prompt is being shown. */
	None,
	/** The awaited input arrived. */
	Input,
	/** The owner cancelled the gate before the input. */
	Cancelled
};

/** Broadcast on TerQTETags::UI_Prompt. The UI owns presentation; PromptId identifies UI-owned content. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerQTEPromptMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|QTE")
	TObjectPtr<APlayerController> PlayerController = nullptr;

	/** Identifies one gate activation; show and hide messages of the same activation share it. */
	UPROPERTY(BlueprintReadOnly, Category="Ter|QTE")
	FGuid GateId;

	UPROPERTY(BlueprintReadOnly, Category="Ter|QTE")
	FName PromptId;

	UPROPERTY(BlueprintReadOnly, Category="Ter|QTE")
	bool bVisible = false;

	/** Set on the hide message; None while bVisible is true. */
	UPROPERTY(BlueprintReadOnly, Category="Ter|QTE")
	ETerQTEPromptEndReason EndReason = ETerQTEPromptEndReason::None;
};

/** 잡기 탈출 게이지의 플레이어별 표시 상태. */
USTRUCT()
struct FTerGrabMashGaugeMessage
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<APlayerController> PlayerController = nullptr;

	TWeakObjectPtr<ACharacter> Boss;
	TWeakObjectPtr<ACharacter> Captive;

	FGuid SessionId;
	float Gauge = 0.0f;
	float TimeLeft = 0.0f;
	float GunFireRemainingPercent = 0.0f;
	float GunFiringProgressPercent = 0.0f;
	bool bVisible = false;
	bool bStarted = false;
	bool bPulse = false;
};
