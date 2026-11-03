#include "Boss/Crunch/TerCrunchBossCharacter.h"
#include "Boss/Crunch/TerCrunchIntroComponent.h"

#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Animation/AnimInstance.h"
#include "Boss/TerBossAttributeSet.h"
#include "Boss/TerBossGameplayTags.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "GameplayEffect.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicalAnimationComponent.h"
#include "Physics/TerPhysics.h"
#include "Sound/TerSoundSubsystem.h"
#include "Sound/SoundBase.h"
#include "VFX/TerFluidInteractionComponent.h"
#include "VFX/TerDamageVFXComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

bool ACrunchBossCharacter::IsFlamePunchActive() const
{
	return bEnableFlamePunch && Attributes && Attributes->GetHealth() > 0.0f
		&& Attributes->GetMaxHealth() > 0.0f
		&& Attributes->GetHealth() <= Attributes->GetMaxHealth() * FlamePunchHealthThreshold;
}

namespace CrunchBossCharacterPrivate
{
	const FName TorsoBody(TEXT("spine_03"));
	const FName EngineLoopSockets[] = { TEXT("Muzzle_01"), TEXT("Muzzle_02") };
	struct FCrunchHitLimb
	{
		EAIHitRegion Region;
		FName Body;
		FName Tip;
		float Side;
	};
	const FCrunchHitLimb HitLimbs[] =
	{
		{ EAIHitRegion::LeftArm, TEXT("upperarm_l"), TEXT("hand_l"), -1.0f },
		{ EAIHitRegion::RightArm, TEXT("upperarm_r"), TEXT("hand_r"), 1.0f },
		{ EAIHitRegion::LeftLeg, TEXT("thigh_l"), TEXT("foot_l"), -1.0f },
		{ EAIHitRegion::RightLeg, TEXT("thigh_r"), TEXT("foot_r"), 1.0f }
	};
#if !UE_BUILD_SHIPPING
	TAutoConsoleVariable<int32> CVarCrunchHitFeedbackTrace(TEXT("ter.CrunchHitFeedback.Trace"), 0,
		TEXT("Log Crunch limb physics and evaluated bones during hit feedback."));
#endif
}

