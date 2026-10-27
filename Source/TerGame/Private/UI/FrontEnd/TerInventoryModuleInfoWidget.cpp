#include "UI/FrontEnd/TerInventoryModuleInfoWidget.h"

#include "Blueprint/WidgetTree.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"

void UTerInventoryModuleInfoWidget::NativeOnInitialized()
{
    // 현재 인벤토리 BP의 텍스트를 연결한다. 기존 Scan Info 이름은 아래에서 계속 지원한다.
    if (!ModuleNameText)
    {
        ModuleNameText = Cast<UTextBlock>(GetWidgetFromName(TEXT("ModuleName")));
    }
    if (!ModuleDescriptionText)
    {
        ModuleDescriptionText = Cast<UTextBlock>(GetWidgetFromName(TEXT("Description_1")));
    }
    if (!ModuleStatsText)
    {
        ModuleStatsText = Cast<UTextBlock>(GetWidgetFromName(TEXT("Description_2")));
    }
    // 복제한 Scan Info의 기존 Designer 이름도 지원하여 원본 위젯을 변경하지 않는다.
    if (!ModuleNameText)
    {
        ModuleNameText = Cast<UTextBlock>(GetWidgetFromName(TEXT("EnemyName")));
    }
    if (!ModuleDescriptionText)
    {
        ModuleDescriptionText = Cast<UTextBlock>(GetWidgetFromName(TEXT("EnemyHP")));
    }
    if (!ModuleStatsText)
    {
        ModuleStatsText = Cast<UTextBlock>(GetWidgetFromName(TEXT("ShieldInfo")));
    }
    CacheRevealWidgets();
    Super::NativeOnInitialized();
}

void UTerInventoryModuleInfoWidget::SetModuleInfo(
    const FText& Name, const FText& Description, const FText& Stats)
{
    RestoreRevealContent();
    if (ModuleNameText)
    {
        ModuleNameText->SetText(Name);
    }
    if (ModuleDescriptionText)
    {
        ModuleDescriptionText->SetText(Description);
        OnDescriptionPresenceChanged(!Description.IsEmpty());
    }
    if (ModuleStatsText)
    {
        ModuleStatsText->SetText(Stats);
    }
    StartReveal();
}

void UTerInventoryModuleInfoWidget::ReplayReveal()
{
    RestoreRevealContent();
    StartReveal();
}

void UTerInventoryModuleInfoWidget::CacheRevealWidgets()
{
    // Designer의 참조와 행 분류는 재생마다 검색하지 않는다.
    TArray<UWidget*> Widgets;
    WidgetTree->GetAllWidgets(Widgets);
    for (UWidget* Widget : Widgets)
    {
        if (UTextBlock* Text = Cast<UTextBlock>(Widget))
        {
            FTerTargetTextLine& Line = Lines.AddDefaulted_GetRef();
            Line.Widget = Text;
            Line.Row = Text == ModuleNameText ? 1
                : Text == ModuleDescriptionText ? 2 : Text == ModuleStatsText ? 3 : 0;
        }
        else if (Widget->IsA<UImage>() || Widget->IsA<UBorder>())
        {
            FTerTargetScanVisual& Visual = Visuals.AddDefaulted_GetRef();
            Visual.Widget = Widget;
        }
    }
    LineStartTimes.SetNumZeroed(Lines.Num());
}

void UTerInventoryModuleInfoWidget::RestoreRevealContent()
{
    // 중간 복호화 문자열이나 점멸 중 알파를 다음 재생의 원본으로 저장하지 않는다.
    for (int32 Index : ActiveLines)
    {
        FTerTargetTextLine& Line = Lines[Index];
        if (Line.Widget)
        {
            Line.Widget->SetText(Line.FinalText);
            Line.Widget->SetRenderOpacity(1.0f);
        }
    }
    for (int32 Index : ActiveVisuals)
    {
        const FTerTargetScanVisual& Visual = Visuals[Index];
        if (UImage* Image = Cast<UImage>(Visual.Widget))
        {
            Image->SetColorAndOpacity(Visual.BaseColor);
        }
        else if (UBorder* Border = Cast<UBorder>(Visual.Widget))
        {
            Border->SetBrushColor(Visual.BaseColor);
        }
    }
    ActiveLines.Reset();
    ActiveVisuals.Reset();
}

