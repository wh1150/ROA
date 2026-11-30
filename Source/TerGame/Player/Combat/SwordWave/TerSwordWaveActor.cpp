#include "TerSwordWaveActor.h"
#include "TerSwordWaveScarDefinition.h"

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
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "Math/RotationMatrix.h"
#include "Physics/TerPhysics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

#if WITH_EDITOR
#include "UObject/UnrealType.h"
#endif

namespace
{
	const FName BrushActive(TEXT("BrushActive"));
	const FName BrushStartTime(TEXT("BrushStartTime"));
	const FName BrushDrawDuration(TEXT("BrushDrawDuration"));
	const FName BrushEraseDuration(TEXT("BrushEraseDuration"));
	const FName BrushFadeDelay(TEXT("BrushFadeDelay"));
	const FName BrushDrawLimit(TEXT("BrushDrawLimit"));
}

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
	Niagara = CreateDefaultSubobject<UNiagaraComponent>(TEXT("WaveNiagara"));
	Niagara->SetupAttachment(RootComponent);
	Niagara->SetAutoActivate(false);
	// Shared hard reference loads with the projectile class, before the attack notify fires.
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> DefaultEffect(
		TEXT("/Game/Ter/Player/Combat/SwordWave/Niagara/NS_Projectile_Slash.NS_Projectile_Slash"));
	WaveEffect = DefaultEffect.Object;
}

void ATerSwordWaveActor::Initialize(const FVector& Direction, bool bInLeaveScars)
{
	bLeaveScars = bInLeaveScars;
	if (ScarClass)
	{
		const auto* Settings = ScarClass->GetDefaultObject<UTerSwordWaveScarDefinition>();
		ScarMaterial = Settings->ScarMaterial;
		ScarEffect = Settings->ScarEffect;
		ScarWidth = Settings->ScarWidth;
		ScarLengthScale = Settings->ScarLengthScale;
		ScarFadeDelay = Settings->ScarFadeDelay;
		ScarSampleDistance = Settings->ScarSampleDistance;
		ScarSpawnDistance = Settings->ScarSpawnDistance;
	}
	TravelDirection = Direction.GetSafeNormal();
	HalfSize = Size.ComponentMax(FVector(1.0)) * 0.5;
	StopDistance = FMath::Max(0.0f, Distance);
}

#if WITH_EDITOR
void ATerSwordWaveActor::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	if (PropertyChangedEvent.MemberProperty &&
		PropertyChangedEvent.MemberProperty->GetFName() == GET_MEMBER_NAME_CHECKED(ATerSwordWaveActor, ScarClass))
	{
		// Once an author chooses a definition, clearing it must not resurrect hidden legacy scars.
		ScarMaterial = nullptr;
	}
}
#endif

void ATerSwordWaveActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Niagara->SetAsset(WaveEffect);
	// The trailing material scrolls backwards at the projectile's travel speed (cm/s).
	Niagara->SetCustomPrimitiveDataFloat(0, Speed);
	Niagara->SetCustomPrimitiveDataFloat(3, Travelled);
	// The slash system's main render geometry spans 550 cm along local X/Y.
	Niagara->SetRelativeScale3D(Size.ComponentMax(FVector(1.0)) / 550.0);
	Mesh->SetVisibility(!WaveEffect);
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
#if WITH_EDITOR
	if (GetWorld() && GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		// Persona preview worlds do not dispatch BeginPlay.
		bAllowTickBeforeBeginPlay = true;
		if (WaveEffect)
		{
			Niagara->Activate(true);
		}
	}
#endif
}

void ATerSwordWaveActor::BeginPlay()
{
	Super::BeginPlay();
	if ((!WaveEffect && !WaveMesh) || Speed <= 0.0f || StopDistance <= 0.0f || TravelDirection.IsNearlyZero())
	{
		Destroy();
		return;
	}
	MoveAndHit(0.0f);
	if (!IsActorBeingDestroyed() && WaveEffect && GetNetMode() != NM_DedicatedServer)
	{
		Niagara->Activate(true);
	}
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

void ATerSwordWaveActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(ScarContacts); ++Index)
	{
		UpdateScarProgress(Index, nullptr);
	}
	Super::EndPlay(EndPlayReason);
}