ACrunchBossCharacter::ACrunchBossCharacter()
{
	CrunchIntro = CreateDefaultSubobject<UTerCrunchIntroComponent>(TEXT("CrunchIntro"));
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	HitPhysicalAnimation = CreateDefaultSubobject<UPhysicalAnimationComponent>(TEXT("HitPhysicalAnimation"));
	FluidInteraction = CreateDefaultSubobject<UTerFluidInteractionComponent>(TEXT("FluidInteraction"));
	DamageVFX = CreateDefaultSubobject<UTerDamageVFXComponent>(TEXT("DamageVFX"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> FaultSystem(TEXT("/Game/Ter/VFX/Boss_Crunch/Groggy/NS_TerGroggy_JointFault"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> SmokeSystem(TEXT("/Game/Ter/VFX/Boss_Crunch/Reusable/Malfunction/NS_TerBlackMachinerySmoke"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> OilSystem(TEXT("/Game/Ter/VFX/Boss_Crunch/Reusable/Malfunction/NS_TerViscousOilLeak"));
	auto AddGroggyEffect = [this](FName Name, UNiagaraSystem* System, FName Socket,
		const FVector& Offset, float Scale)
	{
		UNiagaraComponent* Effect = CreateDefaultSubobject<UNiagaraComponent>(Name);
		Effect->SetupAttachment(GetMesh(), Socket);
		Effect->SetRelativeLocation(Offset);
		Effect->SetRelativeScale3D(FVector(Scale));
		Effect->SetAutoActivate(false);
		Effect->SetAsset(System);
		GroggyEffects.Add(Effect);
	};
	AddGroggyEffect(TEXT("Groggy_LeftShoulder"), FaultSystem.Object, TEXT("clavicle_l"), FVector(6.6f, 8.2f, 13.7f), 1.0f);
	AddGroggyEffect(TEXT("Groggy_RightElbow"), FaultSystem.Object, TEXT("lowerarm_r"), FVector(-10.1f, -2.1f, 14.7f), 0.9f);
	AddGroggyEffect(TEXT("Groggy_Chest"), FaultSystem.Object, TEXT("Chest"), FVector(18.5f, -18.8f, 16.4f), 1.65f);
	AddGroggyEffect(TEXT("Groggy_BackSmoke"), SmokeSystem.Object, TEXT("FX_UltSteam_Back"), FVector::ZeroVector, 1.0f);
	AddGroggyEffect(TEXT("Groggy_LeftArmEmbers"), FaultSystem.Object, TEXT("lowerarm_l"), FVector(28, 0, -20), 0.55f);
	AddGroggyEffect(TEXT("Groggy_RightArmEmbers"), FaultSystem.Object, TEXT("lowerarm_r"), FVector(-28, 0, -20), 0.55f);
	AddGroggyEffect(TEXT("Groggy_LeftOilLeak"), OilSystem.Object, TEXT("lowerarm_l"), FVector(35.5f, -10.3f, -20.2f), 1.0f);
	AddGroggyEffect(TEXT("Groggy_RightOilLeak"), OilSystem.Object, TEXT("lowerarm_r"), FVector(-36.5f, 8.2f, -17.8f), 1.0f);
	// 애니메이션을 따르는 부착만 사용한다. 적중 부위는 뼈 조회 없이 박스의 Region으로 반환한다.
	auto AddHurtbox = [this](FName Name, EAIHitRegion Region, FName Socket,
		const FVector& Extent, const FVector& Offset)
	{
		UAIHurtboxComponent* Box = CreateDefaultSubobject<UAIHurtboxComponent>(Name);
		Box->Region = Region;
		Box->SetupAttachment(GetMesh(), Socket);
		Box->SetBoxExtent(Extent, false);
		Box->SetRelativeLocation(Offset);
		Hurtboxes.Add(Box);
	};
	AddHurtbox(TEXT("Hurtbox_Body"), EAIHitRegion::Body, TEXT("spine_03"), FVector(62, 42, 42), FVector(-10, 8, 0));
	AddHurtbox(TEXT("Hurtbox_Head"), EAIHitRegion::Head, TEXT("head"), FVector(22, 22, 22), FVector(12, 0, 0));
	AddHurtbox(TEXT("Hurtbox_UpperArm_L"), EAIHitRegion::LeftArm, TEXT("upperarm_l"), FVector(30, 25, 25), FVector(25, 0, 0));
	AddHurtbox(TEXT("Hurtbox_UpperArm_R"), EAIHitRegion::RightArm, TEXT("upperarm_r"), FVector(30, 25, 25), FVector(-25, 0, 0));
	AddHurtbox(TEXT("Hurtbox_Forearm_L"), EAIHitRegion::LeftArm, TEXT("lowerarm_l"), FVector(48, 31, 31), FVector(40, 0, 0));
	AddHurtbox(TEXT("Hurtbox_Forearm_R"), EAIHitRegion::RightArm, TEXT("lowerarm_r"), FVector(48, 31, 31), FVector(-40, 0, 0));
	AddHurtbox(TEXT("Hurtbox_Leg_L"), EAIHitRegion::LeftLeg, TEXT("thigh_l"), FVector(62, 24, 24), FVector(-55, 0, 0));
	AddHurtbox(TEXT("Hurtbox_Leg_R"), EAIHitRegion::RightLeg, TEXT("thigh_r"), FVector(62, 24, 24), FVector(55, 0, 0));
}

void ACrunchBossCharacter::BeginPlay()
{
	Super::BeginPlay();
	DamageVFX->Initialize(GetMesh());
	// 캐릭터와 겹쳐도 보스가 밀려나지 않게 한다. 지형 겹침 보정은 유지한다.
	GetCharacterMovement()->MaxDepenetrationWithPawn = 0.0f;
	GetCharacterMovement()->MaxDepenetrationWithPawnAsProxy = 0.0f;
	// 이동 캡슐이 Hurtbox보다 먼저 공격 적중을 소비하지 않도록 한다.
	GetCapsuleComponent()->SetCollisionResponseToChannel(TerObjectType::Attack, ECR_Ignore);
	USkeletalMeshComponent* BossMesh = GetMesh();
	if (GetNetMode() != NM_DedicatedServer)
	{
		const int32 ArmSlot = BossMesh->GetMaterialIndex(TEXT("M02_forearms"));
		if (ArmSlot != INDEX_NONE)
		{
			ArmGlowMaterial = BossMesh->CreateDynamicMaterialInstance(ArmSlot);
			if (ArmGlowMaterial)
			{
				ArmGlowMaterial->SetScalarParameterValue(TEXT("isEmpowered"), 0.0f);
				ArmLightIntensity = ArmGlowMaterial->K2_GetScalarParameterValue(TEXT("Light Source Intensity"));
			}
		}
		const int32 HeadSlot = BossMesh->GetMaterialIndex(TEXT("M06_head"));
		if (HeadSlot != INDEX_NONE)
		{
			HeadGlowMaterial = BossMesh->CreateDynamicMaterialInstance(HeadSlot);
			if (HeadGlowMaterial) { HeadGlowColor = HeadGlowMaterial->K2_GetVectorParameterValue(TEXT("Iris Color")); }
		}
		OnRep_ArmGlowActive();
		OnRep_GroggyGlowSuppressed();
	}
	CombatComponent->OnReactionRequested.AddDynamic(this, &ThisClass::HandleGlowReaction);
	CombatComponent->OnReactionFinished.AddDynamic(this, &ThisClass::HandleGlowReactionFinished);
	if (UAnimInstance* AnimInstance = BossMesh->GetAnimInstance())
	{
		AnimInstance->OnMontageSectionChanged.AddDynamic(this, &ThisClass::HandleGlowMontageSection);
	}
	BossMesh->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	BossMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	BossMesh->SetAllBodiesSimulatePhysics(false);
	BossMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	HitPhysicalAnimation->SetSkeletalMeshComponent(BossMesh);
	FPhysicalAnimationData Drive;
	Drive.bIsLocalSimulation = true;
	Drive.OrientationStrength = 1500.0f;
	Drive.AngularVelocityStrength = 100.0f;
	for (const CrunchBossCharacterPrivate::FCrunchHitLimb& Limb : CrunchBossCharacterPrivate::HitLimbs)
	{
		HitPhysicalAnimation->ApplyPhysicalAnimationSettingsBelow(Limb.Body, Drive);
	}
	HitPhysicalAnimation->ApplyPhysicalAnimationSettings(CrunchBossCharacterPrivate::TorsoBody, Drive);
}

bool ACrunchBossCharacter::TryStartCombatIntro(AActor* Target)
{
	return CrunchIntro && CrunchIntro->TryStart(Target);
}

void ACrunchBossCharacter::OnCombatStateChanged(bool bInCombat)
{
	Super::OnCombatStateChanged(bInCombat);
	if (!bInCombat && CrunchIntro)
	{
		CrunchIntro->CancelIntro();
	}
	if (!HasAuthority() || bArmGlowActive == bInCombat) { return; }
	bArmGlowActive = bInCombat;
	OnRep_ArmGlowActive();
	ForceNetUpdate();
}

void ACrunchBossCharacter::OnRep_ArmGlowActive()
{
	UpdateEngineLoopSound();
	if (!ArmGlowMaterial && !HeadGlowMaterial) { return; }
	ArmGlowStartAlpha = ArmGlowAlpha;
	ArmGlowStartTime = GetWorld()->GetTimeSeconds();
	GetWorldTimerManager().SetTimer(ArmGlowTimer, this, &ThisClass::UpdateArmGlow, 1.0f / 60.0f, true);
	UpdateArmGlow();
}

void ACrunchBossCharacter::OnRep_GroggyGlowSuppressed()
{
	if (GetNetMode() == NM_DedicatedServer) { return; }
	UpdateEngineLoopSound();
	for (UNiagaraComponent* Effect : GroggyEffects)
	{
		if (!Effect) { continue; }
		if (bGroggyGlowSuppressed && !IsDead())
		{
			Effect->Activate(true);
			if (Effect->GetFName() == TEXT("Groggy_LeftArmEmbers") || Effect->GetFName() == TEXT("Groggy_RightArmEmbers"))
			{
				Effect->SetEmitterEnable(TEXT("NE_TerGroggy_ElectricArc"), false);
			}
		}
		else { Effect->Deactivate(); }
	}
	if (!ArmGlowMaterial && !HeadGlowMaterial) { return; }
	GroggyGlowStartAlpha = GroggyGlowAlpha;
	GroggyGlowStartTime = GetWorld()->GetTimeSeconds();
	GetWorldTimerManager().SetTimer(ArmGlowTimer, this, &ThisClass::UpdateArmGlow, 1.0f / 60.0f, true);
	UpdateArmGlow();
}

void ACrunchBossCharacter::SetGroggyGlowSuppressed(bool bSuppressed)
{
	if (!HasAuthority() || bGroggyGlowSuppressed == bSuppressed) { return; }
	bGroggyGlowSuppressed = bSuppressed;
	OnRep_GroggyGlowSuppressed();
	ForceNetUpdate();
}

void ACrunchBossCharacter::HandleGlowReaction(FTerCombatReactionResult Result, FVector AttackDirection)
{
	if (Result.Reaction == ETerCombatReaction::Death) { UpdateEngineLoopSound(); }
	// Armor depletion plays the long groggy montage; ordinary hit flinches keep their lights.
	if (Result.Reaction == ETerCombatReaction::ArmorDepleted && CombatComponent->GetActiveReaction() == Result.Reaction)
	{
		SetGroggyGlowSuppressed(true);
	}
}

void ACrunchBossCharacter::HandleGlowReactionFinished(FTerCombatReactionResult Result)
{
	if (Result.Reaction == ETerCombatReaction::ArmorDepleted && !IsDead())
	{
		// A replacement groggy starts after the old reaction's finish callbacks return.
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (HasActorBegunPlay() && !IsDead() && CombatComponent->GetActiveReaction() != ETerCombatReaction::ArmorDepleted)
			{
				SetGroggyGlowSuppressed(false);
			}
		}));
	}
	if (IsDead())
	{
		for (UNiagaraComponent* Effect : GroggyEffects) { if (Effect) { Effect->Deactivate(); } }
	}
}

void ACrunchBossCharacter::HandleGlowMontageSection(UAnimMontage* Montage, FName SectionName, bool bLooped)
{
	if (CombatComponent->GetActiveReaction() == ETerCombatReaction::ArmorDepleted
		&& !IsDead() && SectionName == TEXT("Recover")
		&& GetMesh()->GetAnimInstance()->GetCurrentActiveMontage() == Montage)
	{
		SetGroggyGlowSuppressed(false);
	}
}

void ACrunchBossCharacter::UpdateEngineLoopSound()
{
	if (!HasActorBegunPlay() || GetNetMode() == NM_DedicatedServer) { return; }
	const bool bShouldPlay = bArmGlowActive && !bGroggyGlowSuppressed && !IsDead();
	if (bEngineSoundActive == bShouldPlay) { return; }
	bEngineSoundActive = bShouldPlay;
	GetWorldTimerManager().ClearTimer(EngineLoopCrossfadeTimer);
	PendingEngineStartSounds = 0;
	for (TWeakObjectPtr<UAudioComponent>& Component : EngineTransitionSoundComponents)
	{
		if (UAudioComponent* Sound = Component.Get())
		{
			Sound->OnAudioFinished.RemoveDynamic(this, &ThisClass::HandleEngineStartSoundFinished);
			Sound->Stop();
		}
		Component.Reset();
	}
	for (TWeakObjectPtr<UAudioComponent>& Component : EngineLoopSoundComponents)
	{
		if (UAudioComponent* Sound = Component.Get()) { Sound->Stop(); }
		Component.Reset();
	}
#if !UE_BUILD_SHIPPING
	UE_LOG(LogTemp, Log, TEXT("[CrunchEngineAudio] time=%.3f boss=%s state=%s armActive=%d groggySuppressed=%d armAlpha=%.3f groggyAlpha=%.3f"),
		GetWorld()->GetTimeSeconds(), *GetName(), bShouldPlay ? TEXT("On") : TEXT("Off"),
		bArmGlowActive, bGroggyGlowSuppressed, ArmGlowAlpha, GroggyGlowAlpha);
#endif
	float StartSoundDuration = 0.0f;
	if (UTerSoundSubsystem* Subsystem = UTerSoundSubsystem::Get(this))
	{
		const FGameplayTag SoundTag = bShouldPlay ? BossGameplayTags::Sound_Crunch_EngineHumbleOn
			: BossGameplayTags::Sound_Crunch_EngineHumbleOff;
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(EngineTransitionSoundComponents); ++Index)
		{
			UAudioComponent* Sound = Subsystem->SpawnAttached(SoundTag, GetMesh(),
				CrunchBossCharacterPrivate::EngineLoopSockets[Index]);
			EngineTransitionSoundComponents[Index] = Sound;
			if (bShouldPlay && Sound)
			{
				++PendingEngineStartSounds;
				Sound->OnAudioFinished.AddDynamic(this, &ThisClass::HandleEngineStartSoundFinished);
				if (USoundBase* Asset = Sound->GetSound(); Asset && !Asset->IsLooping())
				{
					const float Duration = Asset->GetDuration();
					if (FMath::IsFinite(Duration)) { StartSoundDuration = FMath::Max(StartSoundDuration, Duration); }
				}
			}
		}
	}
	const float FadeDuration = FMath::Clamp(EngineLoopCrossfadeDuration, 0.0f, StartSoundDuration);
	if (bShouldPlay && PendingEngineStartSounds > 0 && FadeDuration > 0.0f)
	{
		GetWorldTimerManager().SetTimer(EngineLoopCrossfadeTimer, FTimerDelegate::CreateWeakLambda(this, [this, FadeDuration]()
		{
			PendingEngineStartSounds = 0;
			for (TWeakObjectPtr<UAudioComponent>& Component : EngineTransitionSoundComponents)
			{
				if (UAudioComponent* Sound = Component.Get())
				{
					Sound->OnAudioFinished.RemoveDynamic(this, &ThisClass::HandleEngineStartSoundFinished);
					Sound->FadeOut(FadeDuration, 0.0f);
				}
			}
			StartEngineLoopSounds(FadeDuration);
		}), FMath::Max(UE_SMALL_NUMBER, StartSoundDuration - FadeDuration), false);
	}
	if (bShouldPlay && PendingEngineStartSounds == 0) { StartEngineLoopSounds(); }
}

void ACrunchBossCharacter::HandleEngineStartSoundFinished()
{
	if (PendingEngineStartSounds > 0 && --PendingEngineStartSounds == 0)
	{
		GetWorldTimerManager().ClearTimer(EngineLoopCrossfadeTimer);
		StartEngineLoopSounds();
	}
}

void ACrunchBossCharacter::StartEngineLoopSounds(float FadeDuration)
{
	if (!HasActorBegunPlay() || !bEngineSoundActive || !bArmGlowActive || bGroggyGlowSuppressed || IsDead()) { return; }
	if (UTerSoundSubsystem* Subsystem = UTerSoundSubsystem::Get(this))
	{
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(EngineLoopSoundComponents); ++Index)
		{
			TWeakObjectPtr<UAudioComponent>& Component = EngineLoopSoundComponents[Index];
			if (Component.IsValid() && Component->IsPlaying()) { continue; }
			Component = Subsystem->SpawnAttached(BossGameplayTags::Sound_Crunch_EngineHumbleLoop,
				GetMesh(), CrunchBossCharacterPrivate::EngineLoopSockets[Index]);
			if (Component.IsValid() && FadeDuration > 0.0f) { Component->FadeIn(FadeDuration); }
		}
	}
}

void ACrunchBossCharacter::UpdateArmGlow()
{
	const float Progress = ArmGlowFadeDuration > 0.0f
		? FMath::Clamp(static_cast<float>(GetWorld()->GetTimeSeconds() - ArmGlowStartTime) / ArmGlowFadeDuration, 0.0f, 1.0f) : 1.0f;
	ArmGlowAlpha = FMath::Lerp(ArmGlowStartAlpha, bArmGlowActive ? 1.0f : 0.0f, FMath::SmoothStep(0.0f, 1.0f, Progress));
	const float GroggyDuration = bGroggyGlowSuppressed ? GroggyGlowFadeOutDuration : GroggyGlowFadeInDuration;
	const float GroggyProgress = GroggyDuration > 0.0f
		? FMath::Clamp(static_cast<float>(GetWorld()->GetTimeSeconds() - GroggyGlowStartTime) / GroggyDuration, 0.0f, 1.0f) : 1.0f;
	GroggyGlowAlpha = FMath::Lerp(GroggyGlowStartAlpha, bGroggyGlowSuppressed ? 0.0f : 1.0f,
		FMath::SmoothStep(0.0f, 1.0f, GroggyProgress));
	if (ArmGlowMaterial)
	{
		ArmGlowMaterial->SetScalarParameterValue(TEXT("isEmpowered"), ArmGlowAlpha);
		ArmGlowMaterial->SetScalarParameterValue(TEXT("Light Source Intensity"), ArmLightIntensity * GroggyGlowAlpha);
	}
	if (HeadGlowMaterial) { HeadGlowMaterial->SetVectorParameterValue(TEXT("Iris Color"), HeadGlowColor * GroggyGlowAlpha); }
	if (Progress >= 1.0f && GroggyProgress >= 1.0f) { GetWorldTimerManager().ClearTimer(ArmGlowTimer); }
}

void ACrunchBossCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ACrunchBossCharacter, bArmGlowActive);
	DOREPLIFETIME(ACrunchBossCharacter, bGroggyGlowSuppressed);
}

void ACrunchBossCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEngineSoundActive = false;
	GetWorldTimerManager().ClearTimer(EngineLoopCrossfadeTimer);
	PendingEngineStartSounds = 0;
	for (TWeakObjectPtr<UAudioComponent>& Component : EngineTransitionSoundComponents)
	{
		if (UAudioComponent* Sound = Component.Get())
		{
			Sound->OnAudioFinished.RemoveDynamic(this, &ThisClass::HandleEngineStartSoundFinished);
			Sound->Stop();
		}
		Component.Reset();
	}
	for (TWeakObjectPtr<UAudioComponent>& Component : EngineLoopSoundComponents)
	{
		if (UAudioComponent* Sound = Component.Get()) { Sound->Stop(); }
		Component.Reset();
	}
	GetWorldTimerManager().ClearTimer(ArmGlowTimer);
	CombatComponent->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleGlowReaction);
	CombatComponent->OnReactionFinished.RemoveDynamic(this, &ThisClass::HandleGlowReactionFinished);
	if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
	{
		AnimInstance->OnMontageSectionChanged.RemoveDynamic(this, &ThisClass::HandleGlowMontageSection);
	}
	Super::EndPlay(EndPlayReason);
}

bool ACrunchBossCharacter::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	const float HealthBefore = Attributes->GetHealth();
	const bool bResolved = Super::ReceiveCombatHit(Request);
	// 추가 Hurtbox 접촉은 HP를 다시 깎지 않고 기존 타격량으로 물리 반응만 재생한다.
	const float HealthDamage = Request.bArmorOnly && Request.SwingTargetState.IsValid()
		? Request.SwingTargetState->ArmorDamage : FMath::Max(0.0f, HealthBefore - Attributes->GetHealth());
	const FGameplayEffectSpecHandle& HitSpec = Request.DamageSpec.IsValid() ? Request.DamageSpec
		: Request.PoiseDamageSpec;
	const FTerGameplayEffectContext* Context = Request.bArmorOnly
		? FTerGameplayEffectContext::Extract(Request.ArmorHitContext)
		: (HitSpec.IsValid() ? FTerGameplayEffectContext::Extract(HitSpec.Data->GetContext()) : nullptr);
	const FHitResult* Hit = Context ? Context->GetHitResult() : nullptr;
	if (bResolved && !Request.bArmorOnly)
	{
		DamageVFX->ProcessHealthDamage(HealthBefore, Attributes->GetHealth(), Attributes->GetMaxHealth(), Hit);
	}
	const EAIHitRegion Region = Hit ? UAIHurtboxComponent::GetHitRegion(*Hit) : EAIHitRegion::Unknown;
	USkeletalMeshComponent* BossMesh = GetMesh();
	int32 LimbIndex = INDEX_NONE;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(CrunchBossCharacterPrivate::HitLimbs); ++Index)
	{
		if (CrunchBossCharacterPrivate::HitLimbs[Index].Region == Region) { LimbIndex = Index; break; }
	}
	const FName TargetBody = LimbIndex != INDEX_NONE ? CrunchBossCharacterPrivate::HitLimbs[LimbIndex].Body : NAME_None;
	FBodyInstance* Body = LimbIndex != INDEX_NONE ? BossMesh->GetBodyInstance(TargetBody) : nullptr;
	const float DeltaSpeed = HitVelocityChangeAtReferenceDamage * HealthDamage / FMath::Max(HitReferenceDamage, UE_SMALL_NUMBER);
	const FVector Direction = LimbIndex != INDEX_NONE ? GetActorRightVector() * CrunchBossCharacterPrivate::HitLimbs[LimbIndex].Side : FVector::ZeroVector;
	const FName ImpulseBone = Region == EAIHitRegion::LeftLeg ? FName(TEXT("calf_l"))
		: (Region == EAIHitRegion::RightLeg ? FName(TEXT("calf_r"))
			: (LimbIndex != INDEX_NONE ? CrunchBossCharacterPrivate::HitLimbs[LimbIndex].Tip : NAME_None));
	const FVector ApplicationPoint = LimbIndex != INDEX_NONE ? BossMesh->GetSocketLocation(ImpulseBone) : FVector::ZeroVector;
	const TCHAR* Result;
	if (!bResolved) Result = TEXT("Rejected");
	else if (IsDead()) Result = TEXT("Dead");
	else if (CombatComponent->IsReacting()) Result = TEXT("CombatReaction");
	else if (!Hit) Result = TEXT("NoHitResult");
	else if (LimbIndex == INDEX_NONE) Result = TEXT("OtherRegion");
	else if (HealthDamage <= 0.0f) Result = TEXT("NoHealthDamage");
	else if (!Body) Result = TEXT("MissingBody");
	else if (DeltaSpeed <= 0.0f) Result = TEXT("ZeroSpeed");
	else
	{
		BossMesh->SetAllBodiesBelowSimulatePhysics(TargetBody, true);
		if (Region == EAIHitRegion::LeftLeg || Region == EAIHitRegion::RightLeg)
		{
			// 발은 애니메이션 위치를 유지해 다리 반동에 따라 휘둘리지 않게 한다.
			BossMesh->SetAllBodiesBelowSimulatePhysics(CrunchBossCharacterPrivate::HitLimbs[LimbIndex].Tip, false);
		}
		BossMesh->SetAllBodiesBelowPhysicsBlendWeight(TargetBody, RightArmHitBlendWeight);
		// 위치 지정 충격에는 bVelChange가 없어 질량 * 속도 변화량으로 변환한다.
		// 팔은 손, 다리는 무릎 위치에서 바깥쪽으로 밀고 드라이브로 복귀한다.
		BossMesh->AddImpulseAtLocation(Direction * Body->GetBodyMass() * DeltaSpeed,
			ApplicationPoint, TargetBody);
		LimbHitRemaining[LimbIndex] = RightArmHitDuration;
		// 몸통 반동 중에는 추가 접촉으로 충격을 겹쳐 쌓지 않는다.
		if (TorsoHitRemaining <= 0.0f)
		{
			if (FBodyInstance* Torso = BossMesh->GetBodyInstance(CrunchBossCharacterPrivate::TorsoBody))
			{
				const FTerCombatHitData* HitData = Context->GetCombatHitData();
				FVector TorsoDirection = HitData ? HitData->GetAttackDirection().GetSafeNormal2D() : FVector::ZeroVector;
				if (TorsoDirection.IsNearlyZero()) { TorsoDirection = -GetActorForwardVector(); }
				// 척추 아래 전체를 켜면 팔의 독립 반응까지 덮어쓰므로 몸통 바디 하나만 제어한다.
				BossMesh->SetBodySimulatePhysics(CrunchBossCharacterPrivate::TorsoBody, true);
				Torso->PhysicsBlendWeight = RightArmHitBlendWeight * TorsoHitBlendScale;
				BossMesh->AddImpulseAtLocation(TorsoDirection * Torso->GetBodyMass() * DeltaSpeed * TorsoHitVelocityScale,
					BossMesh->GetSocketLocation(CrunchBossCharacterPrivate::TorsoBody) + GetActorUpVector() * 25.0f,
					CrunchBossCharacterPrivate::TorsoBody);
				TorsoHitRemaining = RightArmHitDuration;
			}
		}
		SetActorTickEnabled(true);
		Result = TEXT("Applied");
	}
