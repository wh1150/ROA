#include "Combat/Component/TerPlayerCombatComponent.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Camera/TerPlayerCameraManager.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/TerCameraTags.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/Message/TerEnemyDeathMessage.h"
#include "Combat/TerJustDodgeDetector.h"
#include "Combat/TerTimeControlSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Sound/TerSoundSubsystem.h"
#include "Sound/TerSoundCatalog.h"
#include "Sound/TerSoundCatalogComponent.h"
#include "Sound/TerSoundTags.h"
#include "System/TerUtilLibrary.h"
#include "TimerManager.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerUIMessages.h"
#include "Player/Component/TerLockOnTarget.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Data/TerCharacterMovementProfile.h"
#include "Player/Combat/Data/TerGuardMotionData.h"
#include "VFX/TerPlayerAfterimageComponent.h"
#include "VFX/TerAfterimagePreset.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace TerPlayerCombatComponentPrivate
{
	const FName ScreenEffectFocusSocket(TEXT("ScreenEffectFocus"));
	const FName MuleBulldozerDash(TEXT("MuleBulldozerDash"));
	// Contact is frame 36 at 60 fps, played at 1.5x in the first montage segment.
	constexpr float DiveContactTime = 0.4f;

	bool IsMuleLaunchHit(const FTerCombatHitData& Hit)
	{
		return Hit.GetHitId() == MuleBulldozerDash || Hit.AttackTag == TerCombatGameplayTags::Attack_MuleJumpSlam;
	}

	bool TryGetScreenEffectBodyCenter(const FHitResult& Hit, FVector& OutLocation)
	{
		const AActor* HitActor = Hit.GetActor();
		if (!IsValid(HitActor))
		{
			return false;
		}
		if (const ITerLockOnTarget* LockOnTarget = Cast<ITerLockOnTarget>(HitActor))
		{
			OutLocation = LockOnTarget->GetDefaultLockOnPivotLocation();
			return !OutLocation.ContainsNaN();
		}

		const ACharacter* Victim = Cast<ACharacter>(HitActor);
		if (!IsValid(Victim))
		{
			return false;
		}
		const USkeletalMeshComponent* Mesh = Victim->GetMesh();
		if (IsValid(Mesh) && Mesh->DoesSocketExist(ScreenEffectFocusSocket))
		{
			OutLocation = Mesh->GetSocketLocation(ScreenEffectFocusSocket);
			return !OutLocation.ContainsNaN();
		}
		const UCapsuleComponent* Capsule = Victim->GetCapsuleComponent();
		if (!IsValid(Capsule))
		{
			return false;
		}
		OutLocation = Capsule->GetComponentLocation();
		return !OutLocation.ContainsNaN();
	}
}

UTerPlayerCombatComponent::UTerPlayerCombatComponent()
{
	static ConstructorHelpers::FObjectFinder<UAnimMontage> DiveMontage(
		TEXT("/Game/Ter/Player/TestAnims/Hits/Katana_Animations/Hit/AM_MuleDive_FallAndSkid"));
	MuleDiveMontage = DiveMontage.Object;
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	OnAbilitySystemInitialized.AddUObject(this, &ThisClass::HandleAbilitySystemReady);
}

FTerLowHealthEvaluation UTerPlayerCombatComponent::EvaluateLowHealth(const float HealthRatio,
	const float WarningThreshold, const float CriticalThreshold, const float DesaturationThreshold)
{
	FTerLowHealthEvaluation Result;
	const float Ratio = FMath::IsFinite(HealthRatio) ? FMath::Clamp(HealthRatio, 0.0f, 1.0f) : 1.0f;
	if (Ratio <= WarningThreshold)
	{
		Result.Stage = Ratio <= CriticalThreshold ? ETerLowHealthStage::Critical : ETerLowHealthStage::Warning;
		Result.Severity = FMath::Clamp(1.0f - Ratio / FMath::Max(WarningThreshold, 0.001f), 0.0f, 1.0f);
	}
	Result.Desaturation = FMath::Clamp(1.0f - Ratio / FMath::Max(DesaturationThreshold, 0.001f), 0.0f, 1.0f);
	return Result;
}

void UTerPlayerCombatComponent::HandleAbilitySystemReady()
{
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	if (!AbilitySystem)
	{
		return;
	}
	UnbindLowHealth();
	LowHealthAbilitySystem = AbilitySystem;
	if (ATerPlayerState* PlayerState = Cast<ATerPlayerState>(AbilitySystem->GetOwnerActor()))
	{
		PlayerStateRestoredHandle = PlayerState->OnPlayerStateRestored.AddUObject(
			this, &ThisClass::RefreshRegenerativeArmorRecovery);
	}
	HealthChangedHandle = AbilitySystem->GetGameplayAttributeValueChangeDelegate(
		UTerCharacterAttributeSet::GetHealthAttribute()).AddUObject(this, &ThisClass::HandleHealthAttributeChanged);
	MaxHealthChangedHandle = AbilitySystem->GetGameplayAttributeValueChangeDelegate(
		UTerCharacterAttributeSet::GetMaxHealthAttribute()).AddUObject(this, &ThisClass::HandleHealthAttributeChanged);
	MaxArmorChangedHandle = AbilitySystem->GetGameplayAttributeValueChangeDelegate(
		UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute()).AddUObject(this, &ThisClass::HandleMaxArmorChanged);
	EffectAppliedHandle = AbilitySystem->OnGameplayEffectAppliedDelegateToSelf.AddUObject(
		this, &ThisClass::HandleEffectAppliedToSelf);
	// 늦게 생성된 HUD의 체력 요청에도 현재 빈사 단계를 다시 보낸다.
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		HealthRequestListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerPlayerTags::UI_Health_Request, this, &ThisClass::HandleHealthRequest);
		if (GetOwner() && GetOwner()->HasAuthority())
		{
			EnemyDeathListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
				TerCombatGameplayTags::Event_EnemyDeath, this, &ThisClass::HandleEnemyDeath);
		}
	}
	UpdateLowHealth(true);
	// 복원 알림보다 늦게 캐릭터가 생성되어도 현재 실드 상태를 놓치지 않는다.
	RefreshRegenerativeArmorRecovery();
}

void UTerPlayerCombatComponent::HandleHealthAttributeChanged(const FOnAttributeChangeData& Data)
{
	UpdateLowHealth();
}

void UTerPlayerCombatComponent::HandleMaxArmorChanged(const FOnAttributeChangeData& Data)
{
	if (Data.NewValue > Data.OldValue)
	{
		RefreshRegenerativeArmorRecovery();
	}
}

void UTerPlayerCombatComponent::RefreshRegenerativeArmorRecovery()
{
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	if (!GetOwner() || !GetOwner()->HasAuthority() || !AbilitySystem || IsDead()
		|| bRegenerativeArmorBroken
		|| AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute())
			>= AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute()))
	{
		return;
	}

	if (ArmorRecoveryDelayEndTime < 0.0 && NextArmorRecoveryTime < 0.0)
	{
		ScheduleArmorRecovery();
	}
}

void UTerPlayerCombatComponent::HandleEffectAppliedToSelf(UAbilitySystemComponent* Source,
	const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle Handle)
{
	// 즉시 실행 GE가 Health에 양수를 더하면 회복 적용 시점이다. 이미 최대 체력이어도 재생한다.
	// 휴식·부활의 체력 복원은 GE가 아닌 직접 설정이라 여기로 오지 않는다.
	if (!Spec.Def || Spec.Def->DurationPolicy != EGameplayEffectDurationType::Instant || IsDead())
	{
		return;
	}
	bool bHeals = false;
	bool bRestoresArmor = false;
	for (int32 Index = 0; Index < Spec.Def->Modifiers.Num() && Index < Spec.Modifiers.Num(); ++Index)
	{
		const FGameplayModifierInfo& Modifier = Spec.Def->Modifiers[Index];
		if (Modifier.ModifierOp != EGameplayModOp::Additive || Spec.Modifiers[Index].GetEvaluatedMagnitude() <= 0.0f)
		{
			continue;
		}
		bHeals |= Modifier.Attribute == UTerCharacterAttributeSet::GetHealthAttribute();
		bRestoresArmor |= Modifier.Attribute == UTerPlayerAttributeSet::GetRegenerativeArmorAttribute();
	}
	// 파괴 상태의 실드 회복 GE는 예약된 파괴 회복을 대신한다. 이미 더해진 양만 남기고 자연 회복 대기를 시작한다.
	// 파괴 상태가 아니면 자연 회복 대기·재생 상태를 건드리지 않는다.
	if (bRestoresArmor && bRegenerativeArmorBroken && GetOwner() && GetOwner()->HasAuthority())
	{
		bRegenerativeArmorBroken = false;
		ScheduleArmorRecovery();
		if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
		{
			Sound->PlayAtLocation(TerSoundTags::Player_Shield_RestoreStart, GetOwner()->GetActorLocation(), GetOwner());
		}
		PlayDefenseCameraEffect(TerCameraTags::ScreenEffect_Player_RegenArmor_Restore);
	}
	// 파괴 상태가 아니면 수복 연출 대신 회복음만 낸다. GE가 적용된 경우만 오므로 실드가 가득 찬 경우는 재생하지 않는다.
	else if (bRestoresArmor && GetOwner())
	{
		if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
		{
			Sound->PlayAtLocation(TerSoundTags::Player_Shield_Recover, GetOwner()->GetActorLocation(), GetOwner());
		}
	}
	if (!bHeals)
	{
		return;
	}
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
	{
		Sound->Play2D(TerSoundTags::Player_Heal);
	}
	PlayDefenseCameraEffect(TerCameraTags::ScreenEffect_Player_Heal);
}