void ATerSwordWaveActor::MoveAndHit(float Step)
{
	const FVector Start = GetActorLocation();
	Step = FMath::Min(Step, FMath::Max(0.0f, StopDistance - Travelled));
#if WITH_EDITOR
	if (GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		// Show the actual projectile defaults without any gameplay collision or damage.
		SetActorLocation(Start + TravelDirection * Step);
		Travelled += Step;
		Niagara->SetCustomPrimitiveDataFloat(3, Travelled);
		if (Speed <= 0.0f || Travelled >= StopDistance - UE_KINDA_SMALL_NUMBER)
		{
			FinishTravel();
		}
		return;
	}
#endif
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
		FCollisionObjectQueryParams DamageTypes(TerObjectType::Enemy);
		DamageTypes.AddObjectTypesToQuery(TerObjectType::Breakable);

		QueryHits.Reset();
		GetWorld()->SweepMultiByObjectType(QueryHits, Start, End, Rotation,
			DamageTypes, Shape, Query);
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
			Params.AttackSource = TerCombatGameplayTags::AttackSource_Player;
			Params.bHitStop = bHitStop;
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
	// Use actual movement so pauses, hitches and the final shortened step stay in sync.
	Niagara->SetCustomPrimitiveDataFloat(3, Travelled);
	if (Travelled >= StopDistance - UE_KINDA_SMALL_NUMBER)
	{
		FinishTravel();
	}
}

void ATerSwordWaveActor::FinishTravel()
{
	if (WaveEffect && GetNetMode() != NM_DedicatedServer)
	{
		constexpr float SmokeLingerTime = 0.4f;
		Niagara->SetCustomPrimitiveDataFloat(1, FMath::Max(GetGameTimeSinceCreation(), UE_KINDA_SMALL_NUMBER));
		Niagara->SetCustomPrimitiveDataFloat(2, SmokeLingerTime);
		// Finish surface contact now; the remaining lifetime is visual only.
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(ScarContacts); ++Index)
		{
			UpdateScarProgress(Index, nullptr);
		}
		SetActorTickEnabled(false);
		SetLifeSpan(SmokeLingerTime);
	}
	else
	{
		Destroy();
	}
}

void ATerSwordWaveActor::LeaveScars(const FVector& Start, float Step, const FCollisionQueryParams& Query)
{
	if (!bLeaveScars || !ScarMaterial || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const float Spacing = FMath::Max(ScarSampleDistance, 10.0f);
	int32 Samples = 0;
	while (DistanceToScarSample <= Step && Samples < 16)
	{
		const float SampleTime = GetWorld()->GetTimeSeconds() - (Step - DistanceToScarSample) / FMath::Max(Speed, 1.0f);
		SampleScarContacts(Start + TravelDirection * DistanceToScarSample, SampleTime, Query);
		DistanceToScarSample += Spacing;
		++Samples;
	}
	// Bound work after a hitch; break contact rather than bridge an unchecked region.
	if (DistanceToScarSample <= Step)
	{
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(ScarContacts); ++Index)
		{
			UpdateScarProgress(Index, nullptr);
			ScarContacts[Index] = FHitResult();
		}
		DistanceToScarSample = Step + Spacing;
	}
	DistanceToScarSample -= Step;
	if (Travelled + Step >= StopDistance - UE_KINDA_SMALL_NUMBER)
	{
		SampleScarContacts(Start + TravelDirection * Step, GetWorld()->GetTimeSeconds(), Query);
	}
}

