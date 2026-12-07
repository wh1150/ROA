#include "Boss/TerBossGunComponent.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "Animation/AnimInstance.h"
#include "Boss/TerBossAIController.h"
#include "Combat/Component/TerMonsterDamageReceiverComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/Damage/TerDamageable.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerJustDodgeDetector.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Components/AudioComponent.h"
#include "Sound/TerSoundSubsystem.h"
#include "UObject/ConstructorHelpers.h"

namespace BossGunPrivate
{
	static const FName EnemyAttackProfile(TEXT("EnemyAttack"));
	static const FName TrailVelocityParameter(TEXT("User.X_Velocity"));
	static const FName TrailScaleParameter(TEXT("User.BulletScaleFactor"));
	// ABP_Etasphera37: bIsFiring은 총열(weapon_2) 회전, GunRotL/R은 받침대(stand) 위아래 꺾기(가산, 뼈 공간).
	static const FName AnimFiringVariable(TEXT("bIsFiring"));
	static const FName AnimLeftStandVariable(TEXT("GunRotL"));
	static const FName AnimRightStandVariable(TEXT("GunRotR"));
	// bTurretOverride면 포탑 목표 각도(몸 기준, +오른쪽)를 TurretYawOverride로 바꾼다.
	static const FName AnimTurretOverrideVariable(TEXT("bTurretOverride"));
	static const FName AnimTurretYawVariable(TEXT("TurretYawOverride"));
	// 지금 실제로 적용 중인 포탑 각도(turrete 뼈 가산 회전).
	static const FName AnimTurretAppliedYawVariable(TEXT("TurretYaw"));
}

