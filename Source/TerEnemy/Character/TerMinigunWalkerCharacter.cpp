#include "TerMinigunWalkerCharacter.h"
#include "Ability/TerGA_MinigunWalkerAttack.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Animation/AnimInstance.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Controller/TerWalkerAIController.h"
#include "Data/TerEnemyStatusTableRow.h"
#include "MontageData/TerCommonEnemyMontageData.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Physics/TerPhysics.h"
#include "Sound/TerSoundSubsystem.h"

ATerMinigunWalkerCharacter::ATerMinigunWalkerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 총열 회전 보간이 있을 때만 켠다.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	ShoveReactionStage = TerCombatGameplayTags::Reaction_Falldown;

	// 평소에는 충돌 없음. 사격 중에만 플레이어 이동을 막는다(정면으로 붙지 못하고 옆·뒤로 돌아가게).
	GunBlocker = CreateDefaultSubobject<UBoxComponent>(TEXT("GunBlocker"));
	GunBlocker->SetupAttachment(GetMesh());
	GunBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GunBlocker->SetCollisionObjectType(ECC_WorldDynamic);
	GunBlocker->SetCollisionResponseToAllChannels(ECR_Ignore);
	GunBlocker->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Block);
	GunBlocker->SetGenerateOverlapEvents(false);
	GunBlocker->SetCanEverAffectNavigation(false);
}

void ATerMinigunWalkerCharacter::BeginPlay()
{
	Super::BeginPlay();

	CombatComponent->OnReactionRequested.AddUniqueDynamic(this, &ThisClass::HandleMinigunCombatReaction);

	bAimStance = false;
	bFiring = false;
	bAimOffsetEnabled = false;
	AimWorldRotation = AimTargetRotation = FRotator(0.f, GetActorRotation().Yaw, 0.f);
	ContinuousAimYaw = 0.f;
	BarrelSpin = BarrelSpinTarget = 0.f;
	if (USkeletalMeshComponent* Gun = Cast<USkeletalMeshComponent>(RifleMesh)) Gun->SetPlayRate(0.f);

	// 총 충돌 상자를 총 메시에 붙이고 총 메시의 로컬 범위에 맞춘다.
	if (IsValid(GunBlocker) && IsValid(RifleMesh))
	{
		FBox LocalBox = RifleMesh->CalcBounds(FTransform::Identity).GetBox();
		// 총열(앞으로 뻗은 부분)은 빼고 몸통만 막는다: 총열 뼈 위치에서 총구 쪽 축 방향으로 상자를 자른다.
		const USkeletalMeshComponent* GunSkeletal = Cast<USkeletalMeshComponent>(RifleMesh);
		if (GunSkeletal && !GunBlockerBarrelBone.IsNone() && GunSkeletal->GetBoneIndex(GunBlockerBarrelBone) != INDEX_NONE
			&& GunSkeletal->DoesSocketExist(MuzzleSocket))
		{
			const FVector BarrelStart = GunSkeletal->GetSocketTransform(GunBlockerBarrelBone, RTS_Component).GetLocation();
			const FVector BarrelDirection = (GunSkeletal->GetSocketTransform(MuzzleSocket, RTS_Component).GetLocation() - BarrelStart).GetSafeNormal();
			const int32 Axis = FMath::Abs(BarrelDirection.X) >= FMath::Abs(BarrelDirection.Y)
				? (FMath::Abs(BarrelDirection.X) >= FMath::Abs(BarrelDirection.Z) ? 0 : 2)
				: (FMath::Abs(BarrelDirection.Y) >= FMath::Abs(BarrelDirection.Z) ? 1 : 2);
			if (BarrelDirection[Axis] > 0.f) LocalBox.Max[Axis] = FMath::Min(LocalBox.Max[Axis], BarrelStart[Axis]);
			else LocalBox.Min[Axis] = FMath::Max(LocalBox.Min[Axis], BarrelStart[Axis]);
		}
		GunBlocker->AttachToComponent(RifleMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		GunBlocker->SetRelativeLocation(LocalBox.GetCenter());
		GunBlocker->SetBoxExtent(LocalBox.GetExtent() * GunBlockerScale);
	}
	GunBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	DefaultWalkSpeed = MoveSpeed;
	StrafeWalkSpeed = StrafeSpeed;
	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
	GetCharacterMovement()->RotationRate = FRotator(0.f, MoveTurnRate, 0.f);
}

void ATerMinigunWalkerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CombatComponent->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleMinigunCombatReaction);
	GetWorldTimerManager().ClearTimer(ShoveContactTimerHandle);
	StopSpinSound(0.f);
	StopFireSound();
	HideFireWarning();
	Super::EndPlay(EndPlayReason);
}

void ATerMinigunWalkerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!FMath::IsNearlyEqual(BarrelSpin, BarrelSpinTarget))
	{
		const float Rate = BarrelSpinTarget > BarrelSpin ? 1.f / FMath::Max(SpinUpTime, 0.01f) : 1.f / FMath::Max(SpinDownTime, 0.01f);
		BarrelSpin = FMath::FInterpConstantTo(BarrelSpin, BarrelSpinTarget, DeltaTime, Rate);
		if (USkeletalMeshComponent* Gun = Cast<USkeletalMeshComponent>(RifleMesh)) Gun->SetPlayRate(BarrelSpin * MaxBarrelSpinPlayRate);
	}

	RefreshTickEnabled();
}

void ATerMinigunWalkerCharacter::RefreshTickEnabled()
{
	SetActorTickEnabled(!FMath::IsNearlyEqual(BarrelSpin, BarrelSpinTarget));
}

bool ATerMinigunWalkerCharacter::StartAttack()
{
	if (!IsValid(TargetPlayer) || !IsValid(AIController) || !IsWeaponReady() || bShoving) return false;
	return AbilitySystemComponent->TryActivateAbilityByClass(UTerGA_MinigunWalkerAttack::StaticClass(), false);
}

bool ATerMinigunWalkerCharacter::IsAttackActive() const
{
	const FGameplayAbilitySpec* AttackSpec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_MinigunWalkerAttack::StaticClass()) : nullptr;
	return AttackSpec && AttackSpec->IsActive();
}

void ATerMinigunWalkerCharacter::CancelCombatAbilities()
{
	if (UTerGA_MinigunWalkerAttack* AttackGA = GetActiveMinigunAttackGA())
	{
		AttackGA->AbortAttackGA();
	}
}

void ATerMinigunWalkerCharacter::SetAimStance(bool bAim)
{
	bAimStance = bAim;
	if (!bAim)
	{
		bAimOffsetEnabled = false;
		bAimSettling = false;
		bRaisingWeapon = false;
		bBackStepRaising = false;
	}
}

