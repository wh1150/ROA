#include "Boss/Stalker/TerStalkerGrabAbility.h"

#include "AI/Combat/TerAIAttackTraceComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Camera/Mode/TerCameraMode.h"
#include "Camera/TerCameraTags.h"
#include "Character/TerCharacter.h"
#include "Combat/Component/TerGrabHoldComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossGunComponent.h"
#include "Boss/TerBossPatternData.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Player/TerPlayerTags.h"
#include "Sound/TerSoundSubsystem.h"
#include "QTE/TerQTEGate.h"
#include "TimerManager.h"
#include "Components/InputComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "QTE/TerQTETags.h"
#include "QTE/TerQTETypes.h"

bool UStalkerGrabAbility::ShouldProcessAttackTraceHit(const FHitResult& Hit, FName HitId)
{
	if (AttackPhase == EBossAttackPhase::Active) { CapturePlayer(Cast<ATerCharacter>(Hit.GetActor())); }
	// The shared attack path would dispatch normal damage and BP hit logic; a grab never uses it.
	return false;
}

bool UStalkerGrabAbility::CapturePlayer(ATerCharacter* Player)
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (bEndingGrab || Hold || !Boss || !Player) { return false; }
	static const FName SuccessSection(TEXT("GrabSuccess"));
	UAnimInstance* Anim = Boss->GetMesh()->GetAnimInstance();
	if (!Anim || !AttackMontage || !AttackMontage->IsValidSectionName(SuccessSection)
		|| !Anim->Montage_IsActive(AttackMontage)) { return false; }
	Hold = NewObject<UTerGrabHoldComponent>(Boss);
	Hold->RegisterComponent();
	Hold->OnReleased.AddUObject(this, &ThisClass::HandlePlayerReleased);
	if (!Hold->Capture(Player, Boss->GetMesh(), GrabSocket, HoldRelativeLocation, HoldRelativeRotation, MaxHoldDuration))
	{
		if (Hold)
		{
			Hold->OnReleased.RemoveAll(this);
			Hold->DestroyComponent();
			Hold = nullptr;
		}
		return false;
	}

	SetGrabPresentationPhase(EGrabPresentationPhase::Capture);
	StopPatternMovement();
	Boss->GetCharacterMovement()->StopMovementImmediately();
	Boss->AttackTrace->EndAttack();
	Boss->SetAttackTracking(false);
	// Stay in the same montage task: playing a second montage would interrupt and end the grab.
	Anim->Montage_JumpToSection(SuccessSection, AttackMontage);
	QTEResult = EStalkerGrabQTEResult::None;
	if (auto* Gun = Boss->FindComponentByClass<UBossGunComponent>())
	{
		FBossGunFireSettings Settings;
		Settings.bHoldFire = true;
		Settings.Aim = EBossGunAim::Focus;   // turret centred on the captive (symmetrical), user 2026-12-02
		Gun->StartFiring(Settings, 0.0f, this);
	}
	HeldPlayer = Player;
	if (CaptiveMontage) { Player->PlayAnimMontage(CaptiveMontage); }
	OnPlayerCaptured(Player);
	return true;
}

bool UStalkerGrabAbility::IsGrabQTEActive() const
{
	return bMashActive;
}

// ---- Mash QTE (teammate feedback 2026-11-24) ---------------------------------------------------------------------
// At the lift's end the minigun spins up, then fires until the grab ends. The player mashes E to fill a gauge that
// drains when they stop; both montages hold on their pry sections at the gauge's position, so the pincers creak open
// as it fills. Full gauge = escape (the escape section snaps them open), time out = thrown.

