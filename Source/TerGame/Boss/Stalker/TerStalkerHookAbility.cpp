#include "Boss/Stalker/TerStalkerHookAbility.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Boss/Projectile/TerStalkerHookActor.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossPatternData.h"
#include "Character/TerCharacter.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerTags.h"
#include "QTE/TerQTETags.h"
#include "QTE/TerQTETypes.h"
#include "Sound/TerSoundSubsystem.h"
#include "TimerManager.h"

namespace StalkerHookPrivate
{
	FGameplayTagContainer MakeBlockedActions()
	{
		FGameplayTagContainer Tags;
		const FGameplayTag Actions[] = {
			TerPlayerTags::State_Action_Attack, TerPlayerTags::State_Action_ChargeInput,
			TerPlayerTags::State_Action_Charge, TerPlayerTags::State_Action_Dash,
			TerPlayerTags::State_Action_Guard, TerPlayerTags::State_Action_Interact,
			TerPlayerTags::State_Action_UseItem, TerPlayerTags::State_Action_Rest,
			TerPlayerTags::State_Action_Ride, TerPlayerTags::State_Action_Portal
		};
		for (const FGameplayTag Tag : Actions) { Tags.AddTag(Tag); }
		return Tags;
	}
}

AActor* UStalkerHookAbility::GetTarget() const
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	return AI && IsValid(AI->TargetActor) ? AI->TargetActor.Get() : nullptr;
}

void UStalkerHookAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	if (EventData.EventTag == BossGameplayTags::Event_Hook_Fire)
	{
		FireHooks();
		return;
	}
	Super::HandleBossEvent(EventData);
}

void UStalkerHookAbility::FireHooks()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	UWorld* World = GetWorld();
	if (!Boss || !World || !HookClass || !Hooks.IsEmpty()) { return; }
	USkeletalMeshComponent* Mesh = Boss->GetMesh();
	const AActor* Target = GetTarget();
	FVector Aim = Boss->GetActorLocation() + Boss->GetActorForwardVector() * 1500.0f;
	FVector Side = Boss->GetActorRightVector();
	float SideSign = FMath::RandBool() ? 1.0f : -1.0f;
	if (Target)
	{
		const FVector TargetVelocity = Target->GetVelocity();
		Aim = Target->GetActorLocation() + TargetVelocity * AimLeadTime;
		if (const ACharacter* TargetCharacter = Cast<ACharacter>(Target))
		{
			Aim.Z -= TargetCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		}
		Aim.Z += AimHeight;
		Side = FVector::CrossProduct(FVector::UpVector, (Aim - Boss->GetActorLocation()).GetSafeNormal2D());
		const float Lateral = FVector::DotProduct(TargetVelocity, Side);
		if (FMath::Abs(Lateral) > 50.0f) { SideSign = FMath::Sign(Lateral); }
	}
	for (int32 Index = 0; Index < HookSockets.Num(); ++Index)
	{
		const FName Socket = HookSockets[Index];
		if (!Mesh->DoesSocketExist(Socket)) { continue; }
		const FVector PortOffset = HookSocketOffsets.IsValidIndex(Index) ? HookSocketOffsets[Index] : FVector::ZeroVector;
		const FVector Port = Mesh->GetSocketTransform(Socket).TransformPosition(PortOffset);
		// Hook 0 at the target; the next ones beside it, alternating sides starting with the dodge side.
		const float Offset = Index == 0 ? 0.0f : SideSign * SideAimOffset * ((Index + 1) / 2) * (Index % 2 == 1 ? 1.0f : -1.0f);
		const FVector Direction = (Aim + Side * Offset - Port).GetSafeNormal();
		FActorSpawnParameters Spawn;
		Spawn.Owner = Boss;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AStalkerHookActor* Hook = World->SpawnActor<AStalkerHookActor>(HookClass, Port, Direction.Rotation(), Spawn);
		if (!Hook) { continue; }
		Hook->OnContact.BindUObject(this, &ThisClass::HandleHookContact);
		Hook->OnSpent.BindUObject(this, &ThisClass::HandleHookSpent);
		Hook->Launch(Mesh, Socket, PortOffset, Direction, HookSpeed, HookMaxRange);
		Hooks.Add(Hook);
	}
	UE_LOG(LogTemp, Log, TEXT("StalkerHook: fired %d hooks at %s"), Hooks.Num(), *GetNameSafe(Target));
	if (Hooks.IsEmpty()) { JumpToSection(RetractSection); }
}

