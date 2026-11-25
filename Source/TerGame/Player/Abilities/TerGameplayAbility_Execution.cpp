#include "Player/Abilities/TerGameplayAbility_Execution.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/MorphTarget.h"
#include "Engine/SkeletalMesh.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/Mode/TerCameraMode.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/TerCameraTags.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Abilities/TerAbilityTask_RideAimTick.h"
#include "Player/Component/TerLockOnComponent.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"

namespace TerExecutionPrivate
{
	constexpr float MuleMountPushOff = 4.0f / 30.0f;

	/** 몽타주 섹션 시작 시각을 재생 시간(초)으로. 없으면 -1. */
	float SectionStart(const UAnimMontage* Montage, const TCHAR* Name)
	{
		const int32 Index = Montage ? Montage->GetSectionIndex(FName(Name)) : INDEX_NONE;
		if (Index == INDEX_NONE) return -1.0f;
		float Start, End;
		Montage->GetSectionStartAndEndTime(Index, Start, End);
		return Start / FMath::Max(Montage->RateScale, UE_KINDA_SMALL_NUMBER);
	}

	UAnimInstance* GetAnim(const ATerCharacter* Character)
	{
		return Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	}
}

UTerGameplayAbility_Execution::UTerGameplayAbility_Execution()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	SetAssetTags(FGameplayTagContainer(TerPlayerTags::State_Action_Execution));
	ActivationOwnedTags.AddTag(TerPlayerTags::State_Action_Execution);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Execution);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Ride);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Rest);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Portal);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_GuardStun);
	const FGameplayTag Actions[] =
	{
		TerPlayerTags::State_Action_Attack, TerPlayerTags::State_Action_ChargeInput,
		TerPlayerTags::State_Action_Charge, TerPlayerTags::State_Action_Guard,
		TerPlayerTags::State_Action_UseItem
	};
	for (const FGameplayTag Tag : Actions)
	{
		CancelAbilitiesWithTag.AddTag(Tag);
		BlockAbilitiesWithTag.AddTag(Tag);
	}
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Dash);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Interact);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Rest);
	BlockAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Ride);
}

bool UTerGameplayAbility_Execution::Start(ATerCharacter* Character, AActor* Target)
{
	UTerPlayerAbilitySystemComponent* ASC = IsValid(Character) ? Character->GetTerAbilitySystemComponent() : nullptr;
	const ITerExecutionTarget* Executable = IsValid(Target) ? Cast<ITerExecutionTarget>(Target) : nullptr;
	if (!ASC || !Executable || !Executable->CanBeExecuted(Character))
	{
		return false;
	}
	TSubclassOf<UTerGameplayAbility_Execution> AbilityClass = Executable->GetExecutionAbilityClass();
	if (!AbilityClass)
	{
		AbilityClass = StaticClass();
	}
	FGameplayEventData Request;
	Request.Instigator = Character;
	Request.Target = Target;
	FGameplayAbilitySpec Spec(AbilityClass, 1, INDEX_NONE, Character);
	return ASC->GiveAbilityAndActivateOnce(Spec, &Request).IsValid();
}

bool UTerGameplayAbility_Execution::IsSessionCurrent() const
{
	const ATerCharacter* Character = ExecCharacter.Get();
	const UAbilitySystemComponent* ASC = ExecASC.Get();
	const UWorld* World = ExecWorld.Get();
	return IsActive() && !bEnding && IsValid(Character) && World && !World->bIsTearingDown
		&& IsValid(ExecTarget.Get()) && ASC && ASC->GetAvatarActor() == Character;
}

