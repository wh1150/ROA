#include "Player/Animation/TerEllieFaceAnimInstance.h"

#include "Animation/AnimMontage.h"
#include "Character/TerCharacter.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Player/TerPlayerAttackMessage.h"
#include "Player/TerPlayerTags.h"

namespace TerEllieFacePrivate
{
	// 얼굴 클립은 30 fps(Ellie_Tool_FaceClipsUE.py). 되감기·사망 정지 위치는 프레임 격자 위에 둔다.
	constexpr float Frame = 1.f / 30.f;
	// 사망 표정은 어떤 요청에도 밀리지 않는다(부활 때 풀림).
	constexpr int32 DeathPriority = 1000000;

	const FName SourceAttack(TEXT("AttackMessage"));
	const FName SourceReaction(TEXT("Reaction"));
	const FName SourceDamage(TEXT("Damage"));
	const FName SourceCall(TEXT("Call"));
	const FName SourceDeadPoll(TEXT("DeadPoll"));
}

UTerEllieFaceAnimInstance::UTerEllieFaceAnimInstance()
{
	using namespace TerEllieFacePrivate;
	// 몽타주는 ABP_Ellie_HeadFace 클래스 기본값에서 지정한다(Ellie_Tool_HeadFaceUE.py). 여기서는 우선순위·되감기 위치만.
	AttackFocus.Priority = 10;
	AttackFocus.RestartTime = 0.f;          // 엔벨로프 0프레임 = 1.0
	AttackShout.Priority = 10;
	AttackShout.RestartTime = 4.f * Frame;  // 0프레임 0.3, 4~18프레임 1.0
	HitLight.Priority = 20;
	HitLight.RestartTime = 1.f * Frame;     // 1프레임 최고점
	HitHeavy.Priority = 30;
	HitHeavy.RestartTime = 1.f * Frame;
	HitHeavy.bSuppressBlink = true;         // 눈을 0.9 감은 표정
	GuardHit.Priority = 20;
	GuardHit.RestartTime = 0.f;
	DeathHoldTime = 12.f * Frame;           // HitHeavy 엔벨로프 0.9 지점
}

void UTerEllieFaceAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	// 부모(몸) 다음에 틱해야 Copy Pose From Mesh가 같은 프레임의 몸 포즈를 읽는다(ABP_Ellie_PartFollow EventGraph와 같음).
	// ABP 에디터 미리보기에는 부모가 없다.
	if (USkeletalMeshComponent* Comp = GetOwningComponent())
	{
		if (USceneComponent* Parent = Comp->GetAttachParent())
		{
			Comp->AddTickPrerequisiteComponent(Parent);
		}
	}

	Phase = EBlinkPhase::Waiting;
	PhaseTime = 0.f;
	bInDoubleBlink = false;
	// 첫 깜빡임은 짧게 기다린다(여러 캐릭터가 동시에 깜빡이지 않게 무작위).
	WaitRemaining = FMath::FRandRange(0.5f, FMath::Max(0.5f, BlinkIntervalMax));
	BlinkAlpha = 0.f;
	BlinkMuscleAlpha = 0.f;
	BlinkTime = -1.f;
	BlinkTime2 = -1.f;
	bDoubleBlinkPending = false;
	bForceDoubleBlink = false;

	// 같은 인스턴스가 Uninitialize -> Initialize 되는 경우(컴포넌트 재등록 등)에도 깨끗한 상태로 시작한다. 바인딩은 첫 업데이트에서.
	UnbindSignals();
	ResetExpressionState();
}

void UTerEllieFaceAnimInstance::NativeUninitializeAnimation()
{
	UnbindSignals();
	ResetExpressionState();
	Super::NativeUninitializeAnimation();
}

void UTerEllieFaceAnimInstance::BeginDestroy()
{
	UnbindSignals();
	Super::BeginDestroy();
}

void UTerEllieFaceAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	// 표정 처리는 깜빡임 고정(BlinkOverride)과 상관없이 매 프레임 돈다.
	TryBindSignals();
	UpdateExpressions();

	if (BlinkOverride >= 0.f)
	{
		BlinkAlpha = FMath::Clamp(BlinkOverride, 0.f, 1.f);
		BlinkMuscleAlpha = 0.f;  // 고정은 눈꺼풀만(미리보기·검사 도구가 그렇게 가정)
		return;
	}
	UpdateBlink(DeltaSeconds);
}

// ---------------------------------------------------------------- 깜빡임

void UTerEllieFaceAnimInstance::UpdateBlink(float DeltaSeconds)
{
	if (HasBlinkShape())
	{
		UpdateShapedBlink(DeltaSeconds);
		return;
	}
	BlinkMuscleAlpha = 0.f;
	if (Phase == EBlinkPhase::Shaped)
	{
		Phase = EBlinkPhase::Waiting;  // 모양이 사라진 경우(에디터에서 지움): 예전 방식으로 돌아간다
	}
	float Remaining = FMath::Max(DeltaSeconds, 0.f);
	// 이번 프레임 안에서 완전히 감긴 구간(Holding)을 지났는지. 프레임이 길면(PIE 58~125 ms 측정) 0.04초 유지 구간을
	// 건너뛰어 눈이 0.96까지만 감기므로, 지났으면 이 프레임은 1.0(완전히 감음)을 보여 준다.
	bool bTouchedHold = false;  // set only when Closing -> Holding happens in this frame (a frame that ended in Holding already showed 1)
	// 긴 프레임에서도 단계를 건너뛸 수 있게 남은 시간을 단계별로 소비한다.
	for (int32 Guard = 0; Guard < 8 && Remaining > 0.f; ++Guard)
	{
		switch (Phase)
		{
		case EBlinkPhase::Waiting:
			if (!bAutoBlink || IsBlinkSuppressed())
			{
				Remaining = 0.f;
				break;
			}
			if (WaitRemaining > Remaining)
			{
				WaitRemaining -= Remaining;
				Remaining = 0.f;
			}
			else
			{
				Remaining -= WaitRemaining;
				StartBlink();
			}
			break;
		case EBlinkPhase::Closing:
		case EBlinkPhase::Holding:
		case EBlinkPhase::Opening:
		{
			const float Duration = Phase == EBlinkPhase::Closing ? BlinkCloseTime
				: Phase == EBlinkPhase::Holding ? BlinkHoldTime : BlinkOpenTime;
			const float Left = Duration - PhaseTime;
			if (Left > Remaining)
			{
				PhaseTime += Remaining;
				Remaining = 0.f;
			}
			else
			{
				Remaining -= FMath::Max(Left, 0.f);
				PhaseTime = 0.f;
				if (Phase == EBlinkPhase::Closing)
				{
					Phase = EBlinkPhase::Holding;
					bTouchedHold = true;
				}
				else if (Phase == EBlinkPhase::Holding)
				{
					Phase = EBlinkPhase::Opening;
				}
				else
				{
					FinishBlink();
				}
			}
			break;
		}
		default:  // Shaped: 위에서 Waiting으로 돌려 놓으므로 오지 않는다
			Remaining = 0.f;
			break;
		}
	}

	BlinkAlpha = (bTouchedHold && Phase != EBlinkPhase::Closing) ? 1.f : EvaluateAlpha();
}

float UTerEllieFaceAnimInstance::EvaluateAlpha() const
{
	switch (Phase)
	{
	case EBlinkPhase::Closing:
		// 눈꺼풀은 빨리 내려와서 끝에서 멈춘다(ease-out).
		return FMath::Sin(HALF_PI * FMath::Clamp(PhaseTime / FMath::Max(BlinkCloseTime, KINDA_SMALL_NUMBER), 0.f, 1.f));
	case EBlinkPhase::Holding:
		return 1.f;
	case EBlinkPhase::Opening:
		// 천천히 올라간다(smoothstep).
		return 1.f - FMath::SmoothStep(0.f, 1.f, PhaseTime / FMath::Max(BlinkOpenTime, KINDA_SMALL_NUMBER));
	default:
		return 0.f;
	}
}

