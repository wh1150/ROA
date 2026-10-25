#include "VFX/TerShieldProjectileTestActor.h"

#include "AbilitySystemComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Components/ArrowComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "VFX/TerPlayerShieldVFXComponent.h"
#include "VFX/TerShieldLaunchPreviewComponent.h"

ATerShieldProjectileTestActor::ATerShieldProjectileTestActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	LaunchDirection = CreateDefaultSubobject<UArrowComponent>(TEXT("LaunchDirection"));
	LaunchDirection->SetupAttachment(RootComponent);
	SourceAbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("SourceAbilitySystem"));
	SourceAbilitySystem->SetIsReplicated(false);
#if WITH_EDITORONLY_DATA
	LaunchPreview = CreateEditorOnlyDefaultSubobject<UTerShieldLaunchPreviewComponent>(TEXT("LaunchPreview"));
	if (LaunchPreview) { LaunchPreview->SetupAttachment(RootComponent); }
#endif
}

void ATerShieldProjectileTestActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
#if WITH_EDITORONLY_DATA
	if (LaunchPreview) { LaunchPreview->SetRadius(SpawnRadius); }
#endif
}

void ATerShieldProjectileTestActor::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority() || !SphereMesh) { return; }
	SourceAbilitySystem->InitAbilityActorInfo(this, this);
	SphereComponents.Reserve(PoolCapacity);
	for (int32 Index = 0; Index < PoolCapacity; ++Index)
	{
		UStaticMeshComponent* Sphere = NewObject<UStaticMeshComponent>(this);
		Sphere->SetupAttachment(RootComponent);
		Sphere->SetMobility(EComponentMobility::Movable);
		Sphere->SetStaticMesh(SphereMesh);
		Sphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Sphere->SetGenerateOverlapEvents(false);
		Sphere->SetCastShadow(false);
		Sphere->SetVisibility(false);
		Sphere->SetAbsolute(true, true, true);
		Sphere->RegisterComponent();
		SphereComponents.Add(Sphere);
	}
	if (bAutoFire) { StartFiring(); }
}

void ATerShieldProjectileTestActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(FireTimer);
	Super::EndPlay(EndPlayReason);
}

bool ATerShieldProjectileTestActor::ResolveTarget()
{
	AActor* Candidate = IsValid(TargetActor) ? TargetActor.Get() : UGameplayStatics::GetPlayerPawn(this, 0);
	if (ResolvedTarget.Get() != Candidate)
	{
		ResolvedTarget = Candidate;
		TargetShield = Candidate ? Candidate->FindComponentByClass<UTerPlayerShieldVFXComponent>() : nullptr;
		PreviousTargetCenter = GetTargetCenter();
	}
	return ResolvedTarget.IsValid() && TargetShield.IsValid();
}

FVector ATerShieldProjectileTestActor::GetTargetCenter() const
{
	return ResolvedTarget.IsValid() ? ResolvedTarget->GetActorTransform().TransformPositionNoScale(
		TargetShield.IsValid() ? TargetShield->CenterOffset : FVector::ZeroVector) : FVector::ZeroVector;
}

void ATerShieldProjectileTestActor::StartFiring()
{
	if (!HasActorBegunPlay() || !HasAuthority() || SphereComponents.Num() != PoolCapacity) { return; }
	bAutoFire = true;
	GetWorldTimerManager().ClearTimer(FireTimer);
	const float Delay = FireRate > 0.0f ? 1.0f / FMath::Clamp(FireRate, 0.01f, 100.0f) : 0.1f;
	GetWorldTimerManager().SetTimer(FireTimer, this, &ThisClass::AutoFire, Delay, true, 0.1f);
}

void ATerShieldProjectileTestActor::StopFiring()
{
	bAutoFire = false;
	GetWorldTimerManager().ClearTimer(FireTimer);
}

void ATerShieldProjectileTestActor::AutoFire()
{
	if (!bAutoFire) { StopFiring(); return; }
	if (FireRate > 0.0f) { FireBurst(); }
	// Looping timers retain fractional time across frames. Reconfigure only when the artist changes rate.
	const float Delay = FireRate > 0.0f ? 1.0f / FMath::Clamp(FireRate, 0.01f, 100.0f) : 0.1f;
	if (!FMath::IsNearlyEqual(GetWorldTimerManager().GetTimerRate(FireTimer), Delay))
	{
		GetWorldTimerManager().SetTimer(FireTimer, this, &ThisClass::AutoFire, Delay, true);
	}
}