UBossGunComponent::UBossGunComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	BulletReactionStage = TerCombatGameplayTags::Reaction_None;
	// 클래스 초기화 때 한 번 참조를 확보한다. 사격 중에는 로딩이 없다.
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Trail(TEXT("/Game/GunFX/NiagaraSystem/BulletTrails/NS_BulletTrail"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Muzzle(TEXT("/Game/GunFX/NiagaraSystem/MuzzleFlashes/AR/NS_Muzzle_AR_01"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Impact(TEXT("/Game/GunFX/NiagaraSystem/ImpactFX/Concrete/NS_Impact_Concrete_Low"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> HeavyImpact(TEXT("/Game/GunFX/NiagaraSystem/ImpactFX/Concrete/NS_Impact_Concrete_Med"));
	HeavyImpactFX = HeavyImpact.Object;
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Laser(TEXT("/Game/Ter/VFX/Enemy/RifleWalker/NS_RifleLaser"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Smoke(TEXT("/Game/GunFX/NiagaraSystem/OverHeatSmoke/Looping/NS_OverHeat_SmokeTrail_Thick_Loop"));
	TrailFX = Trail.Object;
	MuzzleFX = Muzzle.Object;
	ImpactFX = Impact.Object;
	LaserFX = Laser.Object;
	OverheatFX = Smoke.Object;
}

void UBossGunComponent::StartFiring(const FBossGunFireSettings& Settings, float Duration, const UObject* Source)
{
	FireSource = Source;
	const bool bWasShooting = bFiring && !FireSettings.bHoldFire;
	const bool bWasStitching = bFiring && FireSettings.Aim == EBossGunAim::Stitch;
	const bool bWasFocusing = bFiring && FireSettings.Aim == EBossGunAim::Focus;
	FireSettings = Settings;
	FireDuration = FMath::Max(0.0f, Duration);
	FireElapsed = 0.0f;
	if (!bWasShooting)
	{
		// 첫 발은 바로 나간다.
		ShotTimer = 0.0f;
		bNextLeft = Settings.Guns != EBossGunSide::Right;
	}
	if (Settings.Aim == EBossGunAim::Sweep) { SweepYaw = Settings.SweepFromYaw * SweepSign; }
	if (!bWasFocusing) { bHasTurretTwist = false; }
	if (Settings.Aim == EBossGunAim::Stitch)
	{
		const AActor* Target = GetAimTarget();
		// 박음질 구간이 이어지는 동안은 예측 속도를 이어 쓴다(구간 경계에서 포탑이 튀지 않게).
		if (!bWasStitching && Target) { SmoothedLeadVelocity = Target->GetVelocity(); }
		// 새 박음질의 첫 조준은 바로 맞추고, 그 뒤로는 StitchTurnSpeed로만 돈다.
		if (!bWasStitching) { bSnapStitchYaw = true; }
		StitchBaseDistance = Target && GetOwner()
			? static_cast<float>(FVector::Dist2D(Target->GetActorLocation(), GetOwner()->GetActorLocation())) : 1500.0f;
	}
	bFiring = true;
	UpdateSweep(0.0f);
	if (!Settings.bLaser) { ClearLasers(); }
	SetComponentTickEnabled(true);
	PushAnimState();
	UpdateFireSound(false);
}

void UBossGunComponent::StopFiringFrom(const UObject* Source)
{
	if (!Source || FireSource.Get() == Source) { StopFiring(); }
}

void UBossGunComponent::StopFiring()
{
	if (!bFiring) { return; }
	bFiring = false;
	ClearLasers();
	PushAnimState();
	UpdateFireSound(true);
}

void UBossGunComponent::UpdateFireSound(const bool bSpinDown)
{
	const bool bShooting = bFiring && !FireSettings.bHoldFire;
	UAudioComponent* Loop = FireLoopSound.Get();
	if (bShooting == (Loop != nullptr)) { return; }
	UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this);
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (Loop)
	{
		Loop->Stop();
		FireLoopSound.Reset();
		if (bSpinDown && Sound && Mesh && SpinDownSoundTag.IsValid()) { Sound->SpawnAttached(SpinDownSoundTag, Mesh, LeftMuzzleBone); }
	}
	else if (Sound && Mesh && FireLoopSoundTag.IsValid())
	{
		FireLoopSound = Sound->SpawnAttached(FireLoopSoundTag, Mesh, LeftMuzzleBone);
	}
}

void UBossGunComponent::SetOverheated(bool bOverheated)
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (UNiagaraComponent* Smoke = OverheatSmoke[Side].Get()) { Smoke->Deactivate(); }
		OverheatSmoke[Side].Reset();
		if (bOverheated && Mesh && OverheatFX)
		{
			OverheatSmoke[Side] = UNiagaraFunctionLibrary::SpawnSystemAttached(OverheatFX, Mesh,
				Side == 0 ? LeftMuzzleBone : RightMuzzleBone, FVector::ZeroVector, FRotator::ZeroRotator,
				EAttachLocation::SnapToTarget, true);
		}
	}
	if (bOverheated && !bOverheatedNow && OverheatSoundTag.IsValid() && Mesh)
	{
		if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this)) { Sound->SpawnAttached(OverheatSoundTag, Mesh, LeftMuzzleBone); }
	}
	bOverheatedNow = bOverheated;
	ApplyWeakPointMultiplier();
}

void UBossGunComponent::SetWeakPointBonus(float Multiplier)
{
	WeakPointBonus = FMath::Max(1.0f, Multiplier);
	ApplyWeakPointMultiplier();
}

void UBossGunComponent::SetTurretLocked(const bool bLocked)
{
	if (bTurretLocked == bLocked) { return; }
	bTurretLocked = bLocked;
	// 잠금 동안 틱을 켜 두고 포탑 각도를 0으로 되돌린다. 풀면 ABP가 다시 타겟을 따라간다.
	if (bLocked) { SetComponentTickEnabled(true); }
	PushAnimState();
}

void UBossGunComponent::UpdateTurretLock(const float DeltaTime) const
{
	if (!bTurretLocked) { return; }
	// ABP는 목표 각도로 TurretTurnSpeed(도/초)만큼만 돈다. 잠금은 적용 각도(TurretYaw)를 직접 0으로 보간한다.
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	FProperty* Applied = Anim ? Anim->GetClass()->FindPropertyByName(BossGunPrivate::AnimTurretAppliedYawVariable) : nullptr;
	if (FDoubleProperty* D = CastField<FDoubleProperty>(Applied))
	{
		D->SetPropertyValue_InContainer(Anim, FMath::FInterpTo(D->GetPropertyValue_InContainer(Anim), 0.0, DeltaTime, TurretLockReturnSpeed));
	}
	else if (FFloatProperty* F = CastField<FFloatProperty>(Applied))
	{
		F->SetPropertyValue_InContainer(Anim, FMath::FInterpTo(F->GetPropertyValue_InContainer(Anim), 0.0f, DeltaTime, TurretLockReturnSpeed));
	}
}

void UBossGunComponent::ApplyWeakPointMultiplier()
{
	// 약점 HurtBox 피해 배율.
	const float Multiplier = GetWeakPointMultiplier();
	UTerMonsterDamageReceiverComponent* Receiver = GetOwner() ? GetOwner()->FindComponentByClass<UTerMonsterDamageReceiverComponent>() : nullptr;
	TArray<UPrimitiveComponent*> Primitives;
	if (Receiver && GetOwner()) { GetOwner()->GetComponents(Primitives); }
	for (const UPrimitiveComponent* Primitive : Primitives)
	{
		if (Primitive->GetFName() == WeakPointHurtBox)
		{
			Receiver->SetHurtBoxDamageMultiplier(Primitive, Multiplier);
		}
	}
}

void UBossGunComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (FBullet& Bullet : Bullets) { EndTrail(Bullet); }
	Bullets.Reset();
	bFiring = false;
	ClearLasers();
	if (UAudioComponent* Loop = FireLoopSound.Get()) { Loop->Stop(); }
	FireLoopSound.Reset();
	for (TWeakObjectPtr<UNiagaraComponent>& Smoke : OverheatSmoke)
	{
		if (Smoke.IsValid()) { Smoke->DestroyComponent(); }
		Smoke.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void UBossGunComponent::UpdateSweep(float DeltaTime)
{
	FireElapsed += DeltaTime;
	if (!IsTurretOverridden()) { return; }
	if (FireSettings.Aim == EBossGunAim::Focus)
	{
		// 포탑 뼈에서 잰 각도: 몸 중심에서 재면 바로 옆의 타겟을 지나쳐 돌아 한쪽 총구만 타겟을 본다.
		const AActor* Target = GetAimTarget();
		const ACharacter* Owner = Cast<ACharacter>(GetOwner());
		if (Target && Owner)
		{
			USkeletalMeshComponent* Mesh = Owner->GetMesh();
			const FVector Pivot = Mesh && Mesh->GetBoneIndex(TurretBone) != INDEX_NONE
				? Mesh->GetBoneLocation(TurretBone) : Owner->GetActorLocation();
			SweepYaw = FMath::FindDeltaAngleDegrees(Owner->GetActorRotation().Yaw, (Target->GetActorLocation() - Pivot).Rotation().Yaw);
			// 애니(그랩 등)가 몸통을 액터와 다르게 틀면 몸 기준 각도만큼 돌려도 포탑이 비뚤다(user 2026-12-02).
			// 실제 두 총열의 가운데 선이 타겟을 지나도록, 지금 포탑 각도에 남은 오차를 더한다.
			const FProperty* Applied = Mesh && Mesh->GetAnimInstance()
				? Mesh->GetAnimInstance()->GetClass()->FindPropertyByName(BossGunPrivate::AnimTurretAppliedYawVariable) : nullptr;
			if (Applied && Mesh->GetBoneIndex(LeftBreechBone) != INDEX_NONE && Mesh->GetBoneIndex(RightBreechBone) != INDEX_NONE
				&& Mesh->GetBoneIndex(LeftMuzzleBone) != INDEX_NONE && Mesh->GetBoneIndex(RightMuzzleBone) != INDEX_NONE)
			{
				const UAnimInstance* Anim = Mesh->GetAnimInstance();
				double TurretYaw = 0.0;
				if (const FDoubleProperty* D = CastField<FDoubleProperty>(Applied)) { TurretYaw = D->GetPropertyValue_InContainer(Anim); }
				else if (const FFloatProperty* F = CastField<FFloatProperty>(Applied)) { TurretYaw = F->GetPropertyValue_InContainer(Anim); }
				// 총구(weapon_2)는 사격 중 돌아서 위치가 흔들린다: 돌지 않는 두 개머리 사이 선에 수직인 방향을 포탑 정면으로 쓴다.
				const FVector BreechL = Mesh->GetBoneLocation(LeftBreechBone);
				const FVector BreechR = Mesh->GetBoneLocation(RightBreechBone);
				const FVector Breech = (BreechL + BreechR) * 0.5;
				const FVector Muzzle = (Mesh->GetBoneLocation(LeftMuzzleBone) + Mesh->GetBoneLocation(RightMuzzleBone)) * 0.5;
				FVector Forward = FVector::CrossProduct(FVector::UpVector, BreechR - BreechL).GetSafeNormal2D();
				if (FVector::DotProduct(Forward, Muzzle - Breech) < 0.0) { Forward = -Forward; }
				if (!Forward.IsNearlyZero())
				{
					const float Closed = FRotator::NormalizeAxis(static_cast<float>(TurretYaw) + FMath::FindDeltaAngleDegrees(
						Forward.Rotation().Yaw, (Target->GetActorLocation() - Breech).Rotation().Yaw));
					// 뼈 위치는 지난 프레임 자세라 바로 쓰면 떨린다: 몸 비틀림 보정값만 부드럽게 따라간다.
					const float Twist = FMath::FindDeltaAngleDegrees(SweepYaw, Closed);
					TurretTwistYaw = bHasTurretTwist && DeltaTime > 0.0f
						? FMath::FInterpTo(TurretTwistYaw, Twist, DeltaTime, 4.0f) : Twist;
					bHasTurretTwist = true;
					SweepYaw = FRotator::NormalizeAxis(SweepYaw + TurretTwistYaw);
				}
			}
		}
		return;
	}
	if (FireSettings.Aim == EBossGunAim::Stitch)
	{
		// 타겟이 탄이 날아가는 동안 갈 곳을 노린다. 옆으로 비켜도 탄착선이 따라온다(포탑은 ABP 회전 속도로 따라간다).
		const AActor* Target = GetAimTarget();
		const ACharacter* Owner = Cast<ACharacter>(GetOwner());
		if (Target && Owner)
		{
			// 포탑은 몸 중심보다 뒤에 있다. 몸 중심에서 잰 각도를 쓰면 옆의 타겟을 지나쳐 돈다.
			const USkeletalMeshComponent* Mesh = Owner->GetMesh();
			const FVector Pivot = Mesh && Mesh->GetBoneIndex(TurretBone) != INDEX_NONE
				? Mesh->GetBoneLocation(TurretBone) : Owner->GetActorLocation();
			const FVector Offset = Target->GetActorLocation() - Pivot;
			const float LeadTime = static_cast<float>(Offset.Size2D()) / FMath::Max(BulletSpeed, 1.0f);
			// 방향키를 톡톡 끊어 누르면 속도가 확확 바뀐다. 예측에 쓰는 속도를 부드럽게 따라가게 해 포탑이 튀지 않게 한다.
			SmoothedLeadVelocity = StitchLeadSmoothing > 0.0f
				? FMath::VInterpTo(SmoothedLeadVelocity, Target->GetVelocity(), DeltaTime, StitchLeadSmoothing)
				: Target->GetVelocity();
			const FVector Aim = Offset + SmoothedLeadVelocity * LeadTime;
			const float DesiredYaw = FMath::FindDeltaAngleDegrees(Owner->GetActorRotation().Yaw, Aim.Rotation().Yaw);
			const float MaxStep = StitchTurnSpeed * DeltaTime;
			SweepYaw = bSnapStitchYaw || StitchTurnSpeed <= 0.0f
				? DesiredYaw : SweepYaw + FMath::Clamp(FMath::FindDeltaAngleDegrees(SweepYaw, DesiredYaw), -MaxStep, MaxStep);
			bSnapStitchYaw = false;
		}
		return;
	}
	const float Alpha = FireDuration > 0.0f ? FMath::Clamp(FireElapsed / FireDuration, 0.0f, 1.0f) : 1.0f;
	SweepYaw = FMath::Lerp(FireSettings.SweepFromYaw, FireSettings.SweepToYaw, Alpha) * SweepSign;
}

void UBossGunComponent::UpdateLasers()
{
	UWorld* World = GetWorld();
	if (!World || !bFiring || !FireSettings.bLaser || !LaserFX) { ClearLasers(); return; }
	static const FName BeamStart(TEXT("User.BeamStart"));
	static const FName BeamEnd(TEXT("User.BeamEnd"));
	static const FName WarningProgress(TEXT("User.WarningProgress"));
	// 쏘지 않는 예고 구간에는 차오르고, 사격 구간에는 가득 찬 상태로 둔다.
	const float Progress = FireSettings.bHoldFire && FireDuration > 0.0f ? FMath::Clamp(FireElapsed / FireDuration, 0.0f, 1.0f) : 1.0f;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const bool bLeft = Side == 0;
		const bool bUsed = FireSettings.Guns == EBossGunSide::Both || (FireSettings.Guns == EBossGunSide::Left) == bLeft;
		FVector Muzzle, Barrel;
		if (!bUsed || !GetBarrel(bLeft, Muzzle, Barrel))
		{
			if (Lasers[Side].IsValid()) { Lasers[Side]->DestroyComponent(); }
			Lasers[Side].Reset();
			continue;
		}
		FRotator Aim = Barrel.Rotation();
		Aim.Pitch = AimPitch;
		FVector End = Muzzle + Aim.Vector() * BulletRange;
		FHitResult Ground;
		FCollisionObjectQueryParams GroundObjects;
		GroundObjects.AddObjectTypesToQuery(ECC_WorldStatic);
		GroundObjects.AddObjectTypesToQuery(ECC_WorldDynamic);
		if (World->LineTraceSingleByObjectType(Ground, Muzzle, End, GroundObjects,
			FCollisionQueryParams(SCENE_QUERY_STAT(BossGunLaser), false, GetOwner())))
		{
			End = Ground.ImpactPoint;
		}
		UNiagaraComponent* Laser = Lasers[Side].Get();
		if (!Laser)
		{
			Laser = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, LaserFX, Muzzle, Aim, FVector::OneVector, false, true);
			Lasers[Side] = Laser;
		}
		if (Laser)
		{
			Laser->SetWorldLocationAndRotation(Muzzle, Aim);
			Laser->SetVariablePosition(BeamStart, Muzzle);
			Laser->SetVariablePosition(BeamEnd, End);
			Laser->SetVariableFloat(WarningProgress, Progress);
		}
	}
}

void UBossGunComponent::ClearLasers()
{
	for (TWeakObjectPtr<UNiagaraComponent>& Laser : Lasers)
	{
		if (Laser.IsValid()) { Laser->DestroyComponent(); }
		Laser.Reset();
	}
}

void UBossGunComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateAimPitch(DeltaTime);
	UpdateSweep(DeltaTime);
	// 이미 날던 탄을 먼저 옮긴다. 이번 틱에 쏜 탄은 트레일과 함께 다음 틱부터 움직인다.
	for (int32 Index = Bullets.Num() - 1; Index >= 0; --Index)
	{
		if (!MoveBullet(Bullets[Index], DeltaTime))
		{
			EndTrail(Bullets[Index]);
			Bullets.RemoveAtSwap(Index);
		}
	}
	if (bFiring && !FireSettings.bHoldFire)
	{
		ShotTimer -= DeltaTime;
		const float Interval = FMath::Max(FireSettings.FireInterval, 0.02f);
		while (ShotTimer <= 0.0f)
		{
			const bool bLeft = FireSettings.Guns == EBossGunSide::Both ? bNextLeft : FireSettings.Guns == EBossGunSide::Left;
			FireShot(bLeft);
			bNextLeft = !bNextLeft;
			ShotTimer += Interval;
		}
	}
	UpdateLasers();
	PushAnimState();
	UpdateTurretLock(DeltaTime);
	if (!bFiring && !bTurretLocked && Bullets.IsEmpty() && FMath::IsNearlyZero(AimPitch, 0.01f))
	{
		AimPitch = 0.0f;
		PushAnimState();
		SetComponentTickEnabled(false);
	}
}