void UTerPlayerCombatComponent::HandleHealthRequest(FGameplayTag Channel, const FTerPlayerUIHealthRequest& Request)
{
	if (Request.PlayerController && Request.PlayerController->GetPawn() == GetOwner())
	{
		BroadcastLowHealth();
	}
}

void UTerPlayerCombatComponent::HandleEnemyDeath(FGameplayTag Channel, const FTerEnemyDeathMessage& Message)
{
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	if (!GetOwner() || !GetOwner()->HasAuthority() || !AbilitySystem || IsDead()
		|| !AbilitySystem->HasAttributeSetForAttribute(UTerPlayerAttributeSet::GetKillShieldRecoveryAttribute()))
	{
		return;
	}
	const float Amount = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetKillShieldRecoveryAttribute());
	const float MaxArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	const float CurrentArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	if (Amount <= 0.0f || MaxArmor <= 0.0f || CurrentArmor >= MaxArmor)
	{
		return;
	}
	const float RecoveredArmor = FMath::Min(MaxArmor, CurrentArmor + Amount);
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), RecoveredArmor);
	UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this);
	// 실드 회복 GE와 같은 규칙: 파괴 상태면 파괴 회복 대신 자연 회복 대기를 시작한다.
	if (bRegenerativeArmorBroken)
	{
		bRegenerativeArmorBroken = false;
		ScheduleArmorRecovery();
		if (Sound) Sound->PlayAtLocation(TerSoundTags::Player_Shield_RestoreStart, GetOwner()->GetActorLocation(), GetOwner());
		PlayDefenseCameraEffect(TerCameraTags::ScreenEffect_Player_RegenArmor_Restore);
	}
	else if (Sound)
	{
		Sound->PlayAtLocation(TerSoundTags::Player_Shield_Recover, GetOwner()->GetActorLocation(), GetOwner());
	}
}

void UTerPlayerCombatComponent::UnbindLowHealth()
{
	if (UAbilitySystemComponent* AbilitySystem = LowHealthAbilitySystem.Get())
	{
		if (ATerPlayerState* PlayerState = Cast<ATerPlayerState>(AbilitySystem->GetOwnerActor()))
		{
			PlayerState->OnPlayerStateRestored.Remove(PlayerStateRestoredHandle);
		}
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(
			UTerCharacterAttributeSet::GetHealthAttribute()).Remove(HealthChangedHandle);
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(
			UTerCharacterAttributeSet::GetMaxHealthAttribute()).Remove(MaxHealthChangedHandle);
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(
			UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute()).Remove(MaxArmorChangedHandle);
		AbilitySystem->OnGameplayEffectAppliedDelegateToSelf.Remove(EffectAppliedHandle);
	}
	HealthChangedHandle.Reset();
	MaxHealthChangedHandle.Reset();
	MaxArmorChangedHandle.Reset();
	PlayerStateRestoredHandle.Reset();
	EffectAppliedHandle.Reset();
	HealthRequestListener.Unregister();
	EnemyDeathListener.Unregister();
	LowHealthAbilitySystem.Reset();
	StopLowHealthPresentation();
	LowHealthStage = ETerLowHealthStage::None;
	LowHealthSeverity = LowHealthDesaturation = 0.0f;
	bLowHealthDead = false;
}

void UTerPlayerCombatComponent::UpdateLowHealth(const bool bForceBroadcast)
{
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	if (!AbilitySystem)
	{
		return;
	}
	const float Health = AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute());
	const float MaxHealth = AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetMaxHealthAttribute());
	const bool bHealthDepleted = IsDead() || Health <= 0.0f;
	FTerLowHealthEvaluation Evaluation;
	if (!bHealthDepleted && MaxHealth > 0.0f)
	{
		Evaluation = EvaluateLowHealth(Health / MaxHealth, LowHealthWarningThreshold,
			LowHealthCriticalThreshold, LowHealthDesaturationThreshold);
	}
	const ETerLowHealthStage PreviousStage = LowHealthStage;
	const bool bChanged = PreviousStage != Evaluation.Stage || bLowHealthDead != bHealthDepleted
		|| LowHealthSeverity != Evaluation.Severity || LowHealthDesaturation != Evaluation.Desaturation;
	LowHealthStage = Evaluation.Stage;
	LowHealthSeverity = Evaluation.Severity;
	LowHealthDesaturation = Evaluation.Desaturation;
	bLowHealthDead = bHealthDepleted;
	if (PreviousStage == ETerLowHealthStage::None && LowHealthStage != ETerLowHealthStage::None)
	{
		if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
		{
			Sound->Play2D(TerSoundTags::Player_LowHealth_Enter);
		}
		PlayHeartbeat();
	}
	else if (PreviousStage != ETerLowHealthStage::None && LowHealthStage == ETerLowHealthStage::None)
	{
		StopLowHealthPresentation();
		// 회복으로 벗어난 경우만 재생한다. HUD 소멸 연출도 아래 메시지에서 같은 시점에 시작한다.
		if (!bHealthDepleted)
		{
			if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
			{
				Sound->Play2D(TerSoundTags::Player_LowHealth_Recover);
			}
		}
	}
	if (bChanged || bForceBroadcast)
	{
		BroadcastLowHealth();
	}
}

void UTerPlayerCombatComponent::PlayHeartbeat()
{
	UWorld* World = GetWorld();
	if (!World || LowHealthStage == ETerLowHealthStage::None || IsDead())
	{
		return;
	}
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
	{
		Sound->Play2D(TerSoundTags::Player_LowHealth_Heartbeat);
	}
	PlayDefenseCameraEffect(TerCameraTags::ScreenEffect_Player_LowHealth_Heartbeat);
	// 지속 연출은 빙의 전이나 라이브러리 미적재로 거절될 수 있어 박동마다 다시 시도한다.
	if (LowHealthScreenEffect.Id == 0 || !LowHealthScreenEffect.Camera.IsValid())
	{
		FTerScreenEffectRequest Request;
		Request.Target = Cast<APawn>(GetOwner());
		Request.Instigator = GetOwner();
		Request.EntryTag = TerCameraTags::ScreenEffect_Player_LowHealth_Ambient;
		LowHealthScreenEffect = UTerScreenEffectFunctions::PlayScreenEffect(Request);
	}
	// 다음 박동 간격은 매번 현재 Severity로 다시 구해 피해·회복을 바로 반영한다.
	const float Interval = FMath::Lerp(HeartbeatIntervalAtWarning, HeartbeatIntervalAtZero, LowHealthSeverity);
	World->GetTimerManager().SetTimer(HeartbeatTimerHandle, this, &ThisClass::PlayHeartbeat,
		FMath::Max(Interval, 0.05f), false);
}

void UTerPlayerCombatComponent::StopLowHealthPresentation()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HeartbeatTimerHandle);
	}
	if (LowHealthScreenEffect.Id != 0)
	{
		UTerScreenEffectFunctions::StopScreenEffect(LowHealthScreenEffect);
	}
	LowHealthScreenEffect = FTerScreenEffectHandle();
}

void UTerPlayerCombatComponent::BroadcastLowHealth() const
{
	if (!UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}
	FTerPlayerUILowHealthMessage Message;
	Message.Pawn = Cast<APawn>(GetOwner());
	Message.Stage = LowHealthStage;
	Message.Severity = LowHealthSeverity;
	Message.Desaturation = LowHealthDesaturation;
	Message.bDead = bLowHealthDead;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_LowHealth_Changed, Message);
}

void UTerPlayerCombatComponent::ResetRegenerativeArmorRecovery()
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		ClearArmorRecoveryTimers();
		bRegenerativeArmorBroken = false;
	}
}

void UTerPlayerCombatComponent::UninitializeFromAbilitySystem()
{
	ClearMuleDiveLanding();
	ResetPerfectGuardSequence();
	StopLightReaction();
#if !UE_BUILD_SHIPPING
	CheatMode = 0;
	bInfiniteShield = false;
#endif
	StopChargePush();
	CancelDodgeSlowMotion();
	EndDodgeInvulnerability();
	DestroyJustDodgeDetector();
	ClearArmorRecoveryTimers();
	bRegenerativeArmorBroken = false;
	UnbindLowHealth();
	Super::UninitializeFromAbilitySystem();
	RootMotionSuppressions.Reset();
	UpdateRootMotionMode();
}

#if !UE_BUILD_SHIPPING
bool UTerPlayerCombatComponent::SetCheatMode(const int32 Mode)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !GetInitializedAbilitySystem()
		|| Mode < 0 || Mode > 2)
	{
		return false;
	}
	CheatMode = Mode;
	return true;
}

bool UTerPlayerCombatComponent::SetInfiniteShield(const bool bEnabled)
{
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	if (!GetOwner() || !GetOwner()->HasAuthority() || !AbilitySystem)
	{
		return false;
	}
	if (bEnabled)
	{
		if (IsDead() || !AbilitySystem->HasAttributeSetForAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute())
			|| AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute()) <= 0.0f)
		{
			return false;
		}
		ClearArmorRecoveryTimers();
		bRegenerativeArmorBroken = false;
		AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(),
			AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute()));
	}
	bInfiniteShield = bEnabled;
	return true;
}

bool UTerPlayerCombatComponent::CheatRequestReaction(
	const FTerCombatReactionResult& Result, const FVector& AttackDirection)
{
	const ETerCombatReaction Reaction = Result.Reaction;
	if (!GetOwner() || !GetOwner()->HasAuthority() || !GetInitializedAbilitySystem() || IsDead()
		|| Reaction != ETerCombatReaction::PoiseBroken)
	{
		return false;
	}

	const bool bHadSoundBinding = OnReactionRequested.IsAlreadyBound(this, &ThisClass::HandleHitReactionSound);
	OnReactionRequested.AddUniqueDynamic(this, &ThisClass::HandleHitReactionSound);
	const bool bRequested = BeginReaction(Result, AttackDirection);
	if (!bHadSoundBinding)
	{
		OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleHitReactionSound);
	}
	return bRequested;
}
#endif

