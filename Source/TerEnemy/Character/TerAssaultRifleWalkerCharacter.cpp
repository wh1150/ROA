#include "TerAssaultRifleWalkerCharacter.h"
#include "Ability/TerGA_AssaultRifleWalkerAttack.h"
#include "Character/TerCharacter.h"
#include "Controller/TerAssaultRifleWalkerAIController.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Data/TerEnemyStatusTableRow.h"
#include "MontageData/TerRifleEnemyMontageData.h"
#include "TimerManager.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/TerPlayerState.h"
#include "Squad/ARSquad/TerARSquadSubsystem.h"

ATerAssaultRifleWalkerCharacter::ATerAssaultRifleWalkerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	DisplayName = NSLOCTEXT("TerEnemy", "AssaultRifleWalker", "Assault Rifle Walker");
	GetCharacterMovement()->RotationRate = FRotator(0.f, DefaultTurnRate, 0.f);
}

bool ATerAssaultRifleWalkerCharacter::StartAttack()
{
	if (!IsValid(TargetPlayer) || !IsValid(AIController) || bPlayerDead) return false;
	return AssaultRifleAttackHandle.IsValid() && AbilitySystemComponent->TryActivateAbility(AssaultRifleAttackHandle, false);
}

bool ATerAssaultRifleWalkerCharacter::CanDodge() const
{
	// 피격 모션과 넉백을 회피 요청으로 끊지 않는다.
	// Dodge 쿨타임 적용.
	return IsValid(CombatComponent) && !CombatComponent->IsReacting() 
		&& GetWorld()->GetTimeSeconds() >= NextAllowedDodgeTime;
}

bool ATerAssaultRifleWalkerCharacter::StartDodge()
{
	if (!Super::StartDodge()) return false;

	NextAllowedDodgeTime = GetWorld()->GetTimeSeconds() + DodgeCoolTime;
	return true;
}

bool ATerAssaultRifleWalkerCharacter::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	if (Request.PoiseDamageSpec.IsValid())
	{
		const FTerGameplayEffectContext* Context = FTerGameplayEffectContext::Extract(Request.PoiseDamageSpec.Data->GetContext());
		const FTerCombatHitData* HitData = Context ? Context->GetCombatHitData() : nullptr;
		// 총알의 퍼펙트 가드 반격은 포이즈와 공격 상태에 영향을 주지 않는다.
		if (HitData && HitData->GetHitId() == TerCombatGameplayTags::Attack_PerfectGuardCounter.GetTag().GetTagName()) return false;
	}
	return Super::ReceiveCombatHit(Request);
}

void ATerAssaultRifleWalkerCharacter::UpdateAimOffset(float DeltaTime)
{
	const float ActorYaw = GetActorRotation().Yaw;
	const float RawAimYaw = FMath::FindDeltaAngleDegrees(ActorYaw, AimWorldRotation.Yaw);
	const float MaxAimYaw = bStanding ? MaxAimTwist : 120.f;
	const float TargetAimYaw = FMath::Clamp(RawAimYaw, -MaxAimYaw, MaxAimYaw);
	
	// 각도에 따라 회전 속도 보간
	float TurnRate = DefaultTurnRate;
	if (bEaseAimOnStrafeEntry)
	{
		const float RemainingYaw = FMath::Abs(TargetAimYaw - ContinuousAimYaw);
		TurnRate = FMath::Clamp(RemainingYaw * 8.f, 200.f, 420.f);
	}

	ContinuousAimYaw = FMath::FInterpConstantTo(ContinuousAimYaw, TargetAimYaw, DeltaTime, TurnRate);

	if (bEaseAimOnStrafeEntry && FMath::IsNearlyEqual(ContinuousAimYaw, TargetAimYaw, 1.f))
	{
		bEaseAimOnStrafeEntry = false;
	}
}