void UBossGunComponent::UpdateAimPitch(float DeltaTime)
{
	float Desired = 0.0f;
	FVector Muzzle, Direction;
	const AActor* Target = bFiring ? GetAimTarget() : nullptr;
	const ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (Target && Owner && GetBarrel(true, Muzzle, Direction) && FireSettings.Aim == EBossGunAim::Stitch)
	{
		// 바닥의 조준점: 보스에서 총열 방향으로 Range만큼. 구간 동안 Range가 늘어 탄착이 걸어 나간다.
		const bool bFromOwner = FireSettings.StitchStartDistance > 0.0f;
		const float Alpha = bFromOwner && FireSettings.bHoldFire ? 0.0f
			: FireDuration > 0.0f ? FMath::Clamp(FireElapsed / FireDuration, 0.0f, 1.0f) : 1.0f;
		const float From = bFromOwner ? FireSettings.StitchStartDistance : StitchBaseDistance + FireSettings.StitchFromOffset;
		const float Range = FMath::Max(MinStitchRange, FMath::Lerp(From, StitchBaseDistance + FireSettings.StitchToOffset, Alpha));
		const FVector Flat = Direction.GetSafeNormal2D();
		const float MuzzleAhead = static_cast<float>(FVector::DotProduct(Muzzle - Owner->GetActorLocation(), Flat));
		const float GroundZ = static_cast<float>(Owner->GetActorLocation().Z - Owner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		Desired = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(GroundZ - Muzzle.Z, FMath::Max(100.0f, Range - MuzzleAhead))),
			MinAimPitch, MaxAimPitch);
	}
	else if (Target && GetBarrel(true, Muzzle, Direction))
	{
		const FVector Offset = Target->GetActorLocation() - Muzzle;
		Desired = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Offset.Z, Offset.Size2D())), MinAimPitch, MaxAimPitch);
	}
	AimPitch = FMath::FixedTurn(AimPitch, Desired, AimPitchSpeed * DeltaTime);
}