void ATerMinigunWalkerCharacter::SetFiring(bool bInFiring)
{
	// 사격 소리: 사격을 시작하면 시작음 → 루프, 멈추면 바로 끊는다.
	if (bInFiring && !bFiring)
	{
		StopFireSound();
		if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
		{
			USceneComponent* Attach = IsValid(RifleMesh) ? static_cast<USceneComponent*>(RifleMesh) : GetRootComponent();
			FireAudio = Sound->SpawnAttached(TerEnemyNativeGameplayTags::Sound_Enemy_MinigunWalker_Fire, Attach);
		}
	}
	else if (!bInFiring)
	{
		StopFireSound();
	}

	bFiring = bInFiring;
	if (IsValid(GunBlocker))
	{
		GunBlocker->SetCollisionEnabled(bFiring && bGunBlocksPlayerWhileFiring ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
	RefreshTickEnabled();
}

bool ATerMinigunWalkerCharacter::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	if (AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
	{
		return false;
	}

	const FGameplayEffectSpecHandle& Spec = Request.PoiseDamageSpec.IsValid() ? Request.PoiseDamageSpec : Request.DamageSpec;
	if (Spec.IsValid())
	{
		const FGameplayEffectContextHandle& EffectContext = Spec.Data->GetContext();
		const FTerGameplayEffectContext* Context = FTerGameplayEffectContext::Extract(EffectContext);
		const FTerCombatHitData* HitData = Context ? Context->GetCombatHitData() : nullptr;
		// 총알의 퍼펙트 가드 반격은 포이즈와 공격 상태에 영향을 주지 않는다.
		if (HitData && HitData->GetHitId() == TerCombatGameplayTags::Attack_PerfectGuardCounter.GetTag().GetTagName()) return false;

		// 감지 전에 공격받아도 공격자를 타깃으로 잡는다.
		AActor* Attacker = EffectContext.GetInstigator() ? EffectContext.GetInstigator() : EffectContext.GetEffectCauser();
		ATerCharacter* Player = Cast<ATerCharacter>(Attacker);
		if (IsValid(Player) && IsValid(AIController) && TargetPlayer != Player && !CombatComponent->IsDead())
		{
			AIController->SetCombatTarget(Player);
		}
	}
	return Super::ReceiveCombatHit(Request);
}

// ---------------------------------------------------------------- 조준

void ATerMinigunWalkerCharacter::UpdateAnimAim(float DeltaTime)
{
	// AnimBP 로 넘기는 조준 방향은 목표를 각속도 제한으로 따라간다(단계 전환 때의 목표 점프를 몇 프레임에 잇는다).
	// 총을 든 직후(BeginAimSettle)에는 총이 플레이어 쪽으로 도는 모습이 보이도록 더 느린 AimRaise 속도를 쓴다.
	// 이 함수는 이번 프레임 몸 회전이 끝난 뒤(애님 갱신 직전)에 불려 같은 프레임 몸 방향으로 계산된다.
	const float Step = FMath::Max(DeltaTime, 0.f);
	const float YawSpeed = bAimSettling ? AimRaiseYawSpeed : AnimAimMaxYawSpeed;
	const float PitchSpeed = bAimSettling ? AimRaisePitchSpeed : AnimAimMaxPitchSpeed;

	// 좌우는 몸 기준 각도로만 움직인다. 표시 각도는 항상 ±MaxAimYaw 안이라(몸 앞쪽) 등 뒤를 지나 반대쪽으로 뒤집히지 않는다.
	// (예전에는 월드 각도를 이어 붙이다가, 몸이 반대쪽으로 돌 때 +90 → -85 로 한 프레임에 뒤집혀 상체가 반 바퀴 돌았다.)
	// 지난 프레임 표시 방향(월드)을 이번 몸 방향 기준으로 다시 재므로, 몸이 돈 만큼은 같은 프레임에 그대로 보정된다.
	const float ActorYaw = GetActorRotation().Yaw;
	const float Current = FMath::FindDeltaAngleDegrees(ActorYaw, AimWorldRotation.Yaw);
	const float Target = BodyRelativeAimYaw(FMath::FindDeltaAngleDegrees(ActorYaw, AimTargetRotation.Yaw), Current);
	const float MaxYawStep = YawSpeed * Step;
	const float Relative = FMath::Clamp(Current + FMath::Clamp(Target - Current, -MaxYawStep, MaxYawStep), -MaxAimYaw, MaxAimYaw);

	const float PitchDelta = FMath::FindDeltaAngleDegrees(AimWorldRotation.Pitch, AimTargetRotation.Pitch);
	const float MaxPitchStep = PitchSpeed * Step;
	const float Pitch = AimWorldRotation.Pitch + FMath::Clamp(PitchDelta, -MaxPitchStep, MaxPitchStep);
	AimWorldRotation = FRotator(Pitch, ActorYaw + Relative, 0.f).GetNormalized();
	ContinuousAimYaw = Relative;

	if (bAimSettling && FMath::Abs(Target - Relative) < 0.5f
		&& FMath::Abs(FMath::FindDeltaAngleDegrees(AimWorldRotation.Pitch, AimTargetRotation.Pitch)) < 0.5f)
	{
		bAimSettling = false;
	}
}

float ATerMinigunWalkerCharacter::BodyRelativeAimYaw(float DesiredRelative, float CurrentRelative) const
{
	// 목표가 등 뒤에서 지금 상체와 반대쪽이면 지금 쪽 한계에 머문다. 앞을 가로질러 반대쪽으로 크게 휘두르지 않고,
	// 몸 Turn 도 상체가 있는 쪽으로 돌게 한다(UpdateTargetTracking). 플레이어가 바로 뒤에서 좌우로 오가도 흔들리지 않는다.
	constexpr float BehindYaw = 160.f;
	if (FMath::Abs(DesiredRelative) > BehindYaw && CurrentRelative * DesiredRelative < 0.f)
	{
		return FMath::Sign(CurrentRelative) * MaxAimYaw;
	}
	return FMath::Clamp(DesiredRelative, -MaxAimYaw, MaxAimYaw);
}

void ATerMinigunWalkerCharacter::BeginAimSettle(bool bFromBodyForward)
{
	if (bFromBodyForward)
	{
		// AO 없이 몸 정면을 보던 상태에서 조준 AO 를 켠다. AO 각도 (0, 0) = 조준 idle 자세 그대로라
		// AO 가 블렌드되어 들어와도 겉모습이 바뀌지 않고, 그 뒤 AimRaise 속도로 목표까지 돈다.
		AimWorldRotation = FRotator(0.f, GetActorRotation().Yaw, 0.f);
		ContinuousAimYaw = 0.f;
	}
	bAimSettling = true;
}

// ---------------------------------------------------------------- 몸 회전(Turn)

namespace TerMinigunWalkerPrivate
{
	constexpr float DrivenTurnSampleStep = 1.f / 60.f;
	constexpr double RaisePoseTime = 0.8;     // LowToAim 이 끝나 조준 idle 이 되는 시간
	constexpr double RaiseResumeTime = 0.3;   // 들다가 피격 반응이 끼면 반응이 끝나고 조준 idle 로 돌아오기까지 기다리는 시간
}

void ATerMinigunWalkerCharacter::BuildDrivenTurnYawCurve(const UAnimMontage& Montage)
{
	// 몽타주 루트 회전을 짧은 구간마다 더해 누적 yaw 표를 만든다.
	// 0 부터 한 번에 뽑아 yaw 로 바꾸면 180° 근처에서 +180/-180 이 뒤집혀, 회전 비율이 0 에 묶였다가 한 프레임에 1 이 됐다.
	DrivenTurnYawCurve.Reset();
	DrivenTurnYawCurve.Add(0.f);
	const FAnimExtractContext Context;
	const float Length = Montage.GetPlayLength();
	float Accumulated = 0.f;
	for (float Position = 0.f; Position < Length - KINDA_SMALL_NUMBER;)
	{
		const float Next = FMath::Min(Position + TerMinigunWalkerPrivate::DrivenTurnSampleStep, Length);
		Accumulated += Montage.ExtractRootMotionFromTrackRange(Position, Next, Context).GetRotation().Rotator().Yaw;
		DrivenTurnYawCurve.Add(Accumulated);
		Position = Next;
	}
}

float ATerMinigunWalkerCharacter::SampleDrivenTurnYaw(float Position) const
{
	if (DrivenTurnYawCurve.Num() < 2) return 0.f;
	const float Index = FMath::Max(Position, 0.f) / TerMinigunWalkerPrivate::DrivenTurnSampleStep;
	const int32 Lower = FMath::Min(FMath::FloorToInt(Index), DrivenTurnYawCurve.Num() - 1);
	const int32 Upper = FMath::Min(Lower + 1, DrivenTurnYawCurve.Num() - 1);
	return FMath::Lerp(DrivenTurnYawCurve[Lower], DrivenTurnYawCurve[Upper], Index - Lower);
}

bool ATerMinigunWalkerCharacter::StartDrivenTurn(float TargetYaw)
{
	const float StartYaw = GetActorRotation().Yaw;
	if (!StartTurn(TargetYaw)) return false;

	// StartTurn 이 고른 몽타주(Turn 데이터 4개 중 지금 재생 중인 것)를 찾아 루트모션을 끈다.
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	const UTerCommonEnemyMontageData* TurnData = GetTurnMontageData();
	DrivenTurnMontage.Reset();
	DrivenTurnInstanceID = INDEX_NONE;
	if (!AnimInstance || !TurnData) return true;
	for (UAnimMontage* Candidate : { TurnData->TurnLeft90Montage.Get(), TurnData->TurnRight90Montage.Get(), TurnData->TurnLeft180Montage.Get(), TurnData->TurnRight180Montage.Get() })
	{
		FAnimMontageInstance* Instance = IsValid(Candidate) ? AnimInstance->GetActiveInstanceForMontage(Candidate) : nullptr;
		if (!Instance || !Instance->IsPlaying()) continue;

		BuildDrivenTurnYawCurve(*Candidate);
		const float RootYaw = DrivenTurnYawCurve.Last();
		// 루트 회전이 없는 몽타주는 루트모션(워핑) 그대로 둔다.
		if (FMath::Abs(RootYaw) < 1.f) return true;

		Instance->PushDisableRootMotion();
		DrivenTurnMontage = Candidate;
		DrivenTurnInstanceID = Instance->GetInstanceID();
		DrivenTurnStartYaw = StartYaw;
		DrivenTurnDeltaYaw = FMath::FindDeltaAngleDegrees(StartYaw, TargetYaw);
		DrivenTurnRootYaw = RootYaw;
		return true;
	}
	return true;
}

bool ATerMinigunWalkerCharacter::HasSpinFireMontages() const
{
	return IsValid(SpinFireMontage);
}

bool ATerMinigunWalkerCharacter::ShouldStartSpinFire(float DistanceToPlayer2D)
{
	const bool bRequested = HasSpinFireRequest();
	bSpinFireRequested = false;
	if (!bRequested || !HasSpinFireMontages() || DistanceToPlayer2D > SpinFirePattern.MaxDistance) return false;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastSpinFireTime < SpinFireCooldown) return false;
	LastSpinFireTime = Now;
	return true;
}

// StartDrivenTurn 과 같은 방식: 몽타주 루트모션은 끄고, 루트 회전 곡선(3바퀴) 비율대로 UpdateDrivenTurn 이 몸을 돌린다.
bool ATerMinigunWalkerCharacter::StartSpinFireTurn()
{
	UAnimMontage* Montage = SpinFireMontage.Get();
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(Montage) || !AnimInstance || CombatComponent->IsDead()) return false;
	if (AnimInstance->Montage_Play(Montage) <= 0.f) return false;
	FAnimMontageInstance* Instance = AnimInstance->GetActiveInstanceForMontage(Montage);
	if (!Instance) return false;

	BuildDrivenTurnYawCurve(*Montage);
	const float RootYaw = DrivenTurnYawCurve.Last();
	if (FMath::Abs(RootYaw) < 1.f)
	{
		AnimInstance->Montage_Stop(0.f, Montage);
		return false;
	}
	Instance->PushDisableRootMotion();
	DrivenTurnMontage = Montage;
	DrivenTurnInstanceID = Instance->GetInstanceID();
	DrivenTurnStartYaw = GetActorRotation().Yaw;
	DrivenTurnDeltaYaw = RootYaw;
	DrivenTurnRootYaw = RootYaw;
	bTrackTurning = false;
	return true;
}