void UTerGameplayAbility_Execution::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	ExecCharacter = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
	ExecASC = GetAbilitySystemComponentFromActorInfo();
	ExecWorld = ExecCharacter.IsValid() ? ExecCharacter->GetWorld() : nullptr;
	ExecController = ExecCharacter.IsValid() ? ExecCharacter->GetController() : nullptr;
	ExecTarget = TriggerEventData ? const_cast<AActor*>(TriggerEventData->Target.Get()) : nullptr;
	ITerExecutionTarget* Executable = Cast<ITerExecutionTarget>(ExecTarget.Get());
	if (!IsSessionCurrent() || !Executable || !ExecController.IsValid() || !Executable->CanBeExecuted(ExecCharacter.Get())
		|| !CommitAbility(Handle, ActorInfo, ActivationInfo) || !IsSessionCurrent())
	{
		Abort();
		return;
	}

	ATerCharacter* Character = ExecCharacter.Get();
	AActor* Target = ExecTarget.Get();
	Character->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	Target->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleActorEndPlay);
	UAbilitySystemComponent* ASC = ExecASC.Get();
	DeadHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).AddUObject(this, &ThisClass::HandleInvalidState);
	ReactingHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Reacting).AddUObject(this, &ThisClass::HandleInvalidState);
	GuardStunHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_GuardStun).AddUObject(this, &ThisClass::HandleInvalidState);
	Character->GetTerAbilitySystemComponent()->ResetActionInput();
	if (UTerLockOnComponent* LockOn = Character->FindComponentByClass<UTerLockOnComponent>())
	{
		LockOn->EndLockOn();
	}

	// 이동·충돌·입력을 잠근다. 위치는 끝날 때까지 이 어빌리티가 직접 정한다.
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	bPreviousControllerYaw = Character->bUseControllerRotationYaw;
	bMovementLocked = true;
	Character->bUseControllerRotationYaw = false;
	Character->ConsumeMovementInputVector();
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	PreviousCapsuleCollision = Character->GetCapsuleComponent()->GetCollisionEnabled();
	Character->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	bCapsuleLocked = true;
	ExecController->SetIgnoreMoveInput(true);
	ExecController->SetIgnoreLookInput(true);
	bInputLocked = true;
	if (TSubclassOf<UAnimInstance> Class = Executable->GetExecutionAnimClass())
	{
		PreviousAnimClass = Character->GetMesh()->GetAnimClass();
		Character->GetMesh()->SetAnimInstanceClass(Class);
	}

	bExecutionBegun = true;
	Executable->BeginExecution(Character);
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	BuildTimeline();
	StartTime = ExecWorld->GetTimeSeconds();
	NextEvent = 0;
	ClimbStartLocation = Character->GetActorLocation();
	ClimbStartRotation = Character->GetActorQuat();

	// 슬로우모션에서도 끊기지 않게 매 프레임 진행한다(시계는 게임 시간이라 몽타주와 같이 느려진다).
	UTerAbilityTask_RideAimTick* Task = UTerAbilityTask_RideAimTick::Create(this);
	Task->Ticked.AddDynamic(this, &ThisClass::TickExecution);
	Task->ReadyForActivation();
	TickTask = Task;
	TickExecution();
}

void UTerGameplayAbility_Execution::BuildTimeline()
{
	using TerExecutionPrivate::SectionStart;
	const ITerExecutionTarget* Executable = Cast<ITerExecutionTarget>(ExecTarget.Get());
	// 몽타주의 Land 섹션이 몸체에 올라서는 순간(오르기)과 땅에 닿는 순간(백플립)을 정한다.
	const float ClimbLand = SectionStart(Executable->GetExecutionMontage(ETerExecutionBeat::Climb), TEXT("Land"));
	ActiveClimbPathTime = FMath::Clamp(ClimbLand > 0.0f ? ClimbLand : ClimbPathTime, 0.2f, ClimbDuration);
	const float LeapLand = SectionStart(Executable->GetExecutionMontage(ETerExecutionBeat::Leap), TEXT("Land"));
	ActiveLeapAirTime = FMath::Max(LeapLand > 0.0f ? LeapLand : LeapAirTime, 0.2f);

	Timeline.Reset();
	auto AddBeat = [this](const double Time, const ETerExecutionBeat Beat) { Timeline.Add({Time, EEvent::Beat, Beat}); };
	bHackingExecution = Executable->UsesHackingExecution();
	if (bHackingExecution)
	{
		const auto MontageDuration = [Executable](const ETerExecutionBeat Beat)
		{
			const UAnimMontage* Montage = Executable->GetExecutionMontage(Beat);
			return Montage ? Montage->GetPlayLength() / FMath::Max(Montage->RateScale, UE_KINDA_SMALL_NUMBER) : 0.0f;
		};
		const float MountDuration = MontageDuration(ETerExecutionBeat::Climb);
		const double Call = MountDuration >= 0.2f ? MountDuration : ClimbDuration;
		ActiveClimbPathTime = FMath::Clamp(ClimbLand > 0.0f ? ClimbLand : ClimbPathTime, 0.2f, static_cast<float>(Call));
		const double Rip = Call + MontageDuration(ETerExecutionBeat::CallCompanion);
		const double Hack = Rip + MontageDuration(ETerExecutionBeat::RipCover);
		const double Swarm = Hack + TerExecutionHack::SwarmStart;
		const double Leap = Hack + TerExecutionHack::LeapTime;
		const double Rear = Leap - TerExecutionHack::RearBlastLead;
		AddBeat(0.0, ETerExecutionBeat::Climb);
		AddBeat(Call, ETerExecutionBeat::CallCompanion);
		AddBeat(Rip, ETerExecutionBeat::RipCover);
		AddBeat(Hack, ETerExecutionBeat::Hack);
		AddBeat(Hack + TerExecutionHack::HackComplete, ETerExecutionBeat::HackComplete);
		for (const float Time : TerExecutionHack::DeflectTimes)
			AddBeat(Hack + Time, ETerExecutionBeat::DeflectBetty);
		AddBeat(Swarm, ETerExecutionBeat::Swarm);
		AddBeat(Hack + TerExecutionHack::LeapPrepareTime, ETerExecutionBeat::LeapPrepare);
		AddBeat(Rear, ETerExecutionBeat::DetonateRear);
		AddBeat(Leap, ETerExecutionBeat::DetonateDiagonal);
		AddBeat(Leap, ETerExecutionBeat::Leap);
		for (int32 Index = 0; Index < 4; ++Index)
			AddBeat(Leap + ActiveLeapAirTime * (0.12 + Index * 0.09), ETerExecutionBeat::DetonateBody);
		AddBeat(Leap + ActiveLeapAirTime * 0.5, ETerExecutionBeat::Finale);
		Timeline.Add({Leap + ActiveLeapAirTime, EEvent::Release});
		Timeline.Add({Leap + ActiveLeapAirTime + LeapTimeout, EEvent::End});
	}
	else
	{
		const double Buck = ClimbDuration;
		const double Slam = Buck + BuckDuration;
		const double Slash = Slam + SlamDuration;
		const double Leap = Slash + SlashDuration;
		AddBeat(0.0, ETerExecutionBeat::Climb);
		AddBeat(Buck, ETerExecutionBeat::Buck);
		AddBeat(Slam, ETerExecutionBeat::Slam);
		AddBeat(Slam + FMath::Min(SlamImpactDelay, SlamDuration), ETerExecutionBeat::SlamImpact);
		AddBeat(Slash, ETerExecutionBeat::Slash);
		for (const float Hit : SlashHitTimes)
		{
			AddBeat(Slash + FMath::Clamp(Hit, 0.0f, SlashDuration), ETerExecutionBeat::SlashHit);
		}
		AddBeat(Leap, ETerExecutionBeat::Leap);
		AddBeat(Leap + FinaleDelay, ETerExecutionBeat::Finale);
		Timeline.Add({Leap + ActiveLeapAirTime, EEvent::Release});
		Timeline.Add({Leap + ActiveLeapAirTime + LeapTimeout, EEvent::End});
	}
	const auto ByTime = [](const FTimelineEvent& A, const FTimelineEvent& B) { return A.Time < B.Time; };
	Timeline.StableSort(ByTime);

	// 카메라 큐는 비트 시각 기준으로 놓는다. 비트 뒤에 붙여 정렬하므로 같은 시각이면 비트(백플립 시작 등)가 먼저 처리된다.
	CameraCues = Executable->GetExecutionCameraCues();
	bCameraReturned = false;
	const int32 BeatEventCount = Timeline.Num();
	for (int32 CueIndex = 0; CueIndex < CameraCues.Num(); ++CueIndex)
	{
		const FTerExecutionCameraCue& Cue = CameraCues[CueIndex];
		int32 Seen = 0;
		for (int32 Index = 0; Index < BeatEventCount; ++Index)
		{
			const FTimelineEvent& Event = Timeline[Index];
			if (Event.Kind != EEvent::Beat || Event.Beat != Cue.Beat || Seen++ != Cue.Occurrence) continue;
			const double Time = Event.Time + Cue.Offset + (Cue.bFromLanding ? ActiveLeapAirTime : 0.0f);
			Timeline.Add({FMath::Max(Time, 0.0), EEvent::Camera, Cue.Beat, CueIndex});
			break;
		}
	}
	Timeline.StableSort(ByTime);
}