bool UStalkerHookAbility::HandleHookContact(AStalkerHookActor* Hook, AActor* Actor, const FHitResult& Hit)
{
	ATerCharacter* Player = Cast<ATerCharacter>(Actor);
	if (!Player || HookResult != EStalkerHookResult::None) { return false; }
	UAbilitySystemComponent* PlayerASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player);
	if (!PlayerASC) { return false; }
	// Dodging through the hook: it flies on.
	if (PlayerASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_DodgeInvulnerable)
		|| PlayerASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)
		|| PlayerASC->HasMatchingGameplayTag(TerPlayerTags::State_Grabbed)) { return false; }

	if (PlayerASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_PerfectGuard))
	{
		// Parried: the player's perfect-guard reaction plays through the normal hit path, the hook bounces off.
		HookResult = EStalkerHookResult::Deflected;
		const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
		const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
		FTerCombatHitDispatchParams Params;
		Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
		Params.Target = Player;
		Params.SourceObject = this;
		Params.HitResult = Hit;
		Params.HitId = TEXT("StalkerHook");
		Params.AttackDirection = (Hit.TraceEnd - Hit.TraceStart).GetSafeNormal();
		Params.bCanBeGuarded = true;
		Params.bPerfectGuardOnly = true;
		Params.bUseAttackDirectionForGuard = true;
		Params.FixedDamage = Pattern ? Pattern->Damage : 0.0f;
		Params.AttackVFXActor = GetAvatarActorFromActorInfo();
		if (Params.SourceAbilitySystem) { FTerCombatHitDispatcher::Dispatch(Params); }
		Hook->Deflect();
		RetractHooks(Hook);
		JumpToSection(DeflectSection);
		return true;
	}

	// Hooked (a normal guard does not stop it).
	HookResult = EStalkerHookResult::Hooked;
	USkeletalMeshComponent* Body = Player->GetMesh();
	const bool bHasBone = Body && Body->DoesSocketExist(LatchBone);
	Hook->Latch(bHasBone ? static_cast<USceneComponent*>(Body) : Player->GetRootComponent(), bHasBone ? LatchBone : NAME_None);
	LatchedHook = Hook;
	RetractHooks(Hook);
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(Player))
	{
		Sound->PlayAtLocation(BossGameplayTags::Sound_Stalker_Hook_Hit, Hit.ImpactPoint, GetAvatarActorFromActorInfo());
	}
	JumpToSection(ReelSection);
	StartPull(Player);
	return true;
}

void UStalkerHookAbility::HandleHookSpent(AStalkerHookActor* Hook)
{
	if (HookResult != EStalkerHookResult::None) { return; }
	for (const AStalkerHookActor* Other : Hooks)
	{
		if (IsValid(Other) && Other->IsFlying()) { return; }
	}
	HookResult = EStalkerHookResult::Missed;
	JumpToSection(RetractSection);
}

void UStalkerHookAbility::RetractHooks(const AStalkerHookActor* Except)
{
	for (AStalkerHookActor* Hook : Hooks)
	{
		if (IsValid(Hook) && Hook != Except) { Hook->Retract(); }
	}
}

void UStalkerHookAbility::ClearHooks()
{
	RetractHooks(nullptr);
	Hooks.Reset();
	LatchedHook.Reset();
}

// ---- Pull --------------------------------------------------------------------------------------------------------

