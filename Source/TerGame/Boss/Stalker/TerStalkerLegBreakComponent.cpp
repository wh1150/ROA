#include "Boss/Stalker/TerStalkerLegBreakComponent.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Boss/TerBossArmorComponent.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossGunComponent.h"
#include "Boss/TerBossPatternData.h"
#include "Components/SkeletalMeshComponent.h"
#include "TimerManager.h"

UStalkerLegBreakComponent::UStalkerLegBreakComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UStalkerLegBreakComponent::BeginPlay()
{
	Super::BeginPlay();
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority()) { return; }
	if (UBossArmorComponent* Armor = Owner->FindComponentByClass<UBossArmorComponent>())
	{
		Armor->DepletionReactionOverride.BindUObject(this, &ThisClass::OverrideDepletionReaction);
	}
	if (UTerCombatComponent* Combat = Owner->FindComponentByClass<UTerCombatComponent>())
	{
		Combat->OnReactionRequested.AddDynamic(this, &ThisClass::HandleReactionRequested);
		Combat->OnReactionFinished.AddDynamic(this, &ThisClass::HandleReactionFinished);
	}
	// 발악 패턴은 패턴 목록(무작위 선택)에 넣지 않으므로 Ability를 직접 부여한다(패턴 DA를 SourceObject로). 보스가 ASC를
	// 초기화하고 패턴을 부여한 뒤(소유자 BeginPlay 뒤)에 한다.
	Owner->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetOwner());
		UAbilitySystemComponent* ASC = Boss ? Boss->GetAbilitySystemComponent() : nullptr;
		if (ASC && FrontFrenzyPattern && FrontFrenzyPattern->AbilityClass
			&& !ASC->FindAbilitySpecFromClass(FrontFrenzyPattern->AbilityClass))
		{
			ASC->GiveAbility(FGameplayAbilitySpec(FrontFrenzyPattern->AbilityClass, 1, INDEX_NONE, FrontFrenzyPattern));
		}
	}));
}

void UStalkerLegBreakComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AActor* Owner = GetOwner())
	{
		if (UBossArmorComponent* Armor = Owner->FindComponentByClass<UBossArmorComponent>())
		{
			Armor->DepletionReactionOverride.Unbind();
		}
		if (UTerCombatComponent* Combat = Owner->FindComponentByClass<UTerCombatComponent>())
		{
			Combat->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleReactionRequested);
			Combat->OnReactionFinished.RemoveDynamic(this, &ThisClass::HandleReactionFinished);
		}
	}
	FallLoop.Reset();
	Super::EndPlay(EndPlayReason);
}

bool UStalkerLegBreakComponent::AreAllBroken(const TArray<FName>& Entries) const
{
	const UBossArmorComponent* Armor = GetOwner() ? GetOwner()->FindComponentByClass<UBossArmorComponent>() : nullptr;
	if (!Armor || Entries.IsEmpty()) { return false; }
	for (const FName Entry : Entries)
	{
		FBossArmorEntryState State;
		if (!Armor->GetArmorEntryState(Entry, State) || !State.bValid || State.CurrentArmor > 0.0f) { return false; }
	}
	return true;
}

void UStalkerLegBreakComponent::OverrideDepletionReaction(FBossArmorHitResult& Result)
{
	bool bFrenzyNow = false;
	if (!bFrenzyUsed && !bFrenzyPending && AreAllBroken(FrontLegEntries))
	{
		bFrenzyPending = true;
		bFrenzyNow = true;
	}
	// 누워 있는 동안 다른 다리가 깨져도 넘어짐을 끊지 않는다.
	if (bFallen)
	{
		Result.bShouldReactToDepletion = false;
		Result.bHasDepletionReactionMontages = false;
		return;
	}
	const bool bLeft = !bFellLeft && SideFallMontageL && AreAllBroken(LeftLegEntries);
	const bool bRight = !bFellRight && SideFallMontageR && AreAllBroken(RightLegEntries);
	if (!bLeft && !bRight)
	{
		if (bFrenzyNow)
		{
			// 두 번째 앞다리의 주저앉기 대신 발악한다(user 2026-12-03). 타격 처리(경직 판정 포함)가 끝난 다음 틱에 시작한다:
			// 그때 경직 중이면(앞선 다리의 장갑 파괴 리액션, 이 타격의 강인도 경직) TryStartFrenzy가 그 리액션을 끊는다.
			Result.bShouldReactToDepletion = false;
			Result.bHasDepletionReactionMontages = false;
			ScheduleFrenzy();
		}
		return;
	}
	(bLeft ? bFellLeft : bFellRight) = true;
	PendingFallMontage = bLeft ? SideFallMontageL : SideFallMontageR;
	FTerCombatReactionMontages Fall;
	Fall.Fallback = PendingFallMontage;
	Result.bShouldReactToDepletion = true;
	Result.bHasDepletionReactionMontages = true;
	Result.DepletionReactionMontages = Fall;
}