void UTerInventoryModuleInfoWidget::StartReveal()
{
    const FString GlyphSource = ScrambleCharacters.IsEmpty() ? TEXT("?") : ScrambleCharacters;
    if (CachedScrambleCharacters != GlyphSource)
    {
        CachedScrambleCharacters = GlyphSource;
        RandomGlyphs = UTerUIEffectLibrary::SplitTextCharacters(GlyphSource);
    }
    for (int32 Index = 0; Index < Lines.Num(); ++Index)
    {
        FTerTargetTextLine& Line = Lines[Index];
        if (!Line.Widget || !Line.Widget->IsVisible())
        {
            continue;
        }
        const FText Text = Line.Widget->GetText();
        if (!Line.FinalText.EqualTo(Text))
        {
            Line.OriginalGlyphs = UTerUIEffectLibrary::SplitTextCharacters(Text.ToString());
        }
        Line.FinalText = Text;
        // 글자 경계는 유지하되 재생마다 복원 순서를 바꾼다. 행 지연은 Tick 밖에서 계산한다.
        Line.RevealSeed = FMath::Rand();
        Line.RestoreProgress = UTerUIEffectLibrary::GetGlyphRestoreProgress(
            Line.OriginalGlyphs, Line.RevealSeed);
        LineStartTimes[Index] = UTerUIEffectLibrary::GetScanInfoRowDelay(
            Line.Row, Line.RevealSeed, RowStartInterval);
        Line.Widget->SetRenderOpacity(0.0f);
        ActiveLines.Add(Index);
    }
    for (int32 Index = 0; Index < Visuals.Num(); ++Index)
    {
        FTerTargetScanVisual& Visual = Visuals[Index];
        if (!Visual.Widget || !Visual.Widget->IsVisible())
        {
            continue;
        }
        Visual.BaseColor = Visual.Widget->IsA<UImage>()
            ? Cast<UImage>(Visual.Widget)->GetColorAndOpacity()
            : Cast<UBorder>(Visual.Widget)->GetBrushColor();
        ActiveVisuals.Add(Index);
    }
    Elapsed = 0.0f;
    LastShuffleStep = INDEX_NONE;
    bRevealing = !ActiveLines.IsEmpty() || !ActiveVisuals.IsEmpty();
}

void UTerInventoryModuleInfoWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
    Super::NativeTick(Geometry, DeltaTime);
    if (!bRevealing)
    {
        return;
    }
    Elapsed += FMath::Max(0.0f, DeltaTime);
    const int32 Step = FMath::FloorToInt(Elapsed / FMath::Max(0.01f, ShuffleInterval));
    const float LineDuration = FMath::Max(AppearBlinkDuration, RevealDuration + CompleteBlinkDuration);
    for (int32 ActiveIndex = ActiveLines.Num() - 1; ActiveIndex >= 0; --ActiveIndex)
    {
        const int32 Index = ActiveLines[ActiveIndex];
        FTerTargetTextLine& Line = Lines[Index];
        if (!Line.Widget)
        {
            ActiveLines.RemoveAtSwap(ActiveIndex);
            continue;
        }
        const float Age = Elapsed - LineStartTimes[Index];
        const float Progress = RevealDuration > 0.0f
            ? FMath::Clamp(Age / RevealDuration, 0.0f, 1.0f) : 1.0f;
        const bool bUpdateText = Progress < 1.0f ? Step != LastShuffleStep
            : !Line.Widget->GetText().IdenticalTo(Line.FinalText);
        if (Age >= 0.0f && bUpdateText)
        {
            Line.Widget->SetText(Progress >= 1.0f ? Line.FinalText : FText::FromString(
                UTerUIEffectLibrary::MakeScrambledText(Line.OriginalGlyphs,
                    Line.RestoreProgress, RandomGlyphs, Progress)));
        }
        float Alpha = UTerUIEffectLibrary::GetTextAppearAlpha(
            Age, AppearBlinkDuration, BlinkInterval);
        if (Progress < 1.0f)
        {
            Alpha *= UnresolvedOpacity;
        }
        else if (Age >= RevealDuration && CompleteBlinkDuration > 0.0f)
        {
            Alpha *= UTerUIEffectLibrary::GetBlinkPulse(FMath::Clamp(
                (Age - RevealDuration) / CompleteBlinkDuration, 0.0f, 1.0f));
        }
        if (Line.Widget->GetRenderOpacity() != Alpha)
        {
            Line.Widget->SetRenderOpacity(Alpha);
        }
        // 완료한 행은 최종 텍스트/알파를 유지하고 다른 행의 종료를 기다리며 다시 갱신하지 않는다.
        if (Age >= LineDuration)
        {
            ActiveLines.RemoveAtSwap(ActiveIndex);
        }
    }
    for (int32 Index : ActiveVisuals)
    {
        const FTerTargetScanVisual& Visual = Visuals[Index];
        FLinearColor Color = Visual.BaseColor;
        Color.A *= UTerUIEffectLibrary::GetTextAppearAlpha(
            Elapsed, AppearBlinkDuration, BlinkInterval);
        if (UImage* Image = Cast<UImage>(Visual.Widget))
        {
            if (Image->GetColorAndOpacity() != Color)
            {
                Image->SetColorAndOpacity(Color);
            }
        }
        else if (UBorder* Border = Cast<UBorder>(Visual.Widget))
        {
            if (Border->GetBrushColor() != Color)
            {
                Border->SetBrushColor(Color);
            }
        }
    }
    if (Elapsed >= AppearBlinkDuration)
    {
        ActiveVisuals.Reset();
    }
    LastShuffleStep = Step;
    bRevealing = !ActiveLines.IsEmpty() || !ActiveVisuals.IsEmpty();
}

bool UTerInventoryModuleInfoWidget::SetModuleStatus(
    const FText& EquipmentStatus, const FText& SetBonusStatus)
{
    if (EquipmentStatusText.EqualTo(EquipmentStatus) && SetBonusStatusText.EqualTo(SetBonusStatus))
    {
        return false;
    }
    RestoreRevealContent();
    EquipmentStatusText = EquipmentStatus;
    SetBonusStatusText = SetBonusStatus;
    if (MarkerNameText_3)
    {
        MarkerNameText_3->SetText(EquipmentStatus);
    }
    if (MarkerNameText_4)
    {
        MarkerNameText_4->SetText(SetBonusStatus);
    }
    return true;
}