void UStalkerHookAbility::StartPull(ATerCharacter* Player)
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	UAbilitySystemComponent* PlayerASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player);
	if (!Boss || !Player || !PlayerASC) { return; }
	PulledPlayer = Player;
	bPulling = true;
	PullStartTime = GetWorld()->GetTimeSeconds();
	LastPullTime = PullStartTime;
	PullGauge = 0.0f;
	// The drag lasts at least the QTE window plus a beat, so a close hook still gives the player the full mash.
	const float Distance = FVector::Dist2D(Player->GetActorLocation(), GetPullTarget());
	const float MinDuration = PullQTETime + 0.3f;
	PullSpeedThisTime = FMath::Min(PullSpeed, FMath::Max(Distance - ArriveDistance, 1.0f) / MinDuration);
	// The chain winch runs for the whole drag, however long it lasts (user 2026-12-07).
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(Player))
	{
		ReelSound = Sound->SpawnAttachedFadeIn(BossGameplayTags::Sound_Stalker_Hook_Reel, Boss->GetMesh(), 0.06f,
			HookSockets.IsEmpty() ? NAME_None : HookSockets[0]);
	}

	PlayerASC->BlockAbilitiesWithTags(StalkerHookPrivate::MakeBlockedActions());
	FGameplayTagContainer Blocked = StalkerHookPrivate::MakeBlockedActions();
	PlayerASC->CancelAbilities(&Blocked);
	PlayerASC->AddLooseGameplayTag(TerPlayerTags::State_Grabbed);
	Player->ConsumeMovementInputVector();
	Player->GetCharacterMovement()->StopMovementImmediately();
	Player->GetCharacterMovement()->DisableMovement();
	APlayerController* PC = Cast<APlayerController>(Player->GetController());
	if (PC) { PC->SetIgnoreMoveInput(true); }
	bPullLocked = true;
	if (DraggedMontage) { Player->PlayAnimMontage(DraggedMontage); }

	if (PC && PC->IsLocalController())
	{
		PullInput = NewObject<UInputComponent>(PC, TEXT("HookPullMashInput"));
		PullInput->Priority = 1000;
		PullInput->RegisterComponent();
		PullInput->BindKey(EKeys::E, IE_Pressed, this, &ThisClass::OnPullMashPressed).bConsumeInput = true;
		PC->PushInputComponent(PullInput);
		PullController = PC;
		PullSessionId = FGuid::NewGuid();
		bPullQTEOpen = true;
		PublishPullGauge(true, true);
	}
	// Every frame (a fixed-rate timer stepped unevenly against the frame rate and read as stutter).
	PullTick = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::TickPull);
}

FVector UStalkerHookAbility::GetPullTarget() const
{
	// The claw's point on the boss's centre line: the player comes in straight in front of the face.
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss) { return FVector::ZeroVector; }
	const FVector Origin = Boss->GetActorLocation();
	const FVector Forward = Boss->GetActorForwardVector().GetSafeNormal2D();
	const FVector Claw = Boss->GetMesh()->GetSocketLocation(GrabSocket);
	return Origin + Forward * FVector::DotProduct(Claw - Origin, Forward);
}

void UStalkerHookAbility::TickPull()
{
	ATerCharacter* Player = PulledPlayer.Get();
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const UAbilitySystemComponent* PlayerASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player);
	if (!bPulling || !Player || !Boss || !PlayerASC || PlayerASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
	{
		BreakFree();
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const float Elapsed = Now - PullStartTime;
	const float DeltaTime = FMath::Max(0.0f, float(Now - LastPullTime));
	LastPullTime = Now;
	if (bPullQTEOpen)
	{
		if (Elapsed >= PullQTETime)
		{
			// Too slow: the gauge goes away and the drag ends in the claw.
			bPullQTEOpen = false;
			PublishPullGauge(false);
		}
		else
		{
			PublishPullGauge(true);
		}
	}

	const FVector Location = Player->GetActorLocation();
	FVector ToClaw = GetPullTarget() - Location;
	ToClaw.Z = 0.0f;
	if (ToClaw.Size() <= ArriveDistance || Elapsed >= MaxPullTime)
	{
		// Dragged all the way: the claw takes over (the grab's mash QTE follows).
		EndPull();
		HookResult = EStalkerHookResult::Dragged;
		if (AStalkerHookActor* Hook = LatchedHook.Get()) { Hook->Retract(); }
		if (!CapturePlayer(Player)) { JumpToSection(SnapSection); }
		return;
	}
	// Smooth haul: eases in after the bite, then a steady speed.
	const float Ramp = PullRampTime > 0.0f ? FMath::SmoothStep(0.0f, 1.0f, Elapsed / PullRampTime) : 1.0f;
	const float Step = FMath::Min(PullSpeedThisTime * Ramp * DeltaTime, ToClaw.Size() - ArriveDistance * 0.5f);
	FVector Next = Location + ToClaw.GetSafeNormal() * FMath::Max(0.0f, Step);
	// Keep the feet on the ground.
	FHitResult Floor;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(StalkerHookPull), false, Player);
	Params.AddIgnoredActor(Boss);
	// The hook rides on the chest: a floor trace through it would lift the player.
	for (const AStalkerHookActor* Hook : Hooks) { Params.AddIgnoredActor(Hook); }
	const float HalfHeight = Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (GetWorld()->LineTraceSingleByChannel(Floor, Next + FVector(0, 0, HalfHeight), Next - FVector(0, 0, HalfHeight + 300.0f),
		ECC_Visibility, Params))
	{
		Next.Z = Floor.ImpactPoint.Z + HalfHeight + 2.0f;
	}
	const FRotator Facing(0.0f, ToClaw.Rotation().Yaw, 0.0f);
	Player->SetActorLocationAndRotation(Next, Facing, true);
	PullTick = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::TickPull);
}

