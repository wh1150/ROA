#include "TerInstantReplayNotifications.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "TerInstantReplayNotifications"

void FTerInstantReplayNotifications::Show(const FText& Message, bool bFailure, const FString& OutputPath)
{
    check(IsInGameThread());

    if (!FSlateApplication::IsInitialized())
    {
        return;
    }

    Items.RemoveAll([](const TWeakPtr<SNotificationItem>& Item)
    {
        return !Item.IsValid();
    });

    FNotificationInfo Info(Message);
    Info.ExpireDuration = bFailure ? 12.0f : 5.0f;
    Info.bUseSuccessFailIcons = true;

    if (!OutputPath.IsEmpty())
    {
        Info.HyperlinkText = LOCTEXT("OpenFolder", "Open folder");
        Info.Hyperlink = FSimpleDelegate::CreateLambda([OutputPath]()
        {
            FPlatformProcess::ExploreFolder(*FPaths::GetPath(OutputPath));
        });

        Info.ButtonDetails.Emplace(
            LOCTEXT("CopyPath", "Copy path"),
            LOCTEXT("CopyPathTooltip", "Copy the output path to the clipboard."),
            FSimpleDelegate::CreateLambda([OutputPath]()
            {
                FPlatformApplicationMisc::ClipboardCopy(*OutputPath);
            }),
            SNotificationItem::CS_None);
        if (OutputPath.EndsWith(TEXT(".mp4")) && OnConvert)
        {
            const TFunction<void(const FString&, const FString&)> Convert = OnConvert;
            Info.ButtonDetails.Emplace(LOCTEXT("GIF", "GIF"), LOCTEXT("GIFHelp", "Convert the last 10 seconds to a 640px, 15fps GIF."),
                FSimpleDelegate::CreateLambda([Convert, OutputPath]()
                {
                    Convert(TEXT("gif"), OutputPath);
                }), SNotificationItem::CS_None);
            Info.ButtonDetails.Emplace(LOCTEXT("WebM", "WebM"), LOCTEXT("WebMHelp", "Convert the full clip to VP9 WebM."),
                FSimpleDelegate::CreateLambda([Convert, OutputPath]()
                {
                    Convert(TEXT("webm"), OutputPath);
                }), SNotificationItem::CS_None);
        }
    }

    TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info);

    if (Item.IsValid())
    {
        if (bFailure)
        {
            Item->SetCompletionState(SNotificationItem::CS_Fail);
        }

        Items.Add(Item);
    }
}

void FTerInstantReplayNotifications::Shutdown()
{
    check(IsInGameThread());

    for (const TWeakPtr<SNotificationItem>& WeakItem : Items)
    {
        if (TSharedPtr<SNotificationItem> Item = WeakItem.Pin())
        {
            Item->SetEnabled(false);
            Item->SetHyperlink(FSimpleDelegate(), FText::GetEmpty());
            Item->SetFadeOutDuration(0.0f);
            Item->Fadeout();
        }
    }

    Items.Empty();
    OnConvert = nullptr;
}

#undef LOCTEXT_NAMESPACE
