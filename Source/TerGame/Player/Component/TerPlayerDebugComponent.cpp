#include "Player/Component/TerPlayerDebugComponent.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/Combat/PlayerAttack/TerPlayerAttackComponent.h"
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Combat/Combo/TerChargeComboComponent.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Data/TerCharacterMovementProfile.h"
#include "Player/TerPlayerActionStateMessage.h"
#include "Player/TerPlayerTags.h"

#if !UE_BUILD_SHIPPING
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Components/SkeletalMeshComponent.h"
#include "Combat/TerCombatDefenseMessage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Animation/AnimMontage.h"
#include "Character/BodyPart/TerWingActor.h"
#include "Character/BodyPart/TerWingMotionData.h"
#include "Character/BodyPart/TerWingMurielAnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Physics/TerPhysics.h"
#include "Player/Component/TerLockOnComponent.h"
#include "Player/TerPlayerState.h"
#include "Skill/TerSkillComponent.h"
#include "TerLogChannels.h"
#include "Engine/TargetPoint.h"
#include "Kismet/GameplayStatics.h"
#include "VFX/TerAfterimagePreset.h"
#include "VFX/TerPlayerAfterimageComponent.h"
#endif

UTerPlayerDebugComponent::UTerPlayerDebugComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// 에디터(PIE)에서만 생성됩니다. 쿠킹에서 제외되므로 사용처는 컴포넌트가 없는 경우를 기본 동작으로 처리합니다.
	bIsEditorOnly = true;
}

bool UTerPlayerDebugComponent::IsMenuAccessBypassed(const APawn* Pawn)
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UTerPlayerDebugComponent* Debug = Pawn ? Pawn->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr;
	return Debug && Debug->bBypassMenuAccess;
#endif
}

bool UTerPlayerDebugComponent::AreTutorialsDisabled(const APawn* Pawn)
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UTerPlayerDebugComponent* Debug = Pawn ? Pawn->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr;
	return Debug && Debug->bDisableTutorials;
#endif
}

void UTerPlayerDebugComponent::BeginPlay()
{
	Super::BeginPlay();

#if !UE_BUILD_SHIPPING
	if (const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner()))
	{
		if (UTerPlayerAttackComponent* Trace = Character->GetAttackTraceComponent())
		{
			Trace->DebugSettings.bShowTrace = bShowAttackTrace;
		}
	}
	if (bLearnAllSkillsOnStart && GetOwner()->HasAuthority() && GetWorld())
	{
		bLearnAllSkillsPending = true;
		LearnAllSkillsDeadline = GetWorld()->GetTimeSeconds() + 10.0;
	}
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		ActionStateListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerPlayerTags::Message_Player_ActionStateChanged, this, &ThisClass::OnActionStateChanged);
	}
#endif
}

void UTerPlayerDebugComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(DebugHitTimer);
		GetWorld()->GetTimerManager().ClearTimer(RootMotionDebugTimer);
	}
	if (AActor* Source = DebugHitSource.Get())
	{
		Source->Destroy();
	}
	ActionStateListener.Unregister();
#if !UE_BUILD_SHIPPING
	if (bSlowMotionEnabled)
	{
		UGameplayStatics::SetGlobalTimeDilation(this, 1.0f);
	}
	if (const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner()))
	{
		if (UTerPlayerAfterimageComponent* Afterimages = Character->GetAfterimageComponent())
		{
			Afterimages->UpdateBackgroundWindow(this, nullptr);
		}
	}
#endif
	Super::EndPlay(EndPlayReason);
}

void UTerPlayerDebugComponent::RecordEvent(const FString& Event)
{
#if !UE_BUILD_SHIPPING
	const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	if (DebugMode == ETerPlayerDebugMode::Off || !Character || !Character->IsLocallyControlled() || !GetWorld())
	{
		return;
	}
	constexpr int32 MaxEvents = 20;
	if (RecentEvents.Num() == MaxEvents)
	{
		RecentEvents.RemoveAt(0);
	}
	RecentEvents.Add(FString::Printf(TEXT("[%.2f] %s"), GetWorld()->GetTimeSeconds(), *Event));
#endif
}

void UTerPlayerDebugComponent::RecordInput(FGameplayTag InputTag, const FString& Result)
{
#if !UE_BUILD_SHIPPING
	if (DebugMode != ETerPlayerDebugMode::Off)
	{
		LastInputTag = InputTag;
		LastInputResult = Result;
		RecordEvent(FString::Printf(TEXT("Input %s: %s"), *InputTag.ToString(), *Result));
	}
#endif
}

void UTerPlayerDebugComponent::RecordAttackAimAssistTarget(AActor* Target, const FString& SearchResult)
{
#if !UE_BUILD_SHIPPING
	const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	if (DebugMode != ETerPlayerDebugMode::Targeting || !Character || !Character->IsLocallyControlled() || !GetWorld())
	{
		return;
	}
	LastAimAssistSelection = GetNameSafe(Target);
	LastAimAssistSearchResult = SearchResult;
	++AimAssistAttackCount;
	LastAimAssistSelectionTime = GetWorld()->GetTimeSeconds();
	if (IsValid(Target))
	{
		LastAimAssistTarget = Target;
		LastAimAssistTargetName = Target->GetName();
		LastAimAssistTargetLocation = Target->GetActorLocation();
		LastAimAssistOrigin = Character->GetActorLocation();
		LastAimAssistYaw = Character->GetTerCharacterMovement()->GetAttackAimAssistYaw();
	}
#endif
}