bool UTerPlayerCombatComponent::IsHeavyReacting() const
{
	return GetActiveReaction() == ETerCombatReaction::PoiseBroken
		&& GetActiveReactionStage() == TerCombatGameplayTags::Reaction_Falldown;
}

bool UTerPlayerCombatComponent::DoesReactionBlockMovement() const
{
	const FGameplayTag Stage = GetActiveReactionStage();
	return GetActiveReaction() == ETerCombatReaction::PoiseBroken &&
		(Stage == TerCombatGameplayTags::Reaction_Medium || Stage == TerCombatGameplayTags::Reaction_Large ||
			Stage == TerCombatGameplayTags::Reaction_Falldown);
}

FTerCombatReactionResult UTerPlayerCombatComponent::ResolveHitReaction(const FTerCombatHitData& CombatHitData,
	const FTerDamageResolution& Resolution) const
{
	if (Resolution.DefenseResult != ETerDamageDefenseResult::None
		|| (Resolution.HealthDamage <= 0.0f && Resolution.RegenerativeArmorDamage <= 0.0f))
	{
		return Super::ResolveHitReaction(CombatHitData, Resolution);
	}
	static const FName MuleFinisher(TEXT("MuleComboFinisher"));
	static const FName MuleRearKick1(TEXT("MuleRearKick1")), MuleRearKick2(TEXT("MuleRearKick2"));
	const FName HitId = CombatHitData.GetHitId();
	if (HitId == MuleFinisher || TerPlayerCombatComponentPrivate::IsMuleLaunchHit(CombatHitData)
		|| HitId == MuleRearKick1 || HitId == MuleRearKick2)
	{
		return { ETerCombatReaction::PoiseBroken, CombatHitData.GetReactionStage() };
	}
	const FTerCombatReactionResult Result = Super::ResolveHitReaction(CombatHitData, Resolution);
	static const FName MuleRightStomp(TEXT("MuleComboRight")), MuleLeftStomp(TEXT("MuleComboLeft"));
	if ((HitId == MuleRightStomp || HitId == MuleLeftStomp)
		&& (Result.Reaction == ETerCombatReaction::None || Result.Reaction == ETerCombatReaction::PoiseBroken))
	{
		return { ETerCombatReaction::PoiseBroken, TerCombatGameplayTags::Reaction_Medium };
	}
	return Result;
}

bool UTerPlayerCombatComponent::BeginReaction(const FTerCombatReactionResult& Result, const FVector& AttackDirection,
	const FTerCombatReactionMontages* OneShotMontages, bool bRestartSameReaction)
{
	if (Result.Reaction != ETerCombatReaction::PoiseBroken ||
		TerCombatReactionStages::GetBaseStage(Result.ReactionStage) != TerCombatGameplayTags::Reaction_Light ||
		GetActiveReaction() == ETerCombatReaction::PoiseBroken)
	{
		StopLightReaction();
		const bool bBegan = Super::BeginReaction(Result, AttackDirection, OneShotMontages, bRestartSameReaction);
		if (bBegan) bChargeReactionCancelable = bBeginningChargeReaction;
		return bBegan;
	}
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UAnimInstance* AnimInstance = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	UAnimMontage* Montage = OneShotMontages ? OneShotMontages->Resolve(Character, AttackDirection)
		: ResolveReactionMontage(Result, AttackDirection);
	if (!GetInitializedAbilitySystem() || IsDead() || IsReacting() || !AnimInstance || !Montage || Montage->HasRootMotion())
	{
		return false;
	}
	// An overlay needs its own slot group; never interrupt an action sharing the configured group.
	for (const FAnimMontageInstance* Instance : AnimInstance->MontageInstances)
	{
		if (Instance && Instance->IsActive() && Instance->Montage && Instance->Montage != LightReactionMontage.Get()
			&& Instance->Montage->GetGroupName() == Montage->GetGroupName())
		{
			return false;
		}
	}
	StopLightReaction();
	StopHitRecoveryMontage();
	if (AnimInstance->Montage_Play(Montage, 1.0f, EMontagePlayReturnType::MontageLength, 0.0f, false) <= 0.0f)
	{
		return false;
	}
	LightReactionAnimInstance = AnimInstance;
	LightReactionMontage = Montage;
	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ThisClass::HandleLightReactionEnded, LightReactionSerial);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, Montage);
	OnReactionRequested.Broadcast(Result, AttackDirection);
	return true;
}

void UTerPlayerCombatComponent::StopLightReaction()
{
	++LightReactionSerial;
	UAnimInstance* AnimInstance = LightReactionAnimInstance.Get();
	UAnimMontage* Montage = LightReactionMontage.Get();
	LightReactionAnimInstance.Reset();
	LightReactionMontage.Reset();
	if (AnimInstance && Montage && AnimInstance->Montage_IsActive(Montage))
	{
		AnimInstance->Montage_Stop(0.1f, Montage);
	}
}

void UTerPlayerCombatComponent::HandleLightReactionEnded(UAnimMontage* Montage, bool bInterrupted, uint64 AnimationSerial)
{
	if (AnimationSerial != LightReactionSerial || Montage != LightReactionMontage.Get()) return;
	LightReactionAnimInstance.Reset();
	LightReactionMontage.Reset();
	OnReactionFinished.Broadcast(FTerCombatReactionResult(ETerCombatReaction::PoiseBroken, TerCombatGameplayTags::Reaction_Light));
}

bool UTerPlayerCombatComponent::PlayReactionAnimation(
	const FTerCombatReactionResult& Result,
	const FVector& AttackDirection,
	const FTerCombatReactionMontages* OneShotMontages)
{
	StopLightReaction();
	// 퍼펙트 가드 전용 공격을 막을 때는 큰 가드 모션(OneShotMontages)이 넘어오므로 일반 패링 모션으로 바꾸지 않는다.
	if (Result.Reaction == ETerCombatReaction::PerfectGuard && GuardMotionData.IsValid() && !OneShotMontages)
	{
		return PlayPerfectGuardReaction(AttackDirection);
	}
	ResetPerfectGuardSequence();
	if (Result.Reaction == ETerCombatReaction::GuardHit && IsLightGuardReaction())
	{
		StopReactionAnimation();
		StopCanMoveReactionMontage();
		return false;
	}
	if (DoesReactionBlockMovement())
	{
		if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
		{
			Character->ConsumeMovementInputVector();
			Character->GetCharacterMovement()->StopMovementImmediately();
		}
	}
	if (AActor* Owner = GetOwner(); Owner && Result.Reaction == ETerCombatReaction::PoiseBroken
		&& Result.ReactionStage == TerCombatGameplayTags::Reaction_Falldown)
	{
		const FVector DirectionToAttacker = -AttackDirection.GetSafeNormal2D();
		if (!DirectionToAttacker.IsNearlyZero())
		{
			Owner->SetActorRotation(DirectionToAttacker.Rotation());
		}
		if (bResolvingMuleDive && MuleDiveMontage)
		{
			FTerCombatReactionMontages Dive;
			Dive.Fallback = MuleDiveMontage;
			return Super::PlayReactionAnimation(Result, AttackDirection, &Dive);
		}
	}
	return Super::PlayReactionAnimation(Result, AttackDirection, OneShotMontages);
}

void UTerPlayerCombatComponent::SetGuardMotionData(const UTerGuardMotionData* Data)
{
	if (GuardMotionData.Get() != Data)
	{
		ResetPerfectGuardSequence();
	}
	GuardMotionData = Data;
}

bool UTerPlayerCombatComponent::IsLightGuardReaction() const
{
	const UTerGuardMotionData* Data = GuardMotionData.Get();
	return GetActiveGuardReaction() == ETerCombatReaction::GuardHit
		&& GetGuardImpactReactionStage() == TerCombatGameplayTags::Reaction_Light
		&& Data && !Data->LightGuardHitMontages.IsEmpty();
}

bool UTerPlayerCombatComponent::IsPerfectGuardMontagePlaying() const
{
	UAnimInstance* AnimInstance = PerfectGuardAnimInstance.Get();
	FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetMontageInstanceForID(PerfectGuardMontageInstanceId) : nullptr;
	return Instance && Instance->Montage == ActivePerfectGuardMontage.Get() && Instance->IsPlaying();
}

void UTerPlayerCombatComponent::ResetPerfectGuardSequence()
{
	UAnimInstance* AnimInstance = PerfectGuardAnimInstance.Get();
	FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetMontageInstanceForID(PerfectGuardMontageInstanceId) : nullptr;
	UAnimMontage* Montage = ActivePerfectGuardMontage.Get();
	if (AnimInstance)
	{
		AnimInstance->OnMontageEnded.RemoveDynamic(this, &ThisClass::HandlePerfectGuardMontageEnded);
	}
	PerfectGuardAnimInstance.Reset();
	ActivePerfectGuardMontage.Reset();
	PerfectGuardMontageInstanceId = INDEX_NONE;
	PerfectGuardSequenceStartTime = 0.0;
	bPerfectGuardAllowsMovement = false;
	bPerfectGuardUsesUpperBody = false;
	if (Instance && Montage && Instance->Montage == Montage && Instance->IsActive())
	{
		Instance->Stop(FAlphaBlend(Montage->GetBlendOutArgs()));
	}
}

void UTerPlayerCombatComponent::HandlePerfectGuardMovementInput()
{
	if (bPerfectGuardAllowsMovement && !bPerfectGuardUsesUpperBody)
	{
		ResetPerfectGuardSequence();
	}
}

