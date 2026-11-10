#include "TerInstantReplayStyle.h"

#include "Brushes/SlateImageBrush.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Styling/SlateStyle.h"
#include "Styling/SlateStyleRegistry.h"

TSharedPtr<FSlateStyleSet> FTerInstantReplayStyle::Style;

FName FTerInstantReplayStyle::GetStyleSetName()
{
    static const FName Name(TEXT("TerInstantReplayStyle"));
    return Name;
}

void FTerInstantReplayStyle::Register()
{
    check(IsInGameThread());
    if (Style.IsValid())
    {
        return;
    }

    Style = MakeShared<FSlateStyleSet>(GetStyleSetName());
    Style->SetContentRoot(IPluginManager::Get().FindPlugin(TEXT("TerInstantReplay"))->GetBaseDir() / TEXT("Resources"));
    const TCHAR* Commands[] =
    {
        TEXT("SaveReplay"), TEXT("ToggleManualRecording"), TEXT("Screenshot")
    };
    for (const TCHAR* Command : Commands)
    {
        const FString IconName = FString(TEXT("TerInstantReplay.")) + Command;
        const FString ImagePath = Style->RootToContentDir(Command, TEXT(".svg"));
        Style->Set(*IconName, new FSlateVectorImageBrush(ImagePath, FVector2D(20.0, 20.0)));
        Style->Set(*(IconName + TEXT(".Small")), new FSlateVectorImageBrush(ImagePath, FVector2D(16.0, 16.0)));
    }
    FSlateStyleRegistry::RegisterSlateStyle(*Style);
}

void FTerInstantReplayStyle::Unregister()
{
    check(IsInGameThread());
    if (Style.IsValid())
    {
        FSlateStyleRegistry::UnRegisterSlateStyle(*Style);
        Style.Reset();
    }
}