float UTerEllieFaceAnimInstance::SampleShape(const TArray<float>& Shape, float Time) const
{
	const int32 N = Shape.Num();
	if (N == 0 || Time < 0.f || BlinkShapeRate <= 0.f)
	{
		return 0.f;
	}
	const float X = Time * BlinkShapeRate;
	const int32 I = FMath::FloorToInt(X);
	if (I >= N - 1)
	{
		return I == N - 1 ? FMath::Clamp(Shape[N - 1], 0.f, 1.f) : 0.f;  // 마지막 샘플 뒤는 0
	}
	const float A = FMath::Clamp(Shape[I], 0.f, 1.f);
	const float B = FMath::Clamp(Shape[I + 1], 0.f, 1.f);
	return FMath::Clamp(A + (B - A) * (X - I), 0.f, 1.f);
}

float UTerEllieFaceAnimInstance::ShapeDuration() const
{
	return HasBlinkShape() ? (BlinkShape.Num() - 1) / BlinkShapeRate : 0.f;
}

float UTerEllieFaceAnimInstance::ShapePeakTime() const
{
	int32 Best = 0;
	for (int32 I = 1; I < BlinkShape.Num(); ++I)
	{
		if (BlinkShape[I] > BlinkShape[Best])
		{
			Best = I;
		}
	}
	return BlinkShapeRate > 0.f ? Best / BlinkShapeRate : 0.f;
}

void UTerEllieFaceAnimInstance::StartShapedBlink(bool bRollDouble)
{
	Phase = EBlinkPhase::Shaped;
	BlinkTime = 0.f;
	BlinkTime2 = -1.f;
	// 두 번 깜빡임은 시작할 때 정한다(끝날 때 다시 뽑지 않음 -> 세 번 연속 없음).
	bDoubleBlinkPending = bForceDoubleBlink || (bRollDouble && FMath::FRand() < DoubleBlinkChance);
	bForceDoubleBlink = false;
}

