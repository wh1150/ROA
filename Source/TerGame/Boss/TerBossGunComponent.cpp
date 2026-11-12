#include "Boss/TerBossGunComponent.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "Animation/AnimInstance.h"
#include "Boss/TerBossAIController.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/Damage/TerDamageable.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerJustDodgeDetector.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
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
	TrailFX = Trail.Object;
	MuzzleFX = Muzzle.Object;
	ImpactFX = Impact.Object;
}

void UBossGunComponent::StartFiring(const FBossGunFireSettings& Settings)
{
	FireSettings = Settings;
	if (!bFiring)
	{
		// 첫 발은 바로 나간다.
		ShotTimer = 0.0f;
		bNextLeft = Settings.Guns != EBossGunSide::Right;
	}
	bFiring = true;
	SetComponentTickEnabled(true);
	PushAnimState();
}

void UBossGunComponent::StopFiring()
{
	if (!bFiring) { return; }
	bFiring = false;
	PushAnimState();
}

void UBossGunComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (FBullet& Bullet : Bullets) { EndTrail(Bullet); }
	Bullets.Reset();
	bFiring = false;
	Super::EndPlay(EndPlayReason);
}

void UBossGunComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateAimPitch(DeltaTime);
	// 이미 날던 탄을 먼저 옮긴다. 이번 틱에 쏜 탄은 트레일과 함께 다음 틱부터 움직인다.
	for (int32 Index = Bullets.Num() - 1; Index >= 0; --Index)
	{
		if (!MoveBullet(Bullets[Index], DeltaTime))
		{
			EndTrail(Bullets[Index]);
			Bullets.RemoveAtSwap(Index);
		}
	}
	if (bFiring)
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
	PushAnimState();
	if (!bFiring && Bullets.IsEmpty() && FMath::IsNearlyZero(AimPitch, 0.01f))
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
	if (Target && GetBarrel(true, Muzzle, Direction))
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
	FBullet& Bullet = Bullets.AddDefaulted_GetRef();
	Bullet.Location = Muzzle;
	Bullet.Direction = FMath::VRandCone(Aim.Vector(), FMath::DegreesToRadians(FireSettings.Spread));
	Bullet.Remaining = BulletRange;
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
	const bool bGround = World->LineTraceSingleByObjectType(GroundHit, Start, End, GroundObjects, Params);
	if (bGround) { End = GroundHit.ImpactPoint; }

	// 플레이어 판정: 적 공격 프로필은 Player 오브젝트만 겹친다.
	TArray<FHitResult> Hits;
	World->SweepMultiByProfile(Hits, Start, End, FQuat::Identity, BossGunPrivate::EnemyAttackProfile,
		FCollisionShape::MakeSphere(BulletRadius), Params);
	for (const FHitResult& Hit : Hits)
	{
		AActor* Victim = Hit.GetActor();
		const APawn* VictimPawn = Cast<APawn>(Victim);
		// 회피 순간 제자리에 남는 저스트 회피 감지기도 맞힌다. 플레이어는 이미 그 자리에 없으므로 탄은 계속 날아간다.
		const bool bDodgeDetector = IsValid(Victim) && Victim->IsA<ATerJustDodgeDetector>();
		if (!bDodgeDetector && (!VictimPawn || !VictimPawn->IsPlayerControlled() || !Victim->Implements<UTerDamageable>())) { continue; }
		FTerCombatHitDispatchParams HitParams;
		HitParams.SourceAbilitySystem = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner());
		HitParams.Target = Victim;
		HitParams.SourceObject = this;
		HitParams.HitResult = Hit;
		HitParams.HitId = TEXT("BossGun");
		HitParams.AttackDirection = Bullet.Direction;
		HitParams.bCanBeGuarded = bBulletCanBeGuarded;
		HitParams.FixedDamage = DamageOverride >= 0.0f ? DamageOverride : BulletDamage;
		HitParams.PoiseDamage = PoiseDamageOverride >= 0.0f ? PoiseDamageOverride : BulletPoiseDamage;
		HitParams.ReactionStage = BulletReactionStage;
		HitParams.AttackVFXActor = GetOwner();
		if (HitParams.SourceAbilitySystem) { FTerCombatHitDispatcher::Dispatch(HitParams); }
		if (bDodgeDetector) { continue; }
		if (bDrawDebug) { DrawDebugSphere(World, Hit.ImpactPoint, BulletRadius, 8, FColor::Red, false, 1.0f); }
		return false;
	}
	if (bDrawDebug) { DrawDebugLine(World, Start, End, FColor::Orange, false, 0.5f, 0, 1.0f); }
	if (bGround)
	{
		if (ImpactFX)
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, ImpactFX, GroundHit.ImpactPoint,
				GroundHit.ImpactNormal.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
		}
		return false;
	}
	Bullet.Location = End;
	Bullet.Remaining -= Step;
	return Bullet.Remaining > 0.0f;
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