void ATerMinigunWalkerCharacter::StopSpinFireTurn()
{
	if (!IsSpinFiring()) return;
	if (UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
	{
		AnimInstance->Montage_Stop(0.25f, DrivenTurnMontage.Get());
	}
	DrivenTurnMontage.Reset();
	DrivenTurnInstanceID = INDEX_NONE;
}

bool ATerMinigunWalkerCharacter::IsSpinFiring() const
{
	const UAnimMontage* Montage = DrivenTurnMontage.Get();
	return Montage && Montage == SpinFireMontage.Get();
}

float ATerMinigunWalkerCharacter::GetSpinFireProgress() const
{
	if (!IsSpinFiring() || FMath::Abs(DrivenTurnRootYaw) < 1.f) return 1.f;
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	const FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetMontageInstanceForID(DrivenTurnInstanceID) : nullptr;
	if (!Instance) return 1.f;
	return FMath::Clamp(SampleDrivenTurnYaw(Instance->GetPosition()) / DrivenTurnRootYaw, 0.f, 1.f);
}

void ATerMinigunWalkerCharacter::UpdateDrivenTurn(float DeltaTime)
{
	UAnimMontage* Montage = DrivenTurnMontage.Get();
	if (!Montage) return;

	// 블렌드 아웃 중에도(끊겨서 빠지는 중 포함) 위치가 계속 진행하므로 끝까지 곡선대로 돌린다. 인스턴스가 사라지면 그 자리에서 멈춘다.
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetMontageInstanceForID(DrivenTurnInstanceID) : nullptr;
	if (!Instance || Instance->Montage != Montage || CombatComponent->IsDead())
	{
		DrivenTurnMontage.Reset();
		DrivenTurnInstanceID = INDEX_NONE;
		return;
	}

	// 이번 프레임 애님 갱신 뒤의 몽타주 위치(다리 포즈와 같은 시점)의 루트 회전 비율만큼 몸을 돌린다.
	const float Position = FMath::Clamp(Instance->GetPosition() + DeltaTime * Instance->GetPlayRate() * Montage->RateScale, 0.f, Montage->GetPlayLength());
	const float Fraction = FMath::Clamp(SampleDrivenTurnYaw(Position) / DrivenTurnRootYaw, 0.f, 1.f);
	SetActorRotation(FRotator(0.f, DrivenTurnStartYaw + DrivenTurnDeltaYaw * Fraction, 0.f));
}

void ATerMinigunWalkerCharacter::InitializeAimReference(const FVector& MuzzleStart, const FVector& MuzzleDirection)
{
	// 실제 총열 선이 몸 중심 평면(총열 방향 기준 X=0)을 지나는 점을 기준점으로 삼는다.
	const FTransform AimFrame(FRotator(0.f, MuzzleDirection.Rotation().Yaw, 0.f), GetActorLocation(), GetActorScale3D());
	const FVector LocalStart = AimFrame.InverseTransformPosition(MuzzleStart);
	const FVector LocalDirection = AimFrame.InverseTransformVectorNoScale(MuzzleDirection);
	AimReferenceOffset = LocalStart;
	if (LocalDirection.X > KINDA_SMALL_NUMBER)
	{
		AimReferenceOffset -= LocalDirection * (LocalStart.X / LocalDirection.X);
	}
	AimReferenceOffset.X = 0.f;
	AimFeedbackYaw = 0.f;
	AimFeedbackPitch = 0.f;
	bHasAimFeedbackSample = false;
}

FVector ATerMinigunWalkerCharacter::GetAimReferenceLocation(float AimYaw) const
{
	const FTransform AimFrame(FRotator(0.f, AimYaw, 0.f), GetActorLocation(), GetActorScale3D());
	return AimFrame.TransformPosition(AimReferenceOffset);
}

FRotator ATerMinigunWalkerCharacter::GetAimPoseRotation(const FVector& AimPoint, float AimYaw) const
{
	FRotator AimRotation = (AimPoint - GetAimReferenceLocation(AimYaw)).Rotation();
	AimRotation.Pitch = FMath::Clamp(AimRotation.Pitch + AimPitchCorrection + AimFeedbackPitch, -MaxAimPitchDown, MaxAimPitch);
	AimRotation.Yaw += AimYawCorrection + AimFeedbackYaw;
	return AimRotation.GetNormalized();
}

// 총열 선이 논리 조준점을 지나도록 AO 각도 오차를 시간에 걸쳐 누적한다(프레임마다 한 번에 더하지 않는다).
void ATerMinigunWalkerCharacter::UpdateAimFeedback(const FVector& MuzzleStart, const FVector& MuzzleDirection, float DeltaTime)
{
	if (!IsValid(RifleMesh)) return;

	const FTransform MuzzleInMesh = FTransform(MuzzleDirection.Rotation(), MuzzleStart).GetRelativeTransform(GetMesh()->GetComponentTransform());
	if (bHasAimFeedbackSample && MuzzleInMesh.Equals(LastAimFeedbackMuzzle, KINDA_SMALL_NUMBER)) return;
	LastAimFeedbackMuzzle = MuzzleInMesh;
	bHasAimFeedbackSample = true;

	const FVector ToTarget = AimTargetWorldLocation - MuzzleStart;
	if (ToTarget.Size2D() < AimFeedbackMinDistance || FVector::DotProduct(ToTarget.GetSafeNormal2D(), AimTargetRotation.Vector().GetSafeNormal2D()) <= 0.f) return;
	// AO 가 한계 각도에 막혀 총열이 목표에 닿지 못하는 동안의 오차는 쌓지 않는다.
	if (FMath::Abs(ContinuousAimYaw) >= MaxAimYaw - KINDA_SMALL_NUMBER) return;

	const FRotator DesiredRotation = ToTarget.Rotation();
	const FRotator BarrelRotation = MuzzleDirection.Rotation();
	const float YawStep = FMath::Clamp(FMath::FindDeltaAngleDegrees(BarrelRotation.Yaw, DesiredRotation.Yaw), -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
	const float PitchStep = FMath::Clamp(FMath::FindDeltaAngleDegrees(BarrelRotation.Pitch, DesiredRotation.Pitch), -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
	const float Alpha = 1.f - FMath::Exp(-AimFeedbackSpeed * FMath::Max(DeltaTime, 0.f));
	AimFeedbackYaw = FMath::Clamp(AimFeedbackYaw + Alpha * YawStep, -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
	AimFeedbackPitch = FMath::Clamp(AimFeedbackPitch + Alpha * PitchStep, -MaxAimFeedbackAngle, MaxAimFeedbackAngle);
}

bool ATerMinigunWalkerCharacter::GetPlayerAimLocation(FVector& OutLocation) const
{
	const USkeletalMeshComponent* PlayerMesh = IsValid(TargetPlayer) ? TargetPlayer->GetMesh() : nullptr;
	if (!IsValid(PlayerMesh) || !PlayerMesh->DoesSocketExist(TargetAimBone)) return false;
	OutLocation = PlayerMesh->GetSocketLocation(TargetAimBone) - FVector::UpVector * TargetAimHeightOffset;
	return true;
}

bool ATerMinigunWalkerCharacter::CanSeeTarget() const
{
	FVector MuzzleStart;
	FVector MuzzleDirection;
	FVector AimLocation;
	if (!IsValid(TargetPlayer) || !GetMuzzleRay(MuzzleStart, MuzzleDirection) || !GetPlayerAimLocation(AimLocation)) return false;
	return !IsAimBlockedByWorld(MuzzleStart, AimLocation, *TargetPlayer);
}

// 총구→목표 사이를 전투 판정을 막는 월드가 가리는지. 아군 Walker 와 플레이어는 무시한다.
bool ATerMinigunWalkerCharacter::IsAimBlockedByWorld(const FVector& Start, const FVector& End, const AActor& Player) const
{
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjectParams.AddObjectTypesToQuery(TerObjectType::Obstacle);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(MinigunAimObstacle), false, this);
	QueryParams.AddIgnoredActor(&Player);
	// 플레이어에 붙은 액터(유체 상호작용 볼륨 등)는 플레이어의 일부로 보고 무시한다.
	TArray<AActor*> PlayerAttachedActors;
	Player.GetAttachedActors(PlayerAttachedActors, true, true);
	QueryParams.AddIgnoredActors(PlayerAttachedActors);

	TArray<FHitResult> Hits;
	GetWorld()->LineTraceMultiByObjectType(Hits, Start, End, ObjectParams, QueryParams);
	for (const FHitResult& Hit : Hits)
	{
		const AActor* HitActor = Hit.GetActor();
		if (HitActor && HitActor->IsA<ATerWalkerCharacter>()) continue;
		const UPrimitiveComponent* Component = Hit.GetComponent();
		if (IsValid(Component) && Component->GetCollisionResponseToChannel(TerTraceChannel::Combat) == ECR_Block)
		{
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------- 사격 전조

// 데칼은 아래(-Z)로 투사하도록 눕히고(Pitch -90), 로컬 Z(= 머티리얼 U)가 앞(Yaw 방향), 로컬 Y(= V)가 폭이 되게 돌린다.
// 크기는 DecalSize(1,1,1) × 월드 스케일(절반 깊이, 절반 폭, 절반 길이)로 잡아 매 틱 갱신이 렌더 상태 재생성 없이 트랜스폼만 바꾸게 한다.
UDecalComponent* ATerMinigunWalkerCharacter::CreateFireWarningDecal(FName Name, UMaterialInterface* Material, int32 SortOrder, TObjectPtr<UMaterialInstanceDynamic>& OutMaterial)
{
	UDecalComponent* Decal = NewObject<UDecalComponent>(this, Name);
	Decal->SetUsingAbsoluteLocation(true);
	Decal->SetUsingAbsoluteRotation(true);
	Decal->SetUsingAbsoluteScale(true);
	Decal->DecalSize = FVector::OneVector;
	Decal->SortOrder = SortOrder;
	OutMaterial = UMaterialInstanceDynamic::Create(Material, this);
	Decal->SetDecalMaterial(OutMaterial);
	Decal->RegisterComponent();
	return Decal;
}

void ATerMinigunWalkerCharacter::GetNearFireWarningRay(FVector& OutApex, float& OutYaw) const
{
	const FVector Center = GetActorLocation();
	FVector MuzzleStart;
	FVector MuzzleDirection;
	FVector Direction = GetMuzzleRay(MuzzleStart, MuzzleDirection) ? MuzzleDirection.GetSafeNormal2D() : FVector::ZeroVector;
	if (Direction.IsNearlyZero()) Direction = GetActorForwardVector().GetSafeNormal2D();
	OutYaw = static_cast<float>(Direction.Rotation().Yaw);
	// 선의 중심은 몸 중심(원거리 선·부채꼴과 같음), 방향만 총구를 따른다. 총은 몸 왼쪽에 들려 있어 실제 탄 길은 선과 옆으로 평행하게 조금 비켜 있다.
	OutApex = Center;
}

float ATerMinigunWalkerCharacter::GetFireWarningGrowth(float Progress) const
{
	return 1.f - FMath::Pow(1.f - FMath::Clamp(Progress, 0.f, 1.f), FMath::Max(FireWarningGrowExponent, 1.f));
}

// 상자는 안쪽 원호의 양옆 끝(가장 안쪽, Apex 에서 Rin² - (폭/2)² 의 제곱근)부터 바깥 원호(OuterRadius)까지. 원호 모양은 머티리얼이 자른다.
void ATerMinigunWalkerCharacter::ShowFireWarningLine(const ACharacter& Player, const FVector& Apex, float Yaw, float InnerRadius, float OuterRadius, float Width, float LateralOffset)
{
	if (!FireWarningDecalMaterial || GetNetMode() == NM_DedicatedServer) return;

	const UCapsuleComponent* PlayerCapsule = Player.GetCapsuleComponent();
	const FVector PlayerFoot = Player.GetActorLocation() - FVector(0.f, 0.f, PlayerCapsule ? PlayerCapsule->GetScaledCapsuleHalfHeight() : 0.f);
	const FVector Foot = Apex - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const FVector Direction = FRotator(0.f, Yaw, 0.f).Vector();
	const float LineWidth = FMath::Max(Width, 1.f);
	const float HalfWidth = LineWidth * 0.5f;
	const float Inner = FMath::Max(InnerRadius, 0.f);
	const float Outer = FMath::Max(OuterRadius, Inner + 1.f);
	// 띠 안에서 꼭짓점에서 옆으로 가장 먼 곳이 안쪽 원호와 만나는 지점이 상자 시작.
	const float FarSide = FMath::Abs(LateralOffset) + HalfWidth;
	const float BoxStart = Inner > FarSide ? FMath::Sqrt(FMath::Square(Inner) - FMath::Square(FarSide)) : 0.f;
	const float LineLength = FMath::Max(Outer - BoxStart, 1.f);
	const FVector Right = FRotator(0.f, Yaw, 0.f).RotateVector(FVector::RightVector);
	const FVector Start = Foot + Direction * BoxStart + Right * LateralOffset;

	// 높이는 플레이어 발까지 기울이고(그 너머는 같은 높이), 투사 깊이로 높낮이를 덮는다.
	const float Along = FMath::Max(static_cast<float>(FVector::DotProduct(PlayerFoot - Start, Direction)), 1.f);
	const float HeightDelta = static_cast<float>(PlayerFoot.Z - Start.Z) * FMath::Min(LineLength / Along, 1.f);
	FVector Center = Start + Direction * (LineLength * 0.5f);
	Center.Z = Start.Z + HeightDelta * 0.5f;

	if (!FireWarningDecal)
	{
		FireWarningDecal = CreateFireWarningDecal(TEXT("FireWarningDecal"), FireWarningDecalMaterial, 1, FireWarningMaterial);
		FireWarningLineParams = FVector4f(-1.f, -1.f, -1.f, -1.f);
		FireWarningLineWidth = -1.f;
		FireWarningLineApexLateral = -1000.f;
	}

	FireWarningDecal->SetWorldLocationAndRotation(Center, FRotator(-90.f, Yaw, 0.f));
	FireWarningDecal->SetWorldScale3D(FVector(FireWarningProjectionDepth + FMath::Abs(HeightDelta) * 0.5f, HalfWidth, LineLength * 0.5f));

	// 원호·가장자리 두께가 늘어나지 않게 길이·꼭짓점·안쪽·바깥을 폭 단위로 넘긴다(바뀐 값만).
	if (FireWarningMaterial)
	{
		static const FName ParamNames[4] = { TEXT("LengthRatio"), TEXT("ApexOffset"), TEXT("InnerRatio"), TEXT("OuterRatio") };
		static const FName UnitName(TEXT("UnitCm"));
		const FVector4f Params(LineLength / LineWidth, BoxStart / LineWidth, Inner / LineWidth, Outer / LineWidth);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			if (!FMath::IsNearlyEqual(Params[Index], FireWarningLineParams[Index], 0.002f))
			{
				FireWarningMaterial->SetScalarParameterValue(ParamNames[Index], Params[Index]);
				FireWarningLineParams[Index] = Params[Index];
			}
		}
		if (LineWidth != FireWarningLineWidth)
		{
			FireWarningMaterial->SetScalarParameterValue(UnitName, LineWidth);
			FireWarningLineWidth = LineWidth;
		}
		// 머티리얼 V(폭) 는 데칼 로컬 +Y(= Yaw 기준 오른쪽)로 커진다. 띠가 오른쪽으로 옮겨지면 꼭짓점은 띠 기준 왼쪽.
		static const FName ApexLateralName(TEXT("ApexLateral"));
		const float ApexLateral = LateralOffset / LineWidth;
		if (!FMath::IsNearlyEqual(ApexLateral, FireWarningLineApexLateral, 0.002f))
		{
			FireWarningMaterial->SetScalarParameterValue(ApexLateralName, ApexLateral);
			FireWarningLineApexLateral = ApexLateral;
		}
	}

	if (!FireWarningDecal->IsVisible()) FireWarningDecal->SetVisibility(true);
}

// 부채꼴을 감싸는 상자: Apex 에서 앞으로 반지름까지, 폭 = 양쪽 끝 각도의 좌우 폭. 모양(원호·각도·안쪽 비우기)은 머티리얼이 자른다.
void ATerMinigunWalkerCharacter::ShowFireWarningFan(const FVector& Apex, float Yaw, float InRadius, float InAngle)
{
	if (!FireWarningFanMaterial || GetNetMode() == NM_DedicatedServer) return;

	const float HalfAngle = FMath::Clamp(InAngle * 0.5f, 0.5f, 90.f);
	const float Radius = FMath::Max(InRadius, 1.f);
	const float Width = 2.f * Radius * FMath::Sin(FMath::DegreesToRadians(HalfAngle));
	const FVector Foot = Apex - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const FVector Center = Foot + FRotator(0.f, Yaw, 0.f).Vector() * (Radius * 0.5f);

	if (!FireWarningFanDecal)
	{
		FireWarningFanDecal = CreateFireWarningDecal(TEXT("FireWarningFanDecal"), FireWarningFanMaterial, 0, FireWarningFanMaterialInstance);
	}

	FireWarningFanDecal->SetWorldLocationAndRotation(Center, FRotator(-90.f, Yaw, 0.f));
	FireWarningFanDecal->SetWorldScale3D(FVector(FireWarningFanProjectionDepth, Width * 0.5f, Radius * 0.5f));
	if (FireWarningFanMaterialInstance)
	{
		static const FName WidthRatioName(TEXT("FanWidthRatio"));
		static const FName InnerRatioName(TEXT("FanInnerRatio"));
		static const FName HalfAngleName(TEXT("FanHalfAngle"));
		static const FName UnitName(TEXT("UnitCm"));
		FireWarningFanMaterialInstance->SetScalarParameterValue(UnitName, Radius);
		FireWarningFanMaterialInstance->SetScalarParameterValue(WidthRatioName, Width / Radius);
		FireWarningFanMaterialInstance->SetScalarParameterValue(InnerRatioName, FMath::Clamp(FireWarningFanInnerRadius / Radius, 0.f, 1.f));
		FireWarningFanMaterialInstance->SetScalarParameterValue(HalfAngleName, HalfAngle);
		static const FName SweepOnName(TEXT("SweepOn"));
		FireWarningFanMaterialInstance->SetScalarParameterValue(SweepOnName, 0.f);
	}

	if (!FireWarningFanDecal->IsVisible()) FireWarningFanDecal->SetVisibility(true);
}

void ATerMinigunWalkerCharacter::SetFireWarningFanSweep(float RelativeYaw, float Direction)
{
	if (!FireWarningFanMaterialInstance) return;
	static const FName SweepOnName(TEXT("SweepOn"));
	static const FName SweepAngleName(TEXT("SweepAngle"));
	static const FName SweepDirName(TEXT("SweepDir"));
	FireWarningFanMaterialInstance->SetScalarParameterValue(SweepOnName, 1.f);
	FireWarningFanMaterialInstance->SetScalarParameterValue(SweepAngleName, RelativeYaw);
	FireWarningFanMaterialInstance->SetScalarParameterValue(SweepDirName, Direction >= 0.f ? 1.f : -1.f);
}

bool ATerMinigunWalkerCharacter::IsInFireWarningFan(const FVector& Apex, float Yaw, const FVector& Location) const
{
	const FVector ToLocation = (Location - Apex) * FVector(1.f, 1.f, 0.f);
	if (ToLocation.SizeSquared() > FMath::Square(FireWarningFanRadius)) return false;
	if (ToLocation.SizeSquared() < 1.f) return true;
	const float CosHalf = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(FireWarningFanAngle * 0.5f, 0.f, 90.f)));
	return FVector::DotProduct(ToLocation.GetSafeNormal(), FRotator(0.f, Yaw, 0.f).Vector()) >= CosHalf;
}

void ATerMinigunWalkerCharacter::HideFireWarningLine()
{
	if (FireWarningDecal && FireWarningDecal->IsVisible()) FireWarningDecal->SetVisibility(false);
}

void ATerMinigunWalkerCharacter::HideFireWarning()
{
	HideFireWarningLine();
	if (FireWarningFanDecal && FireWarningFanDecal->IsVisible()) FireWarningFanDecal->SetVisibility(false);
	if (SpinFireWarningDecal && SpinFireWarningDecal->IsVisible()) SpinFireWarningDecal->SetVisibility(false);
}

// 몸 중심을 가운데로 한 정사각 상자(한 변 = 지름). 원·안쪽 비우기는 머티리얼(M_MinigunSpinWarning)이 자른다. 회전 중에도 제자리에 둔다.
void ATerMinigunWalkerCharacter::ShowSpinFireWarning()
{
	if (!SpinFireWarningMaterial || GetNetMode() == NM_DedicatedServer) return;

	// 반지름 = 회전 사격 최대 범위(나선이 끝나는 거리, 월드 cm. 액터 스케일과 무관)
	const float Radius = FMath::Max(SpinFireWarningRadius, 1.f);
	const FVector Foot = GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	if (!SpinFireWarningDecal)
	{
		SpinFireWarningDecal = CreateFireWarningDecal(TEXT("SpinFireWarningDecal"), SpinFireWarningMaterial, 0, SpinFireWarningMaterialInstance);
	}

	SpinFireWarningDecal->SetWorldLocationAndRotation(Foot, FRotator(-90.f, GetActorRotation().Yaw, 0.f));
	SpinFireWarningDecal->SetWorldScale3D(FVector(FireWarningFanProjectionDepth, Radius, Radius));
	if (SpinFireWarningMaterialInstance)
	{
		static const FName UnitName(TEXT("UnitCm"));
		static const FName InnerRatioName(TEXT("InnerRatio"));
		SpinFireWarningMaterialInstance->SetScalarParameterValue(UnitName, Radius);
		// 안쪽을 비우지 않고 반지름(= 탄이 닿는 최대 거리)까지 꽉 찬 원(안쪽 가장자리 발광이 없게 -1)
		SpinFireWarningMaterialInstance->SetScalarParameterValue(InnerRatioName, -1.f);
	}

	if (!SpinFireWarningDecal->IsVisible()) SpinFireWarningDecal->SetVisibility(true);
}

bool ATerMinigunWalkerCharacter::GetMuzzleGroundDistance(float& OutDistance) const
{
	FVector MuzzleStart;
	FVector MuzzleDirection;
	if (!GetMuzzleRay(MuzzleStart, MuzzleDirection) || MuzzleDirection.Z > -0.02) return false;
	const double FootZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Hit = MuzzleStart + MuzzleDirection * ((FootZ - MuzzleStart.Z) / MuzzleDirection.Z);
	OutDistance = static_cast<float>(FVector::Dist2D(Hit, GetActorLocation()));
	return true;
}

// ---------------------------------------------------------------- 총열 회전

float ATerMinigunWalkerCharacter::GetBarrelLength() const
{
	const USkeletalMeshComponent* GunSkeletal = Cast<USkeletalMeshComponent>(RifleMesh);
	if (!GunSkeletal || GunBlockerBarrelBone.IsNone() || GunSkeletal->GetBoneIndex(GunBlockerBarrelBone) == INDEX_NONE
		|| !GunSkeletal->DoesSocketExist(MuzzleSocket)) return 0.f;
	return static_cast<float>(FVector::Dist(GunSkeletal->GetSocketLocation(GunBlockerBarrelBone), GunSkeletal->GetSocketLocation(MuzzleSocket)));
}

void ATerMinigunWalkerCharacter::SetBarrelSpinTarget(float Target, bool bSpinDownSound)
{
	const float Previous = BarrelSpinTarget;
	BarrelSpinTarget = FMath::Clamp(Target, 0.f, 1.f);

	// 멈추기 시작할 때: 회전 루프를 끄고 정지 소리(이미 멈춰 있는 총열을 멈추라고 할 때는 내지 않는다).
	// 돌기 시작 소리는 첫 탄 시각에 맞춰야 해서 사격 GA 가 PlaySpinUpSound 로 직접 낸다.
	if (BarrelSpinTarget < Previous - 0.5f)
	{
		// 정지 소리가 회전 소리(시작+루프)를 짧게 줄이며 이어받는다. 총열이 이미 거의 멈춰 있으면 회전 소리만 끈다.
		if (bSpinDownSound && BarrelSpin > 0.1f) PlaySpinSound(TerEnemyNativeGameplayTags::Sound_Enemy_MinigunWalker_SpinDown);
		else StopSpinSound(0.1f);
	}
	RefreshTickEnabled();
}

float ATerMinigunWalkerCharacter::GetSpinUpSoundDuration() const
{
	// 회전 소리는 루프라 길이를 잴 수 없다. 예열 길이를 직접 쓴다.
	if (SpinUpSoundLength > 0.f) return SpinUpSoundLength;
	const UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this);
	const float Duration = Sound ? Sound->GetSoundDuration(TerEnemyNativeGameplayTags::Sound_Enemy_MinigunWalker_SpinUp) : 0.f;
	// 루프 소리는 길이가 매우 크게 나온다. 그런 소리에는 맞추지 않는다.
	return Duration > 0.f && Duration < 30.f ? Duration : 0.f;
}

// 회전 루프 소리를 총열이 멈추기 시작할 때까지 재생한다.
void ATerMinigunWalkerCharacter::PlaySpinUpSound()
{
	PlaySpinSound(TerEnemyNativeGameplayTags::Sound_Enemy_MinigunWalker_SpinUp, SpinUpSoundFadeInTime);
}

void ATerMinigunWalkerCharacter::PlaySpinSound(FGameplayTag SoundTag, float FadeInTime)
{
	StopSpinSound(0.1f);
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
	{
		USceneComponent* Attach = IsValid(RifleMesh) ? static_cast<USceneComponent*>(RifleMesh) : GetRootComponent();
		SpinAudio = FadeInTime > 0.f ? Sound->SpawnAttachedFadeIn(SoundTag, Attach, FadeInTime) : Sound->SpawnAttached(SoundTag, Attach);
	}
}

void ATerMinigunWalkerCharacter::StopSpinSound(float FadeTime)
{
	if (IsValid(SpinAudio)) SpinAudio->FadeOut(FadeTime, 0.f);
	SpinAudio = nullptr;
}

void ATerMinigunWalkerCharacter::StopFireSound()
{
	// 끊김 잡음만 막을 만큼 아주 짧게 줄인다.
	if (IsValid(FireAudio)) FireAudio->FadeOut(0.03f, 0.f);
	FireAudio = nullptr;
}

// 사망: 총열이 바로 멈추고 돌던 소리를 끈다.
void ATerMinigunWalkerCharacter::StopBarrelSpinImmediately()
{
	StopSpinSound(0.05f);
	BarrelSpin = BarrelSpinTarget = 0.f;
	if (USkeletalMeshComponent* Gun = Cast<USkeletalMeshComponent>(RifleMesh)) Gun->SetPlayRate(0.f);
	RefreshTickEnabled();
}

bool ATerMinigunWalkerCharacter::IsReadyToFire() const
{
	// 회전 사격 요청(등 뒤 연속 피격)은 쉬는 시간을 기다리지 않는다.
	return HasSpinFireRequest() || GetWorld()->GetTimeSeconds() - LastAttackEndTime >= FireRestTime;
}

// 조준 목표를 플레이어 조준점으로. 근접 시 조준점은 기준점에서 MinAimDistance 앞으로 민다(사격 GA 의 ApplyAim 과 같은 방식).
// AO 각도는 AimRaise 속도로 따라간다(BeginAimSettle). 표시 값은 컨트롤러가 부르는 UpdateAnimAim 이 계산한다.
void ATerMinigunWalkerCharacter::TrackAimToPlayer()
{
	FVector AimLocation;
	if (!IsValid(TargetPlayer)) return;
	if (!GetPlayerAimLocation(AimLocation)) AimLocation = TargetPlayer->GetActorLocation();

	const float ReferenceYaw = (AimLocation - GetActorLocation()).Rotation().Yaw;
	const FVector AimOrigin = GetAimReferenceLocation(ReferenceYaw);
	const FVector ToAim = AimLocation - AimOrigin;
	const FVector PosePoint = ToAim.IsNearlyZero() ? AimLocation : AimOrigin + ToAim.GetSafeNormal() * FMath::Max(ToAim.Size(), MinAimDistance);
	AimTargetWorldLocation = AimLocation;
	AimTargetRotation = GetAimPoseRotation(PosePoint, ReferenceYaw);
	BeginAimSettle(false);
}

// ---------------------------------------------------------------- GA·피격

UTerGA_MinigunWalkerAttack* ATerMinigunWalkerCharacter::GetActiveMinigunAttackGA() const
{
	const FGameplayAbilitySpec* Spec = AbilitySystemComponent ? AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_MinigunWalkerAttack::StaticClass()) : nullptr;
	UTerGA_MinigunWalkerAttack* AttackGA = Spec ? Cast<UTerGA_MinigunWalkerAttack>(Spec->GetPrimaryInstance()) : nullptr;
	return AttackGA && AttackGA->IsActive() ? AttackGA : nullptr;
}

// 약한 경직·장갑 파괴는 사격을 유지한 채 반응 동안 잠깐 멈췄다가 재개한다. 강한 경직에는 사격을 끝낸다.
bool ATerMinigunWalkerCharacter::ShouldPreserveAttackForReaction(const FTerCombatReactionResult& Result) const
{
	const bool bLightPoise = Result.Reaction == ETerCombatReaction::PoiseBroken && Result.ReactionStage == TerCombatGameplayTags::Reaction_Light;
	if (!bLightPoise && Result.Reaction != ETerCombatReaction::ArmorDepleted) return false;
	const UTerGA_MinigunWalkerAttack* AttackGA = GetActiveMinigunAttackGA();
	return AttackGA && AttackGA->CanPauseForHitReaction();
}

bool ATerMinigunWalkerCharacter::ShouldEnterHitReactState(const FTerCombatReactionResult& Result) const
{
	return !ShouldPreserveAttackForReaction(Result);
}

void ATerMinigunWalkerCharacter::InitAbilitySystemComponent()
{
	Super::InitAbilitySystemComponent();

	// 공격 GA 에 테이블(Minigun 행)의 약공격 값 세팅
	const FGameplayAbilitySpecHandle AttackHandle = AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(UTerGA_MinigunWalkerAttack::StaticClass(), 1, INDEX_NONE, this));
	FGameplayAbilitySpec* AttackSpec = AbilitySystemComponent->FindAbilitySpecFromHandle(AttackHandle);
	UTerGA_MinigunWalkerAttack* AttackGA = AttackSpec ? Cast<UTerGA_MinigunWalkerAttack>(AttackSpec->GetPrimaryInstance()) : nullptr;
	if (!BalanceRow.IsNull())
	{
		if (const FTerEnemyStatusTableRow* Values = BalanceRow.GetRow<FTerEnemyStatusTableRow>(TEXT("EnemyStatus")))
		{
			if (AttackGA) AttackGA->SetAttackDamage(Values->WeakDamage, Values->WeakPoiseDamage);
			// 밀치기: 피해는 작게(약공격), 플레이어를 밀어낼 만큼 포이즈는 강공격 값
			ShoveDamage = Values->WeakDamage * ShoveDamageScale;
			ShovePoiseDamage = Values->StrongPoiseDamage;
		}
	}
}

