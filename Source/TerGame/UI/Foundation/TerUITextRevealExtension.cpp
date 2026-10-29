#include "UI/Foundation/TerUITextRevealExtension.h"

#include "Blueprint/UserWidget.h"
#include "Components/TextBlock.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

void UTerUITextRevealExtension::Play(UTextBlock* Text,
    const FTerUITextRevealSettings& Settings, float Delay)
{
    if (!Text)
    {
        return;
    }
    const int32 Index = Playbacks.IndexOfByPredicate([Text](const FPlayback& Playback)
    {
        return Playback.Text == Text;
    });
    FText FinalText = Text->GetText();
    float BaseOpacity = Text->GetRenderOpacity();
    if (Index != INDEX_NONE)
    {
        FPlayback& Previous = Playbacks[Index];
        // 재시작은 이전 원문을 유지하고, 외부에서 새로 설정한 텍스트는 새 원문으로 받는다.
        if (FinalText.EqualTo(Previous.LastText))
        {
            FinalText = Previous.FinalText;
        }
        BaseOpacity = Previous.BaseOpacity;
        Playbacks.RemoveAtSwap(Index);
    }
    if (Settings.Duration <= 0.0f || FinalText.IsEmpty())
    {
        Text->SetText(FinalText);
        Text->SetRenderOpacity(BaseOpacity);
        GetUserWidget()->UpdateCanTick();
        return;
    }
    FPlayback& Playback = Playbacks.AddDefaulted_GetRef();
    Playback.Text = Text;
    Playback.FinalText = FinalText;
    Playback.LastText = FinalText;
    Playback.BaseOpacity = BaseOpacity;
    Playback.Settings = Settings;
    Playback.Elapsed = -FMath::Max(Delay, 0.0f);
    Playback.Cache = UTerUIEffectLibrary::PrepareTextDecode(
        FinalText.ToString(), Settings.Characters, FMath::Rand());
    Text->SetRenderOpacity(0.0f);
    GetUserWidget()->UpdateCanTick();
}

void UTerUITextRevealExtension::Tick(const FGeometry& Geometry, float DeltaTime)
{
    if (Playbacks.IsEmpty())
    {
        return;
    }
    for (int32 Index = Playbacks.Num() - 1; Index >= 0; --Index)
    {
        FPlayback& Playback = Playbacks[Index];
        UTextBlock* Text = Playback.Text.Get();
        if (!Text)
        {
            Playbacks.RemoveAtSwap(Index);
            continue;
        }
        Playback.Elapsed += DeltaTime;
        if (Playback.Elapsed < 0.0f)
        {
            continue;
        }
        const FTerUITextRevealSettings& Settings = Playback.Settings;
        if (Playback.Elapsed >= Settings.Duration
            + FMath::Max(Settings.CompleteBlinkDuration, 0.0f))
        {
            Restore(Playback);
            Playbacks.RemoveAtSwap(Index);
            continue;
        }
        const float Progress = FMath::Clamp(Playback.Elapsed / Settings.Duration, 0.0f, 1.0f);
        const int32 Step = FMath::FloorToInt(
            Playback.Elapsed / FMath::Max(Settings.ShuffleInterval, 0.01f));
        if (Progress < 1.0f && Step != Playback.ShuffleStep)
        {
            const FText Display = FText::FromString(
                UTerUIEffectLibrary::EvaluateTextDecode(Playback.Cache, Progress));
            if (!Text->GetText().EqualTo(Display))
            {
                Text->SetText(Display);
            }
            Playback.LastText = Display;
            Playback.ShuffleStep = Step;
        }
        else if (Progress >= 1.0f && !Playback.LastText.EqualTo(Playback.FinalText))
        {
            Text->SetText(Playback.FinalText);
            Playback.LastText = Playback.FinalText;
        }
        float Alpha = UTerUIEffectLibrary::GetTextAppearAlpha(
            Playback.Elapsed, Settings.AppearBlinkDuration, Settings.BlinkInterval);
        if (Progress < 1.0f)
        {
            Alpha *= FMath::Clamp(Settings.UnresolvedOpacity, 0.0f, 1.0f);
        }
        else if (Settings.CompleteBlinkDuration > 0.0f)
        {
            Alpha *= UTerUIEffectLibrary::GetBlinkPulse(
                (Playback.Elapsed - Settings.Duration) / Settings.CompleteBlinkDuration, 2);
        }
        const float Opacity = Playback.BaseOpacity * Alpha;
        if (!FMath::IsNearlyEqual(Text->GetRenderOpacity(), Opacity))
        {
            Text->SetRenderOpacity(Opacity);
        }
    }
    if (Playbacks.IsEmpty())
    {
        GetUserWidget()->UpdateCanTick();
    }
}

void UTerUITextRevealExtension::Restore(FPlayback& Playback)
{
    if (UTextBlock* Text = Playback.Text.Get())
    {
        // 해제 직전 외부에서 새 데이터를 설정했다면 이전 원문으로 덮어쓰지 않는다.
        if (Text->GetText().EqualTo(Playback.LastText)
            && !Playback.LastText.EqualTo(Playback.FinalText))
        {
            Text->SetText(Playback.FinalText);
        }
        if (!FMath::IsNearlyEqual(Text->GetRenderOpacity(), Playback.BaseOpacity))
        {
            Text->SetRenderOpacity(Playback.BaseOpacity);
        }
    }
}

void UTerUITextRevealExtension::StopAll()
{
    for (FPlayback& Playback : Playbacks)
    {
        Restore(Playback);
    }
    Playbacks.Reset();
    GetUserWidget()->UpdateCanTick();
}

void UTerUITextRevealExtension::Destruct()
{
    StopAll();
    Super::Destruct();
}