void UTerPlayerDebugComponent::DrawTargetingDebug()
{
#if ENABLE_DRAW_DEBUG && !UE_BUILD_SHIPPING
	ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	const UTerCharacterMovementComponent* Movement = Character->GetTerCharacterMovement();
	const UTerCharacterMovementProfile* Data = Movement->GetLocomotionData();
	const UTerLockOnComponent* LockOn = Character->FindComponentByClass<UTerLockOnComponent>();
	AActor* LockOnTarget = LockOn ? LockOn->GetLockOnTarget() : nullptr;
	AActor* AimTarget = Movement->GetAttackAimAssistTarget();
	const FVector Origin = Character->GetActorLocation();
	FVector Location;
	if (IsValid(LockOnTarget))
	{
		LastLockOnTarget = LockOnTarget;
		LastLockOnTargetName = LockOnTarget->GetName();
		LastLockOnTargetLocation = LockOnTarget->GetActorLocation();
		if (LockOn->GetLockOnTargetLocation(Location))
		{
			LastLockOnTargetLocation = Location;
		}
		DrawDebugSphere(GetWorld(), LastLockOnTargetLocation, 45.0f, 16, FColor::Cyan);
		DrawDebugLine(GetWorld(), Origin, LastLockOnTargetLocation, FColor::Cyan);
	}
	if (IsValid(AimTarget))
	{
		Location = AimTarget->GetActorLocation();
		DrawDebugSphere(GetWorld(), Location, 35.0f, 16, FColor::Green);
		DrawDebugLine(GetWorld(), Origin, Location, FColor::Green);
	}
	if (!LastLockOnTargetName.IsEmpty() && !LockOnTarget)
	{
		if (AActor* Target = LastLockOnTarget.Get())
		{
			LastLockOnTargetLocation = Target->GetActorLocation();
		}
		DrawDebugSphere(GetWorld(), LastLockOnTargetLocation, 45.0f, 16, FColor::Cyan);
		DrawDebugString(GetWorld(), LastLockOnTargetLocation + FVector(0.0, 0.0, 55.0),
			TEXT("Last lock-on: ") + LastLockOnTargetName, nullptr, FColor::Cyan, 0.0f, true);
	}
	if (!LastAimAssistTargetName.IsEmpty())
	{
		if (AActor* Target = LastAimAssistTarget.Get())
		{
			LastAimAssistTargetLocation = Target->GetActorLocation();
		}
		DrawDebugSphere(GetWorld(), LastAimAssistTargetLocation, 25.0f, 16, FColor::Yellow);
		DrawDebugString(GetWorld(), LastAimAssistTargetLocation + FVector(0.0, 0.0, 35.0),
			TEXT("Last aim assist: ") + LastAimAssistTargetName, nullptr, FColor::Yellow, 0.0f, true);
		const FVector End = LastAimAssistOrigin + FRotator(0.0, LastAimAssistYaw, 0.0).Vector() * 200.0f;
		DrawDebugDirectionalArrow(GetWorld(), LastAimAssistOrigin, End, 20.0f, FColor::Yellow);
	}
	const bool bLastLockOnEligible = LockOn && LockOn->TryGetFramingTargetLocation(LastLockOnTarget.Get(), Location);
	const bool bLastAimEligible = LockOn && LockOn->TryGetFramingTargetLocation(LastAimAssistTarget.Get(), Location);
	FString Text = FString::Printf(TEXT("Targeting Debug\nLock-on [cyan]: %s\nAim assist [green]: %s (%.3fs left)\nAim assist enabled: %s\n"),
		*GetNameSafe(LockOnTarget), *GetNameSafe(AimTarget), Movement->GetAttackAimAssistTimeRemaining(),
		Data->bEnableAttackAimAssist ? TEXT("Yes") : TEXT("No"));
	Text += FString::Printf(TEXT("Last lock-on: %s | Valid: %s Targetable: %s\nLast aim assist [yellow]: %s | Valid: %s Targetable: %s\n"),
		LastLockOnTargetName.IsEmpty() ? TEXT("None") : *LastLockOnTargetName,
		*LexToString(LastLockOnTarget.IsValid()), *LexToString(bLastLockOnEligible),
		LastAimAssistTargetName.IsEmpty() ? TEXT("None") : *LastAimAssistTargetName,
		*LexToString(LastAimAssistTarget.IsValid()), *LexToString(bLastAimEligible));
	if (LastAimAssistSelectionTime >= 0.0f)
	{
		Text += FString::Printf(TEXT("Attack #%d selection: %s (%.2fs ago)\n%s\n"),
			AimAssistAttackCount, *LastAimAssistSelection, GetWorld()->GetTimeSeconds() - LastAimAssistSelectionTime,
			*LastAimAssistSearchResult);
	}
	if (!LastAimAssistTargetName.IsEmpty())
	{
		Text += FString::Printf(TEXT("Last aim target center distance: %.0f cm\n"), FVector::Dist2D(Origin, LastAimAssistTargetLocation));
	}
	if (!LastLockOnTargetName.IsEmpty())
	{
		Text += FString::Printf(TEXT("Last lock-on center distance: %.0f cm\n"), FVector::Dist2D(Origin, LastLockOnTargetLocation));
	}
	DrawDebugString(GetWorld(), TextOffset, Text, Character, FColor::White, 0.0f, true);
#endif
}