void UStalkerHookAbility::OnPullMashPressed()
{
	if (!bPulling || !bPullQTEOpen) { return; }
	PullGauge = FMath::Min(1.0f, PullGauge + 1.0f / FMath::Max(1, PullPressesToBreak));
	PublishPullGauge(true, false, true);
	if (PullGauge >= 1.0f)
	{
		BreakFree();
	}
}

void UStalkerHookAbility::BreakFree()
{
	if (!bPulling) { return; }
	EndPull();
	HookResult = EStalkerHookResult::BrokeFree;
	if (AStalkerHookActor* Hook = LatchedHook.Get()) { Hook->Snap(); }
	LatchedHook.Reset();
	JumpToSection(SnapSection);
}

void UStalkerHookAbility::EndPull()
{
	if (!bPulling) { return; }
	bPulling = false;
	if (UAudioComponent* Reel = ReelSound.Get()) { Reel->FadeOut(0.12f, 0.0f); }
	ReelSound.Reset();
	if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(PullTick); }
	if (bPullQTEOpen || PullSessionId.IsValid()) { PublishPullGauge(false); }
	bPullQTEOpen = false;
	if (PullInput)
	{
		if (APlayerController* PC = PullController.Get()) { PC->PopInputComponent(PullInput); }
		PullInput->DestroyComponent();
		PullInput = nullptr;
	}
	PullSessionId.Invalidate();
	PullController.Reset();
	ATerCharacter* Player = PulledPlayer.Get();
	if (Player && bPullLocked)
	{
		if (UAbilitySystemComponent* PlayerASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player))
		{
			PlayerASC->UnBlockAbilitiesWithTags(StalkerHookPrivate::MakeBlockedActions());
			PlayerASC->RemoveLooseGameplayTag(TerPlayerTags::State_Grabbed);
		}
		if (AController* Controller = Player->GetController()) { Controller->SetIgnoreMoveInput(false); }
		if (Player->GetCharacterMovement()->MovementMode == MOVE_None)
		{
			Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		}
		if (DraggedMontage) { Player->StopAnimMontage(DraggedMontage); }
	}
	bPullLocked = false;
	PulledPlayer.Reset();
}

void UStalkerHookAbility::PublishPullGauge(bool bVisible, bool bStarted, bool bPulse) const
{
	APlayerController* PlayerController = PullController.Get();
	if (!PlayerController || !PullSessionId.IsValid() || !UGameplayMessageSubsystem::HasInstance(this)) { return; }
	FTerGrabMashGaugeMessage Message;
	Message.PlayerController = PlayerController;
	Message.SessionId = PullSessionId;
	Message.Gauge = PullGauge;
	Message.TimeLeft = FMath::Max(0.0f, PullQTETime - float(GetWorld()->GetTimeSeconds() - PullStartTime));
	if (bVisible)
	{
		Message.Boss = Cast<ACharacter>(GetAvatarActorFromActorInfo());
		Message.Captive = PulledPlayer.Get();
	}
	Message.bVisible = bVisible;
	Message.bStarted = bStarted;
	Message.bPulse = bPulse;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerQTETags::UI_GrabMashGauge, Message);
}

void UStalkerHookAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	EndPull();
	if (AStalkerHookActor* Hook = LatchedHook.Get(); Hook && HookResult == EStalkerHookResult::Hooked) { Hook->Snap(); }
	ClearHooks();
	HookResult = EStalkerHookResult::None;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