void UStalkerGrabAbility::PublishMashGauge(bool bVisible, float TimeLeft, bool bStarted, bool bPulse) const
{
	APlayerController* PlayerController = MashController.Get();
	if (!PlayerController || !MashSessionId.IsValid() || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}

	FTerGrabMashGaugeMessage Message;
	Message.PlayerController = PlayerController;
	Message.SessionId = MashSessionId;
	Message.Gauge = Gauge;
	Message.TimeLeft = TimeLeft;
	if (bVisible)
	{
		Message.Boss = Cast<ACharacter>(GetAvatarActorFromActorInfo());
		Message.Captive = GetCapturedPlayer();
		const FTimerManager& Timers = GetWorld()->GetTimerManager();
		if (GunFireWindowSeconds > 0.0f)
		{
			const float Remaining = FMath::Max(0.0f, Timers.GetTimerRemaining(QTEDeadline));
			Message.GunFiringProgressPercent = FMath::Clamp(1.0f - Remaining / GunFireWindowSeconds, 0.0f, 1.0f);
		}
		const float SpinUpRate = Timers.GetTimerRate(GunSpinUp);
		if (SpinUpRate > 0.0f)
		{
			Message.GunFireRemainingPercent = FMath::Clamp(Timers.GetTimerRemaining(GunSpinUp) / SpinUpRate, 0.0f, 1.0f);
		}
	}
	Message.bVisible = bVisible;
	Message.bStarted = bStarted;
	Message.bPulse = bPulse;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerQTETags::UI_GrabMashGauge, Message);
}

void UStalkerGrabAbility::StartMash()
{
	ACharacter* Player = GetCapturedPlayer();
	APlayerController* PC = Player ? Cast<APlayerController>(Player->GetController()) : nullptr;
	if (!Player) { return; }
	bMashActive = true;
	Gauge = ShownGauge = 0.0f;
	GunFireWindowSeconds = 0.0f;
	MashStartTime = GetWorld()->GetTimeSeconds();
	if (PC && PC->IsLocalController())
	{
		// Normal abilities are blocked while held: a high-priority input component reads the raw key.
		MashInput = NewObject<UInputComponent>(PC, TEXT("GrabMashInput"));
		MashInput->Priority = 1000;
		MashInput->RegisterComponent();
		MashInput->BindKey(EKeys::E, IE_Pressed, this, &ThisClass::OnMashPressed).bConsumeInput = true;
		PC->PushInputComponent(MashInput);
		MashController = PC;
		MashSessionId = FGuid::NewGuid();
	}
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	Timers.SetTimer(MashTick, this, &ThisClass::TickMash, 1.0f / 60.0f, true);
	Timers.SetTimer(QTEDeadline, this, &ThisClass::HandleQTETimeout, QTETimeLimit, false);
	Timers.SetTimer(GunSpinUp, this, &ThisClass::StartGunFire, FMath::Max(0.01f, GunSpinUpTime), false);
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const UBossGunComponent* Gun = Boss ? Boss->FindComponentByClass<UBossGunComponent>() : nullptr;
	UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(Player);
	if (Gun && Sound)
	{
		GunSpinUpSound = Sound->SpawnAttached(BossGameplayTags::Sound_Stalker_MachineGun_SpinUp, Boss->GetMesh(), Gun->LeftMuzzleBone);
	}
	PublishMashGauge(true, QTETimeLimit, true);
	TickMash();
}

void UStalkerGrabAbility::OnMashPressed()
{
	if (!bMashActive) { return; }
	Gauge = FMath::Min(1.0f, Gauge + 1.0f / FMath::Max(1, MashPressesToEscape));
	const float Elapsed = GetWorld()->GetTimeSeconds() - MashStartTime;
	PublishMashGauge(true, FMath::Max(0.0f, QTETimeLimit - Elapsed), false, true);
	if (Gauge >= 1.0f) { HandleEscape(); }
}

void UStalkerGrabAbility::TickMash()
{
	if (!bMashActive) { return; }
	const float Dt = 1.0f / 60.0f;
	Gauge = FMath::Max(0.0f, Gauge - MashDecayPerSecond * Dt);
	// The pose chases the gauge (a press jolts the pincers instead of snapping them) and creaks a little.
	ShownGauge = FMath::FInterpTo(ShownGauge, Gauge, Dt, 14.0f);
	const float Time = GetWorld()->GetTimeSeconds() - MashStartTime;
	const float Creak = 0.035f * (0.4f + Gauge) * FMath::Sin(Time * 23.0f) + 0.015f * FMath::Sin(Time * 61.0f);
	const float Alpha = FMath::Clamp(ShownGauge + Creak, 0.0f, 1.0f);
	if (const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		ScrubSection(Boss->GetMesh()->GetAnimInstance(), AttackMontage, PrySection, Alpha);
	}
	if (ACharacter* Player = GetCapturedPlayer())
	{
		ScrubSection(Player->GetMesh() ? Player->GetMesh()->GetAnimInstance() : nullptr, CaptiveMontage, PlayerPrySection, Alpha);
	}
	PublishMashGauge(true, FMath::Max(0.0f, QTETimeLimit - Time));
}