void UTerPlayerDebugComponent::DrawWingDebug()
{
#if ENABLE_DRAW_DEBUG && !UE_BUILD_SHIPPING
	AActor* Character = GetOwner();
	TArray<AActor*> Attached;
	Character->GetAttachedActors(Attached, true, true);
	const ATerWingActor* Wing = nullptr;
	for (const AActor* Actor : Attached)
	{
		if (const ATerWingActor* Candidate = Cast<ATerWingActor>(Actor))
		{
			Wing = Candidate;
			break;
		}
	}
	auto Name = [](auto Value) { return StaticEnum<decltype(Value)>()->GetNameStringByValue(static_cast<int64>(Value)); };
	auto YesNo = [](const bool bValue) { return bValue ? TEXT("Y") : TEXT("N"); };

	FString Text = TEXT("Wing Debug");
	const UTerWingAnimInstance* Anim = Wing && Wing->GetWingMesh()
		? Cast<UTerWingAnimInstance>(Wing->GetWingMesh()->GetAnimInstance()) : nullptr;
	if (!Wing)
	{
		Text += TEXT("\nNo wing actor");
	}
	else
	{
		Text += FString::Printf(TEXT("  %s / %s"), *Wing->GetName(), Anim ? *Anim->GetClass()->GetName() : TEXT("No AnimInstance"));
	}
	const UTerWingMurielAnimInstance* Muriel = Cast<UTerWingMurielAnimInstance>(Anim);
	if (Muriel)
	{
		Text += FString::Printf(TEXT("\nActor  Pose: %s (%s)  Body: %s (%s)  Charge: %s"),
			*Name(Wing->PoseState), Wing->bHasPoseRequest ? TEXT("request") : TEXT("auto"),
			*Name(Wing->BodyState), Wing->bHasBodyRequest ? TEXT("request") : TEXT("auto"), *Name(Wing->ChargePhase));
		Text += FString::Printf(TEXT("\nRule   [%d] %s%s%s%s%s"), Wing->ActiveRule,
			Wing->ActiveRuleLabel.IsEmpty() ? TEXT("(none)") : *Wing->ActiveRuleLabel,
			Wing->bCloseImmediately ? TEXT("  CloseNow") : TEXT(""), Wing->bFastOpen ? TEXT("  FastOpen") : TEXT(""),
			Wing->bBodyClipsBlocked ? TEXT("  BlockBody") : TEXT(""), Wing->bFireOnOpen ? TEXT("  Fire") : TEXT(""));
		Text += FString::Printf(TEXT("\nInput  Charge: %s (complete %s)  Dash: %s (start %s)"),
			YesNo(Wing->bCharging), YesNo(Wing->bChargeComplete), YesNo(Wing->bDashing), YesNo(Wing->bDashStarted));
		Text += FString::Printf(TEXT("\nAnim   Base: %s  Open: %.2f  Sprint: %.2f  Hold: %.2f  Data: %s"),
			*Name(Muriel->BaseState), Muriel->MurielOpenness, Muriel->SprintWeight, Muriel->HoldTimeRemaining,
			*GetNameSafe(&Muriel->GetMotionData()));
	}
	else if (Anim)
	{
		Text += TEXT("\nActor state control: Muriel wing only");
	}
	if (Anim)
	{
		Text += FString::Printf(TEXT("\nClip   %s  t %.2f  Weight %.2f  Fade %.2f"),
			*Name(Anim->BodyState), Anim->BodyTime, Anim->BodyWeight, Anim->BodyFade);
	}
	if (Muriel)
	{
		Text += FString::Printf(TEXT("\nWeapon %.2f  VFX %d active  Trails: %s"),
			Muriel->WeaponVisibility, Muriel->ActiveFxCount, Muriel->bTrailsActive ? TEXT("On") : TEXT("Off"));
	}
	DrawDebugString(GetWorld(), TextOffset, Text, Character, FColor::White, 0.0f, true);
#endif
}

void UTerPlayerDebugComponent::DrawCapsuleDebug()
{
#if ENABLE_DRAW_DEBUG && !UE_BUILD_SHIPPING
	ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	const UTerCharacterMovementComponent* Movement = Character->GetTerCharacterMovement();
	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const UAnimInstance* AnimInstance = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	const UAnimMontage* Montage = AnimInstance ? AnimInstance->GetCurrentActiveMontage() : nullptr;
	const FTerMovementCollisionDebug& Collision = Movement->GetCollisionDebug();
	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FVector Location = Capsule->GetComponentLocation();
	const UPrimitiveComponent* Base = Cast<UPrimitiveComponent>(Character->GetMovementBaseObject());
	const AActor* BaseActor = Base ? Base->GetOwner() : nullptr;
	const bool bRecentStop = Collision.StopTime >= 0.0 && Now - Collision.StopTime < 0.05;
	const uint8 Mode = static_cast<uint8>(Movement->MovementMode.GetValue());
	const auto ModeColor = [](const uint8 InMode)
	{
		return InMode == MOVE_Walking ? FColor::Green : InMode == MOVE_Falling ? FColor::Yellow
			: InMode == MOVE_Flying ? FColor::Cyan : FColor::White;
	};
	const auto ModeName = [](const uint8 InMode)
	{
		return InMode == MOVE_Walking ? TEXT("Walking") : InMode == MOVE_Falling ? TEXT("Falling")
			: InMode == MOVE_Flying ? TEXT("Flying") : InMode == MOVE_None ? TEXT("None") : TEXT("Other");
	};

	// Sample every frame of the current montage; a different montage starts a new trail.
	FString Section = TEXT("None");
	float Position = 0.0f;
	if (Montage)
	{
		Section = AnimInstance->Montage_GetCurrentSection(Montage).ToString();
		Position = AnimInstance->Montage_GetPosition(Montage);
		if (Montage != CapsuleTrailMontage.Get())
		{
			CapsuleTrail.Reset();
			CapsuleTrailEvents.Reset();
			CapsuleTrailMontage = Montage;
		}
		constexpr int32 MaxTrailSamples = 600;
		const FCapsuleTrailSample* Previous = CapsuleTrail.IsEmpty() ? nullptr : &CapsuleTrail.Last();
		if (!Previous || Previous->MovementMode != Mode)
		{
			CapsuleTrailEvents += FString::Printf(TEXT("[%.2f %s] %s  Z=%.0f\n"), Position, *Section,
				ModeName(Mode), Location.Z);
		}
		if (bRecentStop && (!Previous || !Previous->bAirborneStop))
		{
			CapsuleTrailEvents += FString::Printf(TEXT("[%.2f] Enemy stop: %s gap=%.0f\n"), Position,
				*GetNameSafe(Collision.StopPawn.Get()), Collision.StopGap);
		}
		if (Cast<APawn>(BaseActor) && (!Previous || Previous->MovementMode != MOVE_Walking))
		{
			CapsuleTrailEvents += FString::Printf(TEXT("[%.2f] Standing on pawn: %s\n"), Position, *GetNameSafe(BaseActor));
		}
		if (CapsuleTrail.Num() < MaxTrailSamples)
		{
			FCapsuleTrailSample& Sample = CapsuleTrail.AddDefaulted_GetRef();
			Sample.Location = Location;
			Sample.MovementMode = Mode;
			Sample.bRootMotion = Movement->HasAnimRootMotion();
			Sample.bAirborneStop = bRecentStop;
		}
	}

	// Trail of the latest montage: line colored by movement mode, capsules every few samples and at enemy stops.
	for (int32 Index = 0; Index < CapsuleTrail.Num(); ++Index)
	{
		const FCapsuleTrailSample& Sample = CapsuleTrail[Index];
		const FColor Color = Sample.bAirborneStop ? FColor::Magenta : ModeColor(Sample.MovementMode);
		if (Index > 0)
		{
			DrawDebugLine(World, CapsuleTrail[Index - 1].Location, Sample.Location, Color, false, -1.0f, 0, 2.0f);
		}
		if (Sample.bAirborneStop || Index % 6 == 0)
		{
			DrawDebugCapsule(World, Sample.Location, HalfHeight, Radius, FQuat::Identity, Color);
		}
	}
	DrawDebugCapsule(World, Location, HalfHeight, Radius, Capsule->GetComponentQuat(), ModeColor(Mode),
		false, -1.0f, 0, 2.0f);

	// Nearby pawns: green capsules use the Enemy object type (airborne stop applies), red ones do not.
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Location, FQuat::Identity,
		FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects), FCollisionShape::MakeSphere(800.0f),
		FCollisionQueryParams(SCENE_QUERY_STAT(TerCapsuleDebug), false, Character));
	TArray<const APawn*, TInlineAllocator<8>> Pawns;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		const APawn* Pawn = Cast<APawn>(Overlap.GetActor());
		const UPrimitiveComponent* Root = Pawn ? Cast<UPrimitiveComponent>(Pawn->GetRootComponent()) : nullptr;
		if (!Root || Pawns.Contains(Pawn))
		{
			continue;
		}
		Pawns.Add(Pawn);
		float PawnRadius, PawnHalfHeight;
		Pawn->GetSimpleCollisionCylinder(PawnRadius, PawnHalfHeight);
		const bool bEnemyType = Root->GetCollisionObjectType() == TerObjectType::Enemy;
		const FColor Color = bEnemyType ? FColor::Green : FColor::Red;
		DrawDebugCapsule(World, Pawn->GetActorLocation(), PawnHalfHeight, PawnRadius, FQuat::Identity, Color);
		DrawDebugString(World, Pawn->GetActorLocation() + FVector(0.0, 0.0, PawnHalfHeight + 20.0),
			FString::Printf(TEXT("%s\n%s r=%.0f gap=%.0f"), *Pawn->GetName(), bEnemyType ? TEXT("Enemy") : TEXT("NOT Enemy type"),
				PawnRadius, FVector::Dist2D(Location, Pawn->GetActorLocation()) - PawnRadius - Radius),
			nullptr, Color, 0.0f, true);
	}

	const FFindFloorResult& Floor = Movement->CurrentFloor;
	FString Text = TEXT("Capsule Debug  trail: green=Walking yellow=Falling cyan=Flying magenta=enemy stop\n");
	Text += FString::Printf(TEXT("Mode: %s  Vel2D: %.0f  VelZ: %.0f  Z: %.0f\nRoot motion: %s  Montage: %s  Section: %s  Pos: %.2f\n"),
		ModeName(Mode), Movement->Velocity.Size2D(), Movement->Velocity.Z, Location.Z,
		Movement->HasAnimRootMotion() ? TEXT("Yes") : TEXT("No"), *GetNameSafe(Montage), *Section, Position);
	Text += FString::Printf(TEXT("Base: %s%s\nFloor: %s  Walkable: %s  Dist: %.1f\n"),
		*GetNameSafe(BaseActor), Cast<APawn>(BaseActor) ? TEXT("  << STANDING ON PAWN") : TEXT(""),
		*GetNameSafe(Floor.HitResult.GetActor()), *LexToString(Floor.bWalkableFloor), Floor.FloorDist);
	if (Collision.ImpactTime >= 0.0)
	{
		Text += FString::Printf(TEXT("Last impact: %s  normal Z %.2f  (%.2fs ago)\n"),
			*GetNameSafe(Collision.ImpactActor.Get()), Collision.ImpactNormal.Z, Now - Collision.ImpactTime);
	}
	if (Collision.StopTime >= 0.0)
	{
		Text += FString::Printf(TEXT("Last enemy stop: %s  gap %.1f  removed %.0f cm/s  (%.2fs ago)\n"),
			*GetNameSafe(Collision.StopPawn.Get()), Collision.StopGap, Collision.StopRemovedSpeed, Now - Collision.StopTime);
	}
	Text += FString::Printf(TEXT("Trail: %s (%d samples)\n%s"), *GetNameSafe(CapsuleTrailMontage.Get()), CapsuleTrail.Num(),
		*CapsuleTrailEvents);
	DrawDebugString(World, TextOffset, Text, Character, FColor::White, 0.0f, true);