void UTerGameplayAbility_Execution::TickExecution()
{
	if (!IsSessionCurrent())
	{
		Abort();
		return;
	}
	const double Time = ExecWorld->GetTimeSeconds() - StartTime;
	if (bTimeDilated && Time >= SlowMotionUntil)
	{
		ResetTimeDilation();
	}
	while (Timeline.IsValidIndex(NextEvent) && Timeline[NextEvent].Time <= Time)
	{
		const FTimelineEvent Event = Timeline[NextEvent++];
		if (Event.Kind == EEvent::End)
		{
			bCompleted = true;
			EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
			return;
		}
		if (Event.Kind == EEvent::Release) ReleaseLeap();
		else if (Event.Kind == EEvent::Camera) FireCameraCue(Event.Cue);
		else EnterBeat(Event.Beat);
		if (!IsSessionCurrent())
		{
			Abort();
			return;
		}
	}
	if (bLeaping) UpdateLeap(Time);
	else if (CurrentBeat == ETerExecutionBeat::Climb && !bAttached) UpdateClimb(Time);
	else UpdateAttached(Time);
}

void UTerGameplayAbility_Execution::EnterBeat(const ETerExecutionBeat Beat)
{
	ITerExecutionTarget* Executable = Cast<ITerExecutionTarget>(ExecTarget.Get());
	ATerCharacter* Character = ExecCharacter.Get();
	if (!Executable || !Character)
	{
		Abort();
		return;
	}
	const double Now = ExecWorld->GetTimeSeconds() - StartTime;
	if (Beat != ETerExecutionBeat::SlamImpact && Beat != ETerExecutionBeat::SlashHit && Beat != ETerExecutionBeat::Finale
		&& Beat != ETerExecutionBeat::DetonateRear && Beat != ETerExecutionBeat::DetonateDiagonal
		&& Beat != ETerExecutionBeat::DetonateBody && Beat != ETerExecutionBeat::DeflectBetty
		&& Beat != ETerExecutionBeat::Swarm && Beat != ETerExecutionBeat::HackComplete
		&& Beat != ETerExecutionBeat::LeapPrepare)
	{
		CurrentBeat = Beat;
		BeatStartTime = Now;
	}
	if (bHackingExecution && Beat == ETerExecutionBeat::CallCompanion && !bAttached)
	{
		AttachToAnchor(false);
		if (!IsSessionCurrent()) return;
	}
	// 대상이 먼저 자세를 바꾸게 알린 뒤(앵커 뼈가 그 자세를 따른다) 플레이어 쪽을 맞춘다.
	Executable->NotifyExecutionBeat(Beat);
	if (!IsSessionCurrent())
	{
		return;
	}
	switch (Beat)
	{
	case ETerExecutionBeat::CallCompanion:
	case ETerExecutionBeat::RipCover:
	case ETerExecutionBeat::Hack:
		PlayBeatMontage(Beat);
		if (Beat == ETerExecutionBeat::CallCompanion) PushBeatCamera(TerCameraTags::Profile_Execution_Call);
		if (Beat == ETerExecutionBeat::Hack)
		{
			if (UTerWeaponPresentationComponent* Presentation = Character->FindComponentByClass<UTerWeaponPresentationComponent>())
				bSwordDrawn = Presentation->SetWeaponPresentationStateWithAction(TerEquipmentSlots::Katana, ETerWeaponPresentationState::Action,
					SwordGripSocketName, FTransform(SwordGripRotation), FGameplayTag());
			PushBeatCamera(TerCameraTags::Profile_Execution_Slash);
		}
		break;
	case ETerExecutionBeat::Climb:
	{
		if (!QueryAnchor(Beat))
		{
			Abort();
			return;
		}
		// 정면에서 대상의 오른쪽을 돌아 몸체 위로 오른다.
		const AActor* Target = ExecTarget.Get();
		ClimbSidePoint = Target->GetActorLocation() + Target->GetActorRightVector() * ClimbSideOffset;
		PlayBeatMontage(Beat);
		PushBeatCamera(TerCameraTags::Profile_Execution_Climb);
		break;
	}
	case ETerExecutionBeat::Buck:
		if (bHackingExecution) PlayBeatMontage(Beat);
		if (!bAttached)
		{
			AttachToAnchor(false);
			PlayBeatMontage(ETerExecutionBeat::Buck);
		}
		PushBeatCamera(TerCameraTags::Profile_Execution_Buck);
		PlayShake(false);
		break;
	case ETerExecutionBeat::SlamImpact:
		PlayShake(true);
		break;
	case ETerExecutionBeat::Slash:
	{
		if (!QueryAnchor(Beat))
		{
			Abort();
			return;
		}
		AttachToAnchor(true);
		SlashHitIndex = 0;
		PlayBeatMontage(Beat);
		if (UTerWeaponPresentationComponent* Presentation = Character->FindComponentByClass<UTerWeaponPresentationComponent>())
		{
			bSwordDrawn = Presentation->SetWeaponPresentationStateWithAction(TerEquipmentSlots::Katana, ETerWeaponPresentationState::Action,
				SwordGripSocketName, FTransform(SwordGripRotation), FGameplayTag());
		}
		PushBeatCamera(TerCameraTags::Profile_Execution_Slash);
		break;
	}
	case ETerExecutionBeat::SlashHit:
	{
		// 마지막 베기는 가장 무겁게: 큰 흔들림과 짧은 슬로우모션.
		const bool bLast = ++SlashHitIndex >= SlashHitTimes.Num();
		PlayShake(bLast);
		if (bLast)
		{
			StartSlowMotion(SlashTimeDilation, SlashSlowMotionTime);
		}
		break;
	}
	case ETerExecutionBeat::LeapPrepare:
		StowSword();
		break;
	case ETerExecutionBeat::Leap:
		if (bHackingExecution) PushBeatCamera(TerCameraTags::Profile_Execution_Finale);
		BeginLeap();
		break;
	case ETerExecutionBeat::Finale:
		if (!bHackingExecution) PushBeatCamera(TerCameraTags::Profile_Execution_Finale);
		PlayShake(true, true);
		StartSlowMotion(bHackingExecution ? 0.12f : FinaleTimeDilation, bHackingExecution ? 0.09f : FinaleSlowMotionTime);
		break;
	default:
		break;
	}
}

