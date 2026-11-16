#pragma once

#include "CoreMinimal.h"
#include "TerPopupObjectiveMessages.generated.h"

class APlayerController;

/** Both ACK and Closed must echo this identity, including PlayerController. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerPopupResponseMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Popup")
	TObjectPtr<APlayerController> PlayerController = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Popup")
	FGuid SessionId;

	UPROPERTY(BlueprintReadWrite, Category="Popup")
	FGuid RequestId;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerPopupPresentationMessage : public FTerPopupResponseMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Popup")
	FName PopupId;

	UPROPERTY(BlueprintReadWrite, Category="Popup")
	bool bVisible = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerObjectiveChangedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Objective")
	TObjectPtr<APlayerController> PlayerController = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Objective")
	FGuid SessionId;

	UPROPERTY(BlueprintReadWrite, Category="Objective")
	FGuid RequestId;

	UPROPERTY(BlueprintReadWrite, Category="Objective")
	bool bVisible = false;

	UPROPERTY(BlueprintReadWrite, Category="Objective")
	FText Title;

	UPROPERTY(BlueprintReadWrite, Category="Objective")
	int32 CurrentCount = 0;

	/** 0 = text-only objective (ShowObjective); the count is not shown. */
	UPROPERTY(BlueprintReadWrite, Category="Objective")
	int32 TargetCount = 0;

	UPROPERTY(BlueprintReadWrite, Category="Objective")
	bool bCompleted = false;

	/** Every shown objective of this session completed: the panel holds, fades out, then the entries are hidden (D127). */
	UPROPERTY(BlueprintReadWrite, Category="Objective")
	bool bFadingOut = false;

	/** Valid while bFadingOut: completed look stays this long before the fade starts. */
	UPROPERTY(BlueprintReadWrite, Category="Objective")
	float CompletedHoldSeconds = 0.f;

	/** Valid while bFadingOut: fade duration; entries are hidden after hold + fade. */
	UPROPERTY(BlueprintReadWrite, Category="Objective")
	float FadeOutSeconds = 0.f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerObjectiveRequestMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Objective")
	TObjectPtr<APlayerController> PlayerController = nullptr;

	/** Invalid requests all snapshots for this player; a valid ID requests one objective. */
	UPROPERTY(BlueprintReadWrite, Category="Objective")
	FGuid RequestId;
};