void UStalkerGrabAbility::ScrubSection(UAnimInstance* Anim, UAnimMontage* Montage, FName Section, float Alpha) const
{
	if (!Anim || !Montage || !Anim->Montage_IsActive(Montage)) { return; }
	const int32 Index = Montage->GetSectionIndex(Section);
	if (Index == INDEX_NONE) { return; }
	float Start = 0.0f, End = 0.0f;
	Montage->GetSectionStartAndEndTime(Index, Start, End);
	if (Anim->Montage_IsPlaying(Montage)) { Anim->Montage_Pause(Montage); }
	Anim->Montage_SetPosition(Montage, FMath::Lerp(Start, End - 0.01f, Alpha));
}

void UStalkerGrabAbility::StartGunFire()
{
	ACharacter* Player = GetCapturedPlayer();
	AActor* Boss = GetAvatarActorFromActorInfo();
	UBossGunComponent* Gun = Boss ? Boss->FindComponentByClass<UBossGunComponent>() : nullptr;
	StopGunSpinUpSound();   // the fire loop takes over
	if (!bMashActive || !Player || !Gun) { return; }
	// Keep movement disabled, but let the bullet sweeps hit the captive capsule.
	Player->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
	const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
	Gun->SetDamageOverride(Pattern ? Pattern->Damage : Gun->BulletDamage, 0.0f);
	Gun->StopFiringFrom(this);   // ends the spin-only hold fire started at the capture
	FBossGunFireSettings Settings;
	Settings.Spread = 1.0f;
	Settings.FireInterval = GunFireInterval;
	Settings.Aim = EBossGunAim::Focus;
	Gun->StartFiring(Settings, 0.0f, this);
	if (Gun->IsFiring())
	{
		GunFireWindowSeconds = FMath::Max(0.0f, GetWorld()->GetTimerManager().GetTimerRemaining(QTEDeadline));
	}
}

void UStalkerGrabAbility::StopGunSpinUpSound()
{
	if (UAudioComponent* SpinUp = GunSpinUpSound.Get()) { SpinUp->FadeOut(0.08f, 0.0f); }
	GunSpinUpSound.Reset();
}

void UStalkerGrabAbility::EndMash()
{
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	Timers.ClearTimer(MashTick);
	Timers.ClearTimer(GunSpinUp);
	Timers.ClearTimer(QTEDeadline);
	StopGunSpinUpSound();
	if (MashInput)
	{
		if (APlayerController* PC = MashController.Get()) { PC->PopInputComponent(MashInput); }
		MashInput->DestroyComponent();
		MashInput = nullptr;
	}
	PublishMashGauge(false, 0.0f);
	MashSessionId.Invalidate();
	GunFireWindowSeconds = 0.0f;
	MashController.Reset();
	if (bMashActive)
	{
		// Let both montages run again (escape / throw sections, or the player's release).
		if (const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
		{
			if (UAnimInstance* Anim = Boss->GetMesh()->GetAnimInstance()) { Anim->Montage_Resume(AttackMontage); }
		}
	}
	bMashActive = false;
}

bool UStalkerGrabAbility::JumpToSection(FName Section) const
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim || !AttackMontage || !AttackMontage->IsValidSectionName(Section) || !Anim->Montage_IsActive(AttackMontage))
	{
		return false;
	}
	Anim->Montage_JumpToSection(Section, AttackMontage);
	return true;
}

void UStalkerGrabAbility::ReleaseWithLaunch()
{
	ACharacter* Player = GetCapturedPlayer();
	const AActor* Boss = GetAvatarActorFromActorInfo();
	if (!Player || !Boss || !Hold) { return; }
	FVector Launch;
	if (QTEResult == EStalkerGrabQTEResult::Escaped)
	{
		// Back flip away from the boss.
		const FVector Away = (Player->GetActorLocation() - Boss->GetActorLocation()).GetSafeNormal2D();
		Launch = Away * EscapeLaunch.X + FVector::UpVector * EscapeLaunch.Y;
	}
	else
	{
		Launch = Boss->GetActorForwardVector().GetSafeNormal2D() * ThrowLaunch.X + FVector::UpVector * ThrowLaunch.Y;
	}
	bReleasingOnCue = true;
	Hold->Release();
	StopCaptiveMontage();
	if (UAnimMontage* Exit = QTEResult == EStalkerGrabQTEResult::Escaped ? EscapeMontage.Get() : ThrownMontage.Get())
	{
		Player->PlayAnimMontage(Exit);
	}
	Player->LaunchCharacter(Launch, true, true);
}

