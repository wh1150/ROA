#pragma once

#include "CoreMinimal.h"

class SNotificationItem;

class FTerInstantReplayNotifications
{
public:
    void Show(const FText& Message, bool bFailure = false, const FString& OutputPath = FString());
    void Shutdown();
    TFunction<void(const FString&, const FString&)> OnConvert;

private:
    TArray<TWeakPtr<SNotificationItem>> Items;
};