void UTerPlayerCombatComponent::HandlePerfectGuardMontageBlendingOut(UAnimMontage* Montage, const bool bInterrupted,
	const int32 MontageInstanceId)
{
	if (bInterrupted && MontageInstanceId == PerfectGuardMontageInstanceId && Montage == ActivePerfectGuardMontage.Get())
	{
		ResetPerfectGuardSequence();
	}
}

void UTerPlayerCombatComponent::HandlePerfectGuardMontageEnded(UAnimMontage* Montage, const bool bInterrupted)
{
	// An older instance of the same asset can finish after its replacement has started.
	if (Montage == ActivePerfectGuardMontage.Get() && !IsPerfectGuardMontagePlaying())
	{
		ResetPerfectGuardSequence();
	}
}

UNiagaraSystem* UTerPlayerCombatComponent::GetBulletSliceEffect() const
{
	const UTerGuardMotionData* Data = GuardMotionData.Get();
	return Data && !Data->BulletSliceMontages.IsEmpty() ? Data->BulletSliceEffect.Get() : nullptr;
}

UNiagaraSystem* UTerPlayerCombatComponent::GetBulletDeflectionTrailEffect() const
{
	const UTerGuardMotionData* Data = GuardMotionData.Get();
	return Data ? Data->BulletDeflectionTrailEffect.Get() : nullptr;
}

UNiagaraSystem* UTerPlayerCombatComponent::GetBulletDeflectionSmokeEffect() const
{
	const UTerGuardMotionData* Data = GuardMotionData.Get();
	return Data ? Data->BulletDeflectionSmokeEffect.Get() : nullptr;
}

UNiagaraSystem* UTerPlayerCombatComponent::GetBulletReflectImpactEffect() const
{
	const UTerGuardMotionData* Data = GuardMotionData.Get();
	return Data ? Data->BulletReflectImpactEffect.Get() : nullptr;
}

UAnimMontage* UTerPlayerCombatComponent::SelectPerfectGuardMontage(const bool bUpperBody, const bool bRight) const
{
	const UTerGuardMotionData* Data = GuardMotionData.Get();
	if (!Data)
	{
		return nullptr;
	}
	if (bResolvingBulletSlice)
	{
		TArray<UAnimMontage*, TInlineAllocator<4>> Candidates;
		for (UAnimMontage* Candidate : Data->BulletSliceMontages)
		{
			if (Candidate) Candidates.AddUnique(Candidate);
		}
		const int32 Index = UTerUtilLibrary::RandomIndexExcluding(Candidates.Num(), Candidates.Find(LastBulletSliceMontage.Get()));
		if (Candidates.IsValidIndex(Index)) return Candidates[Index];
	}
	const TArray<TObjectPtr<UAnimMontage>>& Left = bUpperBody ? Data->MovingPerfectGuardLeftMontages : Data->PerfectGuardLeftMontages;
	const TArray<TObjectPtr<UAnimMontage>>& Right = bUpperBody ? Data->MovingPerfectGuardRightMontages : Data->PerfectGuardRightMontages;
	UAnimMontage* Previous = bUpperBody
		? (bRight ? LastMovingPerfectGuardRightMontage.Get() : LastMovingPerfectGuardLeftMontage.Get())
		: (bRight ? LastPerfectGuardRightMontage.Get() : LastPerfectGuardLeftMontage.Get());
	TArray<UAnimMontage*, TInlineAllocator<4>> Montages;
	for (UAnimMontage* Montage : bRight ? Right : Left)
	{
		if (Montage)
		{
			Montages.AddUnique(Montage);
		}
	}
	const int32 Index = UTerUtilLibrary::RandomIndexExcluding(Montages.Num(), Montages.Find(Previous));
	return Montages.IsValidIndex(Index) ? Montages[Index] : nullptr;
}

void UTerPlayerCombatComponent::CapturePerfectGuardAfterimage(const ATerCharacter& Character, const UTerGuardMotionData& Data)
{
	UTerPlayerAfterimageComponent* Afterimages = Character.GetAfterimageComponent();
	if (!Afterimages)
	{
		return;
	}
	const FTerAfterimageSettings Settings = Data.PerfectGuardAfterimagePreset
		? Data.PerfectGuardAfterimagePreset->Settings : Afterimages->GetDefaultSettings();
	const FVector2D RandomOffset = Data.PerfectGuardAfterimageRandomRadius > 0.0f
		? FMath::RandPointInCircle(Data.PerfectGuardAfterimageRandomRadius) : FVector2D::ZeroVector;
	const FVector WorldOffset = FRotator(0.0f, Character.GetActorRotation().Yaw, 0.0f).RotateVector(
		Data.PerfectGuardAfterimageOffset + FVector(RandomOffset.X, RandomOffset.Y, 0.0f));
	UAnimMontage* PreviousMontage = ActivePerfectGuardMontage.Get();
	static const FName ChainStartSection(TEXT("ChainStart"));
	const int32 SectionIndex = Data.bPerfectGuardAfterimageUseChainStart && PreviousMontage
		? PreviousMontage->GetSectionIndex(ChainStartSection) : INDEX_NONE;
	if (SectionIndex != INDEX_NONE)
	{
		Afterimages->CaptureMontageAfterimage(PreviousMontage,
			PreviousMontage->GetAnimCompositeSection(SectionIndex).GetTime(), Settings, WorldOffset);
	}
	else
	{
		Afterimages->CaptureCurrentAfterimage(this, Settings, WorldOffset);
	}
}

bool UTerPlayerCombatComponent::PlayPerfectGuardReaction(const FVector& AttackDirection)
{
	const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	UAnimInstance* AnimInstance = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	const UTerGuardMotionData* Data = GuardMotionData.Get();
	const bool bContinuing = IsPerfectGuardMontagePlaying();
	const double Now = GetWorld()->GetRealTimeSeconds();
	const double SequenceStartTime = bContinuing ? PerfectGuardSequenceStartTime : Now;
	const bool bRight = bContinuing && Data && FMath::Fmod(
		(Now - SequenceStartTime) / FMath::Max(0.001f, Data->PerfectGuardSideHoldDuration), 2.0) >= 1.0;
	const bool bAllowsMovement = IsMovingParryAttack();
	const bool bMoving = Character && (!Character->GetRawMoveInput().IsNearlyZero()
		|| !Character->GetPendingMovementInputVector().IsNearlyZero() || Character->GetVelocity().SizeSquared2D() > 1.0f);
	const bool bUpperBody = bResolvingBulletSlice || (bAllowsMovement && bMoving);
	UAnimMontage* Montage = SelectPerfectGuardMontage(bUpperBody, bRight);
	if (AnimInstance && Data && Montage && bContinuing)
	{
		CapturePerfectGuardAfterimage(*Character, *Data);
	}
	// Capture precedes both the old montage's stop and the new montage's play.
	StopReactionAnimation();
	StopCanMoveReactionMontage();
	ResetPerfectGuardSequence();
	if (!AnimInstance || !Montage)
	{
		return false;
	}
	bool bPlayed = false;
	if (bAllowsMovement)
	{
		bPlayed = AnimInstance->Montage_Play(Montage, 1.0f, EMontagePlayReturnType::MontageLength, 0.0f, false) > 0.0f;
	}
	else
	{
		FTerCombatReactionMontages Montages;
		Montages.Fallback = Montage;
		bPlayed = Super::PlayReactionAnimation(ETerCombatReaction::PerfectGuard, AttackDirection, &Montages);
	}
	if (bPlayed && bContinuing)
	{
		static const FName ChainStartSection(TEXT("ChainStart"));
		if (Montage->IsValidSectionName(ChainStartSection))
		{
			AnimInstance->Montage_JumpToSection(ChainStartSection, Montage);
		}
	}
	if (FAnimMontageInstance* Instance = bPlayed ? AnimInstance->GetActiveInstanceForMontage(Montage) : nullptr)
	{
		if (bAllowsMovement)
		{
			Instance->PushDisableRootMotion();
		}
		PerfectGuardAnimInstance = AnimInstance;
		ActivePerfectGuardMontage = Montage;
		PerfectGuardMontageInstanceId = Instance->GetInstanceID();
		bPerfectGuardAllowsMovement = bAllowsMovement;
		bPerfectGuardUsesUpperBody = bUpperBody;
		FOnMontageBlendingOutStarted BlendingOutDelegate;
		BlendingOutDelegate.BindUObject(this, &ThisClass::HandlePerfectGuardMontageBlendingOut, PerfectGuardMontageInstanceId);
		AnimInstance->Montage_SetBlendingOutDelegate(BlendingOutDelegate, Montage);
		AnimInstance->OnMontageEnded.AddUniqueDynamic(this, &ThisClass::HandlePerfectGuardMontageEnded);
		PerfectGuardSequenceStartTime = SequenceStartTime;
		if (bResolvingBulletSlice) LastBulletSliceMontage = Montage;
		if (bUpperBody)
		{
			(bRight ? LastMovingPerfectGuardRightMontage : LastMovingPerfectGuardLeftMontage) = Montage;
		}
		else
		{
			(bRight ? LastPerfectGuardRightMontage : LastPerfectGuardLeftMontage) = Montage;
		}
	}
	// Movement-allowed attacks release guard recovery even when the chosen motion is full body.
	return bPlayed && !bAllowsMovement;
}

