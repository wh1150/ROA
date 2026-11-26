#include "UI/Skill/TerSkillTreeWidget.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "CoreGlobals.h"
#include "Curves/CurveFloat.h"
#include "GameFramework/Pawn.h"
#include "Skill/TerSkillComponent.h"
#include "UI/Skill/TerSkillNodeWidget.h"

// --- 습득 상태와 연결선 도착 연출 -----------------------------
void UTerSkillTreeWidget::RemoveLineAnimation(int32 EntryIndex)
{
    for (int32 Index = LineAnims.Num() - 1; Index >= 0; --Index)
    {
        if (LineAnims[Index].EntryIndex == EntryIndex)
        {
            LineAnims.RemoveAt(Index, 1, EAllowShrinking::No);
        }
    }
}

const UTerSkillTreeWidget::FTerSkillLineAnim* UTerSkillTreeWidget::FindLineAnimation(int32 EntryIndex) const
{
    for (const FTerSkillLineAnim& Anim : LineAnims)
    {
        if (Anim.EntryIndex == EntryIndex)
        {
            return &Anim;
        }
    }
    return nullptr;
}

void UTerSkillTreeWidget::PlayNodeArrival(UTerSkillNodeWidget* Node, const ETerSkillNodeState NewState)
{
    if (!Node)
    {
        return;
    }
    Node->PlayStateArrivalAnimation(NewState);
    uint64& LastFrame = NewState == ETerSkillNodeState::Learned ? LastLearnSoundFrame : LastUnlockSoundFrame;
    if (LastFrame != GFrameCounter)
    {
        LastFrame = GFrameCounter;
        TerSkillUI::PlaySound(this, NewState == ETerSkillNodeState::Learned ? NodeLearnSound : NodeUnlockSound);
    }
}

float UTerSkillTreeWidget::EvaluateLearnLineFill(float Progress, bool bHoldPreview) const
{
    if (Progress <= 0.0f || Progress >= 1.0f)
    {
        return Progress;
    }

    if (const UCurveFloat* Curve = LearnLineFillCurve.Get())
    {
        const float Value = Curve->GetFloatValue(Progress);
        if (FMath::IsFinite(Value))
        {
            return FMath::Clamp(Value, 0.0f, 1.0f);
        }
    }

    return bHoldPreview ? Progress : FMath::InterpEaseOut(0.0f, 1.0f, Progress, LearnLineEaseExponent);
}

void UTerSkillTreeWidget::TickLineAnimations(float DeltaTime)
{
    if (LineAnims.IsEmpty())
    {
        return;
    }
    // --- 끝난 연출은 노드 상태를 바꾸고 이벤트를 보낸다. 뒤에서부터 지워 인덱스가 밀리지 않게 한다.
    for (int32 Index = LineAnims.Num() - 1; Index >= 0; --Index)
    {
        FTerSkillLineAnim& Anim = LineAnims[Index];
        Anim.Elapsed += DeltaTime;
        const float ArriveTime = Anim.Delay + Anim.Duration;
        // --- 선이 화면상 Node Anim Trigger Ratio만큼 차오르면 도착 노드 애니메이션을 미리 재생한다.
        if (!Anim.bNodeAnimPlayed && Entries.IsValidIndex(Anim.EntryIndex))
        {
            const float Progress = Anim.Duration > 0.0f
                ? FMath::Clamp((Anim.Elapsed - Anim.Delay) / Anim.Duration, 0.0f, 1.0f)
                : (Anim.Elapsed >= Anim.Delay ? 1.0f : 0.0f);
            const float Shown = EvaluateLearnLineFill(Progress, false);
            if (Progress > 0.0f && Shown >= NodeAnimTriggerRatio)
            {
                Anim.bNodeAnimPlayed = true;
                PlayNodeArrival(Entries[Anim.EntryIndex].Widget, Anim.ToState);
            }
        }
        if (!Anim.bArrived && Anim.Elapsed >= ArriveTime)
        {
            ApplyLineArrival(Index);
            // --- 도착 이벤트에서 연출 목록이 바뀌었을 수 있으므로 다시 확인한다.
            if (!LineAnims.IsValidIndex(Index))
            {
                continue;
            }
        }
        // --- 도착 후 빛 퇴장 시간까지 남았다가 지운다.
        if (LineAnims[Index].bArrived && LineAnims[Index].Elapsed >= ArriveTime + LineHeadFadeOutTime)
        {
            LineAnims.RemoveAt(Index);
        }
    }
    Invalidate(EInvalidateWidgetReason::Paint);
}