void UTerGameplayAbility_Execution::PlayBeatMontage(const ETerExecutionBeat Beat)
{
	const ITerExecutionTarget* Executable = Cast<ITerExecutionTarget>(ExecTarget.Get());
	UAnimMontage* Montage = Executable ? Executable->GetExecutionMontage(Beat) : nullptr;
	UAnimInstance* Anim = TerExecutionPrivate::GetAnim(ExecCharacter.Get());
	if (!Montage || !Anim)
	{
		return;
	}
	// 같은 슬롯 그룹의 이전 비트 몽타주는 Montage_Play가 섞으며 넘겨받는다.
	Anim->Montage_Play(Montage, 1.0f);
	ActiveMontage = Montage;
	if (Beat == ETerExecutionBeat::Leap)
	{
		LeapMontage = Montage;
	}
}

bool UTerGameplayAbility_Execution::QueryAnchor(const ETerExecutionBeat Beat)
{
	const ITerExecutionTarget* Executable = Cast<ITerExecutionTarget>(ExecTarget.Get());
	FName Socket;
	FTransform Relative;
	USceneComponent* Component = Executable ? Executable->GetExecutionAnchor(Beat, Socket, Relative) : nullptr;
	if (!Component)
	{
		UE_LOG(LogTer, Warning, TEXT("Execution: '%s' has no anchor for beat %d."), *GetNameSafe(ExecTarget.Get()), static_cast<int32>(Beat));
		return false;
	}
	Anchor = Component;
	AnchorSocket = Socket;
	AnchorRelative = Relative;
	return true;
}