AActor* UBossGunComponent::GetAimTarget() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const ABossAIController* AI = Pawn ? Cast<ABossAIController>(Pawn->GetController()) : nullptr;
	return AI && IsValid(AI->TargetActor) ? AI->TargetActor.Get() : nullptr;
}

bool UBossGunComponent::GetBarrel(bool bLeft, FVector& OutMuzzle, FVector& OutDirection) const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	const FName MuzzleBone = bLeft ? LeftMuzzleBone : RightMuzzleBone;
	const FName BreechBone = bLeft ? LeftBreechBone : RightBreechBone;
	if (!Mesh || Mesh->GetBoneIndex(MuzzleBone) == INDEX_NONE || Mesh->GetBoneIndex(BreechBone) == INDEX_NONE) { return false; }
	const FVector Tip = Mesh->GetBoneLocation(MuzzleBone);
	const FVector Barrel = (Tip - Mesh->GetBoneLocation(BreechBone)).GetSafeNormal();
	if (Barrel.IsNearlyZero()) { return false; }
	OutDirection = Barrel;
	OutMuzzle = Tip + Barrel * MuzzleForwardOffset;
	return true;
}

void UBossGunComponent::FireShot(bool bLeft)
{
	FVector Muzzle, Barrel;
	UWorld* World = GetWorld();
	if (!World || !GetBarrel(bLeft, Muzzle, Barrel)) { return; }
	// 좌우는 실제 총열(포탑이 늦게 돌면 탄도 빗나간다), 위아래는 조준 피치.
	FRotator Aim = Barrel.Rotation();
	Aim.Pitch = AimPitch;
	Aim.Roll = 0.0f;
	if (FireSettings.Aim == EBossGunAim::Focus)
	{
		// 두 총구가 나란히 붙어 있어 가까운 타겟은 총열 방향으로는 빗나간다: 각 총구에서 타겟으로 모은다.
		if (const AActor* Target = GetAimTarget()) { Aim = (Target->GetActorLocation() - Muzzle).Rotation(); }
	}
	const ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (FireSettings.LaneWidth > 0.0f && OwnerCharacter)
	{
		// 조준선이 바닥에 닿는 점을 조준 방향의 옆으로 흩는다: 탄착이 레인 폭의 가로 앞줄로 깔린다.
		const FVector Direction = Aim.Vector();
		const double GroundZ = OwnerCharacter->GetActorLocation().Z - OwnerCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		if (Direction.Z < -0.01)
		{
			const FVector Side = FRotationMatrix(FRotator(0.0, Aim.Yaw, 0.0)).GetUnitAxis(EAxis::Y);
			const FVector Point = Muzzle + Direction * ((GroundZ - Muzzle.Z) / Direction.Z)
				+ Side * (FMath::FRandRange(-0.5f, 0.5f) * FireSettings.LaneWidth);
			Aim = (Point - Muzzle).Rotation();
		}
	}
	FBullet& Bullet = Bullets.AddDefaulted_GetRef();
	Bullet.Location = Muzzle;
	Bullet.Direction = FMath::VRandCone(Aim.Vector(), FMath::DegreesToRadians(FireSettings.Spread));
	Bullet.Remaining = BulletRange;
	Bullet.bHeavy = FireSettings.bHeavyImpact;
	Bullet.ImpactRadius = FireSettings.ImpactRadius;
	if (TrailFX)
	{
		// 시각적인 탄은 같은 속도로 같은 직선을 날고, 판정 탄이 끝나는 순간 지운다.
		// 타이머 없이 이 컴포넌트가 직접 정리하므로 풀링하지 않는다.
		UNiagaraComponent* Trail = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, TrailFX, Muzzle,
			Bullet.Direction.Rotation(), FVector::OneVector, true, false, ENCPoolMethod::None);
		if (Trail)
		{
			Trail->SetVariableFloat(BossGunPrivate::TrailVelocityParameter, BulletSpeed);
			Trail->SetVariableFloat(BossGunPrivate::TrailScaleParameter, 1.0f);
			Trail->Activate(true);
			Bullet.Trail = Trail;
		}
	}
	if (MuzzleFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, MuzzleFX, Muzzle, Bullet.Direction.Rotation(),
			FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
	}
	if (bDrawDebug) { DrawDebugLine(World, Muzzle, Muzzle + Barrel * 300.0f, FColor::Yellow, false, 0.1f, 0, 3.0f); }
}

