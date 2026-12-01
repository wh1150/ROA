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
#include "Components/PointLightComponent.h"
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
	return GetWorld()->GetTimeSeconds() - LastAttackEndTime >= FireRestTime;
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

	// 인식 중에는 총을 든다. 인식 후 처음 들 때는 멈춘 뒤에 들고, 뒤에 공간이 있으면 뒷걸음으로 든다
	// (사격 위치로 걷기는 총을 다 든 뒤에 시작한다). 밀치기 뒤 다시 들 때는 제자리에서 든다. 피격 반응 중에는 기다린다.
	if (!bAimStance)
	{
		if (CombatComponent->IsReacting() || (!bRaisedForTarget && !bAllowTurn)) return;
		BeginWeaponRaise(!bRaisedForTarget);
		return;
	}
	if (bRaisingWeapon)
	{
		// 드는 동안은 AO 없이 몸 정면. 피격 반응이 끼면 조준 idle 로 돌아올 때까지 조준 기준점을 잡지 않는다.
		AimTargetRotation = FRotator(0.f, ActorYaw, 0.f);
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

// 낮춤 → 조준. 뒷걸음이면 몽타주(루트모션)로, 아니면 AnimBP LowToAim 으로 든다. 드는 동안 AO 는 끈다.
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
	bAimOffsetEnabled = false;
	bAimSettling = false;
	RaiseEndTime = GetWorld()->GetTimeSeconds() + Duration;
}

// 다 든 순간(조준 idle, AO 0) 총열로 조준 기준점을 잡고 조준 AO 를 켠다.
// 인식하는 동안 다시 잡지 않는다(AO 가 틀어진 자세에서 잡으면 기준점이 어긋난다).
void ATerMinigunWalkerCharacter::FinishWeaponRaise()
{
	bRaisingWeapon = false;
	bBackStepRaising = false;
	FVector MuzzleStart;
	FVector MuzzleDirection;
	if (GetMuzzleRay(MuzzleStart, MuzzleDirection)) InitializeAimReference(MuzzleStart, MuzzleDirection);
	bAimOffsetEnabled = true;
	BeginAimSettle(true);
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
	if (Now - LastShoveTime < ShoveCooldown || bBackStepRaising) return false;

	// 이번 피격이 약피격이거나 반응 없음일 때만 대신한다.
	const bool bWeakOrNone = PendingReaction.Reaction == ETerCombatReaction::None
		|| (PendingReaction.Reaction == ETerCombatReaction::PoiseBroken && PendingReaction.ReactionStage == TerCombatGameplayTags::Reaction_Light);
	if (!bWeakOrNone) return false;

	// 이미 큰 반응 중이면 끊지 않는다.
	if (CombatComponent->IsReacting())
	{
		const FTerCombatReactionResult Active = CombatComponent->GetActiveReactionResult();
		if (Active.Reaction != ETerCombatReaction::PoiseBroken || Active.ReactionStage != TerCombatGameplayTags::Reaction_Light) return false;
	}

	// 방향은 보지 않는다. 정면에서 벌어져 있으면 아래에서 1회 Turn 한 뒤 밀친다.
	if (!IsTargetInFront(ShoveTriggerDistance, 180.f)) return false;
	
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
	GetWorldTimerManager().SetTimer(ShoveContactTimerHandle, this, &ThisClass::ShoveImpact, FMath::Max(0.01f, ShoveContactTime), false);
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