void UTerGameplayAbility_Execution::AttachToAnchor(const bool bBlend)
{
	ATerCharacter* Character = ExecCharacter.Get();
	USceneComponent* Component = Anchor.Get();
	if (!Character || !Component)
	{
		Abort();
		return;
	}
	Character->AttachToComponent(Component, FAttachmentTransformRules::KeepWorldTransform, AnchorSocket);
	bAttached = true;
	if (bBlend && AnchorBlendTime > 0.0f)
	{
		BlendFromRelative = Character->GetRootComponent()->GetRelativeTransform();
		AnchorBlendStart = ExecWorld->GetTimeSeconds() - StartTime;
	}
	else
	{
		AnchorBlendStart = -1.0;
		Character->SetActorRelativeTransform(AnchorRelative);
	}
}

void UTerGameplayAbility_Execution::UpdateClimb(const double Time)
{
	ATerCharacter* Character = ExecCharacter.Get();
	const USceneComponent* Component = Anchor.Get();
	if (!Character || !Component)
	{
		Abort();
		return;
	}
	// 대상은 그 사이에도 몸을 떨므로 매 틱 앵커의 현재 자리를 목표로 삼는다.
	const FTransform Target = AnchorRelative * Component->GetSocketTransform(AnchorSocket);
	const float Elapsed = static_cast<float>(Time - BeatStartTime);
	const float PushOff = bHackingExecution ? TerExecutionPrivate::MuleMountPushOff : 0.0f;
	const float Alpha = FMath::Clamp((Elapsed - PushOff) / (ActiveClimbPathTime - PushOff), 0.0f, 1.0f);
	if (Alpha >= 1.0f)
	{
		// 몸체 위에 올라선 순간부터 붙잡고 버티는 동작으로 넘어간다.
		Character->SetActorLocationAndRotation(Target.GetLocation(), Target.GetRotation());
		AttachToAnchor(false);
		if (!bHackingExecution) PlayBeatMontage(ETerExecutionBeat::Buck);
		return;
	}
	if (bHackingExecution)
	{
		const FVector Direction = (Target.GetLocation() - ClimbStartLocation)
			.GetSafeNormal2D(UE_SMALL_NUMBER, Target.GetRotation().GetForwardVector().GetSafeNormal2D());
		const FQuat LaunchFacing = Direction.Rotation().Quaternion();
		if (Elapsed < PushOff)
		{
			const float Turn = FMath::SmoothStep(0.0f, PushOff, Elapsed);
			Character->SetActorRotation(FQuat::Slerp(ClimbStartRotation, LaunchFacing, Turn));
			return;
		}
		const float Forward = FMath::InterpEaseOut(0.0f, 1.0f, Alpha, 1.35f);
		FVector Location = FMath::Lerp(ClimbStartLocation, Target.GetLocation(), Forward);
		const double Rise = Target.GetLocation().Z - ClimbStartLocation.Z;
		const double UpwardRise = FMath::Max(Rise, 0.0);
		constexpr double SeatClearance = 40.0;
		// Solve the parabola's height above its chord so its apex clears the rising seat.
		const double RequiredArc = 0.25 * (UpwardRise + 2 * SeatClearance
			+ 2 * FMath::Sqrt(SeatClearance * (UpwardRise + SeatClearance)));
		const double Arc = FMath::Max(static_cast<double>(ClimbArcHeight), RequiredArc);
		Location.Z = ClimbStartLocation.Z + Rise * Alpha + 4 * Arc * Alpha * (1.0f - Alpha);
		const float FaceSeat = FMath::SmoothStep(0.18f, 0.92f, Alpha);
		Character->SetActorLocationAndRotation(Location, FQuat::Slerp(LaunchFacing, Target.GetRotation(), FaceSeat));
		return;
	}
	const float Eased = FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, 2.0f);
	FVector Side = ClimbSidePoint;
	Side.Z = FMath::Max(ClimbStartLocation.Z, Target.GetLocation().Z) + ClimbArcHeight;
	const FVector Location = FMath::Square(1.0f - Eased) * ClimbStartLocation
		+ 2.0f * (1.0f - Eased) * Eased * Side + FMath::Square(Eased) * Target.GetLocation();
	Character->SetActorLocationAndRotation(Location, FQuat::Slerp(ClimbStartRotation, Target.GetRotation(), Eased));
}