bool UBossGunComponent::MoveBullet(FBullet& Bullet, float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || Bullet.Remaining <= 0.0f) { return false; }
	const float Step = FMath::Min(BulletSpeed * DeltaTime, Bullet.Remaining);
	const FVector Start = Bullet.Location;
	FVector End = Start + Bullet.Direction * Step;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BossGunBullet), false, GetOwner());
	// 지형만 찾는다(캐릭터 캡슐에 막혀 탄착이 공중에 남지 않게).
	FCollisionObjectQueryParams GroundObjects;
	GroundObjects.AddObjectTypesToQuery(ECC_WorldStatic);
	GroundObjects.AddObjectTypesToQuery(ECC_WorldDynamic);
	FHitResult GroundHit;
	bool bGround = false;
	// 캐릭터가 들고 있거나 등에 멘 무기 액터(WorldDynamic)는 지형이 아니다. 거기 착탄하지 않고 통과한다.
	for (int32 Attempt = 0; Attempt < 3; ++Attempt)
	{
		bGround = World->LineTraceSingleByObjectType(GroundHit, Start, End, GroundObjects, Params);
		const AActor* HitActor = bGround ? GroundHit.GetActor() : nullptr;
		const AActor* Root = HitActor ? HitActor->GetAttachParentActor() : nullptr;
		while (Root && Root->GetAttachParentActor()) { Root = Root->GetAttachParentActor(); }
		if (!HitActor || !(HitActor->IsA<APawn>() || Cast<APawn>(Root) || Cast<APawn>(HitActor->GetOwner()))) { break; }
		Params.AddIgnoredActor(HitActor);
		bGround = false;
	}
	if (bGround) { End = GroundHit.ImpactPoint; }

	// 플레이어 판정: 적 공격 프로필은 Player 오브젝트만 겹친다. 착탄 판정 탄은 날아가는 도중에는 맞히지 않는다.
	TArray<FHitResult> Hits;
	if (Bullet.ImpactRadius <= 0.0f)
	{
		World->SweepMultiByProfile(Hits, Start, End, FQuat::Identity, BossGunPrivate::EnemyAttackProfile,
			FCollisionShape::MakeSphere(BulletRadius), Params);
		for (const FHitResult& Hit : Hits)
		{
			if (TryHitVictim(Hit, Bullet.Direction))
			{
				if (bDrawDebug) { DrawDebugSphere(World, Hit.ImpactPoint, BulletRadius, 8, FColor::Red, false, 1.0f); }
				return false;
			}
		}
	}
	if (bDrawDebug) { DrawDebugLine(World, Start, End, FColor::Orange, false, 0.5f, 0, 1.0f); }
	if (bGround)
	{
		if (Bullet.ImpactRadius > 0.0f)
		{
			// 착탄 지점 반경 안의 플레이어(와 저스트 회피 감지기)만 맞는다.
			const FVector Point = GroundHit.ImpactPoint;
			World->SweepMultiByProfile(Hits, Point, Point + FVector(0, 0, 1), FQuat::Identity, BossGunPrivate::EnemyAttackProfile,
				FCollisionShape::MakeSphere(Bullet.ImpactRadius), Params);
			TSet<const AActor*> Struck;
			for (const FHitResult& Hit : Hits)
			{
				if (!Struck.Contains(Hit.GetActor())) { Struck.Add(Hit.GetActor()); TryHitVictim(Hit, Bullet.Direction); }
			}
			if (bDrawDebug) { DrawDebugSphere(World, Point, Bullet.ImpactRadius, 12, FColor::Red, false, 0.5f); }
		}
		if (UNiagaraSystem* Impact = Bullet.bHeavy && HeavyImpactFX ? HeavyImpactFX.Get() : ImpactFX.Get())
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Impact, GroundHit.ImpactPoint,
				GroundHit.ImpactNormal.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
		}
		if (ImpactSoundTag.IsValid() && World->GetTimeSeconds() >= NextImpactSoundTime)
		{
			NextImpactSoundTime = World->GetTimeSeconds() + ImpactSoundInterval;
			if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this)) { Sound->PlayAtLocation(ImpactSoundTag, GroundHit.ImpactPoint, GetOwner()); }
		}
		return false;
	}
	Bullet.Location = End;
	Bullet.Remaining -= Step;
	return Bullet.Remaining > 0.0f;
}