void UTerEllieFaceAnimInstance::UpdateShapedBlink(float DeltaSeconds)
{
	float Remaining = FMath::Max(DeltaSeconds, 0.f);
	const float Duration = ShapeDuration();
	const float PeakTime = ShapePeakTime();
	const float Delay = FMath::Clamp(DoubleBlinkStartDelay, 0.f, Duration);
	// 프레임이 길어(PIE 58~125 ms) 정점 샘플을 건너뛰면 눈이 덜 감긴다: 이번 프레임에 어느 깜빡임이든 정점을 지났으면 1.0.
	bool bLatch = false;

	if (Phase != EBlinkPhase::Shaped)
	{
		Phase = EBlinkPhase::Waiting;
		if (!bAutoBlink || IsBlinkSuppressed())
		{
			Remaining = 0.f;
		}
		else if (WaitRemaining > Remaining)
		{
			WaitRemaining -= Remaining;
			Remaining = 0.f;
		}
		else
		{
			Remaining -= WaitRemaining;
			StartShapedBlink(true);
		}
	}

	if (Phase == EBlinkPhase::Shaped)
	{
		// 이미 돌고 있던 두 번째 깜빡임
		if (BlinkTime2 >= 0.f)
		{
			const float T0 = BlinkTime2;
			BlinkTime2 += Remaining;
			bLatch |= T0 < PeakTime && BlinkTime2 >= PeakTime;
			if (BlinkTime2 >= Duration)
			{
				BlinkTime2 = -1.f;
			}
		}
		// 첫 깜빡임(+ 예약된 두 번째를 남은 시간까지 포함해 시작: 긴 프레임에서도 간격이 정확하다)
		if (BlinkTime >= 0.f)
		{
			const float T0 = BlinkTime;
			BlinkTime += Remaining;
			bLatch |= T0 < PeakTime && BlinkTime >= PeakTime;
			if (bDoubleBlinkPending && BlinkTime >= Delay)
			{
				bDoubleBlinkPending = false;
				if (!IsBlinkSuppressed())  // 억제는 새 깜빡임만 막는다: 아직 시작 안 한 두 번째도 새 깜빡임
				{
					BlinkTime2 = BlinkTime - Delay;
					bLatch |= BlinkTime2 >= PeakTime;
					if (BlinkTime2 >= Duration)
					{
						BlinkTime2 = -1.f;
					}
				}
			}
			if (BlinkTime >= Duration)
			{
				BlinkTime = -1.f;
			}
		}
		if (BlinkTime < 0.f && BlinkTime2 < 0.f && !bDoubleBlinkPending)
		{
			Phase = EBlinkPhase::Waiting;
			const float Lo = FMath::Min(BlinkIntervalMin, BlinkIntervalMax);
			const float Hi = FMath::Max(BlinkIntervalMin, BlinkIntervalMax);
			WaitRemaining = FMath::FRandRange(Lo, Hi);
		}
	}

	const float Eyelid = FMath::Max(SampleShape(BlinkShape, BlinkTime), SampleShape(BlinkShape, BlinkTime2));
	BlinkAlpha = bLatch ? 1.f : Eyelid;
	const float Muscle = FMath::Max(SampleShape(BlinkMuscleShape, BlinkTime), SampleShape(BlinkMuscleShape, BlinkTime2));
	// 표정 몽타주 중에는 그 클립이 얼굴 근육을 정한다: 눈꺼풀만 깜빡이고 근육은 가중치만큼 줄인다(눈썹 0.85 + 0.33 과다 방지).
	// 이 가중치는 이번 업데이트 시점 값이라 몽타주가 막 시작한 첫 프레임은 한 프레임 늦다.
	const float SlotWeight = FMath::Clamp(GetSlotMontageGlobalWeight(FName(TEXT("DefaultSlot"))), 0.f, 1.f);
	BlinkMuscleAlpha = Muscle * (1.f - SlotWeight);
}

void UTerEllieFaceAnimInstance::ForceNextDoubleBlink()
{
	bForceDoubleBlink = true;
}

void UTerEllieFaceAnimInstance::StartBlink()
{
	Phase = EBlinkPhase::Closing;
	PhaseTime = 0.f;
}

void UTerEllieFaceAnimInstance::FinishBlink()
{
	Phase = EBlinkPhase::Waiting;
	PhaseTime = 0.f;
	if (!bInDoubleBlink && FMath::FRand() < DoubleBlinkChance)
	{
		bInDoubleBlink = true;
		WaitRemaining = DoubleBlinkGap;
	}
	else
	{
		bInDoubleBlink = false;
		const float Lo = FMath::Min(BlinkIntervalMin, BlinkIntervalMax);
		const float Hi = FMath::Max(BlinkIntervalMin, BlinkIntervalMax);
		WaitRemaining = FMath::FRandRange(Lo, Hi);
	}
}

void UTerEllieFaceAnimInstance::CancelBlink()
{
	// 눈을 거의 감은 표정이 시작될 때: 진행 중인 깜빡임을 끊고, 표정이 끝나자마자 깜빡이지 않도록 새 대기 시간을 뽑는다.
	Phase = EBlinkPhase::Waiting;
	PhaseTime = 0.f;
	bInDoubleBlink = false;
	BlinkTime = -1.f;
	BlinkTime2 = -1.f;
	bDoubleBlinkPending = false;
	BlinkMuscleAlpha = 0.f;
	const float Lo = FMath::Min(BlinkIntervalMin, BlinkIntervalMax);
	const float Hi = FMath::Max(BlinkIntervalMin, BlinkIntervalMax);
	WaitRemaining = FMath::FRandRange(Lo, Hi);
	if (BlinkOverride < 0.f)
	{
		BlinkAlpha = 0.f;
	}
}