void UTerGameplayAbility_Execution::UpdateAttached(const double Time)
{
	ATerCharacter* Character = ExecCharacter.Get();
	if (!Character || !bAttached || AnchorBlendStart < 0.0)
	{
		return;
	}
	const float Alpha = FMath::Clamp(static_cast<float>((Time - AnchorBlendStart) / AnchorBlendTime), 0.0f, 1.0f);
	FTransform Relative = AnchorRelative;
	if (Alpha >= 1.0f) AnchorBlendStart = -1.0;
	else Relative.Blend(BlendFromRelative, AnchorRelative, FMath::SmoothStep(0.0f, 1.0f, Alpha));
	Character->SetActorRelativeTransform(Relative);
}

void UTerGameplayAbility_Execution::BeginLeap()
{
	ATerCharacter* Character = ExecCharacter.Get();
	UWorld* World = ExecWorld.Get();
	if (!Character || !World)
	{
		Abort();
		return;
	}
	// 양팔을 벌리고 넘어가므로 검은 다시 띄운다.
	StowSword();
	if (bHackingExecution)
	{
		TInlineComponentArray<USkeletalMeshComponent*> Meshes(Character);
		for (USkeletalMeshComponent* Mesh : Meshes)
		{
			const USkeletalMesh* Asset = Mesh->GetSkeletalMeshAsset();
			if (!Asset) continue;
			const int32 ForcedLOD = Mesh->GetForcedLOD();
			for (const UMorphTarget* Morph : Asset->GetMorphTargets())
			{
				const FString Name = Morph->GetName().ToLower();
				if (!Name.Contains(TEXT("blink")) && !Name.Contains(TEXT("eye_close"))) continue;
				ClosedEyes.Add({Mesh, Morph->GetFName(), Mesh->GetMorphTarget(Morph->GetFName()), ForcedLOD});
				Mesh->SetForcedLOD(1);
				Mesh->SetMorphTarget(Morph->GetFName(), 1);
			}
		}
	}
	Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	bAttached = false;
	// 머리 위에서 몸체 쪽을 보고 서 있으므로, 대상을 마주 본 채 등 뒤(대상 앞쪽)로 넘어 떨어진다.
	LeapDirection = -Character->GetActorForwardVector().GetSafeNormal2D();
	if (LeapDirection.IsNearlyZero()) LeapDirection = ExecTarget->GetActorForwardVector().GetSafeNormal2D();
	Character->SetActorRotation(FRotator(0.0, (-LeapDirection).Rotation().Yaw, 0.0));
	LeapStart = Character->GetActorLocation();
	LeapEnd = LeapStart + LeapDirection * LeapBackDistance;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerExecutionLeap), false, Character);
	Params.AddIgnoredActor(ExecTarget.Get());
	FHitResult Hit;
	const float HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	bLeapGrounded = World->LineTraceSingleByChannel(Hit, LeapEnd + FVector(0, 0, 200), LeapEnd - FVector(0, 0, 2000), ECC_Visibility, Params);
	LeapEnd.Z = bLeapGrounded ? Hit.ImpactPoint.Z + HalfHeight : LeapStart.Z - 150.0f;
	LeapStartTime = World->GetTimeSeconds() - StartTime;
	bLeaping = true;
	PlayBeatMontage(ETerExecutionBeat::Leap);
}

void UTerGameplayAbility_Execution::UpdateLeap(const double Time)
{
	ATerCharacter* Character = ExecCharacter.Get();
	if (!Character)
	{
		return;
	}
	if (bLeapReleased)
	{
		// 착지 섹션까지 재생되고 몽타주가 빠지기 시작하면 끝낸다.
		UAnimInstance* Anim = TerExecutionPrivate::GetAnim(Character);
		UAnimMontage* Montage = LeapMontage.Get();
		if (!Anim || !Montage || !Anim->Montage_IsActive(Montage) || (!bHackingExecution && Anim->Montage_GetIsStopped(Montage)))
		{
			bCompleted = true;
			EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		}
		return;
	}
	// 몽타주가 몸을 뒤로 한 바퀴 돌리는 동안 액터는 포물선으로 땅까지 옮긴다(높이는 시간에 고르게, 수평은 처음에 빠르게).
	const float Alpha = FMath::Clamp(static_cast<float>((Time - LeapStartTime) / ActiveLeapAirTime), 0.0f, 1.0f);
	const float Horizontal = FMath::InterpEaseOut(0.0f, 1.0f, Alpha, 1.5f);
	FVector Location = FMath::Lerp(LeapStart, LeapEnd, Horizontal);
	Location.Z = FMath::Lerp(LeapStart.Z, LeapEnd.Z, Alpha) + 4.0f * LeapJumpHeight * Alpha * (1.0f - Alpha);
	Character->SetActorLocation(Location);
}