void UStalkerGrabAbility::StopCaptiveMontage()
{
	ACharacter* Player = HeldPlayer.Get();
	UAnimInstance* Anim = Player && Player->GetMesh() ? Player->GetMesh()->GetAnimInstance() : nullptr;
	if (Anim && CaptiveMontage && Anim->Montage_IsActive(CaptiveMontage)) { Anim->Montage_Stop(0.2f, CaptiveMontage); }
	HeldPlayer.Reset();
}

void UStalkerGrabAbility::StartThrow()
{
	if (AActor* Boss = GetAvatarActorFromActorInfo())
	{
		if (auto* Gun = Boss->FindComponentByClass<UBossGunComponent>())
		{
			Gun->StopFiringFrom(this);
			Gun->SetDamageOverride(-1.0f, -1.0f);
		}
	}
	if (!JumpToSection(ThrowSection)) { ReleaseCapturedPlayer(); }
}

void UStalkerGrabAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	if (EventData.EventTag == BossGameplayTags::Event_Grab_Release)
	{
		if (QTEResult != EStalkerGrabQTEResult::None) { ReleaseWithLaunch(); }
		return;
	}
	if (EventData.EventTag != BossGameplayTags::Event_Grab_QTE || bQTEStarted || !GetCapturedPlayer()) { return; }
	bQTEStarted = true;
	// The boss holds on its pry section (scrubbed by the gauge) instead of the hold loop.
	JumpToSection(PrySection);
	if (ACharacter* Player = GetCapturedPlayer())
	{
		UAnimInstance* Anim = Player->GetMesh() ? Player->GetMesh()->GetAnimInstance() : nullptr;
		if (Anim && CaptiveMontage && Anim->Montage_IsActive(CaptiveMontage) && CaptiveMontage->IsValidSectionName(PlayerPrySection))
		{
			Anim->Montage_JumpToSection(PlayerPrySection, CaptiveMontage);
		}
	}
	SetGrabPresentationPhase(EGrabPresentationPhase::Mash);
	StartMash();
}

void UStalkerGrabAbility::ClearQTEInput()
{
	GetWorld()->GetTimerManager().ClearTimer(QTEDeadline);
}

void UStalkerGrabAbility::HandleEscape()
{
	ClearQTEInput();
	EndMash();
	QTEResult = EStalkerGrabQTEResult::Escaped;
	if (AActor* Boss = GetAvatarActorFromActorInfo())
	{
		if (auto* Gun = Boss->FindComponentByClass<UBossGunComponent>()) { Gun->StopFiringFrom(this); }
	}
	SetGrabPresentationPhase(EGrabPresentationPhase::Escape);
	// The pincers are forced open in the escape section; its Release event lets the player go.
	if (!JumpToSection(EscapeSection)) { ReleaseCapturedPlayer(); }
}

void UStalkerGrabAbility::HandleQTETimeout()
{
	ClearQTEInput();
	EndMash();
	QTEResult = EStalkerGrabQTEResult::Failed;
	SetGrabPresentationPhase(EGrabPresentationPhase::Throw);
	// The minigun has been firing through the mash; the boss now throws the player away.
	StartThrow();
}

ACharacter* UStalkerGrabAbility::GetCapturedPlayer() const
{
	return Hold ? Hold->GetCapturedCharacter() : nullptr;
}

void UStalkerGrabAbility::ReleaseCapturedPlayer()
{
	if (Hold) { Hold->Release(); }
}