void UTerEllieFaceAnimInstance::TriggerBlink()
{
	if (Phase == EBlinkPhase::Waiting)
	{
		bInDoubleBlink = false;
		if (HasBlinkShape())
		{
			StartShapedBlink(false);
		}
		else
		{
			StartBlink();
		}
	}
}

void UTerEllieFaceAnimInstance::SetBlinkSuppressed(bool bSuppressed)
{
	bBlinkSuppressed = bSuppressed;
}

void UTerEllieFaceAnimInstance::SetBlinkOverride(float Value)
{
	BlinkOverride = Value;
}

// ---------------------------------------------------------------- 표정

void UTerEllieFaceAnimInstance::TryBindSignals()
{
	if (bSignalsBound)
	{
		return;
	}
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;  // ABP 미리보기·에디터 월드에서는 듣지 않는다.
	}
	ATerCharacter* Character = Cast<ATerCharacter>(GetOwningActor());
	UTerCombatComponent* Combat = Character ? Character->GetCombatComponent() : nullptr;
	if (!Combat)
	{
		return;  // 다음 프레임에 다시 시도.
	}

	Combat->OnReactionRequested.AddUniqueDynamic(this, &ThisClass::HandleReactionRequested);
	BoundCombat = Combat;
	if (UTerDamageReceiverComponent* Receiver = Character->GetDamageReceiverComponent())
	{
		CombatResolvedHandle = Receiver->OnCombatResolved.AddUObject(this, &ThisClass::HandleCombatResolved);
		BoundDamageReceiver = Receiver;
	}
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		AttackListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerPlayerTags::Message_Player_AttackStarted, this, &ThisClass::HandleAttackStarted);
	}
	bSignalsBound = true;
}

void UTerEllieFaceAnimInstance::UnbindSignals()
{
	if (AttackListener.IsValid())
	{
		AttackListener.Unregister();
	}
	AttackListener = FGameplayMessageListenerHandle();
	if (UTerCombatComponent* Combat = BoundCombat.Get())
	{
		Combat->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleReactionRequested);
	}
	if (UTerDamageReceiverComponent* Receiver = BoundDamageReceiver.Get())
	{
		Receiver->OnCombatResolved.Remove(CombatResolvedHandle);
	}
	CombatResolvedHandle.Reset();
	BoundCombat.Reset();
	BoundDamageReceiver.Reset();
	bSignalsBound = false;
}

void UTerEllieFaceAnimInstance::ResetExpressionState()
{
	CurrentMontage = nullptr;
	CurrentPriority = 0;
	bExpressionSuppress = false;
	bDeadFace = false;
	bDeathHoldPaused = false;
	bPendingDamageHit = false;
}

bool UTerEllieFaceAnimInstance::IsExpressionActive() const
{
	// GetActiveInstanceForMontage는 멈춘(블렌드 아웃 중) 인스턴스를 빼고, 일시정지된 인스턴스는 포함한다.
	return CurrentMontage && GetActiveInstanceForMontage(CurrentMontage) != nullptr;
}