#if !UE_BUILD_SHIPPING
	if (CrunchBossCharacterPrivate::CVarCrunchHitFeedbackTrace.GetValueOnGameThread() != 0 && LimbIndex != INDEX_NONE)
	{
		const FTransform Pelvis = BossMesh->GetBoneTransform(BossMesh->GetBoneIndex(TEXT("pelvis")));
		const FVector Tip = BossMesh->GetBoneTransform(BossMesh->GetBoneIndex(CrunchBossCharacterPrivate::HitLimbs[LimbIndex].Tip)).GetLocation();
		UE_LOG(LogTemp, Log, TEXT("[CrunchHitFeedbackPose] boss=%s result=%s targetBody=%s tipInPelvis=%s pelvisWorld=%s"),
			*GetName(), Result, *TargetBody.ToString(), *Pelvis.InverseTransformPosition(Tip).ToCompactString(), *Pelvis.GetLocation().ToCompactString());
	}
	UE_LOG(LogTemp, Log, TEXT("[CrunchHitFeedback] boss=%s component=%s region=%s damage=%.2f result=%s targetBody=%s requestedDeltaSpeed=%.2fcm/s direction=%s applicationPoint=%s simulating=%d blend=%.2f duration=%.2fs"),
		*GetName(), Hit ? *GetNameSafe(Hit->GetComponent()) : TEXT("None"),
		*StaticEnum<EAIHitRegion>()->GetNameStringByValue(static_cast<int64>(Region)),
		HealthDamage, Result, *TargetBody.ToString(), DeltaSpeed,
		*Direction.ToCompactString(), *ApplicationPoint.ToCompactString(),
		Body && BossMesh->IsSimulatingPhysics(TargetBody), RightArmHitBlendWeight, RightArmHitDuration);