void ATerMinigunWalkerCharacter::HandleMinigunCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection)
{
	if (Result.Reaction != ETerCombatReaction::Death) return;

	bShoving = false;
	bShoveTurning = false;
	ShoveTurnMontage.Reset();
	GetWorldTimerManager().ClearTimer(ShoveContactTimerHandle);
	bAimOffsetEnabled = false;
	bRaisingWeapon = false;
	SetFiring(false);
	StopBarrelSpinImmediately();
}

// ---------------------------------------------------------------- 인식 중 상체 추적

const UTerCommonEnemyMontageData* ATerMinigunWalkerCharacter::GetTurnMontageData() const
{
	// 총을 내린 자세면 낮춤 Turn(전신), 조준 자세(사격 중)면 하체 전용 Turn
	const TObjectPtr<UTerCommonEnemyMontageData>& StanceData = bAimStance ? FiringTurnMontageData : LowTurnMontageData;
	return IsValid(StanceData) ? StanceData.Get() : Super::GetTurnMontageData();
}

bool ATerMinigunWalkerCharacter::IsLowAimOffsetActive() const
{
	// 대상을 잃어도 상체가 정면으로 돌아올 때까지는 켜 둔다(UpdateTargetTracking 이 끈다).
	return bLowAimOffsetEnabled && !CombatComponent->IsDead();
}