#endif
}

void UTerPlayerDebugComponent::StartRootMotionDebug()
{
#if !UE_BUILD_SHIPPING
	ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	UTerPlayerCombatComponent* Combat = Character ? Character->GetPlayerCombatComponent() : nullptr;
	UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
	UAnimInstance* AnimInstance = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (!GetWorld() || !Character || !Character->IsLocallyControlled() || !Character->HasAuthority() || !Combat || !Movement || !AnimInstance)
	{
		RootMotionDebugStatus = TEXT("Requires a standalone or local server player with an AnimInstance.");
		return;
	}
	const UTerComboComponent* Combo = Character->GetComboComponent();
	if (!Movement->IsMovingOnGround() || Movement->IsDashing() || Movement->GetDashCharges() <= 0 ||
		Combat->IsDead() || Combat->IsReacting() || (Combo && Combo->GetActionState().IsValid()))
	{
		RootMotionDebugStatus = TEXT("Stand idle on the ground with a dash charge. Release guard and attack inputs.");
		return;
	}
	RootMotionDebugInitialMode = AnimInstance->RootMotionMode;
	if (RootMotionDebugInitialMode == ERootMotionMode::IgnoreRootMotion)
	{
		RootMotionDebugStatus = TEXT("Root motion is already ignored. Restart PIE for a clean comparison.");
		return;
	}
	FTerGameplayEffectContext Context;
	Context.AddInstigator(Character, Character);
	FTerCombatHitData Hit;
	Hit.SetHitId(TEXT("ChargeRepeat"));
	Hit.SetReactionStage(TerCombatGameplayTags::Reaction_Light);
	Hit.SetAttackDirection(-Character->GetActorForwardVector());
	FTerDamageResolution Resolution;
	// Exercise the real hit feedback without applying damage to attributes.
	Resolution.HealthDamage = 1.0f;
	RootMotionDebugStatus = FString::Printf(TEXT("Before: %s\n"), *UEnum::GetValueAsString(RootMotionDebugInitialMode.GetValue()));
	Combat->ApplyChargeHitFeedback(Context, Hit, Resolution);
	RootMotionDebugStatus += FString::Printf(TEXT("After ChargeRepeat feedback: %s\n"), *UEnum::GetValueAsString(AnimInstance->RootMotionMode.GetValue()));
	if (AnimInstance->RootMotionMode != ERootMotionMode::IgnoreRootMotion)
	{
		RootMotionDebugStatus += TEXT("ChargePush did not enter IgnoreRootMotion; sequence stopped.");
		return;
	}
	bRootMotionDebugRunning = true;
	GetWorld()->GetTimerManager().SetTimer(RootMotionDebugTimer, this, &ThisClass::DashRootMotionDebug,
		FMath::Max(0.001f, RootMotionDebugDashDelay), false);
#endif
}