#endif
	return bResolved;
}

void ACrunchBossCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	USkeletalMeshComponent* BossMesh = GetMesh();
	bool bAnyActive = false;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(CrunchBossCharacterPrivate::HitLimbs); ++Index)
	{
		float& Remaining = LimbHitRemaining[Index];
		if (Remaining <= 0.0f) continue;
		const CrunchBossCharacterPrivate::FCrunchHitLimb& Limb = CrunchBossCharacterPrivate::HitLimbs[Index];
		Remaining = IsDead() || CombatComponent->IsReacting()
			? 0.0f : FMath::Max(0.0f, Remaining - DeltaSeconds);
		BossMesh->SetAllBodiesBelowPhysicsBlendWeight(Limb.Body,
			RightArmHitBlendWeight * Remaining / FMath::Max(RightArmHitDuration, UE_SMALL_NUMBER));
#if !UE_BUILD_SHIPPING
		if (CrunchBossCharacterPrivate::CVarCrunchHitFeedbackTrace.GetValueOnGameThread() != 0)
		{
			const FBodyInstance* Body = BossMesh->GetBodyInstance(Limb.Body);
			const FVector Tip = BossMesh->GetBoneTransform(BossMesh->GetBoneIndex(Limb.Tip)).GetLocation();
			const FTransform Pelvis = BossMesh->GetBoneTransform(BossMesh->GetBoneIndex(TEXT("pelvis")));
			UE_LOG(LogTemp, Log, TEXT("[CrunchHitFeedbackFrame] boss=%s targetBody=%s time=%.3f remaining=%.3f tipBone=%s tipInPelvis=%s pelvisWorld=%s body=%s velocity=%s blend=%.3f collision=%d rendered=%d stop=%s"),
				*GetName(), *Limb.Body.ToString(), GetWorld()->GetTimeSeconds(), Remaining, *Tip.ToCompactString(),
				*Pelvis.InverseTransformPosition(Tip).ToCompactString(), *Pelvis.GetLocation().ToCompactString(),
				Body ? *Body->GetUnrealWorldTransform().GetLocation().ToCompactString() : TEXT("Missing"),
				*BossMesh->GetPhysicsLinearVelocity(Limb.Body).ToCompactString(), Body ? Body->PhysicsBlendWeight : 0.0f,
				static_cast<int32>(BossMesh->GetCollisionEnabled()), BossMesh->WasRecentlyRendered(0.2f),
				IsDead() ? TEXT("Dead") : (CombatComponent->IsReacting() ? TEXT("CombatReaction")
					: (Remaining <= 0.0f ? TEXT("Duration") : TEXT("None"))));
		}
#endif
		if (Remaining <= 0.0f)
		{
			BossMesh->SetAllBodiesBelowSimulatePhysics(Limb.Body, false);
		}
		else
		{
			bAnyActive = true;
		}
	}
	if (TorsoHitRemaining > 0.0f)
	{
		TorsoHitRemaining = IsDead() || CombatComponent->IsReacting()
			? 0.0f : FMath::Max(0.0f, TorsoHitRemaining - DeltaSeconds);
		if (FBodyInstance* Torso = BossMesh->GetBodyInstance(CrunchBossCharacterPrivate::TorsoBody))
		{
			Torso->PhysicsBlendWeight = RightArmHitBlendWeight * TorsoHitBlendScale * TorsoHitRemaining / FMath::Max(RightArmHitDuration, UE_SMALL_NUMBER);
			if (TorsoHitRemaining <= 0.0f) { BossMesh->SetBodySimulatePhysics(CrunchBossCharacterPrivate::TorsoBody, false); }
		}
		bAnyActive |= TorsoHitRemaining > 0.0f;
	}
	SetActorTickEnabled(bAnyActive);
}