void ATerMinigunWalkerCharacter::UpdateTargetTracking(float DeltaTime, bool bAllowTurn)
{
	if (bTrackTurning && bTurnMontageEnded) bTrackTurning = false;

	if (!IsValid(TargetPlayer) || bPlayerDead || CombatComponent->IsDead())
	{
		bRaisedForTarget = false;
		bInitialFacingCaptured = false;
		bInitialFacingTurnDone = false;
		bRaisingWeapon = false;
		bBackStepRaising = false;

		// 인식을 잃으면 조준 AO 를 몸 정면·피치 0 으로 천천히 되돌린 뒤 총을 내린다(AnimBP AimToLow). 사격 GA 는 스스로 끝난다.
		if (bAimStance)
		{
			bLowAimOffsetEnabled = false;
			if (IsAttackActive()) return;
			AimTargetRotation = FRotator(0.f, GetActorRotation().Yaw, 0.f);
			BeginAimSettle(false);
			if (!bAimOffsetEnabled || (FMath::Abs(ContinuousAimYaw) < 1.f && FMath::Abs(AimWorldRotation.Pitch) < 1.f))
			{
				SetAimStance(false);
			}
			return;
		}

		// 총을 내린 자세: 상체를 몸 정면으로 천천히 되돌린 뒤 낮춤 AO 를 끈다.
		// (바로 끄면 AO 가중치가 0.2초에 빠지며 상체가 정면으로 한 번에 돌아간다.)
		const bool bLowStance = !bAimOffsetEnabled;
		if (bLowStance)
		{
			const float ActorYaw = GetActorRotation().Yaw;
			const float Current = FMath::FindDeltaAngleDegrees(ActorYaw, AimWorldRotation.Yaw);
			const float Step = LowTrackYawSpeed * DeltaTime;
			AimTargetRotation = FRotator(0.f, ActorYaw + Current + FMath::Clamp(-Current, -Step, Step), 0.f);
		}
		bLowAimOffsetEnabled = bLowStance && FMath::Abs(ContinuousAimYaw) > 0.5f;
		return;
	}
	// 낮춤 AO 는 총을 내린 자세(밀치기)에서만 쓴다. 총을 든 동안은 조준 AO 가 상체를 맡는다.
	bLowAimOffsetEnabled = !bAimOffsetEnabled && !bAimStance;

	// 사격 GA 가 조준·몸 회전을 맡는다.
	if (IsAttackActive()) return;

	const float ActorYaw = GetActorRotation().Yaw;
	if (bShoving)
	{
		// 밀치는 동안 상체는 시작할 때 각도에 고정한다(플레이어를 따라 비틀지 않음).
		// 밀치기 전 Turn 중에는 낮춤 AO 가 몸 기준 각도로 플레이어 쪽(몸 앞쪽 경로)으로 LowTrackYawSpeed 만큼 돈다.
		float Yaw = AimWorldRotation.Yaw;
		if (bShoveTurning)
		{
			FVector AimLocation;
			if (!GetPlayerAimLocation(AimLocation)) AimLocation = TargetPlayer->GetActorLocation();
			const float DesiredRelative = FMath::FindDeltaAngleDegrees(ActorYaw, (AimLocation - GetActorLocation()).Rotation().Yaw);
			const float CurrentRelative = FMath::FindDeltaAngleDegrees(ActorYaw, AimWorldRotation.Yaw);
			const float TargetRelative = BodyRelativeAimYaw(DesiredRelative, CurrentRelative);
			const float Step = LowTrackYawSpeed * DeltaTime;
			Yaw = ActorYaw + CurrentRelative + FMath::Clamp(TargetRelative - CurrentRelative, -Step, Step);
		}
		AimTargetRotation = FRotator(0.f, Yaw, 0.f);
		return;
	}

	// 인식 중에는 총을 든다. 인식 후 처음 들 때는 멈춘 뒤, 인식한 순간의 플레이어 위치로 낮춘 자세 Turn 을 마치고 나서 들고,
	// 뒤에 공간이 있으면 뒷걸음으로 든다(사격 위치로 걷기는 총을 다 든 뒤에 시작한다). 밀치기 뒤 다시 들 때는 제자리에서 든다.
	// 피격 반응 중에는 기다린다.
	if (!bAimStance)
	{
		if (!bRaisedForTarget && !bInitialFacingCaptured)
		{
			InitialFacingLocation = TargetPlayer->GetActorLocation();
			bInitialFacingCaptured = true;
		}
		if (!bRaisedForTarget && bTrackTurning)
		{
			// 처음 Turn 중: 상체는 몸 정면(낮춤 AO 가 플레이어 쪽으로 비틀지 않음)
			AimTargetRotation = FRotator(0.f, ActorYaw, 0.f);
			return;
		}
		if (CombatComponent->IsReacting() || (!bRaisedForTarget && !bAllowTurn)) return;
		if (!bRaisedForTarget && !bInitialFacingTurnDone)
		{
			// 정면에서 FireStartFacingYaw 를 넘으면 낮춘 자세 Turn(LowTurnMontageData)으로 돈다. 끝나면(끊겨도) 다음 프레임에 든다.
			bInitialFacingTurnDone = true;
			const float TargetYaw = (InitialFacingLocation - GetActorLocation()).Rotation().Yaw;
			if (FMath::Abs(FMath::FindDeltaAngleDegrees(ActorYaw, TargetYaw)) > FireStartFacingYaw && StartDrivenTurn(TargetYaw))
			{
				bTrackTurning = true;
				AimTargetRotation = FRotator(0.f, ActorYaw, 0.f);
				return;
			}
		}
		BeginWeaponRaise(!bRaisedForTarget);
		return;
	}
	if (bRaisingWeapon)
	{
		// 드는 동안 상체(조준 AO)는 좌우만 플레이어 쪽으로 AimRaise 속도로 돈다(높이 0, 몸 기준 ±MaxAimYaw 안).
		// 피격 반응이 끼면 조준 idle 로 돌아올 때까지 조준 기준점을 잡지 않는다.
		FVector AimLocation;
		if (!GetPlayerAimLocation(AimLocation)) AimLocation = TargetPlayer->GetActorLocation();
		AimTargetRotation = FRotator(0.f, (AimLocation - GetActorLocation()).Rotation().Yaw, 0.f);
		bAimSettling = true;
		const double Now = GetWorld()->GetTimeSeconds();
		if (CombatComponent->IsReacting()) RaiseEndTime = FMath::Max(RaiseEndTime, Now + TerMinigunWalkerPrivate::RaiseResumeTime);
		if (Now >= RaiseEndTime) FinishWeaponRaise();
		return;
	}
	if (!bAimOffsetEnabled) FinishWeaponRaise();

	// 총을 든 채 상체(조준 AO)가 플레이어를 따라간다.
	TrackAimToPlayer();

	// 정지 중 플레이어가 FiringTurnStartYaw 를 넘으면 하체 Turn 으로 몸을 돌린다(StartDrivenTurn). 도는 동안 AO 각도가 줄어 상체는 플레이어에 머문다.
	if (!bAllowTurn || bTrackTurning || CombatComponent->IsReacting()) return;
	const UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!AnimInstance || AnimInstance->IsAnyMontagePlaying()) return;
	const float DesiredRelative = FMath::FindDeltaAngleDegrees(ActorYaw, (AimTargetWorldLocation - GetActorLocation()).Rotation().Yaw);
	if (FMath::Abs(DesiredRelative) <= FiringTurnStartYaw) return;
	// 플레이어가 거의 정반대인데 상체가 반대쪽에 가 있으면, 짧은 쪽이 아니라 상체가 있는 쪽으로 돈다
	// (짧은 쪽으로 돌면 상체가 앞을 가로질러 반대쪽으로 크게 휘둘린다). 남는 각도는 AO 가 메운다.
	float TurnRelative = DesiredRelative;
	if (FMath::Abs(DesiredRelative) > 160.f && ContinuousAimYaw * DesiredRelative < 0.f)
	{
		TurnRelative = FMath::Sign(ContinuousAimYaw) * 179.f;
	}
	if (StartDrivenTurn(ActorYaw + TurnRelative)) bTrackTurning = true;
}

