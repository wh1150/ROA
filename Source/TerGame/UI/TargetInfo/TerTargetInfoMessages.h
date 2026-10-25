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

    // --- 현재 락온 지점에 대응하는 아머 ID. 몸체 중심 또는 연결되지 않은 지점이면 None이다.
    UPROPERTY(BlueprintReadWrite, Category = "Ter|Target Info")
    FName SelectedArmorEntryId;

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