void ATerAssaultRifleWalkerCharacter::InitializeAimReference(const FVector& MuzzleStart, const FVector& MuzzleDirection)
{
	// 실제 총열 선이 몸 중심 평면(총열 방향 기준 X=0)을 지나는 점을 기준점으로 삼는다.
	// AO 가 상체를 돌려도 총열 선은 이 점 근처를 지나므로, 기준점→목표 방향으로 조준하면 총열 선이 목표를 지난다.
	// AO 입력 기준점은 조준 자세에 진입할 때 잡아 총구 포즈와의 순환 의존을 줄인다.
	const FTransform AimFrame(FRotator(0.f, MuzzleDirection.Rotation().Yaw, 0.f), GetActorLocation(), GetActorScale3D());
	const FVector LocalStart = AimFrame.InverseTransformPosition(MuzzleStart);
	const FVector LocalDirection = AimFrame.InverseTransformVectorNoScale(MuzzleDirection);
	AimReferenceOffset = LocalStart;
	if (LocalDirection.X > KINDA_SMALL_NUMBER)
	{
		// 총열을 따라 몸 중심 평면까지 거슬러 올라가 총열 피치에 따른 높이 차이도 반영한다.
		AimReferenceOffset -= LocalDirection * (LocalStart.X / LocalDirection.X);
	}
	// 총기 길이보다 가까운 목표에서도 전후 방향이 반전되지 않게 한다.
	AimReferenceOffset.X = 0.f;
	AimFeedbackYaw = 0.f;
	AimFeedbackPitch = 0.f;
	bHasAimFeedbackSample = false;
}

FVector ATerAssaultRifleWalkerCharacter::GetAimReferenceLocation(float AimYaw) const
{
	// 실제 총구 포즈와 독립적인 조준 기준을 현재 캐릭터 위치에 적용한다.
	const FTransform AimFrame(FRotator(0.f, AimYaw, 0.f), GetActorLocation(), GetActorScale3D());
	return AimFrame.TransformPosition(AimReferenceOffset);
}

FRotator ATerAssaultRifleWalkerCharacter::GetAimPoseRotation(const FVector& AimPoint, float AimYaw) const
{
	FRotator AimRotation = (AimPoint - GetAimReferenceLocation(AimYaw)).Rotation();
	AimRotation.Pitch += AimPitchCorrection + AimFeedbackPitch;
	AimRotation.Yaw += AimYawCorrection + AimFeedbackYaw;
	return AimRotation.GetNormalized();
}