// 낮춤 → 조준. 뒷걸음이면 몽타주(루트모션)로, 아니면 AnimBP LowToAim 으로 든다.
// 드는 동안에도 조준 AO 를 켜 상체가 좌우로만 플레이어를 따라간다(UpdateTargetTracking). 사격·이동은 다 든 뒤(IsWeaponReady).
void ATerMinigunWalkerCharacter::BeginWeaponRaise(bool bAllowBackStep)
{
	bRaisedForTarget = true;
	bBackStepRaising = false;
	AimTargetRotation = FRotator(0.f, GetActorRotation().Yaw, 0.f);

	double Duration = TerMinigunWalkerPrivate::RaisePoseTime;
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (bAllowBackStep && IsValid(AnimInstance) && ShouldBackStep())
	{
		const float PlayRate = AnimInstance->Montage_Play(BackStepMontage);
		if (PlayRate > 0.f)
		{
			bBackStepRaising = true;
			Duration = BackStepMontage->GetPlayLength();
		}
	}
	// 몽타주 아래에서 AnimBP 가 미리 조준 자세로 넘어가 있게 한다.
	SetAimStance(true);
	bRaisingWeapon = true;
	bAimOffsetEnabled = true;
	BeginAimSettle(false);   // 지금 AO 각도(낮춤 자세 상체 각도)에서 이어서 돈다
	RaiseEndTime = GetWorld()->GetTimeSeconds() + Duration;
}