FLinearColor UTerSkillTreeWidget::GetLineSourceColor(int32 EntryIndex, ETerSkillNodeState State) const
{
    FLinearColor Color = GetStyle(State).LineColor;
    if (Entries.IsValidIndex(EntryIndex))
    {
        const int32 ParentIndex = Entries[EntryIndex].ParentIndex;
        if (Entries.IsValidIndex(ParentIndex) && Entries[ParentIndex].Widget)
        {
            const float Opacity = Color.A;
            Color = Entries[ParentIndex].Widget->GetCategoryColor();
            Color.A *= Opacity;
        }
    }
    return Color;
}

void UTerSkillTreeWidget::SetLearnHoldProgress(UTerSkillNodeWidget* Node, float Progress)
{
    if (!Entries.IsValidIndex(HoldPreviewIndex) || Entries[HoldPreviewIndex].Widget != Node)
    {
        HoldPreviewIndex = INDEX_NONE;
        for (int32 Index = 0; Index < Entries.Num(); ++Index)
        {
            if (Entries[Index].Widget == Node)
            {
                HoldPreviewIndex = Index;
                break;
            }
        }
    }
    const float Linear = Entries.IsValidIndex(HoldPreviewIndex)
        && Entries[HoldPreviewIndex].State == ETerSkillNodeState::Available ? FMath::Clamp(Progress, 0.0f, 1.0f) : 0.0f;
    const float Value = EvaluateLearnLineFill(Linear, true);
    if (HoldPreviewProgress != Value)
    {
        HoldPreviewProgress = Value;
        Invalidate(EInvalidateWidgetReason::Paint);
    }
}