void UStalkerGrabAbility::SetGrabPresentationPhase(EGrabPresentationPhase Phase)
{
	if (bEndingGrab || !Hold || !Hold->IsHolding())
	{
		return;
	}

	ACharacter* Player = GetCapturedPlayer();
	if (!Player)
	{
		return;
	}

	const bool bStartingPresentation = Phase == EGrabPresentationPhase::Capture;
	if (bStartingPresentation)
	{
		ClearGrabPresentation();
	}
	else if (GrabPresentationPhase == EGrabPresentationPhase::None || GrabPresentationPhase == Phase)
	{
		return;
	}

	AActor* Boss = GetAvatarActorFromActorInfo();
	const AController* Controller = Player->GetController();
	if (!Boss || !Controller || !Controller->IsLocalController())
	{
		ClearGrabPresentation();
		return;
	}

	FGameplayTag ProfileTag;
	FGameplayTag EffectTag;
	switch (Phase)
	{
	case EGrabPresentationPhase::Capture:
		ProfileTag = TerCameraTags::Profile_Grab_Capture;
		EffectTag = BossGameplayTags::ScreenEffect_Boss_Stalker_Grab_Capture;
		break;
	case EGrabPresentationPhase::Mash:
		ProfileTag = TerCameraTags::Profile_Grab_Mash;
		EffectTag = BossGameplayTags::ScreenEffect_Boss_Stalker_Grab_Mash;
		break;
	case EGrabPresentationPhase::Escape:
		ProfileTag = TerCameraTags::Profile_Grab_Escape;
		EffectTag = BossGameplayTags::ScreenEffect_Boss_Stalker_Grab_Escape;
		break;
	case EGrabPresentationPhase::Throw:
		ProfileTag = TerCameraTags::Profile_Grab_Throw;
		EffectTag = BossGameplayTags::ScreenEffect_Boss_Stalker_Grab_Throw;
		break;
	case EGrabPresentationPhase::None:
		return;
	}

	GrabPresentationPhase = Phase;
	if (bStartingPresentation)
	{
		UTerCameraComponent* Camera = GrabCameraModeClass ? UTerCameraComponent::FindCameraComponent(Player) : nullptr;
		if (Camera)
		{
			GrabCamera = Camera;
			GrabCameraRequest = Camera->PushCameraRequest(
				GrabCameraModeClass,
				TerCameraTags::Request_QTE,
				ProfileTag,
				Boss);
		}
	}
	else if (UTerCameraComponent* Camera = GrabCamera.Get(); Camera && GrabCameraRequest.IsValid())
	{
		Camera->SetCameraRequestProfile(GrabCameraRequest, ProfileTag);
	}

	if (GrabScreenEffectHandle.Id != 0)
	{
		UTerScreenEffectFunctions::StopScreenEffect(GrabScreenEffectHandle);
	}

	FTerScreenEffectRequest EffectRequest;
	EffectRequest.EntryTag = EffectTag;
	EffectRequest.Instigator = Boss;
	EffectRequest.Target = Player;
	GrabScreenEffectHandle = UTerScreenEffectFunctions::PlayScreenEffect(EffectRequest);
}

void UStalkerGrabAbility::ClearGrabPresentation()
{
	GrabPresentationPhase = EGrabPresentationPhase::None;
	if (UTerCameraComponent* Camera = GrabCamera.Get(); Camera && GrabCameraRequest.IsValid())
	{
		Camera->RemoveCameraRequest(GrabCameraRequest);
	}
	GrabCameraRequest.Reset();
	GrabCamera.Reset();

	if (GrabScreenEffectHandle.Id != 0)
	{
		UTerScreenEffectFunctions::StopScreenEffect(GrabScreenEffectHandle);
	}
	GrabScreenEffectHandle = FTerScreenEffectHandle();
}

void UStalkerGrabAbility::HandlePlayerReleased()
{
	ClearGrabPresentation();
	StopCaptiveMontage();   // any release (death, timeout, cancel) leaves the struggle loop
	// Let go on cue (escape / throw): the montage keeps playing and finishes the ability.
	if (IsActive() && !bEndingGrab && !bReleasingOnCue)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UStalkerGrabAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (bEndingGrab) { return; }
	bEndingGrab = true;
	ClearQTEInput();
	EndMash();
	GetWorld()->GetTimerManager().ClearTimer(PunishEnd);
	if (QTEGate) { QTEGate->Cancel(); QTEGate = nullptr; }
	if (AActor* Boss = GetAvatarActorFromActorInfo())
	{
		if (auto* Gun = Boss->FindComponentByClass<UBossGunComponent>())
		{
			Gun->StopFiringFrom(this);
			Gun->SetDamageOverride(-1.0f, -1.0f);
		}
	}
	bQTEStarted = false;
	bReleasingOnCue = false;
	StopCaptiveMontage();
	if (Hold)
	{
		Hold->OnReleased.RemoveAll(this);
		Hold->Release();
		Hold->DestroyComponent();
		Hold = nullptr;
	}
	ClearGrabPresentation();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	bEndingGrab = false;
}