void UTerPlayerCombatComponent::HandleAttackResolved(
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData,
	const FTerDamageResolution& Resolution)
{
	if (Resolution.DefenseResult == ETerDamageDefenseResult::Dodged)
	{
		return;
	}

	APawn* Attacker = Cast<APawn>(GetOwner());
	const APlayerController* Controller = Attacker ? Cast<APlayerController>(Attacker->GetController()) : nullptr;
	ATerPlayerCameraManager* Camera = Controller ? Cast<ATerPlayerCameraManager>(Controller->PlayerCameraManager) : nullptr;
	if (!Controller || !Controller->IsLocalController() || !Camera)
	{
		return;
	}

	// Entry selection: an authored override replaces the primary tier; result entries are additive.
	const FGameplayTag AttackStage = CombatHitData.GetReactionStage();
	const FGameplayTag ResultEntries[] =
	{
		Resolution.bKilled && Resolution.HealthDamage > 0.0f
			? TerCameraTags::ScreenEffect_Player_Attack_Kill.GetTag() : FGameplayTag(),
		Resolution.bPoiseBroken
			? TerCameraTags::ScreenEffect_Player_Attack_PoiseBreak.GetTag() : FGameplayTag(),
		Resolution.bArmorDepleted
			? TerCameraTags::ScreenEffect_Player_Attack_ArmorBreak.GetTag() : FGameplayTag()
	};

	// Request construction: all attack presentation targets the attacking pawn's local camera.
	const FHitResult* Hit = EffectContext.GetHitResult();
	const FVector* ImpactPoint = Hit ? &Hit->ImpactPoint : nullptr;
	FVector BodyCenter = FVector::ZeroVector;
	const bool bHasBodyCenter = Hit && TerPlayerCombatComponentPrivate::TryGetScreenEffectBodyCenter(*Hit, BodyCenter);
	const FVector* FocusLocation = bHasBodyCenter ? &BodyCenter : nullptr;
	FTerScreenEffectRequest Request;
	Request.Target = Attacker;
	Request.Instigator = Attacker;
	Request.bHasFocus = FocusLocation != nullptr;
	if (FocusLocation)
	{
		Request.FocusLocation = *FocusLocation;
	}
	Request.bHasImpactPoint = ImpactPoint != nullptr;
	if (ImpactPoint)
	{
		Request.ImpactPoint = *ImpactPoint;
	}

	if (!Resolution.bArmorOnly)
	{
		if (CombatHitData.HitScreenEffectOverride.IsValid())
		{
			Request.EntryTag = CombatHitData.HitScreenEffectOverride;
			Camera->PlayScreenEffect(Request);
		}
		else
		{
			Camera->PlayAttackScreenEffect(Attacker, AttackStage, FocusLocation, ImpactPoint);
		}
	}

	for (const FGameplayTag Entry : ResultEntries)
	{
		if (Entry.IsValid())
		{
			Request.EntryTag = Entry;
			Camera->PlayScreenEffect(Request);
		}
	}
}

void UTerPlayerCombatComponent::HandleDamageResolved(
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData,
	const FTerDamageResolution& Resolution)
{
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	if (!AbilitySystem || !GetOwner() || !GetOwner()->HasAuthority() || IsDead())
	{
		return;
	}

	if (Resolution.DefenseResult == ETerDamageDefenseResult::Dodged)
	{
		const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
		const UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
		const UTerCharacterMovementProfile* Profile = Movement ? Movement->GetLocomotionData() : nullptr;
		const float BulletTime = AbilitySystem->HasAttributeSetForAttribute(
			UTerPlayerAttributeSet::GetJustDodgeBulletTimeAttribute())
			? AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetJustDodgeBulletTimeAttribute()) : 0.0f;
		// Without bullet time the dodge only avoids the hit; just dodge rewards are not triggered.
		if (!bDodgeSucceeded && Profile && BulletTime > 0.0f)
		{
			bDodgeSucceeded = true;
			DisableJustDodgeDetector();
			if (UTerPlayerAfterimageComponent* Afterimages = Character->GetAfterimageComponent())
			{
				Afterimages->PlayAfterimagesWithSettings(Profile->JustDodgeAfterimageDuration, true,
					Profile->GetDashAfterimageSettings());
			}
			const float SlowMotionDuration = Profile->JustDodgeSlowMotionDuration;
			if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this); Sound && Character)
			{
				Sound->PlayAtLocation(TerSoundTags::Player_JustDodge, Character->GetActorLocation(), GetOwner());
			}
			BroadcastDefenseMessage(EffectContext, CombatHitData, Resolution.DefenseResult);
			if (UTerTimeControlSubsystem* TimeControl = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
			{
				CancelDodgeSlowMotion();
				FRichCurve RewardCurve;
				const float Multiplier = Profile->JustDodgeSlowMotionCurve.GetRichCurveConst()->Eval(0.0f, 0.2f);
				RewardCurve.AddKey(0.0f, Multiplier);
				RewardCurve.AddKey(1.0f, Multiplier);
				DodgeSlowMotionHandle = TimeControl->RequestSlowMotion(RewardCurve,
					SlowMotionDuration + BulletTime, 0, GetOwner(), SlowMotionDuration);
			}
			// Request-length effects follow the whole slow motion (initial + bullet time).
			PlayDefenseCameraEffect(TerCameraTags::ScreenEffect_Player_Dodge_Just, SlowMotionDuration + BulletTime);
			BeginJustDodgeState(SlowMotionDuration + BulletTime);
			// Sent last: listeners (equipment effects) see the just dodge state already set up.
			// Like guard events, the player is the instigator and the attacker the target.
			FGameplayEventData JustDodgeEvent;
			JustDodgeEvent.Instigator = GetOwner();
			JustDodgeEvent.Target = EffectContext.GetOriginalInstigator();
			JustDodgeEvent.ContextHandle = FGameplayEffectContextHandle(EffectContext.Duplicate());
			UTerPlayerEventLibrary::SendPlayerGameplayEvent(GetOwner(), TerPlayerEventTags::Dash_Perfect, JustDodgeEvent);
		}
		return;
	}

	// 피해가 실제로 적용된 경우만 발행한다. 치명타의 사망 연출은 EnterDeath에서 한 번 발행한다.
	if (!Resolution.bKilled && (Resolution.HealthDamage > 0.0f || Resolution.RegenerativeArmorDamage > 0.0f))
	{
		const float RemainingShield = AbilitySystem->GetNumericAttribute(
			UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
		const bool bShieldBroken = Resolution.RegenerativeArmorDamage > 0.0f && RemainingShield <= 0.0f;
		BroadcastHUDNoise(bShieldBroken ? ETerHUDNoiseEvent::ShieldBreak
			: RemainingShield > 0.0f ? ETerHUDNoiseEvent::Hit : ETerHUDNoiseEvent::UnshieldedHit);
	}
	if (Resolution.DefenseResult == ETerDamageDefenseResult::None
		&& (Resolution.HealthDamage > 0.0f || Resolution.RegenerativeArmorDamage > 0.0f))
	{
		CancelDodgeSlowMotion();
	}

	// 아래 파괴 회복(지연 0)이 장갑을 다시 채우기 전에 판정한다.
	const bool bRegenerativeArmorBrokenByHit = Resolution.RegenerativeArmorDamage > 0.0f
		&& AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()) <= 0.0f;
	if (Resolution.HealthDamage > 0.0f || Resolution.RegenerativeArmorDamage > 0.0f)
	{
		if (bRegenerativeArmorBrokenByHit)
		{
			if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
			{
				Sound->PlayAtLocation(TerSoundTags::Player_Shield_Break, GetOwner()->GetActorLocation(), GetOwner());
			}
			bRegenerativeArmorBroken = true;
		}
		if (bRegenerativeArmorBroken)
		{
			ClearArmorRecoveryTimers();
			if (BrokenArmorRecoveryDelay <= 0.0f)
			{
				RecoverBrokenArmor();
			}
			else if (auto* Time = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
			{
				BrokenArmorRecoveryEndTime = Time->GetTimeSeconds(ETerTimeBasis::Player) + BrokenArmorRecoveryDelay;
				UpdateCombatTickEnabled();
			}
		}
		else
		{
			ScheduleArmorRecovery();
		}
	}

	OnReactionRequested.AddUniqueDynamic(this, &ThisClass::HandleHitReactionSound);
	const UTerGuardMotionData* GuardMotion = GuardMotionData.Get();
	const bool bMovingParryAttack = GuardMotion
		&& CombatHitData.GetReactionStage() != TerCombatGameplayTags::Reaction_Falldown_GuardKnockback_Forced
		&& GuardMotion->AllowsMovingParry(CombatHitData.GetReactionStage());
	TGuardValue<bool> ResolvingMovingParry(bResolvingMovingParryAttack, bMovingParryAttack);
	static const FName RifleShot(TEXT("RifleShot"));
	static const FName MinigunShot(TEXT("MinigunShot"));
	const bool bRangedParryAttack = CombatHitData.GetHitId() == RifleShot || CombatHitData.GetHitId() == MinigunShot;
	TGuardValue<bool> ResolvingRangedParry(bResolvingRangedParryAttack, bRangedParryAttack);
	const bool bBulletSlice = GuardMotion && !GuardMotion->BulletSliceMontages.IsEmpty()
		&& Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard
		&& bRangedParryAttack;
	TGuardValue<bool> ResolvingBulletSlice(bResolvingBulletSlice, bBulletSlice);
	const bool bDirectionalGuard = CombatHitData.UsesAttackDirectionForGuard() && !Resolution.bKilled
		&& (Resolution.DefenseResult == ETerDamageDefenseResult::Guarded
			|| Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard);
	TGuardValue<bool> ResolvingDirectionalGuard(bResolvingDirectionalGuard, bDirectionalGuard);
	{
		TGuardValue<bool> Dive(bResolvingMuleDive, TerPlayerCombatComponentPrivate::IsMuleLaunchHit(CombatHitData));
		Super::HandleDamageResolved(EffectContext, CombatHitData, Resolution);
	}
	if (bDirectionalGuard)
	{
		APawn* Defender = Cast<APawn>(GetOwner());
		ATerPlayerController* Controller = Defender ? Defender->GetController<ATerPlayerController>() : nullptr;
		AActor* Attacker = EffectContext.GetEffectCauser();
		if (!Attacker) Attacker = EffectContext.GetOriginalInstigator();
		if (Controller)
		{
			AActor* FacingTarget = Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard ? Attacker : nullptr;
			Controller->FaceGuardImpact(Defender, -CombatHitData.GetAttackDirection(), FacingTarget);
		}
	}
	ApplyChargeHitFeedback(EffectContext, CombatHitData, Resolution);
	OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleHitReactionSound);
	if (Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard
		&& !Resolution.bKilled && !Resolution.bArmorDepleted && !Resolution.bPoiseBroken)
	{
		UTerTimeControlSubsystem* TimeControl = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>();
		if (TimeControl && GuardMotion)
		{
			const FRuntimeFloatCurve& Curve = bMovingParryAttack
				? GuardMotion->MovingPerfectGuardSlowMotionCurve : GuardMotion->PerfectGuardSlowMotionCurve;
			const float Duration = bMovingParryAttack
				? GuardMotion->MovingPerfectGuardSlowMotionDuration : GuardMotion->PerfectGuardSlowMotionDuration;
			TimeControl->RequestSlowMotion(*Curve.GetRichCurveConst(), Duration);
		}
		PlayDefenseCameraEffect(TerCameraTags::ScreenEffect_Player_Guard_Perfect, 0.0f, bDirectionalGuard);
	}
	else if (Resolution.DefenseResult == ETerDamageDefenseResult::Guarded)
	{
		PlayDefenseCameraEffect(TerCameraTags::ScreenEffect_Player_Guard_Blocked, 0.0f, bDirectionalGuard);
	}
	else if (Resolution.DefenseResult == ETerDamageDefenseResult::None
		&& (Resolution.HealthDamage > 0.0f || Resolution.RegenerativeArmorDamage > 0.0f))
	{
		if (!Resolution.bPoiseBroken && !Resolution.bKilled)
		{
			const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
			if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this); Sound && Character)
			{
				Sound->PlayAtLocation(TerSoundTags::Player_HitNormal, Character->GetActorLocation(), GetOwner());
			}
		}
		APawn* TargetPawn = Cast<APawn>(GetOwner());
		const APlayerController* PlayerController = TargetPawn ? Cast<APlayerController>(TargetPawn->GetController()) : nullptr;
		ATerPlayerCameraManager* Camera = PlayerController ? Cast<ATerPlayerCameraManager>(PlayerController->PlayerCameraManager) : nullptr;
		if (Camera)
		{
			Camera->PlayHitScreenEffect(TargetPawn, EffectContext.GetOriginalInstigator(),
				CombatHitData.GetReactionStage(), Resolution.RegenerativeArmorDamage > 0.0f);
			if (bRegenerativeArmorBrokenByHit)
			{
				// 마지막 재생 장갑을 파괴한 피격은 RegenArmor 피격 연출에 Break 연출을 더한다.
				FTerScreenEffectRequest Request;
				Request.Target = TargetPawn;
				Request.Instigator = EffectContext.GetOriginalInstigator();
				Request.EntryTag = TerCameraTags::ScreenEffect_Player_RegenArmor_Break;
				Camera->PlayScreenEffect(Request);
			}
		}
	}
}

