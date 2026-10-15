#pragma once

#include "CoreMinimal.h"
#include "TerTargetInfoMessages.generated.h"

class AActor;
class APlayerController;
class UTerTargetInfoViewModel;

USTRUCT(BlueprintType)
struct TERGAME_API FTerLockOnTargetChangedMessage
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadWrite, Category = "Ter|Target Info")
    TObjectPtr<APlayerController> PlayerController = nullptr;

    UPROPERTY(BlueprintReadWrite, Category = "Ter|Target Info")
    TObjectPtr<AActor> TargetActor = nullptr;

    UPROPERTY(BlueprintReadWrite, Category = "Ter|Target Info")
    TObjectPtr<UTerTargetInfoViewModel> TargetViewModel = nullptr;

    UPROPERTY(BlueprintReadWrite, Category = "Ter|Target Info")
    bool bHasCompletedEntry = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerLockOnEntryCompletedMessage
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadWrite, Category = "Ter|Target Info")
    TObjectPtr<APlayerController> PlayerController = nullptr;

    UPROPERTY(BlueprintReadWrite, Category = "Ter|Target Info")
    TObjectPtr<AActor> TargetActor = nullptr;
};