void ATerSwordWaveActor::UpdateScarProgress(int32 ContactIndex, const FVector* ContactPoint)
{
	for (int32 Index = DrawingScars.Num() - 1; Index >= 0; --Index)
	{
		FTerSwordWaveScar& Scar = DrawingScars[Index];
		if (Scar.ContactIndex != ContactIndex)
		{
			continue;
		}
		UDecalComponent* Decal = Scar.Decal.Get();
		UMaterialInstanceDynamic* DynamicMaterial = Scar.Material.Get();
		if (Decal && DynamicMaterial)
		{
			if (ContactPoint)
			{
				Scar.Progress = FMath::Clamp(static_cast<float>(FVector::DotProduct(*ContactPoint - Scar.Start, Scar.Direction) / Scar.Length),
					Scar.Progress, 1.0f);
				if (UNiagaraComponent* Effects = Scar.Effects.Get())
				{
					Effects->SetWorldLocation(Scar.Start + Scar.Direction * (Scar.Length * Scar.Progress));
				}
				if (Scar.Progress < 1.0f)
				{
					continue;
				}
			}
			else
			{
				// Freeze the paint boundary once contact ends; erasing continues without this actor.
				DynamicMaterial->SetScalarParameterValue(BrushDrawLimit, Scar.Progress);
				if (Scar.Progress <= UE_KINDA_SMALL_NUMBER)
				{
					Decal->DestroyComponent();
					if (UNiagaraComponent* Effects = Scar.Effects.Get()) Effects->DestroyComponent();
				}
				// Keep the original lifespan so a soft erase can finish even after partial contact.
			}
		}
		if (UNiagaraComponent* Effects = Scar.Effects.Get())
		{
			// Stop spawning once the brush completes or loses contact; existing particles finish naturally.
			Effects->Deactivate();
		}
		DrawingScars.RemoveAtSwap(Index, 1, EAllowShrinking::No);
	}
}