// 다 든 순간(조준 idle) 총열로 조준 기준점을 잡는다. 드는 동안 상체가 좌우로 돌아 있으면 그 자세에서 잡는다
// (좌우 회전은 몸 중심 근처를 축으로 돌아 오차가 작고, 남는 오차는 사격 중 총열 오차 보정이 메운다). 높이는 0 이라 어긋나지 않는다.
// 인식하는 동안 다시 잡지 않는다(높이까지 틀어진 자세에서 잡으면 기준점이 어긋난다).
void ATerMinigunWalkerCharacter::FinishWeaponRaise()
{
	bRaisingWeapon = false;
	bBackStepRaising = false;
	FVector MuzzleStart;
	FVector MuzzleDirection;
	if (GetMuzzleRay(MuzzleStart, MuzzleDirection)) InitializeAimReference(MuzzleStart, MuzzleDirection);
	// AO 가 꺼져 있던 경우만 몸 정면(AO 0)에서 시작하고, 드는 동안 켜져 있었으면 지금 각도에서 이어 간다.
	BeginAimSettle(!bAimOffsetEnabled);
	bAimOffsetEnabled = true;
}

void ATerMinigunWalkerCharacter::CancelTrackTurnForMove()
{
	// 추적 Turn(제자리 걸음 애니) 중에 걷기 시작하면 Turn 을 그만두고 몸 회전은 이동(CMC)에 맡긴다.
	// 두 개가 같이 돌리면 몸 방향이 서로 반대로 당겨지고, 제자리 Turn 애니가 미끄러지며 옆으로 간다.
	if (!bTrackTurning || !DrivenTurnMontage.IsValid()) return;
	if (UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
	{
		AnimInstance->Montage_Stop(0.25f, DrivenTurnMontage.Get());
	}
	DrivenTurnMontage.Reset();
	DrivenTurnInstanceID = INDEX_NONE;
}

// ---------------------------------------------------------------- 뒷걸음·밀치기

bool ATerMinigunWalkerCharacter::IsTargetInFront(float MaxDistance, float MaxAngle) const
{
	if (!IsValid(TargetPlayer)) return false;
	const FVector ToPlayer = TargetPlayer->GetActorLocation() - GetActorLocation();
	if (ToPlayer.SizeSquared2D() > FMath::Square(MaxDistance)) return false;
	const float CosAngle = FVector::DotProduct(GetActorForwardVector().GetSafeNormal2D(), ToPlayer.GetSafeNormal2D());
	return CosAngle >= FMath::Cos(FMath::DegreesToRadians(MaxAngle));
}

bool ATerMinigunWalkerCharacter::IsTargetBehind() const
{
	if (!IsValid(TargetPlayer)) return false;
	const FVector ToPlayer = (TargetPlayer->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	const float CosAngle = FVector::DotProduct(GetActorForwardVector().GetSafeNormal2D(), ToPlayer);
	// 뒤쪽 SpinFireBackAngle 안 = 정면에서 (180 - SpinFireBackAngle/2) 보다 벌어짐
	return CosAngle <= FMath::Cos(FMath::DegreesToRadians(180.f - FMath::Clamp(SpinFireBackAngle, 0.f, 360.f) * 0.5f));
}

bool ATerMinigunWalkerCharacter::CanReplaceWeakReaction(const FTerCombatReactionResult& PendingReaction) const
{
	auto IsLightPoise = [](const FTerCombatReactionResult& Result)
	{
		return Result.Reaction == ETerCombatReaction::PoiseBroken && Result.ReactionStage == TerCombatGameplayTags::Reaction_Light;
	};
	if (PendingReaction.Reaction != ETerCombatReaction::None && !IsLightPoise(PendingReaction)) return false;
	return !CombatComponent->IsReacting() || IsLightPoise(CombatComponent->GetActiveReactionResult());
}

// ---------------------------------------------------------------- 회전 사격(등 뒤 연속 피격)

// 등 뒤 연속 피격(SpinFireComboWindow 안)마다 회전 사격 확률이 오른다. 고르면 진행 중인 사격을 바로 회전 사격으로 바꾸고
// (전조부터), 사격 중이 아니면 다음 사격을 쉬는 시간 없이 회전 사격으로 요청한다. 고른 뒤부터는 약피격 반응이 없다.
bool ATerMinigunWalkerCharacter::TryStartSpinFireForHit(const FTerCombatReactionResult& PendingReaction)
{
	if (!IsValid(TargetPlayer) || CombatComponent->IsDead()) return false;

	const double Now = GetWorld()->GetTimeSeconds();
	if (!IsTargetBehind())
	{
		BackComboHits = 0;
		return false;
	}
	BackComboHits = Now - LastBackHitTime <= SpinFireComboWindow ? BackComboHits + 1 : 1;
	LastBackHitTime = Now;

	if (bShoving || IsSpinFireActive() || bBackStepRaising || !IsWeaponReady() || !HasSpinFireMontages()) return false;
	if (Now - LastSpinFireTime < SpinFireCooldown) return false;
	if (FVector::Dist2D(GetActorLocation(), TargetPlayer->GetActorLocation()) > SpinFirePattern.MaxDistance) return false;

	// 이번 피격이 약피격이거나 반응 없음일 때만 대신한다. 이미 큰 반응 중이면 끊지 않는다(밀치기와 같은 조건).
	if (!CanReplaceWeakReaction(PendingReaction)) return false;

	const float Chance = FMath::Min((BackComboHits - 1) * SpinFireChancePerComboHit, MaxSpinFireComboChance);
	if (Chance <= 0.f || FMath::FRand() >= Chance) return false;

	UTerGA_MinigunWalkerAttack* AttackGA = GetActiveMinigunAttackGA();
	if (AttackGA && AttackGA->SwitchToSpinFire())
	{
		LastSpinFireTime = Now;
	}
	else
	{
		bSpinFireRequested = true;
		SpinFireRequestTime = Now;
	}
	BackComboHits = 0;
	return true;
}

bool ATerMinigunWalkerCharacter::IsSpinFireActive() const
{
	if (HasSpinFireRequest() || IsSpinFiring()) return true;
	const UTerGA_MinigunWalkerAttack* AttackGA = GetActiveMinigunAttackGA();
	return AttackGA && AttackGA->IsSpinMode();
}

bool ATerMinigunWalkerCharacter::HasSpinFireRequest() const
{
	// 요청한 뒤 이 시간 안에 사격이 시작되지 않으면(이동·큰 경직 등) 버린다.
	constexpr double SpinFireRequestTimeout = 3.0;
	return bSpinFireRequested && GetWorld()->GetTimeSeconds() - SpinFireRequestTime <= SpinFireRequestTimeout;
}

bool ATerMinigunWalkerCharacter::ShouldBackStep() const
{
	if (!IsValid(BackStepMontage)) return false;

	// 뒤로 물러날 공간: 캡슐을 뒤로 쓸어 벽·장애물에 막히면 뒷걸음하지 않는다.
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	const FVector Start = GetActorLocation() + FVector::UpVector * 5.f;
	const FVector End = Start - GetActorForwardVector().GetSafeNormal2D() * BackStepDistance;
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjectParams.AddObjectTypesToQuery(TerObjectType::Obstacle);
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(MinigunBackStepSpace), false, this);
	FHitResult Hit;
	return !GetWorld()->SweepSingleByObjectType(Hit, Start, End, FQuat::Identity, ObjectParams, Capsule->GetCollisionShape(), QueryParams);
}

// 연속 피격(ShoveComboWindow 안 두 번째 피격부터)에 약피격 반응 대신 총으로 밀친다.
// 강피격·장갑 파괴 등 큰 반응, 뒷걸음 중, 쿨다운 중, 거리 밖일 때는 하지 않는다.
bool ATerMinigunWalkerCharacter::TryStartShoveForHit(const FTerCombatReactionResult& PendingReaction)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bComboHit = Now - LastHitTime <= ShoveComboWindow;
	LastHitTime = Now;

	if (bShoving || !bComboHit || !IsValid(ShoveMontage) || CombatComponent->IsDead()) return false;
	if (Now - LastShoveTime < ShoveCooldown || bBackStepRaising || IsSpinFireActive()) return false;

	// 이번 피격이 약피격이거나 반응 없음일 때만 대신한다. 이미 큰 반응 중이면 끊지 않는다.
	if (!CanReplaceWeakReaction(PendingReaction)) return false;

	// 등 뒤(SpinFireBackAngle) 피격은 회전 사격이 맡는다. 그 밖에서 정면에서 벌어져 있으면 아래에서 1회 Turn 한 뒤 밀친다.
	if (IsTargetBehind() || !IsTargetInFront(ShoveTriggerDistance, 180.f)) return false;
	
	if (FMath::FRand() >= ShoveChance) return false;

	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInstance)) return false;

	// 진행 중인 사격·이동·약피격 반응을 정리하고 밀친다(회피와 같은 방식). 피격으로 끊기는 사격이라 정지 소리는 내지 않는다.
	bCancellingAttackForShove = true;
	CancelCombatAbilities();
	bCancellingAttackForShove = false;
	// 진행 중이던 Turn 은 그 자리에서 멈춘다(몽타주가 빠지는 동안에도 몸을 더 돌리지 않는다).
	DrivenTurnMontage.Reset();
	DrivenTurnInstanceID = INDEX_NONE;
	if (IsValid(AIController)) AIController->CancelCombatMovement();
	if (CombatComponent->IsReacting()) CombatComponent->FinishReaction();
	CombatComponent->EndKnockback();
	SetAimStance(false);   // 낮춤 Turn(LowTurnMontageData)을 고르도록 Turn 전에 자세를 내린다

	// Turn 단계부터 밀치기로 본다: 피격 반응 무시, 이동·추적 Turn 차단, StateTree Shove 태스크 대기
	bShoving = true;
	LastShoveTime = Now;
	bTrackTurning = false;

	// 플레이어가 정면에서 크게 벌어져 있으면 지금 방향으로 한 번만 돈 뒤 밀친다.
	const float ActorYaw = GetActorRotation().Yaw;
	const float TargetYaw = (TargetPlayer->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
	UAnimMontage* TurnMontage = nullptr;
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(ActorYaw, TargetYaw)) > ShoveTurnStartAngle && StartDrivenTurn(TargetYaw))
	{
		TurnMontage = AnimInstance->GetCurrentActiveMontage();
	}

	if (IsValid(TurnMontage))
	{
		FOnMontageBlendingOutStarted BlendOutDelegate;
		BlendOutDelegate.BindUObject(this, &ThisClass::HandleShoveTurnBlendingOut);
		AnimInstance->Montage_SetBlendingOutDelegate(BlendOutDelegate, TurnMontage);
		ShoveTurnMontage = TurnMontage;
		bShoveTurning = true;
	}
	else if (!BeginShoveMontage())
	{
		return false;
	}

	if (IsValid(AIController)) AIController->SendAIEvent(TerEnemyNativeGameplayTags::Enemy_MinigunShoveStarted);
	return true;
}