void UTerPlayerDebugComponent::DashRootMotionDebug()
{
#if !UE_BUILD_SHIPPING
	ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	UTerPlayerAbilitySystemComponent* AbilitySystem = Character ? Character->GetTerAbilitySystemComponent() : nullptr;
	if (DebugMode != ETerPlayerDebugMode::RootMotion || !Character || !Character->HasAuthority() || !AbilitySystem)
	{
		bRootMotionDebugRunning = false;
		return;
	}
	AbilitySystem->AbilityInputTagPressed(TerPlayerTags::Input_Dash);
	AbilitySystem->AbilityInputTagReleased(TerPlayerTags::Input_Dash);
	const UTerCharacterMovementComponent* Movement = Character->GetTerCharacterMovement();
	const UAnimInstance* AnimInstance = Character->GetMesh()->GetAnimInstance();
	RootMotionDebugStatus += FString::Printf(TEXT("Dash started: %s  Mode: %s\n"), Movement->IsDashing() ? TEXT("Yes") : TEXT("No"),
		AnimInstance ? *UEnum::GetValueAsString(AnimInstance->RootMotionMode.GetValue()) : TEXT("No AnimInstance"));
	GetWorld()->GetTimerManager().SetTimer(RootMotionDebugTimer, this, &ThisClass::FinishRootMotionDebug,
		FMath::Max(0.1f, Movement->GetLocomotionData()->DashDuration) + 0.1f, false);
#endif
}

void UTerPlayerDebugComponent::FinishRootMotionDebug()
{
#if !UE_BUILD_SHIPPING
	bRootMotionDebugRunning = false;
	const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	const UAnimInstance* AnimInstance = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (!AnimInstance)
	{
		RootMotionDebugStatus += TEXT("No AnimInstance at completion.");
		return;
	}
	RootMotionDebugStatus += FString::Printf(TEXT("After dash/push timers: %s\n"), *UEnum::GetValueAsString(AnimInstance->RootMotionMode.GetValue()));
	const UTerCharacterMovementComponent* Movement = Character->GetTerCharacterMovement();
	const UTerPlayerCombatComponent* Combat = Character->GetPlayerCombatComponent();
	const UTerComboComponent* Combo = Character->GetComboComponent();
	if (Movement->IsDashing() || Movement->IsJumpAttacking() || Movement->IsJumpAttackLandingSliding() ||
		(Combat && Combat->IsReacting()) || (Combo && Combo->GetActionState().IsValid()))
	{
		RootMotionDebugStatus += TEXT("Another action/reaction remains active; result is inconclusive.");
		return;
	}
	RootMotionDebugStatus += AnimInstance->RootMotionMode == ERootMotionMode::IgnoreRootMotion
		? TEXT("IgnoreRootMotion remains. Test an attack that normally moves forward.")
		: TEXT("IgnoreRootMotion did not remain in this run.");
#endif
}

void UTerPlayerDebugComponent::ExecuteDebugHit()
{
#if !UE_BUILD_SHIPPING
	const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	if (DebugMode != ETerPlayerDebugMode::Hit || !Character || !Character->IsLocallyControlled())
	{
		GetWorld()->GetTimerManager().ClearTimer(DebugHitTimer);
		RemainingDebugHits = 0;
		return;
	}
	SimulateGuardHit();
	if (--RemainingDebugHits <= 0)
	{
		GetWorld()->GetTimerManager().ClearTimer(DebugHitTimer);
	}
#endif
}

void UTerPlayerDebugComponent::SimulateGuardHit()
{
#if !UE_BUILD_SHIPPING
	ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	UAbilitySystemComponent* AbilitySystem = Character ? Character->GetAbilitySystemComponent() : nullptr;
	if (!Character || !AbilitySystem || !GetWorld() || !Character->HasAuthority())
	{
		DebugHitStatus = TEXT("Debug hit requires standalone or the local server player");
		return;
	}
	if (!DebugHitSource.IsValid())
	{
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.ObjectFlags |= RF_Transient;
		DebugHitSource = GetWorld()->SpawnActor<ATargetPoint>(SpawnParameters);
		if (AActor* Source = DebugHitSource.Get())
		{
			UAbilitySystemComponent* SourceAbilitySystem = NewObject<UAbilitySystemComponent>(Source);
			Source->AddInstanceComponent(SourceAbilitySystem);
			SourceAbilitySystem->RegisterComponent();
			SourceAbilitySystem->InitAbilityActorInfo(Source, Source);
		}
	}
	AActor* Source = DebugHitSource.Get();
	if (!Source)
	{
		DebugHitStatus = TEXT("Debug hit source could not be created");
		return;
	}
	const FVector SourceDirection = Character->GetActorForwardVector().RotateAngleAxis(
		DebugHitDirectionDegrees, FVector::UpVector);
	Source->SetActorLocation(Character->GetActorLocation() + SourceDirection * 100.0f);

	FTerCombatHitDispatchParams Hit;
	Hit.SourceAbilitySystem = Source->FindComponentByClass<UAbilitySystemComponent>();
	Hit.Target = Character;
	Hit.HitId = TEXT("DebugGuardHit");
	Hit.AttackDirection = -SourceDirection;
	Hit.bCanBeGuarded = true;
	Hit.FixedDamage = DebugHitDamage;
	Hit.PoiseDamage = DebugHitPoiseDamage;
	Hit.ReactionStage = DebugHitReactionStage;

	ETerDamageDefenseResult DefenseResult = ETerDamageDefenseResult::None;
	FGameplayMessageListenerHandle Listener;
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		Listener = UGameplayMessageSubsystem::Get(this).RegisterListener<FTerCombatDefenseMessage>(
			TerCombatGameplayTags::Message_Defense,
			[Character, Source, &DefenseResult](FGameplayTag, const FTerCombatDefenseMessage& Message)
			{
				if (Message.Defender == Character && Message.Attacker == Source)
				{
					DefenseResult = Message.DefenseResult;
				}
			});
	}
	const float HealthBefore = AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute());
	const float ArmorBefore = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	const bool bReceived = FTerCombatHitDispatcher::Dispatch(Hit);
	Listener.Unregister();
	DebugHitStatus = FString::Printf(TEXT("%s | HP -%.1f | Armor -%.1f"),
		bReceived ? *UEnum::GetValueAsString(DefenseResult) : TEXT("Hit rejected"),
		HealthBefore - AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute()),
		ArmorBefore - AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()));