void UTerGameplayAbility_Execution::ReleaseLeap()
{
	ATerCharacter* Character = ExecCharacter.Get();
	if (bLeapReleased || !bLeaping || !Character)
	{
		return;
	}
	bLeapReleased = true;
	// 땅에 닿았다: 캡슐·회전·이동을 돌려주고 몽타주는 Land 섹션을 이어 재생한다. 입력은 끝날 때 푼다.
	Character->SetActorLocation(LeapEnd);
	if (bCapsuleLocked)
	{
		Character->GetCapsuleComponent()->SetCollisionEnabled(PreviousCapsuleCollision);
		bCapsuleLocked = false;
	}
	Character->bUseControllerRotationYaw = bPreviousControllerYaw;
	bYawRestored = true;
	Character->GetCharacterMovement()->SetMovementMode(bLeapGrounded ? MOVE_Walking : MOVE_Falling);
}

void UTerGameplayAbility_Execution::PushCamera(const FGameplayTag ProfileTag)
{
	const ITerExecutionTarget* Executable = Cast<ITerExecutionTarget>(ExecTarget.Get());
	const TSubclassOf<UTerCameraMode> ModeClass = Executable ? Executable->GetExecutionCameraMode() : nullptr;
	UTerCameraComponent* Camera = UTerCameraComponent::FindCameraComponent(ExecCharacter.Get());
	if (!ModeClass || !Camera)
	{
		return;
	}
	// 새 샷을 먼저 올리고 이전 요청을 내려 평소 카메라로 잠깐 돌아가지 않게 한다.
	FTerCameraRequestHandle Next = Camera->PushCameraRequest(ModeClass, TerCameraTags::Request_Ride, ProfileTag, ExecTarget.Get());
	if (CameraRequest.IsValid())
	{
		Camera->RemoveCameraRequest(CameraRequest);
	}
	CameraRequest = Next;
	ExecCamera = Camera;
}

void UTerGameplayAbility_Execution::PushBeatCamera(const FGameplayTag ProfileTag)
{
	if (CameraCues.IsEmpty())
	{
		PushCamera(ProfileTag);
	}
}

void UTerGameplayAbility_Execution::FireCameraCue(const int32 CueIndex)
{
	if (!CameraCues.IsValidIndex(CueIndex))
	{
		return;
	}
	const FTerExecutionCameraCue& Cue = CameraCues[CueIndex];
	if (Cue.ProfileTag.IsValid() && !bCameraReturned)
	{
		PushCamera(Cue.ProfileTag);
	}
	if (Cue.bReturnToPlayerCamera && !bCameraReturned)
	{
		// 연출 카메라가 보던 방향을 이어받아 평소 카메라가 그 자리에서부터 따라 들어오게 한다.
		APlayerController* PC = Cast<APlayerController>(ExecController.Get());
		if (PC && PC->PlayerCameraManager)
		{
			PC->SetControlRotation(FRotator(Cue.ReturnPitch, PC->PlayerCameraManager->GetCameraRotation().Yaw, 0.0));
		}
		UTerCameraComponent* Camera = ExecCamera.Get();
		if (Camera && CameraRequest.IsValid())
		{
			Camera->RemoveCameraRequest(CameraRequest);
		}
		CameraRequest.Reset();
		bCameraReturned = true;
	}
	if (Cue.Shake != ETerExecutionCueShake::None && Cue.ShakeScale > 0.0f)
	{
		PlayShake(Cue.Shake == ETerExecutionCueShake::Heavy, false, Cue.ShakeScale);
	}
}

void UTerGameplayAbility_Execution::PlayShake(const bool bHeavy, const bool bFinale, const float Scale) const
{
	const ITerExecutionTarget* Executable = Cast<ITerExecutionTarget>(ExecTarget.Get());
	const TSubclassOf<UCameraShakeBase> Shake = !Executable ? nullptr
		: bFinale ? Executable->GetExecutionFinaleCameraShake() : Executable->GetExecutionCameraShake(bHeavy);
	const APlayerController* PC = Cast<APlayerController>(ExecController.Get());
	if (Shake && PC && PC->PlayerCameraManager)
	{
		PC->PlayerCameraManager->StartCameraShake(Shake, Scale);
	}
}

void UTerGameplayAbility_Execution::StartSlowMotion(const float Dilation, const float GameDuration)
{
	UWorld* World = ExecWorld.Get();
	if (!World || GameDuration <= 0.0f || Dilation >= 1.0f)
	{
		return;
	}
	if (!bTimeDilated) PreviousTimeDilation = UGameplayStatics::GetGlobalTimeDilation(World);
	UGameplayStatics::SetGlobalTimeDilation(World, FMath::Clamp(Dilation, 0.05f, 1.0f));
	bTimeDilated = true;
	SlowMotionUntil = World->GetTimeSeconds() - StartTime + GameDuration;
}