void ATerMinigunWalkerCharacter::ShoveImpact()
{
	if (!bShoving || CombatComponent->IsDead()) return;

	// 밀치기는 총을 가슴 앞에 가로로 들고 미는 동작이라 총구는 옆을 본다. 원은 밀어내는 방향(몸 정면, 밀치기 중엔 돌지 않음)을 보게 한다.
	if (IsValid(ShoveShockwaveVFX))
	{
		const FVector Center = IsValid(RifleMesh) ? RifleMesh->Bounds.Origin : GetActorLocation();
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ShoveShockwaveVFX, Center, GetActorForwardVector().GetSafeNormal2D().Rotation(), FVector::OneVector,
			true, true, ENCPoolMethod::AutoRelease, true);
	}

	if (!IsTargetInFront(ShoveHitRange, ShoveFrontAngle)) return;

	const FVector Direction = (TargetPlayer->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	UPrimitiveComponent* TargetComponent = Cast<UPrimitiveComponent>(TargetPlayer->GetRootComponent());
	FVector Contact = TargetPlayer->GetActorLocation();
	if (TargetComponent) TargetComponent->GetClosestPointOnCollision(GetActorLocation(), Contact);

	FHitResult Hit;
	Hit.HitObjectHandle = FActorInstanceHandle(TargetPlayer);
	Hit.Component = TargetComponent;
	Hit.Location = Hit.ImpactPoint = Contact;
	Hit.ImpactNormal = Hit.Normal = -Direction;
	Hit.TraceStart = GetActorLocation();
	Hit.TraceEnd = Contact;

	static const FName MinigunShoveHitId(TEXT("MinigunShove"));
	FTerCombatHitDispatchParams Params;
	Params.SourceAbilitySystem = AbilitySystemComponent;
	Params.SourceObject = this;
	Params.Target = TargetPlayer;
	Params.HitResult = Hit;
	Params.HitId = MinigunShoveHitId;
	Params.AttackDirection = Direction;
	Params.bCanBeGuarded = true;
	Params.bHitStop = true;
	Params.FixedDamage = ShoveDamage;
	Params.PoiseDamage = ShovePoiseDamage;
	Params.AttackType = ETerAttackType::Strong;
	Params.ReactionStage = ShoveReactionStage;
	FTerCombatHitDispatcher::Dispatch(Params);
}

bool ATerMinigunWalkerCharacter::BeginShoveMontage()
{
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInstance) || AnimInstance->Montage_Play(ShoveMontage) <= 0.f)
	{
		bShoving = false;
		return false;
	}
	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ThisClass::HandleShoveMontageEnded);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, ShoveMontage);
	// ShoveContactTime 은 애니 시간(1배속 기준)이라 몽타주 재생 속도(RateScale)로 나눠 실제 시간으로 바꾼다.
	const float PlayRate = FMath::Max(ShoveMontage->RateScale, 0.01f);
	GetWorldTimerManager().SetTimer(ShoveContactTimerHandle, this, &ThisClass::ShoveImpact, FMath::Max(0.01f, ShoveContactTime / PlayRate), false);
	return true;
}

// 밀치기 전 Turn 이 빠지기 시작하면 각도를 다시 재지 않고 바로 밀친다(Turn 은 1회).
void ATerMinigunWalkerCharacter::HandleShoveTurnBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (!bShoveTurning || Montage != ShoveTurnMontage.Get()) return;
	bShoveTurning = false;
	ShoveTurnMontage.Reset();
	if (!bShoving || bInterrupted || CombatComponent->IsDead())
	{
		bShoving = false;
		return;
	}
	BeginShoveMontage();   // 실패하면 bShoving=false → StateTree Shove 태스크가 끝난다
}

void ATerMinigunWalkerCharacter::HandleShoveMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage != ShoveMontage) return;
	bShoving = false;
	GetWorldTimerManager().ClearTimer(ShoveContactTimerHandle);
}