void UTerEllieFaceAnimInstance::UpdateExpressions()
{
	using namespace TerEllieFacePrivate;

	// 1) 반응 없는 피해: 같은 호출 스택에서 반응 신호가 뒤따르지 않았으면 작은 피격 표정.
	if (bPendingDamageHit)
	{
		bPendingDamageHit = false;
		if (ReactionSerial == PendingDamageSerial)
		{
			++HitDecisionCount;
			LastReaction = ETerCombatReaction::None;
			LastReactionStage = FGameplayTag();
			if (bAutoExpressions)
			{
				RequestExpression(HitLight, SourceDamage);
			}
		}
	}

	// 2) 사망: 큰 피격 표정을 DeathHoldTime에서 멈춰 둔다. 부활하면 푼다.
	if (UTerCombatComponent* Combat = BoundCombat.Get())
	{
		const bool bDead = Combat->IsDead();
		if (bDead && !bDeadFace && bAutoExpressions)
		{
			// 사망 반응 신호 없이 죽은 경우.
			LastReaction = ETerCombatReaction::Death;
			LastReactionStage = FGameplayTag();
			NotifyHitReactionInternal(ETerCombatReaction::Death, FGameplayTag(), SourceDeadPoll);
		}
		else if (!bDead && bDeadFace)
		{
			if (HitHeavy.Montage)
			{
				Montage_Stop(0.3f, HitHeavy.Montage);
			}
			ResetExpressionState();
		}
	}
	if (bDeadFace && !bDeathHoldPaused && CurrentMontage && CurrentMontage == HitHeavy.Montage)
	{
		if (const FAnimMontageInstance* Instance = GetActiveInstanceForMontage(CurrentMontage))
		{
			if (Instance->GetPosition() >= DeathHoldTime)
			{
				Montage_SetPosition(CurrentMontage, DeathHoldTime);
				Montage_Pause(CurrentMontage);
				bDeathHoldPaused = true;
			}
		}
	}

	// 3) 끝난 표정 정리(사망 정지 중에는 건너뜀).
	if (!bDeadFace && CurrentMontage && !IsExpressionActive())
	{
		CurrentMontage = nullptr;
		CurrentPriority = 0;
		bExpressionSuppress = false;
	}
}

bool UTerEllieFaceAnimInstance::RequestExpression(const FTerEllieFaceExpression& Expression, FName Source)
{
	LastRequestSource = Source;
	bLastRequestAccepted = false;
	UAnimMontage* Montage = Expression.Montage;
	if (!Montage)
	{
		return false;
	}

	const bool bActive = IsExpressionActive();
	if (bActive && Expression.Priority < CurrentPriority)
	{
		return false;
	}

	if (bActive && Montage == CurrentMontage)
	{
		// 같은 표정 다시: 가중치는 유지하고 최대 강도 구간으로 되감는다(튐 없음).
		const float Restart = FMath::Clamp(Expression.RestartTime, 0.f, FMath::Max(Montage->GetPlayLength() - KINDA_SMALL_NUMBER, 0.f));
		Montage_SetPosition(Montage, Restart);
	}
	else
	{
		// 같은 슬롯 그룹의 다른 얼굴 몽타주는 새 몽타주의 블렌드 인으로 빠진다.
		if (Montage_Play(Montage, 1.f) <= 0.f)
		{
			return false;  // 실패하면 상태를 바꾸지 않는다.
		}
		CurrentMontage = Montage;
	}

	CurrentPriority = Expression.Priority;
	bExpressionSuppress = Expression.bSuppressBlink;
	if (Expression.bSuppressBlink)
	{
		CancelBlink();
	}
	bLastRequestAccepted = true;
	return true;
}

bool UTerEllieFaceAnimInstance::PlayExpression(const FTerEllieFaceExpression& Expression)
{
	return RequestExpression(Expression, TerEllieFacePrivate::SourceCall);
}

bool UTerEllieFaceAnimInstance::NotifyAttackStarted(ETerAttackType AttackType)
{
	LastAttackType = AttackType;
	return RequestExpression(AttackType == ETerAttackType::Weak ? AttackFocus : AttackShout, TerEllieFacePrivate::SourceCall);
}

bool UTerEllieFaceAnimInstance::NotifyHitReaction(ETerCombatReaction Reaction, FGameplayTag ReactionStage)
{
	return NotifyHitReactionInternal(Reaction, ReactionStage, TerEllieFacePrivate::SourceCall);
}