#endif
}

void UTerPlayerDebugComponent::OnActionStateChanged(FGameplayTag Channel, const FTerPlayerActionStateMessage& Message)
{
#if !UE_BUILD_SHIPPING
	if (Message.Character != GetOwner())
	{
		return;
	}
	FGameplayTagContainer Opened = Message.Windows;
	Opened.RemoveTags(Message.PreviousWindows);
	FGameplayTagContainer Closed = Message.PreviousWindows;
	Closed.RemoveTags(Message.Windows);
	if (!Opened.IsEmpty())
	{
		RecordEvent(FString::Printf(TEXT("Windows opened: %s"), *Opened.ToStringSimple()));
	}
	if (!Closed.IsEmpty())
	{
		RecordEvent(FString::Printf(TEXT("Windows closed: %s"), *Closed.ToStringSimple()));
	}
#endif
}

void UTerPlayerDebugComponent::TryLearnAllSkillsOnStart()
{
#if !UE_BUILD_SHIPPING
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const ATerPlayerState* PlayerState = Pawn ? Pawn->GetPlayerState<ATerPlayerState>() : nullptr;
	UTerSkillComponent* Skills = PlayerState ? PlayerState->GetSkillComponent() : nullptr;
	int32 LearnedCount = 0;
	bool bSaveRequested = false;
	FString Error;
	// Before the PlayerState, attributes and save runtime are ready nothing is learned; retry until the deadline.
	const bool bAllLearned = Skills && Skills->LearnAllSkills(LearnedCount, bSaveRequested, Error);
	if (bAllLearned || LearnedCount > 0)
	{
		bLearnAllSkillsPending = false;
		if (LearnedCount > 0 || !Error.IsEmpty())
		{
			UE_LOG(LogTer, Log, TEXT("PLAYER DEBUG: Learn All Skill on start: %d newly learned. %s"), LearnedCount, *Error);
		}
	}
	else if (GetWorld()->GetTimeSeconds() >= LearnAllSkillsDeadline)
	{
		bLearnAllSkillsPending = false;
		UE_LOG(LogTer, Warning, TEXT("PLAYER DEBUG: Learn All Skill on start gave up: %s"),
			Skills ? *Error : TEXT("skill component unavailable."));
	}
#endif
}

void UTerPlayerDebugComponent::UpdateAfterimageDebug()
{
#if !UE_BUILD_SHIPPING
	const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	UTerPlayerAfterimageComponent* Afterimages = Character ? Character->GetAfterimageComponent() : nullptr;
	if (!Afterimages)
	{
		return;
	}
	if (!bAfterimageAlwaysOn)
	{
		Afterimages->UpdateBackgroundWindow(this, nullptr);
		return;
	}
	const FTerAfterimageSettings Settings = AfterimagePreset ? AfterimagePreset->Settings : Afterimages->GetDefaultSettings();
	Afterimages->UpdateBackgroundWindow(this, &Settings);
#endif
}

void UTerPlayerDebugComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

#if !UE_BUILD_SHIPPING
	if (bLearnAllSkillsPending)
	{
		TryLearnAllSkillsOnStart();
	}
