#include "TerSwordWaveActor.h"

#include "AbilitySystemGlobals.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DecalComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/Material.h"
#include "Kismet/GameplayStatics.h"
#include "Math/RotationMatrix.h"
#include "Physics/TerPhysics.h"

ATerSwordWaveActor::ATerSwordWaveActor()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("ProjectileRoot")));
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WaveMesh"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCastShadow(false);
}

void ATerSwordWaveActor::Initialize(const FVector& Direction)
{
	TravelDirection = Direction.GetSafeNormal();
	HalfSize = Size.ComponentMax(FVector(1.0)) * 0.5;
	StopDistance = FMath::Max(0.0f, Distance);
}

void ATerSwordWaveActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Mesh->SetStaticMesh(WaveMesh);
	Mesh->SetMaterial(0, Material ? Material.Get() : UMaterial::GetDefaultMaterial(MD_Surface));
	if (WaveMesh)
	{
		const FBoxSphereBounds Bounds = WaveMesh->GetBounds();
		const FVector MeshScale = Size.ComponentMax(FVector(1.0)) /
			(Bounds.BoxExtent * 2.0).ComponentMax(FVector(UE_KINDA_SMALL_NUMBER));
		Mesh->SetRelativeScale3D(MeshScale);
		Mesh->SetRelativeLocation(-Bounds.Origin * MeshScale);
	}
}

void ATerSwordWaveActor::BeginPlay()
{
	Super::BeginPlay();
	if (!WaveMesh || Speed <= 0.0f || StopDistance <= 0.0f || TravelDirection.IsNearlyZero())
	{
		Destroy();
		return;
	}
	MoveAndHit(0.0f);
}

void ATerSwordWaveActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsValid(GetOwner()))
	{
		Destroy();
		return;
	}
	MoveAndHit(FMath::Max(0.0f, DeltaSeconds) * Speed);
}

void ATerSwordWaveActor::MoveAndHit(float Step)
{
	const FVector Start = GetActorLocation();
	Step = FMath::Min(Step, FMath::Max(0.0f, StopDistance - Travelled));
	const FQuat Rotation = GetActorQuat();
	const FCollisionShape Shape = FCollisionShape::MakeBox(HalfSize);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(TerSwordWave), false, GetOwner());
	Query.AddIgnoredActor(this);
	if (!bHitWall)
	{
		// Only the center stops the wave; large blades may intersect the floor or wall edges.
		constexpr float WallProbeRadius = 10.0f;
		const FCollisionShape WallShape = FCollisionShape::MakeSphere(WallProbeRadius);
		FCollisionObjectQueryParams Walls;
		Walls.AddObjectTypesToQuery(ECC_WorldStatic);
		Walls.AddObjectTypesToQuery(ECC_WorldDynamic);
		Walls.AddObjectTypesToQuery(TerObjectType::Obstacle);
		QueryHits.Reset();
		GetWorld()->SweepMultiByObjectType(QueryHits, Start, Start + TravelDirection * Step,
			FQuat::Identity, Walls, WallShape, Query);
		float FirstDistance = TNumericLimits<float>::Max();
		for (const FHitResult& Hit : QueryHits)
		{
			// Trigger volumes do not stop the wave. World geometry must block Visibility.
			if (Hit.GetComponent() && Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Block)
			{
				FirstDistance = FMath::Min(FirstDistance, Hit.Distance);
			}
		}
		if (FirstDistance != TNumericLimits<float>::Max())
		{
			bHitWall = true;
			const FVector LocalDirection = Rotation.UnrotateVector(TravelDirection).GetAbs();
			// Center-probe contact happens later than blade-edge contact. Keep the same final burial depth.
			const float Depth = FVector::DotProduct(HalfSize, LocalDirection) + WallProbeRadius;
			StopDistance = FMath::Min(StopDistance, Travelled + FirstDistance + Depth);
			Step = FMath::Min(Step, FMath::Max(0.0f, StopDistance - Travelled));
		}
	}
	const FVector End = Start + TravelDirection * Step;
	if (GetOwner()->HasAuthority())
	{
		QueryHits.Reset();
		GetWorld()->SweepMultiByObjectType(QueryHits, Start, End, Rotation,
			FCollisionObjectQueryParams(TerObjectType::Enemy), Shape, Query);
		UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
		for (const FHitResult& Hit : QueryHits)
		{
			AActor* Target = Hit.GetActor();
			if (!AbilitySystem || !IsValid(Target) || HitActors.Contains(TWeakObjectPtr<AActor>(Target)))
			{
				continue;
			}
			HitActors.Add(Target);
			FTerCombatHitDispatchParams Params;
			Params.SourceAbilitySystem = AbilitySystem;
			Params.AttackSource = TerCombatGameplayTags::AttackSource_Player_SwordWave;
			Params.Target = Target;
			Params.HitResult = Hit;
			Params.AttackDirection = TravelDirection;
			Params.FixedDamage = Damage;
			Params.AttackType = ETerAttackType::Weak;
			Params.bCanBeGuarded = true;
			FTerCombatHitDispatcher::Dispatch(Params);
		}
	}
	LeaveScars(Start, Step, Query);
	SetActorLocation(End);
	Travelled += Step;
	if (Travelled >= StopDistance - UE_KINDA_SMALL_NUMBER)
	{
		Destroy();
	}
}