bool UBossGunComponent::TryHitVictim(const FHitResult& Hit, const FVector& Direction)
{
	AActor* Victim = Hit.GetActor();
	const APawn* VictimPawn = Cast<APawn>(Victim);
	// 회피 순간 제자리에 남는 저스트 회피 감지기도 맞힌다. 플레이어는 이미 그 자리에 없으므로 탄은 계속 날아간다.
	const bool bDodgeDetector = IsValid(Victim) && Victim->IsA<ATerJustDodgeDetector>();
	if (!bDodgeDetector && (!VictimPawn || !VictimPawn->IsPlayerControlled() || !Victim->Implements<UTerDamageable>())) { return false; }
	FTerCombatHitDispatchParams HitParams;
	HitParams.SourceAbilitySystem = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner());
	HitParams.Target = Victim;
	HitParams.SourceObject = this;
	HitParams.HitResult = Hit;
	HitParams.HitId = TEXT("BossGun");
	HitParams.AttackDirection = Direction;
	HitParams.bCanBeGuarded = bBulletCanBeGuarded;
	HitParams.FixedDamage = DamageOverride >= 0.0f ? DamageOverride : BulletDamage;
	HitParams.PoiseDamage = PoiseDamageOverride >= 0.0f ? PoiseDamageOverride : BulletPoiseDamage;
	HitParams.ReactionStage = BulletReactionStage;
	HitParams.AttackVFXActor = GetOwner();
	if (HitParams.SourceAbilitySystem) { FTerCombatHitDispatcher::Dispatch(HitParams); }
	return !bDodgeDetector;
}