void UTerPlayerCombatComponent::HandleHitReactionSound(const FTerCombatReactionResult Result, const FVector AttackDirection)
{
	const ETerCombatReaction Reaction = Result.Reaction;
	const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	UTerSoundSubsystem* Subsystem = UTerSoundSubsystem::Get(this);
	if (!Character || !Subsystem)
	{
		return;
	}
	FGameplayTag SoundTag;
	switch (Reaction)
	{
	case ETerCombatReaction::PoiseBroken:
		for (FGameplayTag Stage = Result.ReactionStage; Stage.IsValid() && Stage != TerCombatGameplayTags::Reaction_None;
			Stage = TerCombatReactionStages::GetLowerStage(Stage))
		{
			if (Stage == TerCombatGameplayTags::Reaction_Light) SoundTag = TerSoundTags::Player_HitLight;
			else if (Stage == TerCombatGameplayTags::Reaction_Medium) SoundTag = TerSoundTags::Player_HitMedium;
			else if (Stage == TerCombatGameplayTags::Reaction_Large || Stage == TerCombatGameplayTags::Reaction_Falldown)
				SoundTag = TerSoundTags::Player_HitHeavy;
			if (SoundTag.IsValid()) break;
		}
		break;
	default:
		return;
	}
	if (Reaction == ETerCombatReaction::PoiseBroken && SoundTag.IsValid())
	{
		const UTerSoundCatalog* Catalog = Character->SoundCatalogComponent ? Character->SoundCatalogComponent->Catalog.Get() : nullptr;
		if (!Catalog) return;
		TArray<FGameplayTag, TInlineAllocator<3>> Candidates;
		for (const auto& Pair : Catalog->Sounds)
		{
			if (Pair.Value && Pair.Key.RequestDirectParent() == SoundTag)
			{
				Candidates.Add(Pair.Key);
			}
		}
		const int32 Index = UTerUtilLibrary::RandomIndexExcluding(Candidates.Num(), Candidates.Find(LastHitSoundTag));
		if (!Candidates.IsValidIndex(Index)) return;
		SoundTag = Candidates[Index];
		LastHitSoundTag = SoundTag;
	}
	if (SoundTag.IsValid())
	{
		Subsystem->PlayAtLocation(SoundTag, Character->GetActorLocation(), GetOwner());
	}
}

void UTerPlayerCombatComponent::PlayDefenseCameraEffect(FGameplayTag EntryTag, const float PlaybackDuration, const bool bSuppressAlign)
{
	FTerScreenEffectRequest Request;
	Request.Target = Cast<APawn>(GetOwner());
	Request.Instigator = GetOwner();
	Request.EntryTag = EntryTag;
	Request.PlaybackDuration = PlaybackDuration;
	Request.bSuppressAlign = bSuppressAlign;
	const FTerScreenEffectHandle Handle = UTerScreenEffectFunctions::PlayScreenEffect(Request);
	if (EntryTag == TerCameraTags::ScreenEffect_Player_Dodge_Just)
	{
		JustDodgeScreenEffect = Handle;
	}
}

void UTerPlayerCombatComponent::EnterDeath(const FVector& AttackDirection)
{
	ClearMuleDiveLanding();
	StopLightReaction();
	if (!IsDead())
	{
		BroadcastHUDNoise(ETerHUDNoiseEvent::Death);
		if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
		{
			Sound->Play2D(TerSoundTags::Player_Death);
		}
	}
	StopChargePush();
	CancelDodgeSlowMotion();
	EndDodgeInvulnerability();
	ClearArmorRecoveryTimers();
	Super::EnterDeath(AttackDirection);
	// HP 0이 아닌 경로의 사망도 빈사 박동과 지속 연출을 끝내고 HUD에 사망을 알린다.
	UpdateLowHealth();
	RootMotionSuppressions.Reset();
	UpdateRootMotionMode();
}

void UTerPlayerCombatComponent::BroadcastHUDNoise(const ETerHUDNoiseEvent Event)
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->IsLocallyControlled() || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}
	FTerHUDNoiseMessage Message;
	Message.Avatar = GetOwner();
	Message.Event = Event;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_HUD_Noise, Message);
}

void UTerPlayerCombatComponent::ClearOwnedStateTags()
{
	Super::ClearOwnedStateTags();
	if (UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_PerfectGuard, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_DodgeInvulnerable, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_JustDodge, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_GuardRecovery, 0);
	}
}

void UTerPlayerCombatComponent::BeginDodgeInvulnerability(const float DashDuration, const float StartRatio, const float EndRatio)
{
	EndDodgeInvulnerability();
	bDodgeSucceeded = false;
	UWorld* World = GetWorld();
	if (!World || !FMath::IsFinite(DashDuration) || DashDuration <= 0.0f
		|| !FMath::IsFinite(StartRatio) || !FMath::IsFinite(EndRatio))
	{
		return;
	}

	const float Start = FMath::Clamp(StartRatio, 0.0f, 1.0f);
	const float End = FMath::Clamp(EndRatio, 0.0f, 1.0f);
	if (End <= Start)
	{
		return;
	}

	DodgeElapsedTime = 0.0f;
	DodgeInvulnerabilityStartTime = DashDuration * Start;
	DodgeInvulnerabilityEndTime = DashDuration * End;
	if (const ACharacter* Character = Cast<ACharacter>(GetOwner()); Character && Character->HasAuthority())
	{
		const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
		const FTransform Transform(Capsule->GetComponentQuat(), Capsule->GetComponentLocation());
		ATerJustDodgeDetector* Detector = JustDodgeDetector.Get();
		if (!Detector)
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.Owner = GetOwner();
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Detector = World->SpawnActor<ATerJustDodgeDetector>(
				ATerJustDodgeDetector::StaticClass(), Transform, SpawnParams);
			JustDodgeDetector = Detector;
		}
		if (Detector)
		{
			Detector->SetActorTransform(Transform);
			Detector->Initialize(this, Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight());
		}
	}
	SetComponentTickEnabled(true);
	if (DodgeInvulnerabilityStartTime <= 0.0f)
	{
		OpenDodgeInvulnerabilityWindow();
	}
}

void UTerPlayerCombatComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateArmorRecovery();
	if (DodgeInvulnerabilityEndTime > 0.0f)
	{
		DodgeElapsedTime += DeltaTime;
		if (DodgeElapsedTime >= DodgeInvulnerabilityEndTime)
		{
			EndDodgeInvulnerability();
		}
		else if (DodgeElapsedTime >= DodgeInvulnerabilityStartTime && !DodgeInvulnerabilityHandle.IsValid())
		{
			OpenDodgeInvulnerabilityWindow();
		}
	}
}