#endif
#if ENABLE_DRAW_DEBUG && !UE_BUILD_SHIPPING
	ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	if (!Character || !Character->IsLocallyControlled())
	{
		return;
	}
	const APlayerController* SlowMotionController = Cast<APlayerController>(Character->GetController());
	if (SlowMotionController && SlowMotionController->WasInputKeyJustPressed(EKeys::One))
	{
		bSlowMotionEnabled = !bSlowMotionEnabled;
		UGameplayStatics::SetGlobalTimeDilation(this, bSlowMotionEnabled ? SlowMotionTimeDilation : 1.0f);
	}
	UTerPlayerAttackComponent* Trace = Character->GetAttackTraceComponent();
	if (Trace && Trace->DebugSettings.bShowTrace != bShowAttackTrace)
	{
		Trace->DebugSettings.bShowTrace = bShowAttackTrace;
	}
	UpdateAfterimageDebug();
	if (DebugMode != ETerPlayerDebugMode::RootMotion && bRootMotionDebugRunning)
	{
		GetWorld()->GetTimerManager().ClearTimer(RootMotionDebugTimer);
		bRootMotionDebugRunning = false;
		RootMotionDebugStatus += TEXT("Sequence stopped after debug mode changed.");
	}
	if (DebugMode == ETerPlayerDebugMode::Off)
	{
		return;
	}
	if (DebugMode == ETerPlayerDebugMode::Targeting)
	{
		DrawTargetingDebug();
		return;
	}
	if (DebugMode == ETerPlayerDebugMode::Capsule)
	{
		DrawCapsuleDebug();
		return;
	}
	if (DebugMode == ETerPlayerDebugMode::Wing)
	{
		DrawWingDebug();
		return;
	}

	const UTerComboComponent* Combo = Character->GetComboComponent();
	const UTerCharacterMovementComponent* Movement = Character->GetTerCharacterMovement();
	UAbilitySystemComponent* AbilitySystem = Character->GetAbilitySystemComponent();
	FString Text;
	if (DebugMode == ETerPlayerDebugMode::RootMotion)
	{
		const APlayerController* Controller = Cast<APlayerController>(Character->GetController());
		if (Controller && Controller->WasInputKeyJustPressed(RootMotionDebugKey) && !bRootMotionDebugRunning)
		{
			StartRootMotionDebug();
		}
		const UAnimInstance* AnimInstance = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
		Text = FString::Printf(TEXT("Root Motion Debug\n%s: ChargeRepeat feedback -> dash after %.3fs\nCurrent mode: %s\nDash charges: %d  Running: %s\n%s"),
			*RootMotionDebugKey.GetDisplayName().ToString(), RootMotionDebugDashDelay,
			AnimInstance ? *UEnum::GetValueAsString(AnimInstance->RootMotionMode.GetValue()) : TEXT("No AnimInstance"),
			Movement ? Movement->GetDashCharges() : 0, bRootMotionDebugRunning ? TEXT("Yes") : TEXT("No"), *RootMotionDebugStatus);
		DrawDebugString(GetWorld(), TextOffset, Text, Character, FColor::White, 0.0f, true);
		return;
	}
	if (DebugMode == ETerPlayerDebugMode::JumpAttack && Movement)
	{
		const UTerCharacterMovementProfile* Data = Movement->GetLocomotionData();
		float Height;
		const bool bHasGround = Movement->GetJumpAttackHeight(Height);
		Text = TEXT("Jump Attack Debug\n");
		Text += bHasGround ? FString::Printf(TEXT("Current height: %.1f cm\n"), Height)
			: TEXT("Current height: no ground in trace range\n");
		Text += FString::Printf(TEXT("End start height: %.1f cm\n"), Data->JumpAttackEndStartHeight);
		Text += FString::Printf(TEXT("Landing slide: %.1f cm  Duration: %.2fs (0 = auto)\n"),
			Data->JumpAttackLandingSlideDistance, Data->JumpAttackLandingSlideDuration);
		Text += FString::Printf(TEXT("Minimum attack height: %.1f cm\nHeight range: %.1f - %.1f cm -> Distance: %.1f - %.1f cm\n"),
			Data->JumpAttackMinHeight, Data->JumpAttackForwardHeightRange.X, Data->JumpAttackForwardHeightRange.Y,
			Data->JumpAttackForwardDistanceRange.X, Data->JumpAttackForwardDistanceRange.Y);
		Text += FString::Printf(TEXT("State: %s\nStart height: %.1f cm\nForward: %.1f / %.1f cm\nPlanned speed: %.1f cm/s\nForward blocked: %s\n"),
			Movement->IsJumpAttacking() ? (Movement->IsJumpAttackDescending() ? TEXT("Descent") : TEXT("Rise"))
				: (Movement->IsJumpAttackLandingSliding() ? TEXT("Landing slide") : TEXT("Idle")),
			Movement->GetJumpAttackStartHeight(), Movement->GetJumpAttackTravelledDistance(), Movement->GetJumpAttackTargetDistance(),
			Movement->GetJumpAttackForwardSpeed(), Movement->IsJumpAttackForwardBlocked() ? TEXT("Yes") : TEXT("No"));
		DrawDebugString(GetWorld(), TextOffset, Text, Character, FColor::White, 0.0f, true);
		return;
	}
	if (DebugMode == ETerPlayerDebugMode::Hit)
	{
		const APlayerController* DebugController = Cast<APlayerController>(Character->GetController());
		if (DebugController && DebugController->WasInputKeyJustPressed(DebugHitKey)
			&& !GetWorld()->GetTimerManager().IsTimerActive(DebugHitTimer))
		{
			RemainingDebugHits = FMath::Max(1, DebugHitCount);
			DebugHitStatus.Reset();
			GetWorld()->GetTimerManager().SetTimer(DebugHitTimer, this, &ThisClass::ExecuteDebugHit,
				FMath::Max(0.01f, DebugHitInterval), true, FMath::Max(0.0f, DebugHitStartDelay));
		}
		Text = FString::Printf(TEXT("Hit Debug\n%s: guardable hits at %.0f deg (%.1f damage, %.1f poise damage each)\nCount: %d  Delay: %.2fs  Interval: %.2fs  Remaining: %d\n"),
			*DebugHitKey.GetDisplayName().ToString(), DebugHitDirectionDegrees, DebugHitDamage, DebugHitPoiseDamage, DebugHitCount, DebugHitStartDelay,
			DebugHitInterval, RemainingDebugHits);
		if (AbilitySystem)
		{
			Text += FString::Printf(TEXT("HP: %.1f / %.1f\n"),
				AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute()),
				AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetMaxHealthAttribute()));
			Text += FString::Printf(TEXT("Poise: %.1f / %.1f\n"),
				AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetPoiseAttribute()),
				AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetMaxPoiseAttribute()));
		}
		if (const UTerPoiseComponent* Poise = Character->GetPoiseComponent())
		{
			Text += FString::Printf(TEXT("Poise damage multiplier: %.2f\n"),
				Poise->GetEffectiveHyperArmorMultiplier(false));
		}
		if (!DebugHitStatus.IsEmpty())
		{
			Text += DebugHitStatus + TEXT("\n");
		}
		DrawDebugString(GetWorld(), TextOffset, Text, Character, FColor::White, 0.0f, true);
		return;
	}
	if (DebugMode == ETerPlayerDebugMode::Charge)
	{
		const APlayerController* Controller = Cast<APlayerController>(Character->GetController());
		Text += FString::Printf(TEXT("Charge Debug\nMouse hold: LMB=%s  RMB=%s\n"),
			Controller && Controller->IsInputKeyDown(EKeys::LeftMouseButton) ? TEXT("Yes") : TEXT("No"),
			Controller && Controller->IsInputKeyDown(EKeys::RightMouseButton) ? TEXT("Yes") : TEXT("No"));

		bool bWeakHeld = false;
		bool bStrongHeld = false;
		if (AbilitySystem)
		{
			bool bFoundWeak = false;
			bool bFoundStrong = false;
			for (const FGameplayAbilitySpec& Spec : AbilitySystem->GetActivatableAbilities())
			{
				if (!Spec.Ability)
				{
					continue;
				}
				if (!bFoundWeak && Spec.GetDynamicSpecSourceTags().HasTagExact(TerPlayerTags::Input_Katana))
				{
					bWeakHeld = Spec.InputPressed;
					bFoundWeak = true;
				}
				if (!bFoundStrong && Spec.GetDynamicSpecSourceTags().HasTagExact(TerPlayerTags::Input_GreatSword))
				{
					bStrongHeld = Spec.InputPressed;
					bFoundStrong = true;
				}
			}
		}
		Text += FString::Printf(TEXT("Attack hold (GAS): Weak=%s  Strong=%s\n"),
			bWeakHeld ? TEXT("Yes") : TEXT("No"), bStrongHeld ? TEXT("Yes") : TEXT("No"));

		const UTerChargeComboComponent* ChargeCombo = Cast<UTerChargeComboComponent>(Combo);
		if (ChargeCombo)
		{
			TArray<FString> CachedInputs;
			for (const ETerAttackInput Input : ChargeCombo->GetCachedAttackInputs())
			{
				CachedInputs.Add(Input == ETerAttackInput::Weak ? TEXT("Weak") : TEXT("Strong"));
			}
			Text += FString::Printf(TEXT("Weak combo: [%s]\n"), *FString::Join(CachedInputs, TEXT(", ")));
			const FGameplayAbilitySpec* PendingSpec = AbilitySystem
				? AbilitySystem->FindAbilitySpecFromHandle(Combo->GetPendingAbility()) : nullptr;
			Text += FString::Printf(TEXT("Input buffer: %s  Transition: %s\nQueued: %s  Queued hold: %s\n"),
				Combo->IsInputBufferOpen() ? TEXT("Open") : TEXT("Closed"),
				Combo->GetActionWindows().HasTagExact(TerPlayerTags::Phase_Attack_Transition) ? TEXT("Open") : TEXT("Closed"),
				PendingSpec ? *GetNameSafe(PendingSpec->Ability.Get()) : TEXT("None"),
				PendingSpec && PendingSpec->InputPressed ? TEXT("Yes") : TEXT("No"));
			const FGameplayTag State = Combo->GetActionState();
			const TCHAR* ChargeState = State == TerPlayerTags::State_Action_ChargeInput ? TEXT("ChargeInput (minimum hold)")
				: State == TerPlayerTags::State_Action_Charge
					? (ChargeCombo->IsChargeComplete() ? TEXT("Charged (waiting for release)") : TEXT("Charging"))
					: TEXT("Idle");
			Text += FString::Printf(TEXT("Charge opportunity: %s\nCharge state: %s\nCharged attack: %s\n"),
				ChargeCombo->IsChargeAvailable() ? TEXT("Available") : TEXT("Unavailable"), ChargeState,
				ChargeCombo->IsCurrentAttackCharged() ? TEXT("Yes") : TEXT("No"));
		}
		else
		{
			Text += TEXT("Charge combo component: Missing\n");
		}
		DrawDebugString(GetWorld(), TextOffset, Text, Character, FColor::White, 0.0f, true);
		return;
	}

	if (Combo)
	{
		Text += FString::Printf(TEXT("Action: %s\nCombo: %s [%d]\n"),
			*Combo->GetActionState().ToString(),
			*StaticEnum<ETerComboState>()->GetNameStringByValue(static_cast<int64>(Combo->GetComboState())),
			Combo->GetComboIndex());
		const FGameplayAbilitySpec* PendingSpec = AbilitySystem
			? AbilitySystem->FindAbilitySpecFromHandle(Combo->GetPendingAbility()) : nullptr;
		Text += FString::Printf(TEXT("Buffer: %s  Pending: %s\n"),
			Combo->IsInputBufferOpen() ? TEXT("Open") : TEXT("Closed"),
			PendingSpec ? *GetNameSafe(PendingSpec->Ability.Get()) : TEXT("None"));
	}
	if (Movement)
	{
		Text += FString::Printf(TEXT("Gait: %s  Speed: %.0f / %.0f\n"),
			*StaticEnum<ETerLocomotionGait>()->GetNameStringByValue(static_cast<int64>(Movement->GetLocomotionGait())),
			Movement->Velocity.Size2D(), Movement->MaxWalkSpeed);
	}
	Text += FString::Printf(TEXT("Last input: %s | %s\n"),
		LastInputTag.IsValid() ? *LastInputTag.ToString() : TEXT("None"),
		LastInputResult.IsEmpty() ? TEXT("None") : *LastInputResult);
	if (Trace)
	{
		Text += FString::Printf(TEXT("Trace: %s  Attack hits: %d  Duplicate exclusions: %d\n%s\n"),
			Trace->IsTracing() ? TEXT("Active") : TEXT("Idle"), Trace->GetDebugHitCount(),
			Trace->GetDebugDuplicateHitCount(), *Trace->GetDebugTraceResult());
	}

	if (DebugMode == ETerPlayerDebugMode::Full)
	{
		if (Combo)
		{
			Text += FString::Printf(TEXT("Windows: %s\nInputBuffer: %s\n"),
				*Combo->GetActionWindows().ToStringSimple(), *LexToString(Combo->IsInputBufferOpen()));
		}
		if (Movement)
		{
			const FTerLocomotionInputState InputState = Movement->GetLocomotionInputState();
			Text += FString::Printf(TEXT("Wants Sprint:%s Walk:%s Strafe:%s Aim:%s Crouch:%s\n"),
				*LexToString(InputState.bWantsToSprint), *LexToString(InputState.bWantsToWalk),
				*LexToString(InputState.bWantsToStrafe), *LexToString(InputState.bWantsToAim),
				*LexToString(InputState.bWantsToCrouch));
			Text += FString::Printf(TEXT("MoveInput: %s  Mode: %s\nOrientToMovement: %s  ControllerRotation: %s\n"),
				*LexToString(Movement->HasMovementInput()), *Movement->GetMovementName(),
				*LexToString(Movement->bOrientRotationToMovement),
				*LexToString(Movement->bUseControllerDesiredRotation));
		}
		if (AbilitySystem)
		{
			FGameplayTagContainer OwnedTags;
			AbilitySystem->GetOwnedGameplayTags(OwnedTags);

			TArray<FString> ActiveAbilities;
			for (const FGameplayAbilitySpec& Spec : AbilitySystem->GetActivatableAbilities())
			{
				if (Spec.IsActive() && Spec.Ability)
				{
					ActiveAbilities.Add(Spec.Ability->GetClass()->GetName());
				}
			}
			Text += FString::Printf(TEXT("Tags: %s\nAbilities: %s\n"),
				*OwnedTags.ToStringSimple(), *FString::Join(ActiveAbilities, TEXT(", ")));
		}
		Text += TEXT("Recent combat events:\n");
		for (const FString& Event : RecentEvents)
		{
			Text += Event + TEXT("\n");
		}
	}

	DrawDebugString(GetWorld(), TextOffset, Text, Character, FColor::White, 0.0f, true);
#endif
}
