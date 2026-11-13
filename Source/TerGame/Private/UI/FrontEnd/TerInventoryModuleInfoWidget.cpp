#include "UI/FrontEnd/TerInventoryModuleInfoWidget.h"

#include "Blueprint/WidgetTree.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/DynamicEntryBox.h"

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
    InitializeEffectColumns();
    CacheRevealWidgets();
    Super::NativeOnInitialized();
}

void UTerInventoryModuleInfoWidget::NativeConstruct()
{
    Super::NativeConstruct();
    ApplyEffectTextColors();
}

void UTerInventoryModuleInfoWidget::InitializeEffectColumns()
{
    SetEffectHeadingWidget = Cast<UTextBlock>(GetWidgetFromName(TEXT("Description")));
    SetEffectsWidget = Cast<UTextBlock>(GetWidgetFromName(TEXT("Description_3")));
    if (!SetEffectHeadingWidget || !SetEffectsWidget)
    {
        SetEffectHeadingWidget = nullptr;
        SetEffectsWidget = nullptr;
        return;
    }
    // --- 일반 효과 제목을 유지하고 디자이너 예시 행은 표시에서 제외한다.
    MarkerNameText_3 = Cast<UTextBlock>(GetWidgetFromName(TEXT("ModuleInfo")));
    EquipmentStatusWidget = Cast<UTextBlock>(GetWidgetFromName(TEXT("ModuleInfo_1")));
    // --- 기존 Construct 색상 노드도 새 위젯을 참조하게 한다.
    if (!MarkerNameText_4)
    {
        MarkerNameText_4 = EquipmentStatusWidget;
    }
    if (ModuleDescriptionText)
    {
        ModuleDescriptionText->SetText(NSLOCTEXT("TerInventory", "ModuleIndividualEffects", "[장비 개별 효과]"));
    }
    if (SetEffectEntries)
    {
        SetEffectsWidget->SetVisibility(ESlateVisibility::Collapsed);
    }
    else
    {
        SetEffectRows.Add(SetEffectsWidget);
    }
    for (const FName PreviewRow : {FName(TEXT("TargetShieldText")), FName(TEXT("TargetShieldText_1")),
        FName(TEXT("TargetShieldText_2")), FName(TEXT("TargetShieldText_3"))})
    {
        if (UWidget* Widget = GetWidgetFromName(PreviewRow))
        {
            Widget->SetVisibility(ESlateVisibility::Collapsed);
        }
    }
}

void UTerInventoryModuleInfoWidget::UpdateSetEffectRows(
    const FText& Fallback, const TArray<FTerInventorySetEffectLine>& EffectLines)
{
    const int32 RowCount = EffectLines.IsEmpty() && !Fallback.IsEmpty() ? 1 : EffectLines.Num();
    if (SetEffectEntries)
    {
        EnsureSetEffectRows(RowCount);
        for (UUserWidget* Entry : SetEffectEntries->GetAllEntries())
        {
            UTextBlock* Row = Cast<UTextBlock>(Entry->GetWidgetFromName(TEXT("EffectText")));
            if (Row && !SetEffectRows.Contains(Row))
            {
                SetEffectRows.Add(Row);
                FTerTargetTextLine& Line = Lines.AddDefaulted_GetRef();
                Line.Widget = Row;
                Line.Row = 3;
                LineStartTimes.Add(0.0f);
            }
        }
    }
    for (int32 Index = 0; Index < SetEffectRows.Num(); ++Index)
    {
        UTextBlock* Row = SetEffectRows[Index];
        if (Index >= RowCount)
        {
            Row->SetText(FText::GetEmpty());
            Row->SetVisibility(ESlateVisibility::Collapsed);
            continue;
        }
        const FTerInventorySetEffectLine* EffectLine = EffectLines.IsValidIndex(Index) ? &EffectLines[Index] : nullptr;
        Row->SetText(EffectLine ? EffectLine->Text : Fallback);
        Row->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    }
}