void ATerSwordWaveActor::SampleScarContacts(const FVector& Center, float SampleTime, const FCollisionQueryParams& Query)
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
			UpdateScarProgress(Index, bConnected ? &Contact.ImpactPoint : nullptr);
			FVector Tangent = FVector::VectorPlaneProject(TravelDirection, Normal).GetSafeNormal();
			const bool bHeadOn = Tangent.IsNearlyZero();
			const FVector SurfaceSpan = FVector::VectorPlaneProject(Span, Normal);
			if (bHeadOn)
			{
				// A frontal impact cuts across the blade's span, not along its travel direction.
				Tangent = SurfaceSpan.GetSafeNormal();
			}
			const FVector Delta = bConnected ? FVector::VectorPlaneProject(Contact.ImpactPoint - Previous.ImpactPoint, Normal) : FVector::ZeroVector;
			ScarDistanceSinceSpawn[Index] = bConnected ? ScarDistanceSinceSpawn[Index] + Delta.Size() : 0.0f;
			const float SpawnSpacing = FMath::Max(ScarSpawnDistance, 10.0f);
			const bool bSpawn = (!bConnected || ScarDistanceSinceSpawn[Index] + UE_KINDA_SMALL_NUMBER >= SpawnSpacing) &&
				(ScarMaxCount <= 0 || ScarSpawnCount[Index] < ScarMaxCount);
			if (bSpawn && !Tangent.IsNearlyZero() && !(bHeadOn && bConnected))
			{
				const float Length = bHeadOn ? SurfaceSpan.Size() * 2.0f :
					(bConnected ? Delta.Size() : FMath::Min(FMath::Max(ScarWidth, 1.0f), FMath::Max(ScarSampleDistance, 10.0f)));
				if (Length > UE_KINDA_SMALL_NUMBER)
				{
					const FVector AlongSurface = bConnected && !bHeadOn ? Delta.GetSafeNormal() : Tangent;
					// Orient the material's dissolve toward projectile travel.
					const FRotator Rotation = FRotationMatrix::MakeFromXZ(-Normal, bHeadOn ? AlongSurface : -AlongSurface).Rotator();
					// Stretch along surface travel only; frontal scars run across the blade instead.
					const float DecalHalfLength = Length * 0.525f * (bHeadOn ? 1.0f : FMath::Max(ScarLengthScale, 0.01f));
					// Anchor the rear end at contact, extending the scar forward by its full length.
					const FVector Position = Contact.ImpactPoint + Normal * 0.15 +
						(bHeadOn ? FVector::ZeroVector : AlongSurface * DecalHalfLength);
					const float SurfaceSpeed = bHeadOn ? Speed : Speed * FMath::Abs(FVector::DotProduct(TravelDirection, AlongSurface));
					const float FadeDuration = DecalHalfLength * 2.0f / FMath::Max(SurfaceSpeed, 1.0f);
					const float DrawDuration = bHeadOn ? 0.0f : FadeDuration;
					const float FadeDelay = FMath::Max(ScarFadeDelay, 0.0f);
					// The original decal's noisy gradient handles reveal/erase in the shader.
					// Keep both durations tied to surface speed; only broken contact changes the draw limit.
					UMaterialInstanceDynamic* DynamicMaterial = UMaterialInstanceDynamic::Create(ScarMaterial, GetTransientPackage());
					DynamicMaterial->SetScalarParameterValue(BrushActive, 1.0f);
					DynamicMaterial->SetScalarParameterValue(BrushStartTime, SampleTime);
					DynamicMaterial->SetScalarParameterValue(BrushDrawDuration, DrawDuration);
					DynamicMaterial->SetScalarParameterValue(BrushEraseDuration, FadeDuration);
					DynamicMaterial->SetScalarParameterValue(BrushFadeDelay, FadeDelay);
					DynamicMaterial->SetScalarParameterValue(BrushDrawLimit, 1.0f);
					const float Lifetime = FMath::Max(UE_KINDA_SMALL_NUMBER,
						SampleTime + DrawDuration + FadeDelay + FadeDuration - GetWorld()->GetTimeSeconds());
					UDecalComponent* Decal = UGameplayStatics::SpawnDecalAttached(DynamicMaterial,
						FVector(4.0f, FMath::Max(ScarWidth, 1.0f) * 0.5f, DecalHalfLength), Contact.GetComponent(),
						NAME_None, Position, Rotation, EAttachLocation::KeepWorldPosition, Lifetime);
					if (Decal)
					{
						++ScarSpawnCount[Index];
						ScarDistanceSinceSpawn[Index] = bConnected ? FMath::Max(0.0f, ScarDistanceSinceSpawn[Index] - SpawnSpacing) : 0.0f;
						// The contacted structure owns the decal; never destroy that owner on fade.
						Decal->bDestroyOwnerAfterFade = false;
						UNiagaraComponent* Effects = nullptr;
						if (ScarEffect)
						{
							// The source effect travels along local X, with local Z pointing off the surface.
							const FRotator EffectRotation = FRotationMatrix::MakeFromXZ(AlongSurface, Normal).Rotator();
							const FVector EffectStart = Contact.ImpactPoint + Normal * 0.15;
							// 400 cm is the preserved Large scar's authored width; distance is covered by brush motion.
							const FVector EffectScale(FMath::Max(ScarWidth, 1.0f) / 400.0f);
							Effects = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ScarEffect,
								EffectStart, EffectRotation, EffectScale, true, true, ENCPoolMethod::None, false);
							if (Effects)
							{
								// Use an unpooled component: an outstanding expiry timer must never affect a reused effect.
								FTimerHandle Expiry;
								GetWorld()->GetTimerManager().SetTimer(Expiry,
									FTimerDelegate::CreateWeakLambda(Effects, [Effects]() { Effects->DestroyComponent(); }),
									Lifetime, false);
							}
						}
						if (!bHeadOn)
						{
							FTerSwordWaveScar& Scar = DrawingScars.AddDefaulted_GetRef();
							Scar.Decal = Decal;
							Scar.Material = DynamicMaterial;
							Scar.Effects = Effects;
							Scar.Start = Contact.ImpactPoint + Normal * 0.15;
							Scar.Direction = AlongSurface;
							Scar.Length = DecalHalfLength * 2.0f;
							Scar.ContactIndex = Index;
						}
					}
				}
			}
		}
		else
		{
			UpdateScarProgress(Index, nullptr);
		}
		ScarContacts[Index] = Contact;
	}
}
