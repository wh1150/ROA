#pragma once

#include "CoreMinimal.h"
#include "TerTargetInfoMessages.generated.h"

class AActor;
class APlayerController;
class UTerTargetInfoViewModel;

// --- 전투가 한 번 시작된 보스. 전투 이탈로는 제거하지 않으며 사망/대상 제거 시 UI가 정리한다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerBossEncounterMessage
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Ter|Target Info")
    TObjectPtr<APlayerController> PlayerController = nullptr;

    UPROPERTY(BlueprintReadOnly, Category="Ter|Target Info")
    TObjectPtr<AActor> BossActor = nullptr;
};

// --- 늦게 생성된 HUD가 진행 중인 보스의 스냅샷을 요청한다.
USTRUCT()
struct FTerBossEncounterRequest
{
    GENERATED_BODY()

    UPROPERTY()
    TObjectPtr<APlayerController> PlayerController = nullptr;
};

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