void UTerInventoryModuleInfoWidget::ApplyEffectTextColors()
{
    UTextBlock* StatusWidget = EquipmentStatusWidget ? EquipmentStatusWidget.Get() : MarkerNameText_3.Get();
    if (StatusWidget)
    {
        if (!DefaultEquipmentStatusColor.IsSet())
        {
            DefaultEquipmentStatusColor = StatusWidget->GetColorAndOpacity();
        }
        const bool bShowUnequipped = bModuleStatusInitialized && !EquipmentStatusText.IsEmpty() && !bEquipmentStatusEquipped;
        StatusWidget->SetColorAndOpacity(bShowUnequipped
            ? FSlateColor(UnmetStatusColor) : DefaultEquipmentStatusColor.GetValue());
    }
    if (!SetEffectHeadingWidget)
    {
        return;
    }
    // --- Common Text가 P3/P4 스타일을 동기화한 뒤 카드의 표시 색을 적용한다.
    SetEffectHeadingWidget->SetColorAndOpacity(FSlateColor(ActiveSetEffectColor));
    if (ModuleDescriptionText)
    {
        ModuleDescriptionText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
    }
    if (ModuleStatsText)
    {
        ModuleStatsText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
    }
    for (int32 Index = 0; Index < CachedSetEffectLines.Num() && Index < SetEffectRows.Num(); ++Index)
    {
        const FTerInventorySetEffectLine& EffectLine = CachedSetEffectLines[Index];
        const FLinearColor Color = !EffectLine.bIsEffect
            ? (EffectLine.bSatisfied || EffectLine.bActive ? ActiveSetEffectColor : UnmetStatusColor)
            : EffectLine.bSatisfied ? FLinearColor::White : InactiveSetEffectColor;
        SetEffectRows[Index]->SetColorAndOpacity(FSlateColor(Color));
    }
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
        if (SetEffectsWidget)
        {
            ModuleDescriptionText->SetVisibility(Stats.IsEmpty()
                ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
        }
        else
        {
            ModuleDescriptionText->SetText(Description);
            OnDescriptionPresenceChanged(!Description.IsEmpty());
        }
    }
    if (ModuleStatsText)
    {
        ModuleStatsText->SetText(SetEffectsWidget && Stats.IsEmpty() ? Description : Stats);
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
                : Text == ModuleDescriptionText || Text == SetEffectHeadingWidget ? 2
                : Text == ModuleStatsText || Text == SetEffectsWidget ? 3 : 0;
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
    ApplyEffectTextColors();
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
        if (Text.IsEmpty())
        {
            continue;
        }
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
    const FText& EquipmentStatus, const FText& SetBonusStatus,
    const FText& SetEffectHeading, const FText& SetEffects,
    const TArray<FTerInventorySetEffectLine>& SetEffectLines, bool bEquipped)
{
    if (bModuleStatusInitialized && EquipmentStatusText.EqualTo(EquipmentStatus)
        && SetBonusStatusText.EqualTo(SetBonusStatus)
        && SetEffectHeadingText.EqualTo(SetEffectHeading) && SetEffectsText.EqualTo(SetEffects)
        && CachedSetEffectLines == SetEffectLines && bEquipmentStatusEquipped == bEquipped)
    {
        return false;
    }
    RestoreRevealContent();
    bModuleStatusInitialized = true;
    bEquipmentStatusEquipped = bEquipped;
    EquipmentStatusText = EquipmentStatus;
    SetBonusStatusText = SetBonusStatus;
    SetEffectHeadingText = SetEffectHeading;
    SetEffectsText = SetEffects;
    CachedSetEffectLines = SetEffectLines;
    if (EquipmentStatusWidget)
    {
        EquipmentStatusWidget->SetText(EquipmentStatus);
    }
    else
    {
        if (MarkerNameText_3)
        {
            MarkerNameText_3->SetText(EquipmentStatus);
        }
        if (MarkerNameText_4)
        {
            MarkerNameText_4->SetText(SetBonusStatus);
        }
    }
    if (SetEffectsWidget)
    {
        SetEffectHeadingWidget->SetText(SetEffectHeading);
        SetEffectHeadingWidget->SetVisibility(SetEffectHeading.IsEmpty()
            ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
        UpdateSetEffectRows(SetEffects, SetEffectLines);
    }
    ApplyEffectTextColors();
    return true;
}