int32 ATerShieldProjectileTestActor::FireBurst()
{
	if (!HasActorBegunPlay() || !HasAuthority() || SphereComponents.Num() != PoolCapacity) { return 0; }
	const bool bHasTarget = ResolveTarget();
	if (bAimAtTarget && !bHasTarget) { return 0; }
	const FVector Center = GetTargetCenter();
	int32 Launched = 0;
	for (int32 Index = 0; Index < PoolCapacity && Launched < FMath::Clamp(SpheresPerBurst, 1, PoolCapacity); ++Index)
	{
		FShot& Shot = Shots[Index];
		if (Shot.bActive) { continue; }
		const float Angle = FMath::FRand() * UE_TWO_PI;
		const float Radius = FMath::Sqrt(FMath::FRand()) * FMath::Max(0.0f, SpawnRadius);
		Shot.Position = GetActorLocation() + (GetActorRightVector() * FMath::Cos(Angle)
			+ GetActorUpVector() * FMath::Sin(Angle)) * Radius;
		const FVector Direction = bAimAtTarget ? (Center - Shot.Position).GetSafeNormal() : GetActorForwardVector();
		Shot.Velocity = Direction * FMath::Max(1.0f, SphereSpeed);
		Shot.Radius = FMath::Max(1.0f, SphereRadius);
		Shot.Damage = FMath::Max(0.0f, DamagePerSphere);
		Shot.Lifetime = FMath::Max(0.1f, SphereLifetime);
		Shot.Age = 0.0f;
		Shot.bActive = true;
		UStaticMeshComponent* Sphere = SphereComponents[Index];
		const float MeshRadius = FMath::Max(1.0f, SphereMesh->GetBounds().BoxExtent.GetMax());
		Sphere->SetWorldScale3D(FVector(Shot.Radius / MeshRadius));
		Sphere->SetWorldLocation(Shot.Position);
		Sphere->SetVisibility(true);
		++Launched;
		++ActiveSphereCount;
	}
	if (Launched > 0)
	{
		if (!IsActorTickEnabled()) { PreviousTargetCenter = Center; }
		SetActorTickEnabled(true);
	}
	return Launched;
}

void ATerShieldProjectileTestActor::ReturnToPool(const int32 Index)
{
	Shots[Index].bActive = false;
	SphereComponents[Index]->SetVisibility(false);
	--ActiveSphereCount;
}

void ATerShieldProjectileTestActor::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bHasTarget = ResolveTarget();
	const FVector Center = GetTargetCenter();
	for (int32 Index = 0; Index < SphereComponents.Num(); ++Index)
	{
		FShot& Shot = Shots[Index];
		if (!Shot.bActive) { continue; }
		const FVector Next = Shot.Position + Shot.Velocity * DeltaSeconds;
		// Relative swept sphere intersection handles high speed and a moving target without substep traces.
		const FVector Start = Shot.Position - PreviousTargetCenter;
		const FVector Travel = (Next - Center) - Start;
		const double Radius = FMath::Max(1.0f, TargetShieldRadius) + Shot.Radius;
		const double C = Start.SizeSquared() - Radius * Radius;
		const double A = Travel.SizeSquared();
		const double B = FVector::DotProduct(Start, Travel);
		const double Discriminant = B * B - A * C;
		double Time = -1.0;
		if (C <= 0.0) { Time = 0.0; }
		else if (A > UE_SMALL_NUMBER && Discriminant >= 0.0) { Time = (-B - FMath::Sqrt(Discriminant)) / A; }
		if (bHasTarget && Time >= 0.0 && Time <= 1.0)
		{
			const FVector ImpactCenter = FMath::Lerp(PreviousTargetCenter, Center, Time);
			const FVector Normal = (FMath::Lerp(Shot.Position, Next, Time) - ImpactCenter).GetSafeNormal();
			FTerCombatHitDispatchParams Hit;
			Hit.SourceAbilitySystem = SourceAbilitySystem;
			Hit.Target = ResolvedTarget.Get();
			Hit.HitId = TEXT("ShieldTestSphere");
			Hit.FixedDamage = Shot.Damage;
			Hit.AttackDirection = Shot.Velocity.GetSafeNormal();
			Hit.bCanBeGuarded = true;
			Hit.AttackTag = AttackTag;
			Hit.AttackType = AttackType;
			Hit.HitResult = FHitResult(ResolvedTarget.Get(), nullptr,
				ImpactCenter + Normal * FMath::Max(1.0f, TargetShieldRadius), Normal);
			Hit.HitResult.bBlockingHit = true;
			if (FTerCombatHitDispatcher::Dispatch(Hit)) { ++ResolvedHitCount; }
			ReturnToPool(Index);
			continue;
		}
		Shot.Age += DeltaSeconds;
		if (Shot.Age >= Shot.Lifetime) { ReturnToPool(Index); continue; }
		Shot.Position = Next;
		SphereComponents[Index]->SetWorldLocation(Next);
	}
	PreviousTargetCenter = Center;
	if (ActiveSphereCount == 0) { SetActorTickEnabled(false); }
}