void UStalkerLegBreakComponent::HandleReactionRequested(const FTerCombatReactionResult Result, const FVector AttackDirection)
{
	UAnimMontage* Fall = PendingFallMontage;
	PendingFallMontage = nullptr;
	if (!Fall || Result.Reaction != ETerCombatReaction::ArmorDepleted) { return; }
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetOwner());
	UAnimInstance* Anim = Boss && Boss->GetMesh() ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim || !Anim->Montage_IsPlaying(Fall)) { return; }
	FallLoop.Begin(Anim, Fall, FallLoopSection, FallLoopCount);
	SetFallen(true);
}

void UStalkerLegBreakComponent::HandleReactionFinished(const FTerCombatReactionResult Result)
{
	if (bFallen) { SetFallen(false); }
	// 보스 자신의 경직 해제(State.Staggered 태그 제거)도 이 알림에서 일어난다. 같은 알림 안에서 시작하면 순서에 따라
	// 태그가 남아 패턴 시작이 거부될 수 있으므로(PIE 2026-12-03: 발악이 씹힘) 다음 틱에 시작한다.
	ScheduleFrenzy();
}

void UStalkerLegBreakComponent::ScheduleFrenzy()
{
	if (bFrenzyPending && GetOwner())
	{
		GetOwner()->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::TryStartFrenzy));
	}
}

void UStalkerLegBreakComponent::SetFallen(const bool bInFallen)
{
	bFallen = bInFallen;
	SetComponentTickEnabled(bInFallen);
	if (!bInFallen) { FallLoop.Reset(); }
	if (UBossGunComponent* Gun = GetOwner() ? GetOwner()->FindComponentByClass<UBossGunComponent>() : nullptr)
	{
		Gun->SetWeakPointBonus(bInFallen ? TurretWeakPointMultiplier : 1.0f);
		// 누워 있는 동안 포탑은 몽타주에 구운 자세 그대로다(타겟을 따라 돌지 않는다, user 2026-12-03).
		Gun->SetTurretLocked(bInFallen);
	}
}

void UStalkerLegBreakComponent::TryStartFrenzy()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetOwner());
	if (!bFrenzyPending || bFallen || !Boss || Boss->IsDead() || !FrontFrenzyPattern) { return; }
	if (Boss->IsStaggered())
	{
		// 우선순위(user 2026-12-03): 넘어짐 > 발악 > 장갑 파괴·경직 리액션. 넘어진 게 아니면 진행 중인 리액션을 끊는다.
		// 리액션 끝 알림(HandleReactionFinished)이 다음 틱에 다시 부른다.
		if (UTerCombatComponent* Combat = Boss->FindComponentByClass<UTerCombatComponent>())
		{
			Combat->FinishReaction();
		}
		return;
	}
	// 하던 공격은 끊고 바로 발악한다.
	Boss->CancelActivePattern();
	FGameplayAbilitySpecHandle Handle;
	if (Boss->ActivatePattern(FrontFrenzyPattern, Handle))
	{
		bFrenzyPending = false;
		bFrenzyUsed = true;
	}
	else if (++FrenzyStartRetries <= 5)
	{
		ScheduleFrenzy();   // 같은 틱에 끝나는 다른 상태(능력 종료 등)를 한두 틱 기다린다
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("StalkerLegBreak: front-leg frenzy could not start (pattern active or on cooldown)."));
	}
}

void UStalkerLegBreakComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	FallLoop.Update();
}