void UTerPlayerCombatComponent::OpenDodgeInvulnerabilityWindow()
{
	DodgeInvulnerabilityHandle = AddStateWindow(TerCombatGameplayTags::State_DodgeInvulnerable);
	if (ATerJustDodgeDetector* Detector = JustDodgeDetector.Get())
	{
		Detector->SetDetectionEnabled(true);
	}
}

void UTerPlayerCombatComponent::DisableJustDodgeDetector()
{
	if (ATerJustDodgeDetector* Detector = JustDodgeDetector.Get())
	{
		Detector->SetDetectionEnabled(false);
	}
}

void UTerPlayerCombatComponent::DestroyJustDodgeDetector()
{
	if (ATerJustDodgeDetector* Detector = JustDodgeDetector.Get())
	{
		Detector->SetActorEnableCollision(false);
		Detector->Destroy();
	}
	JustDodgeDetector.Reset();
}

void UTerPlayerCombatComponent::EndDodgeInvulnerability()
{
	DisableJustDodgeDetector();
	RemoveStateWindow(DodgeInvulnerabilityHandle);
	DodgeInvulnerabilityHandle.Invalidate();
	DodgeInvulnerabilityEndTime = 0.0f;
	UpdateCombatTickEnabled();
}

bool UTerPlayerCombatComponent::IsDodgeInvulnerable() const
{
	return !IsDead() && HasStateWindow(DodgeInvulnerabilityHandle)
		&& DodgeElapsedTime < DodgeInvulnerabilityEndTime;
}

bool UTerPlayerCombatComponent::TryConfirmJustDodge(
	const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& CombatHitData)
{
	if (bDodgeSucceeded || !IsDodgeInvulnerable() || IsHeavyReacting())
	{
		return false;
	}
#if !UE_BUILD_SHIPPING
	if (CheatMode == 2)
	{
		return false;
	}
#endif
	FTerDamageResolution Resolution;
	Resolution.DefenseResult = ETerDamageDefenseResult::Dodged;
	HandleDamageResolved(EffectContext, CombatHitData, Resolution);
	return bDodgeSucceeded;
}

void UTerPlayerCombatComponent::CancelDodgeSlowMotion()
{
	if (UWorld* World = GetWorld())
	{
		if (UTerTimeControlSubsystem* TimeControl = World->GetSubsystem<UTerTimeControlSubsystem>())
		{
			TimeControl->CancelSlowMotion(DodgeSlowMotionHandle);
		}
	}
	DodgeSlowMotionHandle.Invalidate();
	UTerScreenEffectFunctions::StopScreenEffect(JustDodgeScreenEffect);
	JustDodgeScreenEffect = FTerScreenEffectHandle();
	EndJustDodgeState();
}

// 저스트 회피 슬로모션 동안 State_JustDodge 를 붙여 적 AI 가 저스트 회피 진행 여부를 알 수 있게 한다.
void UTerPlayerCombatComponent::BeginJustDodgeState(const float Duration)
{
	EndJustDodgeState();
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	if (!AbilitySystem || Duration <= 0.0f)
	{
		return;
	}

	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_JustDodge, 1);
	// 슬로모션 길이는 실시간 기준이므로 월드 시간 타이머 대신 실시간 티커로 끝낸다.
	JustDodgeStateTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		JustDodgeStateTickerHandle.Reset();
		EndJustDodgeState();
		return false;
	}), Duration);
}

void UTerPlayerCombatComponent::EndJustDodgeState()
{
	if (JustDodgeStateTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(JustDodgeStateTickerHandle);
		JustDodgeStateTickerHandle.Reset();
	}
	if (UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_JustDodge, 0);
	}
}

bool UTerPlayerCombatComponent::CanEnterGuard() const
{
	const FTerCombatReactionStageDefinition* Definition = TerCombatReactionStages::FindDefinition(GetActiveReactionStage());
	return !IsDead() && (GetActiveReaction() == ETerCombatReaction::None
		|| (GetActiveReaction() == ETerCombatReaction::PoiseBroken
			&& (bChargeReactionCancelable || (Definition && Definition->bCanCancelWithGuard))));
}

bool UTerPlayerCombatComponent::CanCancelReactionWithDash() const
{
	return Super::CanCancelReactionWithDash()
		|| (GetActiveReaction() == ETerCombatReaction::PoiseBroken && bChargeReactionCancelable);
}

bool UTerPlayerCombatComponent::TryInterruptReactionForGuard()
{
	if (!CanEnterGuard())
	{
		return false;
	}
	if (IsReacting())
	{
		FinishReaction();
	}
	return !IsDead() && !IsReacting();
}

// Spear walker의 연속 타격 처리를 위해 작성함
void UTerPlayerCombatComponent::ApplyChargeHitFeedback(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!IsValid(Character) || !Character->HasAuthority() || IsDead()) return;
	
	const FName HitId = CombatHitData.GetHitId();
	const bool bChargeHit = HitId == TEXT("ChargeLoop") || HitId == TEXT("ChargeRepeat");
	const bool bDroneHit = HitId == TEXT("DroneMinigun") || HitId == TEXT("DroneAimedBurst");
	// 실크트랩 근접 거미: 휘청거리며 뒤로 밀린다.
	const bool bSpiderHit = HitId == TEXT("SilkTrapSpiderMelee");
	const bool bDamageApplied = Resolution.HealthDamage > 0.f || Resolution.RegenerativeArmorDamage > 0.f;
	const bool bUnguardedHit = Resolution.DefenseResult == ETerDamageDefenseResult::None && bDamageApplied;
	if (!bUnguardedHit || Resolution.bKilled) return;
	if (TerPlayerCombatComponentPrivate::IsMuleLaunchHit(CombatHitData))
	{
		// Let CharacterMovement carry the capsule through the knockdown montage's airborne beat.
		constexpr float FlightTime = 0.68f;
		constexpr float HorizontalSpeed = 1250.0f;
		const FVector Direction = CombatHitData.GetAttackDirection().GetSafeNormal2D();
		const float RiseSpeed = -0.5f * Character->GetCharacterMovement()->GetGravityZ() * FlightTime;
		StopChargePush();
		UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance();
		if (FAnimMontageInstance* Instance = Anim && MuleDiveMontage ? Anim->GetActiveInstanceForMontage(MuleDiveMontage) : nullptr)
		{
			Instance->PushDisableRootMotion();
			Anim->Montage_SetPlayRate(MuleDiveMontage, TerPlayerCombatComponentPrivate::DiveContactTime / FlightTime);
			Character->LandedDelegate.AddUniqueDynamic(this, &ThisClass::LandMuleDive);
			GetWorld()->GetTimerManager().SetTimer(MuleDiveAirTimer, this, &ThisClass::HoldMuleDivePose, FlightTime, false);
		}
		Character->LaunchCharacter(Direction * HorizontalSpeed + FVector::UpVector * RiseSpeed, true, true);
		return;
	}
	if (!bChargeHit && !bDroneHit && !bSpiderHit) return;
	
	const UAbilitySystemComponent* SourceASC = EffectContext.GetOriginalInstigatorAbilitySystemComponent();
	const ACharacter* Attacker = SourceASC ? Cast<ACharacter>(SourceASC->GetAvatarActor()) : nullptr;
	const UCharacterMovementComponent* AttackerMovement = Attacker ? Attacker->GetCharacterMovement() : nullptr;
	if (bChargeHit && !AttackerMovement) return;
	
	const FVector AttackDirection = CombatHitData.GetAttackDirection();
	const float PushSpeed = bDroneHit ? 900.0f : bSpiderHit ? 700.0f : AttackerMovement->MaxWalkSpeed / 2.f;
	const float PushDuration = bDroneHit || bSpiderHit ? 0.25f : 0.1f;

	const FGameplayTag ReactionStage = CombatHitData.GetReactionStage();
	if (bChargeHit)
	{
		// 연속 타격 도중에도 가드·대시로 경직을 끊고 반응할 수 있게 표시한다.
		TGuardValue<bool> ChargeReactionGuard(bBeginningChargeReaction, true);
		BeginReaction({ ETerCombatReaction::PoiseBroken, ReactionStage }, AttackDirection, nullptr, true);
	}
	// 거미에게 맞으면 경직 게이지와 상관없이 휘청이며 하던 공격이 끊긴다. 휘청이는 중에 또 맞아도 처음부터 다시 하지는 않는다.
	if (bSpiderHit) BeginReaction({ ETerCombatReaction::PoiseBroken, ReactionStage }, AttackDirection, nullptr, false);

	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	const FVector Direction = AttackDirection.GetSafeNormal2D();
	if (!Movement || Direction.IsNearlyZero()) return;
	
	SetRootMotionSuppressed(ETerPlayerRootMotionSuppression::ChargePush, true);
	
	Movement->RemoveRootMotionSource(TEXT("ChargePush"));

	TSharedPtr<FRootMotionSource_ConstantForce> Source = MakeShared<FRootMotionSource_ConstantForce>();
	Source->InstanceName = TEXT("ChargePush");
	Source->AccumulateMode = ERootMotionAccumulateMode::Override;
	Source->Priority = 1000;
	Source->Force = Direction * FMath::Max(0.f, PushSpeed);
	Source->Duration = PushDuration;
	Source->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
	Source->FinishVelocityParams.ClampVelocity = 0.f;

	Movement->ApplyRootMotionSource(Source);
	
	// 후속 피격마다 종료 시간이 갱신됨
	GetWorld()->GetTimerManager().SetTimer(ChargePushEndTimerHandle, this, &ThisClass::StopChargePush, PushDuration, false);
}