void ATerSwordWaveActor::LeaveScars(const FVector& Start, float Step, const FCollisionQueryParams& Query)
{
	if (!ScarMaterial || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const float Spacing = FMath::Max(ScarSampleDistance, 10.0f);
	int32 Samples = 0;
	while (DistanceToScarSample <= Step && Samples < 16)
	{
		SampleScarContacts(Start + TravelDirection * DistanceToScarSample, Query);
		DistanceToScarSample += Spacing;
		++Samples;
	}
	// Bound work after a hitch; break contact rather than bridge an unchecked region.
	if (DistanceToScarSample <= Step)
	{
		for (FHitResult& Contact : ScarContacts)
		{
			Contact = FHitResult();
		}
		DistanceToScarSample = Step + Spacing;
	}
	DistanceToScarSample -= Step;
}

void ATerSwordWaveActor::SampleScarContacts(const FVector& Center, const FCollisionQueryParams& Query)
{
	FCollisionObjectQueryParams Walls;
	Walls.AddObjectTypesToQuery(ECC_WorldStatic);
	Walls.AddObjectTypesToQuery(ECC_WorldDynamic);
	Walls.AddObjectTypesToQuery(TerObjectType::Obstacle);
	FCollisionQueryParams SurfaceQuery = Query;
	SurfaceQuery.bTraceComplex = true;
	const FVector Span = GetActorQuat().GetAxisY() * HalfSize.Y;
	const FVector Thickness = GetActorQuat().GetAxisZ() * HalfSize.Z;
	const FVector Depth = GetActorQuat().GetAxisX() * HalfSize.X;
	const FVector Edges[] = { Span, -Span, Thickness, -Thickness, Depth, -Depth };
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Edges); ++Index)
	{
		ScarQueryHits.Reset();
		GetWorld()->LineTraceMultiByObjectType(ScarQueryHits, Center, Center + Edges[Index], Walls, SurfaceQuery);
		FHitResult Contact;
		for (const FHitResult& Hit : ScarQueryHits)
		{
			UPrimitiveComponent* Surface = Hit.GetComponent();
			if (!Hit.bStartPenetrating && Surface && Surface->bReceivesDecals &&
				Surface->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Block &&
				!Hit.ImpactNormal.IsNearlyZero() && (!Contact.GetComponent() || Hit.Distance < Contact.Distance))
			{
				Contact = Hit;
			}
		}
		const FHitResult& Previous = ScarContacts[Index];
		if (Contact.GetComponent())
		{
			const FVector Normal = Contact.ImpactNormal.GetSafeNormal();
			const bool bConnected = Previous.GetComponent() == Contact.GetComponent() &&
				FVector::DotProduct(Previous.ImpactNormal, Normal) > 0.95 &&
				FVector::DistSquared(Previous.ImpactPoint, Contact.ImpactPoint) <= FMath::Square(FMath::Max(ScarSampleDistance, 10.0f) * 2.0f);
			FVector Tangent = FVector::VectorPlaneProject(TravelDirection, Normal).GetSafeNormal();
			const bool bHeadOn = Tangent.IsNearlyZero();
			const FVector SurfaceSpan = FVector::VectorPlaneProject(Span, Normal);
			if (bHeadOn)
			{
				// A frontal impact cuts across the blade's span, not along its travel direction.
				Tangent = SurfaceSpan.GetSafeNormal();
			}
			const FVector Delta = bConnected ? FVector::VectorPlaneProject(Contact.ImpactPoint - Previous.ImpactPoint, Normal) : FVector::ZeroVector;
			if (!Tangent.IsNearlyZero() && !(bHeadOn && bConnected))
			{
				const float Length = bHeadOn ? SurfaceSpan.Size() * 2.0f :
					(bConnected ? Delta.Size() : FMath::Min(FMath::Max(ScarWidth, 1.0f), FMath::Max(ScarSampleDistance, 10.0f)));
				if (Length > UE_KINDA_SMALL_NUMBER)
				{
					const FVector Position = (bConnected ? (Previous.ImpactPoint + Contact.ImpactPoint) * 0.5 : Contact.ImpactPoint) + Normal * 0.15;
					const FRotator Rotation = FRotationMatrix::MakeFromXZ(-Normal, bConnected && !bHeadOn ? Delta.GetSafeNormal() : Tangent).Rotator();
					// Stretch along surface travel only; frontal scars run across the blade instead.
					const float DecalHalfLength = Length * (bHeadOn ? 0.525f : 5.25f);
					UDecalComponent* Decal = UGameplayStatics::SpawnDecalAttached(ScarMaterial,
						FVector(4.0f, FMath::Max(ScarWidth, 1.0f) * 0.5f, DecalHalfLength), Contact.GetComponent(),
						NAME_None, Position, Rotation, EAttachLocation::KeepWorldPosition, FMath::Max(ScarLifetime, 0.01f));
					if (Decal)
					{
						// The contacted structure owns the decal; never destroy that owner on fade.
						Decal->SetFadeOut(0.0f, FMath::Max(ScarLifetime, 0.01f), false);
					}
				}
			}
		}
		ScarContacts[Index] = Contact;
	}
}
