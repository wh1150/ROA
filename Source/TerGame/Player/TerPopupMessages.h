#pragma once

#include "CoreMinimal.h"
#include "TerPopupMessages.generated.h"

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