const FTerEllieFaceExpression* UTerEllieFaceAnimInstance::ExpressionForReaction(ETerCombatReaction Reaction, const FGameplayTag& Stage) const
{
	switch (Reaction)
	{
	case ETerCombatReaction::PoiseBroken:
		// 단계 태그는 자식(예: Falldown.GuardKnockback)이 있을 수 있어 계층으로 비교한다. 모르는 단계는 작은 피격.
		if (Stage.MatchesTag(TerCombatGameplayTags::Reaction_Large) || Stage.MatchesTag(TerCombatGameplayTags::Reaction_Falldown))
		{
			return &HitHeavy;
		}
		return &HitLight;
	case ETerCombatReaction::GuardBroken:
	case ETerCombatReaction::ArmorDepleted:
	case ETerCombatReaction::Death:
		return &HitHeavy;
	case ETerCombatReaction::GuardHit:
		return &GuardHit;
	default:
		return nullptr;  // None, PerfectGuard
	}
}

bool UTerEllieFaceAnimInstance::NotifyHitReactionInternal(ETerCombatReaction Reaction, FGameplayTag ReactionStage, FName Source)
{
	const FTerEllieFaceExpression* Expression = ExpressionForReaction(Reaction, ReactionStage);
	if (!Expression)
	{
		LastRequestSource = Source;
		bLastRequestAccepted = false;
		return false;
	}
	if (Reaction == ETerCombatReaction::Death)
	{
		FTerEllieFaceExpression Death = *Expression;
		Death.Priority = TerEllieFacePrivate::DeathPriority;
		Death.bSuppressBlink = true;
		bDeadFace = true;
		bDeathHoldPaused = false;
		const bool bPlayed = RequestExpression(Death, Source);
		if (bPlayed && CurrentMontage == Death.Montage)
		{
			// 이미 HitHeavy가 일시정지돼 있었다면(중복 사망 신호) 다시 재생해 정지 위치로 간다.
			Montage_Resume(CurrentMontage);
		}
		return bPlayed;
	}
	return RequestExpression(*Expression, Source);
}

void UTerEllieFaceAnimInstance::HandleAttackStarted(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message)
{
	if (Message.Character != GetOwningActor())
	{
		return;
	}
	++AttackMessageCount;
	LastAttackType = Message.AttackType;
	if (bAutoExpressions)
	{
		RequestExpression(Message.AttackType == ETerAttackType::Weak ? AttackFocus : AttackShout, TerEllieFacePrivate::SourceAttack);
	}
}

void UTerEllieFaceAnimInstance::HandleReactionRequested(FTerCombatReactionResult Result, FVector AttackDirection)
{
	// 같은 피격의 OnCombatResolved(먼저 옴)가 남긴 대기 피해를 이 반응이 대신한다.
	++ReactionSerial;
	if (Result.Reaction == ETerCombatReaction::None)
	{
		return;
	}
	++HitDecisionCount;
	LastReaction = Result.Reaction;
	LastReactionStage = Result.ReactionStage;
	if (bAutoExpressions)
	{
		NotifyHitReactionInternal(Result.Reaction, Result.ReactionStage, TerEllieFacePrivate::SourceReaction);
	}
}

void UTerEllieFaceAnimInstance::HandleCombatResolved(
	const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& Hit, const FTerDamageResolution& Resolution)
{
	if (Resolution.bArmorOnly)
	{
		return;  // 같은 스윙의 추가 접촉
	}
	if (Resolution.DefenseResult != ETerDamageDefenseResult::None && Resolution.DefenseResult != ETerDamageDefenseResult::GuardBroken)
	{
		return;  // 막음·완벽 가드·회피: 반응 신호(GuardHit 등)로만 처리
	}
	if (Resolution.HealthDamage <= 0.f && Resolution.RegenerativeArmorDamage <= 0.f)
	{
		return;
	}
	bPendingDamageHit = true;
	PendingDamageSerial = ReactionSerial;
}