void UTerSkillTreeWidget::RefreshSkillStates(const bool bAnimate)
{
    const bool bPlayAnimation = bAnimate && !IsDesignTime();
    if (!bPlayAnimation)
    {
        // --- 즉시 갱신이면 진행 중인 연출은 버리고 최종 상태로 맞춘다.
        LineAnims.Reset();
        HoldPreviewIndex = INDEX_NONE;
        HoldPreviewProgress = 0.0f;
    }
    FGameplayTagContainer OwnerTags;
    if (bReadOwnerSkillTags && !IsDesignTime())
    {
        if (const UAbilitySystemComponent* AbilitySystem =
            UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwningPlayerPawn()))
        {
            AbilitySystem->GetOwnedGameplayTags(OwnerTags);
        }
        // --- 스킬 컴포넌트가 기록한 습득 스킬도 습득으로 본다.
        if (const UTerSkillComponent* SkillComponent = FindSkillComponent())
        {
            OwnerTags.AppendTags(SkillComponent->GetLearnedSkills());
        }
    }

    // --- Entries는 부모가 먼저 오므로 한 번의 순회로 부모 상태를 참조할 수 있다.
    // --- 연출 중에는 Entry.State가 화면에 보이는 이전 상태이므로 새 상태는 따로 계산한다.
    TArray<ETerSkillNodeState, TInlineAllocator<32>> NewStates;
    NewStates.SetNumUninitialized(Entries.Num());
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        FTerSkillTreeLayoutEntry& Entry = Entries[Index];
        const FGameplayTag& Tag = Entry.Widget->SkillTag;
        // --- 게임 중에는 실제 습득 상태만 본다. 디자이너에는 스킬 컴포넌트가 없으므로 Learned By Default 노드를 배운 것으로 미리 보여 준다.
        const bool bPreviewDefault = IsDesignTime() && Entry.Widget->bLearnedByDefault;
        const bool bLearned = bPreviewDefault || LearnedSkillTags.HasTagExact(Tag) || OwnerTags.HasTagExact(Tag);
        const bool bParentLearned = !Entries.IsValidIndex(Entry.ParentIndex) ||
            NewStates[Entry.ParentIndex] == ETerSkillNodeState::Learned;
        const ETerSkillNodeState NewState = bLearned ? ETerSkillNodeState::Learned
            : bParentLearned ? ETerSkillNodeState::Available : ETerSkillNodeState::Locked;
        NewStates[Index] = NewState;

        // --- 같은 노드에 이전 연출이 남아 있으면 새 결과로 대체한다.
        RemoveLineAnimation(Index);
        if (bPlayAnimation && NewState != Entry.State && Entries.IsValidIndex(Entry.ParentIndex))
        {
            // --- 배운 노드: 부모에서 선이 차오른다. 열린 자식: 부모의 차오름이 끝난 뒤 뻗어 나간다.
            FTerSkillLineAnim& Anim = LineAnims.AddDefaulted_GetRef();
            Anim.EntryIndex = Index;
            Anim.ToState = NewState;
            if (NewState == ETerSkillNodeState::Learned)
            {
                // --- 홀드로 이미 다 채운 선은 처음부터 재생하지 않고 도착 연출만 이어간다.
                Anim.Duration = Index == HoldPreviewIndex && HoldPreviewProgress >= 1.0f ? 0.0f : LearnFillDuration;
            }
            else
            {
                const FTerSkillLineAnim* ParentAnim = FindLineAnimation(Entry.ParentIndex);
                Anim.Delay = (ParentAnim ? ParentAnim->Delay + ParentAnim->Duration : 0.0f) + LearnBranchDelay;
                Anim.Duration = LearnBranchDuration;
            }
            continue;
        }
        const ETerSkillNodeState PreviousState = Entry.State;
        Entry.State = NewState;
        // --- 연출 중 바로 바뀌는 노드(부모 없는 루트 등)도 색은 천천히 바꾸고 도착 애니메이션을 재생한다.
        const bool bAnimatedChange = bPlayAnimation && Entry.State != PreviousState;
        Entry.Widget->ApplyState(Entry.State, GetStyle(Entry.State), bAnimatedChange);
        if (bAnimatedChange)
        {
            PlayNodeArrival(Entry.Widget, Entry.State);
        }
    }
    if (bPlayAnimation && !LineAnims.IsEmpty())
    {
        TerSkillUI::PlaySound(this, LineGrowSound);
    }
    Invalidate(EInvalidateWidgetReason::Paint);
}

void UTerSkillTreeWidget::ApplyLineArrival(const int32 AnimIndex)
{
    FTerSkillLineAnim& Anim = LineAnims[AnimIndex];
    Anim.bArrived = true;
    if (!Entries.IsValidIndex(Anim.EntryIndex))
    {
        return;
    }
    FTerSkillTreeLayoutEntry& Entry = Entries[Anim.EntryIndex];
    Entry.State = Anim.ToState;
    // --- 선이 닿은 노드는 색이 천천히 바뀐다(노드의 State Blend Duration).
    Entry.Widget->ApplyState(Entry.State, GetStyle(Entry.State), true);
    // --- 진행도 기준으로 아직 재생하지 않았다면(비율 1 등) 닿는 순간 재생한다.
    if (!Anim.bNodeAnimPlayed)
    {
        Anim.bNodeAnimPlayed = true;
        PlayNodeArrival(Entry.Widget, Entry.State);
    }
    OnLineReachedNode.Broadcast(Entry.Widget);
}