// 총열이 논리 조준점을 향하도록 AO 각도 오차를 누적한다. 총구 측면 오프셋, AO 비선형성, 상체 레이어 흔들림을 함께 보정한다.
void ATerAssaultRifleWalkerCharacter::UpdateAimFeedback(const FVector& MuzzleStart, const FVector& MuzzleDirection)
{
	if (!IsValid(RifleMesh)) return;

	// 본이 갱신되지 않은 포즈(화면 밖, 같은 프레임 재호출)로 같은 오차를 반복 누적하지 않는다.
	const FTransform MuzzleInMesh = FTransform(MuzzleDirection.Rotation(), MuzzleStart).GetRelativeTransform(GetMesh()->GetComponentTransform());
	if (bHasAimFeedbackSample && MuzzleInMesh.Equals(LastAimFeedbackMuzzle, KINDA_SMALL_NUMBER)) return;
	LastAimFeedbackMuzzle = MuzzleInMesh;
	bHasAimFeedbackSample = true;

	const FVector ToTarget = AimTargetWorldLocation - MuzzleStart;
	if (ToTarget.Size2D() < AimFeedbackMinDistance || FVector::DotProduct(ToTarget.GetSafeNormal2D(), AimWorldRotation.Vector().GetSafeNormal2D()) <= 0.f) return;

	const FRotator DesiredRotation = ToTarget.Rotation();
	const FRotator BarrelRotation = MuzzleDirection.Rotation();
	const float YawError = FMath::FindDeltaAngleDegrees(BarrelRotation.Yaw, DesiredRotation.Yaw);
	const float PitchError = FMath::FindDeltaAngleDegrees(BarrelRotation.Pitch, DesiredRotation.Pitch);
	
	// 오차가 커도 건너뛰지 않고 한 번에 반영하는 양만 제한한다. 건너뛰면 보정값이 한도 근처에 묶인 채 다시 풀리지 않는다.
	const float YawStep = FMath::Clamp(YawError, -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
	const float PitchStep = FMath::Clamp(PitchError, -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
	if (!bEaseAimOnStrafeEntry)
	{
		AimFeedbackYaw = FMath::Clamp(AimFeedbackYaw + AimFeedbackGain * YawStep, -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
	}
	AimFeedbackPitch = FMath::Clamp(AimFeedbackPitch + AimFeedbackGain * PitchStep, -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
}

bool ATerAssaultRifleWalkerCharacter::OnSquadJoined(ATerCharacter* Player)
{
	const bool bNewTarget = TargetPlayer != Player;
	Super::OnSquadJoined(Player);
	if (!bNewTarget || !IsValid(Player) || !IsValid(AIController)
		|| AIController->TargetPlayer != Player || CombatComponent->IsDead()) return false;
	
	bAimReferenceCaptured = false;
	ContinuousAimYaw = 0.f;
	AimReferenceReadyTime = GetWorld()->GetTimeSeconds() + 0.2;
	bHasLastSeenAimLocation = false;
	bAimTargetVisible = true;
	NextAimVisibilityCheckTime = 0.0;
	SavedStrafeRemaining = -1.f;
	FVector MuzzleStart;
	FVector MuzzleDirection;
	if (GetMuzzleRay(MuzzleStart, MuzzleDirection)) InitializeAimReference(MuzzleStart, MuzzleDirection);

	bAimOffsetEnabled = true;
	FTimerManagerTimerParameters TimerParameters;
	TimerParameters.bLoop = true;
	TimerParameters.bMaxOncePerFrame = true;
	GetWorldTimerManager().SetTimer(CombatAimTimerHandle, this, &ThisClass::UpdateCombatAim, 0.02f, TimerParameters);
	UpdateCombatAim();
	
	return true;
}

void ATerAssaultRifleWalkerCharacter::UpdateCombatAim()
{
	FVector TargetAimLocation;
	const ATerAssaultRifleWalkerAIController* RifleController = GetAssaultRifleWalkerAIController();
	if (bPlayerDead || CombatComponent->IsDead() || !IsValid(RifleController)
		|| RifleController->TargetPlayer != TargetPlayer || !IsValid(TargetPlayer))
	{
		bAimOffsetEnabled = false;
		GetWorldTimerManager().ClearTimer(CombatAimTimerHandle);
		return;
	}
	
	if (RifleController->IsMovingToAttackPosition())
	{
		bAimOffsetEnabled = false;
		// 이동 중 저장된 시야 판정은 낡았으므로 조준이 다시 켜지면 바로 다시 판정한다.
		NextAimVisibilityCheckTime = 0.0;
		return;
	}
	if (!ResolveAimTargetLocation(TargetAimLocation)) return;

	FVector MuzzleStart;
	FVector MuzzleDirection;
	if (!CombatComponent->IsReacting() && !bIsDodging && GetWorld()->GetTimeSeconds() >= AimReferenceReadyTime
		&& GetMuzzleRay(MuzzleStart, MuzzleDirection))
	{
		if (!bAimReferenceCaptured)
		{
			InitializeAimReference(MuzzleStart, MuzzleDirection);
			bAimReferenceCaptured = true;
		}
		else
		{
			UpdateAimFeedback(MuzzleStart, MuzzleDirection);
		}
	}

	TargetAimLocation -= FVector::UpVector * TargetAimHeightOffset;
	const float ReferenceYaw = (TargetAimLocation - GetActorLocation()).Rotation().Yaw;
	const FVector AimOrigin = GetAimReferenceLocation(ReferenceYaw);
	const FVector ToTarget = TargetAimLocation - AimOrigin;
	FRotator AimDirection = ToTarget.IsNearlyZero() ? GetActorRotation() : ToTarget.Rotation();
	AimDirection.Pitch = FMath::Clamp(AimDirection.Pitch, -MaxAimPitch, MaxAimPitch);
	AimTargetWorldLocation = AimOrigin + AimDirection.Vector() * FMath::Max(ToTarget.Size(), MinAimDistance);
	AimWorldRotation = GetAimPoseRotation(AimTargetWorldLocation, ReferenceYaw);
	bAimOffsetEnabled = true;
	
	if (UTerGA_AssaultRifleWalkerAttack* Attack = GetActiveAssaultRifleAttackGA())
	{
		Attack->TryRepositionPerfectFire();
	}
}

bool ATerAssaultRifleWalkerCharacter::ResolveAimTargetLocation(FVector& OutLocation)
{
	FVector PlayerAimLocation;
	if (!GetPlayerAimLocation(PlayerAimLocation)) return false;

	// 시야 검사는 조준 갱신(0.02초)보다 드물게 한다.
	constexpr double AimVisibilityCheckInterval = 0.1;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextAimVisibilityCheckTime)
	{
		NextAimVisibilityCheckTime = Now + AimVisibilityCheckInterval;
		const ATerAssaultRifleWalkerAIController* RifleController = GetAssaultRifleWalkerAIController();
		FVector SightOrigin;
		// 기준점을 구할 수 없으면 검사를 건너뛰고 플레이어를 그대로 조준한다.
		bAimTargetVisible = !IsValid(RifleController) || !GetSightOrigin(SightOrigin)
			|| !RifleController->IsAimBlockedByWorld(SightOrigin, PlayerAimLocation, *this, *TargetPlayer);
	}

	// 벽 너머 플레이어를 따라가지 않도록 가려진 동안에는 마지막으로 보인 위치를 유지한다.
	if (bAimTargetVisible || !bHasLastSeenAimLocation)
	{
		LastSeenAimLocation = PlayerAimLocation;
		bHasLastSeenAimLocation = true;
	}
	OutLocation = LastSeenAimLocation;
	return true;
}

bool ATerAssaultRifleWalkerCharacter::IsInPlayerFront(const FVector& Location) const
{
	if (!IsValid(TargetPlayer)) return false;
	const FVector Forward = FRotator(0.f, TargetPlayer->GetControlRotation().Yaw, 0.f).Vector();
	const FVector ToLocation = (Location - TargetPlayer->GetActorLocation()).GetSafeNormal2D();
	return FVector::DotProduct(Forward, ToLocation) >= FMath::Cos(FMath::DegreesToRadians(FrontHalfAngle));
}

TOptional<bool> ATerAssaultRifleWalkerCharacter::RollFrontPreference(bool bEnabled, float Chance) const
{
	if (!bEnabled || !IsValid(TargetPlayer)) return {};
	return FMath::FRand() < Chance;
}

bool ATerAssaultRifleWalkerCharacter::GetSightOrigin(FVector& OutLocation) const
{
	FVector MuzzleStart;
	FVector MuzzleDirection;
	if (!GetMuzzleRay(MuzzleStart, MuzzleDirection)) return false;

	const FVector ActorLocation = GetActorLocation();
	OutLocation = FVector(ActorLocation.X, ActorLocation.Y, MuzzleStart.Z);
	return true;
}

ATerAssaultRifleWalkerAIController* ATerAssaultRifleWalkerCharacter::GetAssaultRifleWalkerAIController() const
{
	return Cast<ATerAssaultRifleWalkerAIController>(AIController);
}

bool ATerAssaultRifleWalkerCharacter::GetPlayerAimLocation(FVector& OutLocation) const
{
	if (!IsValid(TargetPlayer)) return false;

	const USkeletalMeshComponent* PlayerMesh = TargetPlayer->GetMesh();
	OutLocation = IsValid(PlayerMesh) && PlayerMesh->DoesSocketExist(TargetAimBone) ? PlayerMesh->GetSocketLocation(TargetAimBone) : TargetPlayer->GetActorLocation();
	return true;
}

UAnimMontage* ATerAssaultRifleWalkerCharacter::GetFireMontage() const
{
	if (!IsValid(MontageData)) return nullptr;
	if (bStanding)
	{
		return MontageData->FireMontage.Get();
	}
	
	return MontageData->CrouchFireMontage.Get();
}

UAnimMontage* ATerAssaultRifleWalkerCharacter::GetSitDownMontage() const
{
	return IsValid(MontageData) ? MontageData->SitDownMontage.Get() : nullptr;
}

UAnimMontage* ATerAssaultRifleWalkerCharacter::GetStandUpMontage() const
{
	return IsValid(MontageData) ? MontageData->StandUpMontage.Get() : nullptr;
}

UTerGA_AssaultRifleWalkerAttack* ATerAssaultRifleWalkerCharacter::GetActiveAssaultRifleAttackGA() const
{
	const FGameplayAbilitySpec* Spec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromHandle(AssaultRifleAttackHandle) : nullptr;
	UTerGA_AssaultRifleWalkerAttack* AttackGA = Spec ? Cast<UTerGA_AssaultRifleWalkerAttack>(Spec->GetPrimaryInstance()) : nullptr;

	return AttackGA && AttackGA->IsActive() ? AttackGA : nullptr;
}

// 피격 시 true 리턴. 공격 복구에 사용
bool ATerAssaultRifleWalkerCharacter::ShouldPreserveAttackForReaction(const FTerCombatReactionResult& Result) const
{
	return Result.Reaction == ETerCombatReaction::PoiseBroken && GetActiveAssaultRifleAttackGA() != nullptr;
}

// 플레이어 체력에 따른 명중률 배수 리턴
float ATerAssaultRifleWalkerCharacter::GetAccuracyPlayerHealthMultiplier() const
{
	// 커브를 지정하지 않았으면 보정 없음
	const FRichCurve* Curve = AccuracyPlayerHealthMultiplierCurve.GetRichCurveConst();
	if (!Curve || Curve->GetNumKeys() == 0) return 1.f;

	const ATerPlayerState* TerPlayerState = IsValid(TargetPlayer) ? TargetPlayer->GetPlayerState<ATerPlayerState>() : nullptr;
	const UTerPlayerAttributeSet* Attributes = TerPlayerState ? TerPlayerState->GetPlayerAttributes() : nullptr;
	if (!Attributes || Attributes->GetMaxHealth() <= 0.f)
	{
		return 1.f;
	}
	
	const float HealthRatio = FMath::Clamp(Attributes->GetHealth() / Attributes->GetMaxHealth(), 0.f, 1.f);
	return FMath::Max(0.f, Curve->Eval(HealthRatio));
}

UTerARSquadSubsystem* ATerAssaultRifleWalkerCharacter::GetARSquadSubsystem()
{
	UTerARSquadSubsystem* SquadSubsystem = CachedARSquadSubsystem.Get();
	if (IsValid(SquadSubsystem)) return SquadSubsystem;
	SquadSubsystem = GetWorld()->GetSubsystem<UTerARSquadSubsystem>();
	CachedARSquadSubsystem = SquadSubsystem;
	return SquadSubsystem;
}

bool ATerAssaultRifleWalkerCharacter::ShouldEnterHitReactState(const FTerCombatReactionResult& Result) const
{
	return !ShouldPreserveAttackForReaction(Result);
}

void ATerAssaultRifleWalkerCharacter::InitAbilitySystemComponent()
{
	Super::InitAbilitySystemComponent();
	if (AssaultRifleAttackHandle.IsValid() || AssaultRifleAttackLoad)
	{
		return;
	}

	UClass* AttackClass = AssaultRifleAttackAbility.Get();
	if (AttackClass || AssaultRifleAttackAbility.IsNull())
	{
		RegisterAssaultRifleAttack(AttackClass);
		return;
	}

	const FSoftObjectPath Path = AssaultRifleAttackAbility.ToSoftObjectPath();
	AssaultRifleAttackLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,
		FStreamableDelegate::CreateUObject(this, &ThisClass::OnAssaultRifleAttackLoaded, Path));
	if (!AssaultRifleAttackLoad)
	{
		RegisterAssaultRifleAttack(nullptr);
	}
}

void ATerAssaultRifleWalkerCharacter::OnAssaultRifleAttackLoaded(FSoftObjectPath RequestedPath)
{
	if (RequestedPath == AssaultRifleAttackAbility.ToSoftObjectPath())
	{
		RegisterAssaultRifleAttack(AssaultRifleAttackAbility.Get());
	}
	AssaultRifleAttackLoad.Reset();
}

void ATerAssaultRifleWalkerCharacter::RegisterAssaultRifleAttack(UClass* AttackClass)
{
	if (!AttackClass)
	{
		AttackClass = UTerGA_AssaultRifleWalkerAttack::StaticClass();
	}

	// TerGA_AssaultRifleWalkerAttack 에 구글시트에서 가져온 공격력 값 세팅
	AssaultRifleAttackHandle = AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(AttackClass, 1, INDEX_NONE, this));
	FGameplayAbilitySpec* AttackSpec = AbilitySystemComponent->FindAbilitySpecFromHandle(AssaultRifleAttackHandle);
	UTerGA_AssaultRifleWalkerAttack* EnemyAttackGA = AttackSpec ? Cast<UTerGA_AssaultRifleWalkerAttack>(AttackSpec->GetPrimaryInstance()) : nullptr;
	if (EnemyAttackGA && !BalanceRow.IsNull())
	{
		if (const FTerEnemyStatusTableRow* Values = BalanceRow.GetRow<FTerEnemyStatusTableRow>(TEXT("EnemyStatus")))
		{
			EnemyAttackGA->SetAttackDamage(Values->WeakDamage, Values->WeakPoiseDamage);
		}
	}
}

void ATerAssaultRifleWalkerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AssaultRifleAttackLoad)
	{
		AssaultRifleAttackLoad->CancelHandle();
		AssaultRifleAttackLoad.Reset();
	}
	GetWorldTimerManager().ClearTimer(CombatAimTimerHandle);
	Super::EndPlay(EndPlayReason);
}

bool ATerAssaultRifleWalkerCharacter::IsAttackActive() const
{
	const FGameplayAbilitySpec* AttackSpec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromHandle(AssaultRifleAttackHandle) : nullptr;
	return AttackSpec && AttackSpec->IsActive();
}

void ATerAssaultRifleWalkerCharacter::CancelCombatAbilities()
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(AssaultRifleAttackHandle);
		UTerGA_AssaultRifleWalkerAttack* AttackGA = Spec ? Cast<UTerGA_AssaultRifleWalkerAttack>(Spec->GetPrimaryInstance()) : nullptr;
		if (AttackGA) AttackGA->AbortAttackGA();
	}
}
