#include "UI/Foundation/TerPotionWidget.h"

#include "Components/DynamicEntryBox.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

void UTerPotionWidget::NativeConstruct()
{
    Super::NativeConstruct();
    SetPotionCount(PotionCount);
}

void UTerPotionWidget::SetPotionCount(int32 Count)
{
    PotionCount = FMath::Max(0, Count);
    if (!PotionEntries)
    {
        return;
    }
    // 소멸 중인 막대도 자리를 유지한다. 재충전되면 제거를 취소하고 같은 엔트리를 사용한다.
    const TArray<UUserWidget*>& Entries = PotionEntries->GetAllEntries();
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        UUserWidget* Entry = Entries[Index];
        const bool bRemoving = Index >= PotionCount;
        const FEntryBlink* Blink = EntryBlinks.Find(Entry);
        if ((Blink && Blink->bRemoving != bRemoving) || (!Blink && bRemoving))
        {
            StartEntryBlink(Entry, bRemoving);
        }
    }
    while (PotionEntries->GetNumEntries() < PotionCount)
    {
        UUserWidget* Entry = PotionEntries->CreateEntry();
        if (!Entry)
        {
            break;
        }
        Entry->SetRenderOpacity(0.0f);
        StartEntryBlink(Entry, false);
    }
    UpdateEntryBlinks();
}

void UTerPotionWidget::StartEntryBlink(UUserWidget* Entry, bool bRemoving)
{
    FEntryBlink& Blink = EntryBlinks.FindOrAdd(Entry);
    Blink.StartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    Blink.Duration = FMath::Max(0.0f, bRemoving ? DisappearBlinkDuration : AppearBlinkDuration);
    Blink.Count = bRemoving ? DisappearBlinkCount : AppearBlinkCount;
    Blink.bRemoving = bRemoving;
    Blink.bStartVisible = Entry->GetRenderOpacity() >= 0.5f;
    if (UWorld* World = GetWorld(); World && !World->GetTimerManager().IsTimerActive(BlinkTimer))
    {
        World->GetTimerManager().SetTimer(BlinkTimer, this, &ThisClass::UpdateEntryBlinks, 1.0f / 60.0f, true);
    }
}

void UTerPotionWidget::UpdateEntryBlinks()
{
    UWorld* World = GetWorld();
    const double Now = World ? World->GetTimeSeconds() : 0.0;
    for (auto It = EntryBlinks.CreateIterator(); It; ++It)
    {
        UUserWidget* Entry = It.Key().Get();
        const FEntryBlink& Blink = It.Value();
        if (!Entry || !PotionEntries)
        {
            It.RemoveCurrent();
            continue;
        }
        const float Progress = Blink.Duration > 0.0f ? (Now - Blink.StartTime) / Blink.Duration : 1.0f;
        if (Progress >= 1.0f)
        {
            if (Blink.bRemoving)
            {
                PotionEntries->RemoveEntry(Entry);
            }
            else
            {
                Entry->SetRenderOpacity(1.0f);
            }
            It.RemoveCurrent();
            continue;
        }
        // 파형은 공통 함수를 사용하고, 시간은 월드 정지·시간 배율을 따른다.
        const float Opacity = UTerUIEffectLibrary::GetToggleBlink(Progress, Blink.Count, Blink.bStartVisible);
        if (Entry->GetRenderOpacity() != Opacity)
        {
            Entry->SetRenderOpacity(Opacity);
        }
    }
    if (World && EntryBlinks.IsEmpty())
    {
        World->GetTimerManager().ClearTimer(BlinkTimer);
    }
}

void UTerPotionWidget::NativeDestruct()
{
    Super::NativeDestruct();
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(BlinkTimer);
    }
    EntryBlinks.Reset();
    if (PotionEntries)
    {
        PotionEntries->Reset();
    }
}