void UTerPlayerCombatComponent::HoldMuleDivePose()
{
	if (auto* Character = Cast<ACharacter>(GetOwner()))
	{
		if (auto* Anim = Character->GetMesh()->GetAnimInstance(); Anim && Anim->Montage_IsActive(MuleDiveMontage))
		{
			Anim->Montage_SetPosition(MuleDiveMontage, TerPlayerCombatComponentPrivate::DiveContactTime);
			Anim->Montage_Pause(MuleDiveMontage);
		}
	}
}

void UTerPlayerCombatComponent::LandMuleDive(const FHitResult& Hit)
{
	ClearMuleDiveLanding();
	auto* Character = CastChecked<ACharacter>(GetOwner());
	UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance();
	if (FAnimMontageInstance* Instance = Anim ? Anim->GetActiveInstanceForMontage(MuleDiveMontage) : nullptr)
	{
		Instance->PopDisableRootMotion();
		Anim->Montage_SetPosition(MuleDiveMontage, TerPlayerCombatComponentPrivate::DiveContactTime);
		Anim->Montage_SetPlayRate(MuleDiveMontage, 1.0f);
		Anim->Montage_Resume(MuleDiveMontage);
	}
}

void UTerPlayerCombatComponent::ClearMuleDiveLanding()
{
	if (auto* Character = Cast<ACharacter>(GetOwner()))
		Character->LandedDelegate.RemoveDynamic(this, &ThisClass::LandMuleDive);
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(MuleDiveAirTimer);
}

void UTerPlayerCombatComponent::SetRootMotionSuppressed(ETerPlayerRootMotionSuppression Reason, bool bSuppressed)
{
	if (bSuppressed)
	{
		RootMotionSuppressions.Add(Reason);
	}
	else
	{
		RootMotionSuppressions.Remove(Reason);
	}
	UpdateRootMotionMode();
}

void UTerPlayerCombatComponent::UpdateRootMotionMode()
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	UAnimInstance* AnimInstance = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (AnimInstance)
	{
		AnimInstance->SetRootMotionMode(RootMotionSuppressions.IsEmpty()
			? ERootMotionMode::RootMotionFromMontagesOnly : ERootMotionMode::IgnoreRootMotion);
	}
}

// Spear walker의 연속 타격 처리 종료를 위해 작성함
void UTerPlayerCombatComponent::StopChargePush()
{
	GetWorld()->GetTimerManager().ClearTimer(ChargePushEndTimerHandle);

	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
		{
			Movement->RemoveRootMotionSource(TEXT("ChargePush"));
		}
	}

	SetRootMotionSuppressed(ETerPlayerRootMotionSuppression::ChargePush, false);
}

void UTerPlayerCombatComponent::UpdateCombatTickEnabled()
{
	SetComponentTickEnabled(DodgeInvulnerabilityEndTime > 0.0f || ArmorRecoveryDelayEndTime >= 0.0
		|| NextArmorRecoveryTime >= 0.0 || BrokenArmorRecoveryEndTime >= 0.0);
}

void UTerPlayerCombatComponent::UpdateArmorRecovery()
{
	if (ArmorRecoveryDelayEndTime < 0.0 && NextArmorRecoveryTime < 0.0 && BrokenArmorRecoveryEndTime < 0.0) return;
	if (IsDead())
	{
		ClearArmorRecoveryTimers();
		return;
	}
	auto* Time = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>();
	if (!Time) return;
	const double Now = Time->GetTimeSeconds(ETerTimeBasis::Player);
	if (BrokenArmorRecoveryEndTime >= 0.0 && Now >= BrokenArmorRecoveryEndTime)
	{
		BrokenArmorRecoveryEndTime = -1.0;
		RecoverBrokenArmor();
	}
	if (ArmorRecoveryDelayEndTime >= 0.0 && Now >= ArmorRecoveryDelayEndTime)
	{
		ArmorRecoveryDelayEndTime = -1.0;
		BeginArmorRecovery();
	}
	while (NextArmorRecoveryTime >= 0.0 && Now >= NextArmorRecoveryTime)
	{
		NextArmorRecoveryTime += FMath::Max(0.01f, ArmorRecoveryTickInterval);
		RecoverArmorTick();
	}
	UpdateCombatTickEnabled();
}

void UTerPlayerCombatComponent::ScheduleArmorRecovery()
{
	ClearArmorRecoveryTimers();
	if (ArmorRecoveryDelay <= 0.0f)
	{
		BeginArmorRecovery();
		return;
	}
	if (auto* Time = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
	{
		ArmorRecoveryDelayEndTime = Time->GetTimeSeconds(ETerTimeBasis::Player) + ArmorRecoveryDelay;
		UpdateCombatTickEnabled();
	}
}

void UTerPlayerCombatComponent::BeginArmorRecovery()
{
	if (IsDead() || bRegenerativeArmorBroken) return;
	if (auto* Time = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
	{
		NextArmorRecoveryTime = Time->GetTimeSeconds(ETerTimeBasis::Player) + FMath::Max(0.01f, ArmorRecoveryTickInterval);
		UpdateCombatTickEnabled();
	}
}

void UTerPlayerCombatComponent::RecoverArmorTick()
{
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	if (!AbilitySystem || IsDead() || bRegenerativeArmorBroken)
	{
		ClearArmorRecoveryTimers();
		return;
	}

	const float MaxArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	const float CurrentArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	// 기본 재생률(최대 실드 비율)에 스킬 보너스 %p를 더한다.
	const float RatePerSecond = FMath::Max(0.0f, ArmorRecoveryRatePerSecond + AbilitySystem->GetNumericAttribute(
		UTerPlayerAttributeSet::GetRegenerativeArmorRecoveryRateBonusPercentAttribute()) / 100.0f);
	const float RecoveredArmor = FMath::Min(
		MaxArmor,
		CurrentArmor + MaxArmor * RatePerSecond * FMath::Max(0.01f, ArmorRecoveryTickInterval));
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), RecoveredArmor);
	if (CurrentArmor <= 0.0f && RecoveredArmor > 0.0f)
	{
		if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this); Sound && GetOwner())
		{
			Sound->PlayAtLocation(TerSoundTags::Player_Shield_RestoreStart, GetOwner()->GetActorLocation(), GetOwner());
		}
		// 비어 있던 재생 장갑이 다시 차오르기 시작하는 시점이다.
		PlayDefenseCameraEffect(TerCameraTags::ScreenEffect_Player_RegenArmor_Restore);
	}
	if (RecoveredArmor >= MaxArmor)
	{
		ClearArmorRecoveryTimers();
		if (CurrentArmor < MaxArmor)
		{
			if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this); Sound && GetOwner())
			{
				Sound->PlayAtLocation(TerSoundTags::Player_Shield_Full, GetOwner()->GetActorLocation(), GetOwner());
			}
		}
	}
}

void UTerPlayerCombatComponent::RecoverBrokenArmor()
{
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	if (!AbilitySystem || IsDead())
	{
		return;
	}

	const float MaxArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	const float CurrentArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	const float FirstRecoveryBonusPercent = AbilitySystem->GetNumericAttribute(
		UTerPlayerAttributeSet::GetRegenerativeArmorFirstRecoveryBonusPercentAttribute());
	// 최대 실드 기준 보너스를 임시로 합연산 적용한다. 기본 50%에 20%p를 더하면 첫 충전량은 70%다.
	const float RecoveryRatio = FMath::Clamp(BrokenArmorRecoveryRatio + FirstRecoveryBonusPercent / 100.0f, 0.0f, 1.0f);
	const float RecoveredArmor = FMath::Max(CurrentArmor, MaxArmor * RecoveryRatio);
	AbilitySystem->SetNumericAttributeBase(
		UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(),
		RecoveredArmor);
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this); Sound && GetOwner())
	{
		if (CurrentArmor <= 0.0f && RecoveredArmor > 0.0f)
		{
			Sound->PlayAtLocation(TerSoundTags::Player_Shield_RestoreStart, GetOwner()->GetActorLocation(), GetOwner());
		}
		if (CurrentArmor < MaxArmor && RecoveredArmor >= MaxArmor)
		{
			Sound->PlayAtLocation(TerSoundTags::Player_Shield_Full, GetOwner()->GetActorLocation(), GetOwner());
		}
	}
	if (CurrentArmor <= 0.0f && RecoveredArmor > 0.0f)
	{
		// 파괴 대기가 끝나 재생 장갑이 다시 차오르기 시작하는 시점이다.
		PlayDefenseCameraEffect(TerCameraTags::ScreenEffect_Player_RegenArmor_Restore);
	}
	bRegenerativeArmorBroken = false;
	BeginArmorRecovery();
}

void UTerPlayerCombatComponent::ClearArmorRecoveryTimers()
{
	ArmorRecoveryDelayEndTime = -1.0;
	NextArmorRecoveryTime = -1.0;
	BrokenArmorRecoveryEndTime = -1.0;
	UpdateCombatTickEnabled();
}

bool UTerPlayerCombatComponent::TryConfirmWarningJustDodge(AActor* Attacker, const FVector& AttackDirection)
{
	if (!IsValid(Attacker) || !GetOwner() || !GetOwner()->HasAuthority()
		|| !GetInitializedAbilitySystem() || IsDead() || IsHeavyReacting())
	{
		return false;
	}

#if !UE_BUILD_SHIPPING
	if (CheatMode == 2) return false;
#endif

	if (bDodgeSucceeded) return true;

	FTerGameplayEffectContext EffectContext;
	EffectContext.AddInstigator(Attacker, Attacker);

	FTerCombatHitData HitData;
	HitData.SetAttackDirection(AttackDirection);

	FTerDamageResolution Resolution;
	Resolution.DefenseResult = ETerDamageDefenseResult::Dodged;
	HandleDamageResolved(EffectContext, HitData, Resolution);
	return bDodgeSucceeded;
}