void UTerGameplayAbility_Execution::ResetTimeDilation()
{
	if (!bTimeDilated)
	{
		return;
	}
	bTimeDilated = false;
	SlowMotionUntil = -1.0;
	if (UWorld* World = ExecWorld.Get())
	{
		UGameplayStatics::SetGlobalTimeDilation(World, PreviousTimeDilation);
	}
}

void UTerGameplayAbility_Execution::StowSword()
{
	if (!bSwordDrawn)
	{
		return;
	}
	bSwordDrawn = false;
	ATerCharacter* Character = ExecCharacter.Get();
	if (UTerWeaponPresentationComponent* Presentation = Character ? Character->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr)
	{
		Presentation->SetWeaponPresentationState(TerEquipmentSlots::Katana, ETerWeaponPresentationState::Stowed);
	}
}

void UTerGameplayAbility_Execution::HandleInvalidState(FGameplayTag Tag, const int32 Count)
{
	if (Count > 0)
	{
		Abort();
	}
}

void UTerGameplayAbility_Execution::HandleActorEndPlay(AActor* Actor, EEndPlayReason::Type Reason)
{
	Abort();
}

void UTerGameplayAbility_Execution::Abort()
{
	if (IsActive() && !bEnding)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UTerGameplayAbility_Execution::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (bEnding || !IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}
	if (ScopeLockCount > 0)
	{
		WaitingToExecute.Add(FPostLockDelegate::CreateUObject(this, &ThisClass::EndAbility,
			Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled));
		return;
	}
	bEnding = true;
	for (const FEyeState& Eye : ClosedEyes)
		if (Eye.Mesh.IsValid())
		{
			Eye.Mesh->SetMorphTarget(Eye.Name, Eye.Weight);
			Eye.Mesh->SetForcedLOD(Eye.ForcedLOD);
		}
	ClosedEyes.Reset();
	// 플레이어 쪽에서 바꾼 것은 모두 여기서만 되돌린다.
	ResetTimeDilation();
	if (UTerCameraComponent* Camera = ExecCamera.Get())
	{
		if (CameraRequest.IsValid())
		{
			Camera->RemoveCameraRequest(CameraRequest);
		}
	}
	CameraRequest.Reset();
	if (UAbilitySystemComponent* ASC = ExecASC.Get())
	{
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).Remove(DeadHandle);
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Reacting).Remove(ReactingHandle);
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_GuardStun).Remove(GuardStunHandle);
	}
	if (ATerCharacter* Character = ExecCharacter.Get())
	{
		Character->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleActorEndPlay);
		StowSword();
		// 착지한 백플립은 Land 섹션을 끝까지 재생하게 두고, 그 밖의 비트 몽타주는 섞으며 멈춘다.
		UAnimMontage* Montage = ActiveMontage.Get();
		const bool bLetLandingFinish = bLeapReleased && Montage == LeapMontage.Get();
		if (UAnimInstance* Anim = TerExecutionPrivate::GetAnim(Character); Anim && Montage && !bLetLandingFinish)
		{
			Anim->Montage_Stop(0.2f, Montage);
		}
		if (bAttached)
		{
			Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			bAttached = false;
		}
		FRotator Upright = Character->GetActorRotation();
		Upright.Pitch = 0.0;
		Upright.Roll = 0.0;
		Character->SetActorRotation(Upright);
		if (bCapsuleLocked)
		{
			Character->GetCapsuleComponent()->SetCollisionEnabled(PreviousCapsuleCollision);
			bCapsuleLocked = false;
		}
		if (bMovementLocked)
		{
			if (!bYawRestored)
			{
				Character->bUseControllerRotationYaw = bPreviousControllerYaw;
			}
			UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
			const UAbilitySystemComponent* ASC = ExecASC.Get();
			if (Movement->MovementMode == MOVE_None && ASC && !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
			{
				// 대상 위에서 풀려날 수 있으므로 낙하로 되돌리고 땅에 닿으면 걷기로 넘어간다.
				Movement->SetMovementMode(MOVE_Falling);
			}
		}
		if (PreviousAnimClass)
		{
			Character->GetMesh()->SetAnimInstanceClass(PreviousAnimClass);
			PreviousAnimClass = nullptr;
		}
	}
	if (bInputLocked && ExecController.IsValid())
	{
		ExecController->SetIgnoreMoveInput(false);
		ExecController->SetIgnoreLookInput(false);
	}
	if (AActor* Target = ExecTarget.Get())
	{
		Target->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleActorEndPlay);
		if (bExecutionBegun)
		{
			if (ITerExecutionTarget* Executable = Cast<ITerExecutionTarget>(Target))
			{
				Executable->NotifyExecutionEnded(bCompleted);
			}
		}
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	ExecCharacter.Reset();
	ExecTarget.Reset();
	ExecController.Reset();
	ExecASC.Reset();
	ExecWorld.Reset();
	ExecCamera.Reset();
}
