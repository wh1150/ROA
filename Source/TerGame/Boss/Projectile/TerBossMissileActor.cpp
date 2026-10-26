#include "Boss/Projectile/TerBossMissileActor.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DecalComponent.h"
#include "Curves/CurveVector.h"
#include "Kismet/GameplayStatics.h"
#include "Physics/TerPhysics.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Engine/World.h"

ABossMissileActor::ABossMissileActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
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
	Collision->IgnoreActorWhenMoving(GetOwner(), true);
	Collision->IgnoreActorWhenMoving(GetInstigator(), true);
	bIsFlying = true;
	SetActorTickEnabled(true);
	if (ImpactIndicatorMaterial && FMath::IsFinite(ExplosionRadius) && ExplosionRadius > 0.0f)
	{
		const FVector Normal = InGroundNormal.GetSafeNormal(SMALL_NUMBER, FVector::UpVector);
		ImpactIndicator = UGameplayStatics::SpawnDecalAtLocation(GetWorld(), ImpactIndicatorMaterial,
			FVector(64.0f, ExplosionRadius, ExplosionRadius), TargetLocation, (-Normal).Rotation());
		if (ImpactIndicator) { ImpactIndicator->SetFadeScreenSize(0.0f); }
	}
	return true;
}

void ABossMissileActor::ClearImpactIndicator()
{
	if (IsValid(ImpactIndicator)) { ImpactIndicator->DestroyComponent(); }
	ImpactIndicator = nullptr;
}

void ABossMissileActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearImpactIndicator();
	Super::EndPlay(EndPlayReason);
}

void ABossMissileActor::Destroyed()
{
	ClearImpactIndicator();
	Super::Destroyed();
}

void ABossMissileActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bIsFlying || bHasImpacted) { return; }
	ElapsedTime += DeltaSeconds;
	const float Time = FMath::Clamp(ElapsedTime / FlightDuration, 0.0f, 1.0f);
	// 초반 진행을 늦추고 후반을 빠르게 한다. 포물선의 정점도 비행 후반으로 이동한다.
	const float Progress = Time * Time;
	FVector Position = FMath::Lerp(StartLocation, TargetLocation, Progress);
	if (FlightPathCurve)
	{
		const FVector Shape = FlightPathCurve->GetVectorValue(Progress);
		const FVector Forward = (TargetLocation - StartLocation).GetSafeNormal2D();
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
		Position = FMath::Lerp(StartLocation, TargetLocation, Shape.X)
			+ Right * (Shape.Y * ArcHeight) + FVector::UpVector * (Shape.Z * ArcHeight);
		if (Time >= 1.0f) { Position = TargetLocation; }
	}
	else { Position.Z += 4.0f * ArcHeight * Progress * (1.0f - Progress); }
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
	ClearImpactIndicator();
	ApplyExplosionDamage(Hit.ImpactPoint);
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
		FTerCombatHitDispatcher::Dispatch(Params);
	}
}
