#include "Boss/Projectile/TerBossMissileActor.h"
#include "Boss/Projectile/TerMissileImpactIndicator.h"
#include "Boss/TerBossGameplayTags.h"
#include "Camera/ScreenEffect/TerScreenEffect.h"

#include "Components/AudioComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Curves/CurveVector.h"
#include "Physics/TerPhysics.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Sound/TerSoundSubsystem.h"

ABossMissileActor::ABossMissileActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	ExplosionEffectTag = TerCombatGameplayTags::VFX_Hit_None;
	LaunchSoundTag = BossGameplayTags::Sound_Crunch_Missile_Launcher;
	WarningSoundTag = BossGameplayTags::Sound_Crunch_Missile_Warning;
	ExplodeSoundTag = BossGameplayTags::Sound_Crunch_Missile_Explode;
	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	SetRootComponent(Collision);
	Collision->InitSphereRadius(8.0f);
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Collision->SetCollisionObjectType(TerObjectType::Attack);
	Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Collision->SetGenerateOverlapEvents(false);
	MissileMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MissileMesh"));
	MissileMesh->SetupAttachment(Collision);
	MissileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

bool ABossMissileActor::Launch(FVector InTargetLocation, FVector InGroundNormal)
{
	if (bIsFlying || bHasImpacted || InTargetLocation.ContainsNaN()
		|| !FMath::IsFinite(FlightDuration) || FlightDuration <= 0.0f
		|| !FMath::IsFinite(ArcHeight) || ArcHeight < 0.0f) { return false; }
	StartLocation = GetActorLocation();
	TargetLocation = InTargetLocation;
	ElapsedTime = 0.0f;
	FlightArcHeight = ArcHeight * FMath::FRandRange(ArcHeightScaleRange.X, ArcHeightScaleRange.Y);
	FlightLateralOffset = FMath::FRandRange(-LateralArcSpread, LateralArcSpread);
	Collision->IgnoreActorWhenMoving(GetOwner(), true);
	Collision->IgnoreActorWhenMoving(GetInstigator(), true);
	bIsFlying = true;
	SetActorTickEnabled(true);
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
	{
		FlightSoundComponent = Sound->SpawnAttached(LaunchSoundTag, Collision);
	}
	if (FlightSmoke && GetNetMode() != NM_DedicatedServer)
	{
		// World-owned so the existing smoke can finish after the missile is destroyed.
		FlightSmokeComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), FlightSmoke,
			GetActorTransform().TransformPosition(FlightSmokeOffset), GetActorRotation());
		if (FlightSmokeComponent)
		{
			FlightSmokeComponent->AttachToComponent(Collision, FAttachmentTransformRules::KeepWorldTransform);
			FlightSmokeComponent->SetAbsolute(false, false, false);
			FlightSmokeComponent->SetRelativeLocation(FlightSmokeOffset);
			FlightSmokeComponent->SetRelativeRotation(FRotator::ZeroRotator);
		}
	}
	if (ImpactIndicatorClass && FMath::IsFinite(ExplosionRadius) && ExplosionRadius > 0.0f)
	{
		const FVector Normal = InGroundNormal.GetSafeNormal(SMALL_NUMBER, FVector::UpVector);
		FActorSpawnParameters Spawn;
		Spawn.Owner = GetOwner();
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		IndicatorActor = GetWorld()->SpawnActor<ATerMissileImpactIndicator>(ImpactIndicatorClass,
			TargetLocation + Normal * ImpactIndicatorHeight, FRotator::ZeroRotator, Spawn);
		if (IndicatorActor)
		{
			IndicatorActor->WarningSoundTag = WarningSoundTag;
			IndicatorActor->Initialize(ExplosionRadius, Normal, FlightDuration);
		}
		return true;
	}
	// 모양/머테리얼은 BP가 구성하며, 발사 시 착탄면 위치와 반경만 적용한다.
	static const FName IndicatorTag(TEXT("Missile.ImpactIndicator"));
	TInlineComponentArray<UStaticMeshComponent*, 4> Meshes(this);
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (Mesh->ComponentHasTag(IndicatorTag))
		{
			ImpactIndicator = Mesh;
			break;
		}
	}
	if (ImpactIndicator && ImpactIndicator->GetStaticMesh()
		&& FMath::IsFinite(ExplosionRadius) && ExplosionRadius > 0.0f)
	{
		const FVector Normal = InGroundNormal.GetSafeNormal(SMALL_NUMBER, FVector::UpVector);
		const FVector Size = ImpactIndicator->GetStaticMesh()->GetBounds().BoxExtent * 2.0;
		ImpactIndicator->SetAbsolute(true, true, true);
		ImpactIndicator->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ImpactIndicator->SetWorldLocationAndRotation(TargetLocation + Normal * ImpactIndicatorHeight,
			FRotationMatrix::MakeFromZ(Normal).ToQuat());
		ImpactIndicator->SetWorldScale3D(FVector(
			2.0f * ExplosionRadius / FMath::Max(Size.X, 1.0),
			2.0f * ExplosionRadius / FMath::Max(Size.Y, 1.0), 1.0));
		if (ImpactIndicatorMaterial) { ImpactIndicator->SetMaterial(0, ImpactIndicatorMaterial); }
		ImpactIndicator->SetVisibility(true, true);
	}
	return true;
}

void ABossMissileActor::ClearImpactIndicator()
{
	if (IsValid(IndicatorActor)) { IndicatorActor->Destroy(); }
	IndicatorActor = nullptr;
	if (IsValid(ImpactIndicator)) { ImpactIndicator->SetVisibility(false, true); }
	ImpactIndicator = nullptr;
}

void ABossMissileActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopFlightSound();
	StopFlightSmoke();
	ClearImpactIndicator();
	Super::EndPlay(EndPlayReason);
}

void ABossMissileActor::Destroyed()
{
	StopFlightSound();
	StopFlightSmoke();
	ClearImpactIndicator();
	Super::Destroyed();
}

void ABossMissileActor::StopFlightSound()
{
	if (UAudioComponent* Sound = FlightSoundComponent.Get()) { Sound->Stop(); }
	FlightSoundComponent.Reset();
}

void ABossMissileActor::StopFlightSmoke()
{
	if (IsValid(FlightSmokeComponent))
	{
		FlightSmokeComponent->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		FlightSmokeComponent->Deactivate();
	}
	FlightSmokeComponent = nullptr;
}

void ABossMissileActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bIsFlying || bHasImpacted) { return; }
	ElapsedTime += DeltaSeconds;
	const float Time = FMath::Clamp(ElapsedTime / FlightDuration, 0.0f, 1.0f);
	if (IndicatorActor) { IndicatorActor->SetFlightProgress(Time); }
	// 초반 진행을 늦추고 후반을 빠르게 한다. 포물선의 정점도 비행 후반으로 이동한다.
	const float Progress = Time * Time;
	FVector Position = FMath::Lerp(StartLocation, TargetLocation, Progress);
	if (FlightPathCurve)
	{
		// Authored curves already contain their launch acceleration and early crest.
		const FVector Shape = FlightPathCurve->GetVectorValue(Time);
		const FVector Forward = (TargetLocation - StartLocation).GetSafeNormal2D();
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
		Position = FMath::Lerp(StartLocation, TargetLocation, Shape.X)
			+ Right * (Shape.Y * ArcHeight + FlightLateralOffset * 4.0f * Time * (1.0f - Time))
			+ FVector::UpVector * (Shape.Z * FlightArcHeight);
		if (Time >= 1.0f) { Position = TargetLocation; }
	}
	else
	{
		Position.Z += 4.0f * FlightArcHeight * Progress * (1.0f - Progress);
		const FVector Right = FVector::CrossProduct(FVector::UpVector, (TargetLocation - StartLocation).GetSafeNormal2D());
		Position += Right * (FlightLateralOffset * 4.0f * Progress * (1.0f - Progress));
	}
	const FVector Direction = Position - GetActorLocation();
	FHitResult Hit;
	SetActorLocationAndRotation(Position, Direction.IsNearlyZero() ? GetActorRotation() : Direction.Rotation(), true, &Hit);
	if (Hit.bBlockingHit)
	{
		Impact(Hit);
	}
	else if (Time >= 1.0f)
	{
		// 착탄점은 호출자가 지면 Trace로 정한다. 접촉 없이 도달했을 때도 그 지점에서 끝난다.
		Hit.Location = Position;
		Hit.ImpactPoint = Position;
		Hit.Normal = FVector::UpVector;
		Hit.ImpactNormal = FVector::UpVector;
		Impact(Hit);
	}
}

void ABossMissileActor::Impact(const FHitResult& Hit)
{
	if (bHasImpacted) { return; }
	bHasImpacted = true;
	bIsFlying = false;
	SetActorTickEnabled(false);
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StopFlightSound();
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
	{
		Sound->PlayAtLocation(ExplodeSoundTag, Hit.ImpactPoint);
	}
	if (IndicatorActor)
	{
		// 미사일은 즉시 제거하되 경고의 착탄 블링크는 끝까지 실행한다.
		IndicatorActor->BeginImpact();
		IndicatorActor = nullptr;
	}
	ClearImpactIndicator();
	ApplyExplosionDamage(Hit.ImpactPoint);
	if (ScreenEffectEntryTag.IsValid())
	{
		UTerScreenEffectFunctions::PlayScreenEffectInRadius(this, ScreenEffectEntryTag,
			Hit.ImpactPoint, ScreenEffectInnerRadius, ScreenEffectOuterRadius, GetOwner());
	}
	OnImpact(Hit);
	Destroy();
}

void ABossMissileActor::ApplyExplosionDamage(const FVector& Origin)
{
	if (!HasAuthority() || !FMath::IsFinite(ExplosionRadius) || ExplosionRadius <= 0.0f) { return; }
	UAbilitySystemComponent* SourceASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner());
	if (!IsValid(SourceASC)) { return; }
	TArray<FHitResult> Hits;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(BossMissileExplosion), false, this);
	QueryParams.AddIgnoredActor(GetOwner());
	GetWorld()->SweepMultiByProfile(Hits, Origin, Origin, FQuat::Identity,
		TEXT("EnemyAttack"), FCollisionShape::MakeSphere(ExplosionRadius), QueryParams);
	TSet<AActor*> HitActors;
	for (const FHitResult& Hit : Hits)
	{
		AActor* Target = Hit.GetActor();
		if (!IsValid(Target) || Target == GetOwner() || Target == this || HitActors.Contains(Target)) { continue; }
		HitActors.Add(Target);
		FTerCombatHitDispatchParams Params;
		Params.SourceAbilitySystem = SourceASC;
		Params.Target = Target;
		Params.HitResult = Hit;
		Params.HitId = TEXT("MissileExplosion");
		Params.AttackDirection = Target->GetActorLocation() - Origin;
		Params.bCanBeGuarded = false;
		Params.FixedDamage = ExplosionDamage;
		Params.PoiseDamage = ExplosionPoiseDamage;
		Params.ReactionStage = ExplosionReactionStage;
		Params.AttackTag = ExplosionAttackTag;
		Params.HitVFX.EffectTag = ExplosionEffectTag;
		FTerCombatHitDispatcher::Dispatch(Params);
	}
}
