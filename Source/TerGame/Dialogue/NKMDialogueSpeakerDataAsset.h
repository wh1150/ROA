#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "NKMTextRef.h"
#include "NKMDialogueSpeakerDataAsset.generated.h"

UCLASS(BlueprintType)
class TERGAME_API UNKMDialogueSpeakerDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName SpeakerId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FNKMTextRef DisplayNameText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FGameplayTag DefaultEmotionTag;
};