void UBossGunComponent::EndTrail(FBullet& Bullet)
{
	if (UNiagaraComponent* Trail = Bullet.Trail.Get()) { Trail->DestroyComponent(); }
	Bullet.Trail.Reset();
}

void UBossGunComponent::PushAnimState() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim) { return; }
	if (FBoolProperty* Firing = CastField<FBoolProperty>(Anim->GetClass()->FindPropertyByName(BossGunPrivate::AnimFiringVariable)))
	{
		Firing->SetPropertyValue_InContainer(Anim, bFiring);
	}
	// Sweep 동안 포탑의 목표 각도(몸 기준)를 ABP 대신 정한다. 포탑은 ABP의 회전 속도로 따라간다.
	if (FBoolProperty* Override = CastField<FBoolProperty>(Anim->GetClass()->FindPropertyByName(BossGunPrivate::AnimTurretOverrideVariable)))
	{
		Override->SetPropertyValue_InContainer(Anim, bTurretLocked || IsTurretOverridden());
	}
	// 잠금 중에는 목표 각도 0(몽타주 자세 그대로).
	const float OverrideYawValue = bTurretLocked ? 0.0f : SweepYaw;
	if (FProperty* OverrideYaw = Anim->GetClass()->FindPropertyByName(BossGunPrivate::AnimTurretYawVariable))
	{
		if (FDoubleProperty* D = CastField<FDoubleProperty>(OverrideYaw)) { D->SetPropertyValue_InContainer(Anim, OverrideYawValue); }
		else if (FFloatProperty* F = CastField<FFloatProperty>(OverrideYaw)) { F->SetPropertyValue_InContainer(Anim, OverrideYawValue); }
	}
	// 받침대(stand_l/r) 뼈 공간 Roll +가 총구를 내린다(양쪽 같은 부호).
	const FRotator StandRotation(0.0, 0.0, -AimPitch);
	for (const FName Variable : { BossGunPrivate::AnimLeftStandVariable, BossGunPrivate::AnimRightStandVariable })
	{
		const FStructProperty* Stand = CastField<FStructProperty>(Anim->GetClass()->FindPropertyByName(Variable));
		if (Stand && Stand->Struct == TBaseStructure<FRotator>::Get())
		{
			*Stand->ContainerPtrToValuePtr<FRotator>(Anim) = StandRotation;
		}
	}
}
