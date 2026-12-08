#include "Character/TerStrafeDrone.h"
#include "Character/TerDroneCarrierSphere.h"
#include "Data/TerEnemyAttributeSet.h"
#include "Suget/Scan/TerScannableComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "CollisionQueryParams.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/Message/TerEnemyDeathMessage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Common/TerDroneGroup.h"
#include "Common/TerEnemyHitSound.h"
#include "Common/TerDroneStandaloneComponent.h"
#include "Common/TerRandomMuzzleFlashComponent.h"
#include "Character/TerCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Physics/TerPhysics.h"
#include "Combat/Ride/TerRideWall.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Player/Abilities/TerGameplayAbility_RideDrone.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/MeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "World/Spawn/TerEnemySpawner.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace TerStrafeDronePrivate
{
	static const FName MuzzleSocket(TEXT("Muzzle"));
	static const FName BodyBone(TEXT("body"));
	static const FName EnemyAttackProfile(TEXT("EnemyAttack"));
	static const FName TrailVelocityParameter(TEXT("User.X_Velocity"));
	static const FName TrailScaleParameter(TEXT("User.BulletScaleFactor"));
	static const FName ShellScaleParameter(TEXT("User.Bullet Scale"));
	constexpr int32 PathCurveSamples = 24;
	constexpr int32 PathExitSamples = 6;
	/** 탄과 조준 레이저가 닿는 최대 거리. */
	constexpr double ShotRange = 6000.0;

	const FCollisionResponseParams EnemyShotTraceResponses = []()
	{
		FCollisionResponseParams Responses;
		Responses.CollisionResponse.SetResponse(TerObjectType::Breakable, ECR_Ignore);
		return Responses;
	}();

	/**
	 * 피격 상자에 내접하는 타원체와 선분(Start→End)의 첫 교점. 구체처럼 정육면체 상자는 정확히 그 구가 되고,
	 * 드론처럼 납작한 상자는 몸통에 가까운 타원체가 된다. 시작점이 안쪽이거나 닿지 않으면 false.
	 */
	bool SegmentVsInscribedEllipsoid(const UBoxComponent* Box, const FVector& Start, const FVector& End, FVector& OutPoint, FVector& OutNormal)
	{
		const FTransform Transform = Box->GetComponentTransform();
		const FVector Extent = Box->GetUnscaledBoxExtent();
		if (Extent.GetMin() <= KINDA_SMALL_NUMBER) return false;
		const FVector LocalStart = Transform.InverseTransformPosition(Start);
		const FVector LocalEnd = Transform.InverseTransformPosition(End);
		const FVector Origin = LocalStart / Extent;
		const FVector Direction = (LocalEnd - LocalStart) / Extent;
		const double A = Direction.SizeSquared();
		if (A < KINDA_SMALL_NUMBER) return false;
		const double B = 2.0 * FVector::DotProduct(Origin, Direction);
		const double C = Origin.SizeSquared() - 1.0;
		const double Discriminant = B * B - 4.0 * A * C;
		if (Discriminant < 0.0) return false;
		// 시작점이 이미 타원체 안쪽이면(대상에 바짝 붙어 쏠 때) 그 자리에서 맞은 것으로 본다.
		if (C < 0.0)
		{
			OutPoint = Start;
			OutNormal = (Start - Transform.GetLocation()).GetSafeNormal();
			return true;
		}
		const double Alpha = (-B - FMath::Sqrt(Discriminant)) / (2.0 * A);
		if (Alpha < 0.0 || Alpha > 1.0) return false;
		const FVector LocalPoint = LocalStart + (LocalEnd - LocalStart) * Alpha;
		OutPoint = Transform.TransformPosition(LocalPoint);
		// 타원체 표면의 법선(기울기)을 월드로 돌린다.
		OutNormal = Transform.GetRotation().RotateVector(LocalPoint / (Extent * Extent)).GetSafeNormal();
		return true;
	}

	double Cross2D(const FVector2D& A, const FVector2D& B) { return A.X * B.Y - A.Y * B.X; }
	FVector2D Rotate2D(const FVector2D& V, const double Radians)
	{
		const double C = FMath::Cos(Radians), S = FMath::Sin(Radians);
		return FVector2D(V.X * C - V.Y * S, V.X * S + V.Y * C);
	}
}

ATerStrafeDrone::ATerStrafeDrone()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::Disabled;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	// 플레이어 근접 공격이 닿는 피격 상자. BeginPlay에서 메시 크기에 맞춘다.
	Hurtbox = CreateDefaultSubobject<UAIHurtboxComponent>(TEXT("HurtBox"));
	Hurtbox->SetupAttachment(SceneRoot);
	Hurtbox->InitBoxExtent(FVector(80.0, 80.0, 45.0));

	ScannableComponent = CreateDefaultSubobject<UTerScannableComponent>(TEXT("ScannableComponent"));
	ScannableComponent->SetMaxScanDistance(5000.0f);
	ScannableComponent->SetScannableInfo(NSLOCTEXT("TerEnemy", "StrafeDroneScanName", "Drone"), FText::GetEmpty());
	ScannableComponent->SetMarkerColor(FLinearColor(1.0f, 0.08f, 0.05f));
	ScannableComponent->SetOutlineColor(ScannableComponent->GetMarkerColor());

	AbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	SoundCatalogComponent = TerEnemyHitSound::CreateSoundCatalog(this);
	static ConstructorHelpers::FObjectFinder<USoundBase> ShotWaves[] = {
		ConstructorHelpers::FObjectFinder<USoundBase>(TEXT("/Game/Ter/Enemy/Drone/Audio/SW_Drone_Shot_01")),
		ConstructorHelpers::FObjectFinder<USoundBase>(TEXT("/Game/Ter/Enemy/Drone/Audio/SW_Drone_Shot_02")),
		ConstructorHelpers::FObjectFinder<USoundBase>(TEXT("/Game/Ter/Enemy/Drone/Audio/SW_Drone_Shot_03")),
		ConstructorHelpers::FObjectFinder<USoundBase>(TEXT("/Game/Ter/Enemy/Drone/Audio/SW_Drone_Shot_04")),
		ConstructorHelpers::FObjectFinder<USoundBase>(TEXT("/Game/Ter/Enemy/Drone/Audio/SW_Drone_Shot_05")) };
	for (const ConstructorHelpers::FObjectFinder<USoundBase>& Wave : ShotWaves)
	{
		if (Wave.Object) ShotSounds.Add(Wave.Object);
	}
	static ConstructorHelpers::FObjectFinder<USoundBase> FlightWave(TEXT("/Game/Ter/Enemy/Drone/Audio/SW_Drone_FlightLoop"));
	FlightLoopSound = FlightWave.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> ThrowExplosionWave(TEXT("/Game/Ter/Enemy/Drone/Audio/SW_Drone_ThrowExplosion"));
	ThrowExplosionSound = ThrowExplosionWave.Object;

	RideAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("RideAnchor"));
	RideAnchor->SetupAttachment(SceneRoot);
	RideAnchor->SetRelativeLocation(FVector(0.0, 0.0, 180.0));

	// 플레이어 상호작용 탐색(OverlapMultiByObjectType, Interactable)에 걸리도록 기체보다 넉넉하게. 구체와 같은 설정.
	InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
	InteractionBounds->SetupAttachment(SceneRoot);
	InteractionBounds->SetRelativeLocation(FVector(0.0, 0.0, 100.0));
	InteractionBounds->InitBoxExtent(FVector(350.0, 350.0, 300.0));
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionBounds->SetCollisionObjectType(TerObjectType::Interactable);
	InteractionBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionBounds->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	InteractionBounds->SetCanEverAffectNavigation(false);

	LedMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LedMesh"));
	LedMesh->SetupAttachment(SceneRoot);
	LedMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LedMesh->SetGenerateOverlapEvents(false);
	LedMesh->SetCastShadow(false);
	LedMesh->SetCanEverAffectNavigation(false);

	StrafeWarning = CreateDefaultSubobject<UNiagaraComponent>(TEXT("StrafeWarning"));
	StrafeWarning->SetupAttachment(LedMesh);
	StrafeWarning->SetAutoActivate(false);
	StrafeWarning->SetAbsolute(false, false, true);
	StrafeWarning->SetRelativeScale3D(FVector(5.0));

	LedLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("LedLight"));
	LedLight->SetupAttachment(LedMesh);
	LedLight->SetCastShadows(false);
	LedLight->SetIntensity(800.0f);
	LedLight->SetAttenuationRadius(160.0f);

	AimCone = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AimCone"));
	AimDot = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AimDot"));
	for (UStaticMeshComponent* Visual : { AimCone.Get(), AimDot.Get() })
	{
		Visual->SetupAttachment(SceneRoot);
		Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Visual->SetGenerateOverlapEvents(false);
		Visual->SetCastShadow(false);
		Visual->SetCanEverAffectNavigation(false);
		Visual->SetVisibility(false);
		// 비균일 액터 스케일과 무관하게 월드 거리로 원뿔 크기를 정한다.
		Visual->SetAbsolute(false, false, true);
	}

	AimScan = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AimScan"));
	AimScan->SetupAttachment(SceneRoot);
	// 발사된 광선은 월드에 남고, 다음 광선만 현재 렌즈/원뿔에서 새로 발사된다.
	AimScan->SetAbsolute(true, true, true);
	AimScan->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AimScan->SetGenerateOverlapEvents(false);
	AimScan->SetCanEverAffectNavigation(false);
	AimScan->SetCastShadow(false);
	AimScan->SetVisibility(false);

	Standalone = CreateDefaultSubobject<UTerDroneStandaloneComponent>(TEXT("Standalone"));
}

UAbilitySystemComponent* ATerStrafeDrone::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void ATerStrafeDrone::BeginPlay()
{
	Super::BeginPlay();

	TInlineComponentArray<UMeshComponent*> CameraCollisionMeshes(this);
	for (UMeshComponent* Mesh : CameraCollisionMeshes)
	{
		Mesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}

	InitializeAimScan();

	TInlineComponentArray<USkeletalMeshComponent*> Meshes(this);
	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		if (Mesh->GetFName() == DroneMeshName) CachedDroneMesh = Mesh;
		else if (Mesh->GetFName() == MinigunMeshName) CachedMinigunMesh = Mesh;
	}
	CachedMuzzleFlash = FindComponentByClass<UTerRandomMuzzleFlashComponent>();
	AbilitySystem->InitAbilityActorInfo(this, this);
	if (CachedMinigunMesh) CachedMinigunMesh->SetPlayRate(0.0f);

	if (CachedDroneMesh)
	{
		// 액터 원점은 메시 아래쪽에 있다. 피격 상자와 추락 접지는 메시 중심·크기로 잡는다.
		const FBoxSphereBounds Local = CachedDroneMesh->CalcBounds(CachedDroneMesh->GetRelativeTransform());
		LocalMeshCenter = Local.Origin;
		CrashContactRadius = FMath::Max(15.0, Local.BoxExtent.Z);
		Hurtbox->SetRelativeLocation(LocalMeshCenter);
		Hurtbox->SetBoxExtent((Local.BoxExtent * 1.25 + FVector(15.0)) * HurtboxScale);

		// LED는 BP에서 잡은 위치 그대로 몸체 본을 따라가게 붙인다.
		const FName Socket = CachedDroneMesh->DoesSocketExist(TerStrafeDronePrivate::BodyBone) ? TerStrafeDronePrivate::BodyBone : NAME_None;
		LedMesh->AttachToComponent(CachedDroneMesh, FAttachmentTransformRules::KeepWorldTransform, Socket);

		DroneMeshRelative = CachedDroneMesh->GetRelativeTransform();
		DroneMeshObjectType = CachedDroneMesh->GetCollisionObjectType();
		DroneMeshCollision = CachedDroneMesh->GetCollisionEnabled();
		DroneMeshResponses = CachedDroneMesh->GetCollisionResponseToChannels();
	}
	if (CachedMinigunMesh)
	{
		MinigunParent = CachedMinigunMesh->GetAttachParent();
		MinigunSocket = CachedMinigunMesh->GetAttachSocketName();
		MinigunRelative = CachedMinigunMesh->GetRelativeTransform();
		MinigunObjectType = CachedMinigunMesh->GetCollisionObjectType();
		MinigunCollision = CachedMinigunMesh->GetCollisionEnabled();
		MinigunResponses = CachedMinigunMesh->GetCollisionResponseToChannels();
	}
	if (LedMesh->GetMaterial(0)) LedMID = LedMesh->CreateDynamicMaterialInstance(0);
	if (AimCone->GetMaterial(0)) AimConeMID = AimCone->CreateDynamicMaterialInstance(0);
	if (LedMID) LedBaseIntensity = LedMID->K2_GetScalarParameterValue(LedIntensityParameter);
	LedBaseLight = LedLight->Intensity;
	FloatPhase = FVector(FMath::FRandRange(0.0f, UE_TWO_PI), FMath::FRandRange(0.0f, UE_TWO_PI), FMath::FRandRange(0.0f, UE_TWO_PI));
	HoldResponseScale = FMath::FRandRange(0.45f, 0.85f);
	CurrentWreckLifetime = WreckLifetime;

	// 분대가 소환한 드론은 Launch 전까지 숨겨 둔다. 레벨 배치, 드론 무리, 적 스포너의 단독 드론은 그 자리에서 순찰을 시작한다.
	// (모체 폭발 때 튀어나오는 시체 드론도 Owner가 없지만 곧바로 분해되므로 순찰·공격하지 않는다.)
	const AActor* SpawnOwner = GetOwner();
	if (SpawnOwner && !SpawnOwner->IsA<ATerDroneGroup>() && !SpawnOwner->IsA<ATerEnemySpawner>())
	{
		Deactivate();
	}
	else
	{
		HoldPoint = GetActorLocation();
		SetState(ETerStrafeDroneState::Holding);
		SetFansRunning(true);
		Standalone->StartStandalone();
	}
}

void ATerStrafeDrone::SetState(const ETerStrafeDroneState NewState)
{
	StrafeWarning->DeactivateImmediate();
	State = NewState;
	StateTime = 0.0f;
	// 풀에 있거나 추락·잔해인 드론은 스캔에 잡히지 않는다(풀 재사용 때문에 컴포넌트는 지우지 않는다).
	if (ScannableComponent)
	{
		ScannableComponent->SetScanEnabled(NewState != ETerStrafeDroneState::Inactive
			&& NewState != ETerStrafeDroneState::Crashing && NewState != ETerStrafeDroneState::Wrecked);
	}
	const float WarningDuration = FMath::Min(StrafeWarningDuration, StrafeTelegraphTime);
	if (State == ETerStrafeDroneState::Strafing && StrafeWarningFX && WarningDuration > 0.0f)
	{
		StrafeWarning->SetAsset(StrafeWarningFX);
		// 원본 1초짜리 단발 섬광을 예고 길이에 맞추고, 기체 스케일과 무관하게 표시한다.
		StrafeWarning->SetCustomTimeDilation(1.0f / WarningDuration);
		StrafeWarning->Activate(true);
	}
	if (State == ETerStrafeDroneState::Wrecked) WreckStartTime = GetWorld()->GetTimeSeconds();
	AimScan->SetVisibility(false);
	if (State == ETerStrafeDroneState::AimCharging)
	{
		for (FAimScanRay& Ray : AimScanRays) Ray = {};
		NextAimScanRay = 0;
	}
	if (!IsAimedAttacking())
	{
		AimCone->SetVisibility(false);
		AimDot->SetVisibility(false);
		AimedTarget.Reset();
	}
	UpdateLed();

	if ((NewState == ETerStrafeDroneState::Crashing || NewState == ETerStrafeDroneState::Wrecked)
		&& HasAuthority() && GetOwner<ATerEnemySpawner>())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Dead, 1);
	}
}

void ATerStrafeDrone::UpdateLed()
{
	const bool bAttack = State == ETerStrafeDroneState::Strafing || IsAimedAttacking()
		|| State == ETerStrafeDroneState::Ridden || State == ETerStrafeDroneState::Thrown;
	// 빨강으로 바뀌는 순간 한 번 강하게 번쩍인다.
	LedFlashRemaining = bAttack ? LedFlashDuration : 0.0f;
	ApplyLedFlash();
	const bool bAlert = State == ETerStrafeDroneState::Launching || State == ETerStrafeDroneState::Holding
		|| State == ETerStrafeDroneState::Recovering || State == ETerStrafeDroneState::Returning || State == ETerStrafeDroneState::Startled;
	const bool bOn = bAttack || bAlert;
	LedMesh->SetVisibility(bOn, true);
	if (!bOn) return;

	const FLinearColor Color = bAttack ? AttackLedColor : AlertLedColor;
	LedLight->SetLightColor(Color);
	if (LedMID) LedMID->SetVectorParameterValue(LedColorParameter, Color);
}

FVector ATerStrafeDrone::GetDefaultLockOnPivotLocation() const
{
	return GetMeshCenter();
}

bool ATerStrafeDrone::TryGetLockOnLocation(FVector& OutLocation) const
{
	if (!IsAlive() || IsHidden()) return false;
	OutLocation = GetDefaultLockOnPivotLocation();
	return true;
}

FVector ATerStrafeDrone::GetMeshCenter() const
{
	return GetActorTransform().TransformPosition(LocalMeshCenter);
}

void ATerStrafeDrone::Launch(const FVector& Start, const FVector& Side)
{
	const FVector SideDir = Side.GetSafeNormal2D();
	// 하늘을 바라본 채 모체 안에서 사출된다.
	SetActorLocationAndRotation(Start, FRotator(EjectPitch, SideDir.IsNearlyZero() ? GetActorRotation().Yaw : SideDir.Rotation().Yaw, 0.0));
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	Hurtbox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SetActorTickEnabled(true);
	Velocity = FVector(0.0, 0.0, EjectSpeed) + SideDir * EjectSideSpeed;
	BarrelSpin = BarrelTarget = 0.0f;
	bFiring = false;
	bPoweredDown = false;
	bDownedBroadcast = false;
	bRideActive = false;
	bEndingRide = false;
	CurrentWreckLifetime = WreckLifetime;
	SetFansRunning(true);
	if (CachedMinigunMesh) CachedMinigunMesh->SetPlayRate(0.0f);
	HoldPoint = Start;
	HoldVelocity = FVector::ZeroVector;
	SmoothedHoldVelocity = FVector::ZeroVector;
	SetState(ETerStrafeDroneState::Launching);
}

void ATerStrafeDrone::ReturnToCarrier(const FVector& Entry, const FVector& Hatch)
{
	if (!IsAlive() || bPoweredDown) return;
	HoldPoint = Entry;
	ReturnHatch = Hatch;
	if (State == ETerStrafeDroneState::Returning) return;
	FocusTarget.Reset();
	StrafeTarget.Reset();
	HoldVelocity = SmoothedHoldVelocity = FVector::ZeroVector;
	bFiring = false;
	BarrelTarget = 0.0f;
	bReturnEntering = false;
	SetState(ETerStrafeDroneState::Returning);
}

void ATerStrafeDrone::TickReturn(const float DeltaSeconds)
{
	if (!bReturnEntering)
	{
		TickHold(DeltaSeconds);
		if (FVector::DistSquared(GetActorLocation(), HoldPoint) <= FMath::Square(60.0))
		{
			bReturnEntering = true;
			Velocity = FVector::ZeroVector;
		}
		return;
	}
	// 구체를 우회해 해치 위에 도착한 뒤에만 본체 안으로 진입한다.
	const FVector Previous = GetActorLocation();
	const FVector Next = FMath::VInterpConstantTo(Previous, ReturnHatch, DeltaSeconds, HoldMaxSpeed * 0.4f);
	SetActorLocation(Next);
	Velocity = DeltaSeconds > UE_SMALL_NUMBER ? (Next - Previous) / DeltaSeconds : FVector::ZeroVector;
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(-60.0f, GetActorRotation().Yaw, 0.0f), DeltaSeconds, 3.0f));
	if (FVector::DistSquared(Next, ReturnHatch) <= FMath::Square(15.0)) Deactivate();
}

float ATerStrafeDrone::GetCorpseDissolveEndDelay() const
{
	if (!CorpseDissolveMaterial) return 0.0f;
	const float Duration = FMath::Clamp(CorpseDissolveDuration, 0.0f, FMath::Max(CurrentWreckLifetime, 0.0f));
	return FTerDroneCorpseDissolve::GetEndDelay(Duration);
}

void ATerStrafeDrone::Deactivate()
{
	CorpseDissolve.Reset();
	// 탑승자가 붙은 채 풀로 돌아가지 않게 먼저 해제한다.
	if (bRideActive) EndRide(ETerRideEndReason::Destroyed);
	RestoreFromBreak();
	StopFlightSound();
	SetState(ETerStrafeDroneState::Inactive);
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	SetActorTickEnabled(false);
	Velocity = FVector::ZeroVector;
	StrafeTarget.Reset();
	HoldVelocity = FVector::ZeroVector;
	SmoothedHoldVelocity = FVector::ZeroVector;
	bDownedBroadcast = false;
}

void ATerStrafeDrone::ApplyLedFlash()
{
	// 남은 시간 비율의 제곱으로 빠르게 꺼지는 번쩍임.
	const float Alpha = LedFlashDuration > 0.0f ? FMath::Square(FMath::Clamp(LedFlashRemaining / LedFlashDuration, 0.0f, 1.0f)) : 0.0f;
	const float Scale = 1.0f + LedFlashBoost * Alpha;
	LedLight->SetIntensity(LedBaseLight * Scale);
	if (LedMID) LedMID->SetScalarParameterValue(LedIntensityParameter, LedBaseIntensity * Scale);
}

void ATerStrafeDrone::PowerDown()
{
	if (!IsAlive() || bPoweredDown) return;
	bPoweredDown = true;
	BlinkRemaining = ShutdownBlinkTime;
	bFiring = false;
	BarrelTarget = 0.0f;
	AimCone->SetVisibility(false);
	AimDot->SetVisibility(false);
	AimScan->SetVisibility(false);
	// 공격 중이던 드론은 맞은 것처럼 그대로 날아가 떨어진다. 떠 있던 드론은 점멸이 끝나면 떨어진다.
	if (State == ETerStrafeDroneState::Strafing || State == ETerStrafeDroneState::Recovering)
	{
		SetFansRunning(false);
		StartCrash(FVector::ZeroVector);
	}
}

void ATerStrafeDrone::BlowApart(const FVector& InVelocity, const float Lifetime)
{
	// 탑승 중인 드론이 분해되면 탑승자를 먼저 해제한다.
	if (bRideActive) EndRide(ETerRideEndReason::Destroyed);
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	Hurtbox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorTickEnabled(true);
	bPoweredDown = true;
	BlinkRemaining = 0.0f;
	SetFansRunning(false);
	CurrentWreckLifetime = Lifetime;
	Velocity = InVelocity;
	bCrashGrounded = true;
	if (CachedDroneMesh && CachedDroneMesh->GetPhysicsAsset())
	{
		BreakApart(GetActorLocation());
		// 구체에서 나온 시체는 분해 충격과 폭발 속도를 합친 뒤 원래의 1/6에서 80%로 줄인다.
		for (USkeletalMeshComponent* Mesh : { CachedDroneMesh.Get(), CachedMinigunMesh.Get() })
		{
			if (!Mesh || !Mesh->IsSimulatingPhysics()) continue;
			for (FBodyInstance* Body : Mesh->Bodies)
			{
				if (Body)
					Body->SetLinearVelocity((Body->GetUnrealWorldVelocity() + InVelocity) * (0.8 / 6.0), false);
			}
		}
	}
	else
	{
		Velocity *= 0.8 / 6.0;
		StartCrash(FVector::ZeroVector);
	}
}

void ATerStrafeDrone::SetFansRunning(const bool bRunning)
{
	// 팬 회전은 메시 애님(ABP)이 돌린다. 멈추면 애님 갱신을 세운다.
	if (CachedDroneMesh) CachedDroneMesh->bPauseAnims = !bRunning;
	if (!bRunning)
	{
		StopFlightSound();
	}
	else if (!FlightVoice.IsValid() && FlightLoopSound)
	{
		// 드론마다 음높이를 조금씩 달리해 여러 대가 겹쳐도 한 소리로 뭉치지 않게 한다.
		FlightVoice = UGameplayStatics::SpawnSoundAttached(FlightLoopSound, SceneRoot, NAME_None, FVector::ZeroVector,
			EAttachLocation::KeepRelativeOffset, false, 1.0f, FMath::FRandRange(0.95f, 1.05f));
	}
}

void ATerStrafeDrone::StopFlightSound()
{
	if (UAudioComponent* Voice = FlightVoice.Get()) Voice->FadeOut(0.3f, 0.0f);
	FlightVoice.Reset();
}

void ATerStrafeDrone::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	StateTime += DeltaSeconds;
	if (StrafeWarning->IsActive() && StateTime >= FMath::Min(StrafeWarningDuration, StrafeTelegraphTime))
	{
		StrafeWarning->DeactivateImmediate();
	}
	if (bPoweredDown)
	{
		// 전원이 끊기면 LED가 점멸하다 꺼진다. 떠 있던 드론은 그때 팬이 멈추며 제자리에서 떨어진다.
		BlinkRemaining = FMath::Max(0.0f, BlinkRemaining - DeltaSeconds);
		const bool bLit = BlinkRemaining > 0.0f && FMath::Frac(BlinkRemaining * ShutdownBlinkRate) < 0.5f;
		LedMesh->SetVisibility(bLit, true);
		if (BlinkRemaining <= 0.0f && IsAlive())
		{
			SetFansRunning(false);
			StartCrash(FVector::ZeroVector, 60.0);
		}
	}
	if (LedFlashRemaining > 0.0f)
	{
		LedFlashRemaining = FMath::Max(0.0f, LedFlashRemaining - DeltaSeconds);
		ApplyLedFlash();
	}

	switch (State)
	{
	case ETerStrafeDroneState::Launching: TickLaunch(DeltaSeconds); break;
	case ETerStrafeDroneState::Holding: TickHold(DeltaSeconds); break;
	case ETerStrafeDroneState::Strafing: TickStrafe(DeltaSeconds); break;
	case ETerStrafeDroneState::AimCharging:
	case ETerStrafeDroneState::AimBurst: TickAimedAttack(DeltaSeconds); break;
	case ETerStrafeDroneState::Recovering: TickRecover(DeltaSeconds); break;
	case ETerStrafeDroneState::Returning: TickReturn(DeltaSeconds); break;
	case ETerStrafeDroneState::Startled: TickStartled(DeltaSeconds); break;
	case ETerStrafeDroneState::Ridden: TickRidden(DeltaSeconds); break;
	case ETerStrafeDroneState::Thrown: TickThrown(DeltaSeconds); break;
	case ETerStrafeDroneState::Crashing: TickCrash(DeltaSeconds); break;
	case ETerStrafeDroneState::Wrecked:
	{
		const float Duration = FMath::Clamp(CorpseDissolveDuration, 0.0f, FMath::Max(CurrentWreckLifetime, 0.0f));
		const float Jitter = Duration > 0.0f && CorpseDissolveMaterial ? FTerDroneCorpseDissolve::StartTimeJitter : 0.0f;
		// Use the same world-game-time clock as the carrier's lifespan, independent of actor dilation.
		const float Remaining = CurrentWreckLifetime - (GetWorld()->GetTimeSeconds() - WreckStartTime);
		if (Duration > 0.0f && Remaining <= Duration + Jitter)
		{
			UMeshComponent* Meshes[] = { CachedDroneMesh.Get(), CachedMinigunMesh.Get() };
			CorpseDissolve.Begin(this, CorpseDissolveMaterial, Meshes, Duration);
			CorpseDissolve.Update(1.0f - Remaining / Duration);
		}
		if (Remaining <= -GetCorpseDissolveEndDelay()) Deactivate();
		return;
	}
	default:
		return;
	}
	TickBarrel(DeltaSeconds);
}

void ATerStrafeDrone::FaceAlong(const FVector& Direction, const float Pitch, const float DeltaSeconds, const float TurnSpeed)
{
	const FVector Flat = FVector(Direction.X, Direction.Y, 0.0).GetSafeNormal();
	const double Yaw = Flat.IsNearlyZero() ? GetActorRotation().Yaw : Flat.Rotation().Yaw;
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(Pitch, Yaw, 0.0), DeltaSeconds, TurnSpeed));
}

void ATerStrafeDrone::FaceFocus(const float DeltaSeconds, const float TurnSpeed)
{
	const AActor* Focus = FocusTarget.Get();
	FVector Look = Focus ? Focus->GetActorLocation() - GetActorLocation() : Velocity;
	Look.Z = 0.0;
	const double Yaw = Look.SizeSquared() > 100.0 ? Look.Rotation().Yaw : GetActorRotation().Yaw;

	// 몸체 기준으로 앞뒤 이동은 기수를, 좌우 이동은 옆으로 기울인다(헬기처럼 진행 방향으로 숙인다).
	const FRotator YawOnly(0.0, Yaw, 0.0);
	const double MaxSpeed = FMath::Max(1.0f, HoldMaxSpeed);
	const double Forward = FVector::DotProduct(Velocity, YawOnly.Vector()) / MaxSpeed;
	const double Right = FVector::DotProduct(Velocity, FRotationMatrix(YawOnly).GetUnitAxis(EAxis::Y)) / MaxSpeed;
	const FRotator Desired(-FMath::Clamp(Forward, -1.0, 1.0) * HoldMaxTilt, Yaw, FMath::Clamp(Right, -1.0, 1.0) * HoldMaxTilt);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), Desired, DeltaSeconds, TurnSpeed));
}

FVector ATerStrafeDrone::AvoidSphere(const FVector& Location, const FVector& Desired, const double DestinationDistance) const
{
	using namespace TerStrafeDronePrivate;
	if (AvoidRadius <= 0.0f || Location.Z > AvoidCenter.Z + AvoidRadius) return Desired;

	const FVector2D ToCenter(AvoidCenter.X - Location.X, AvoidCenter.Y - Location.Y);
	const double Distance = ToCenter.Size();
	FVector2D Move(Desired.X, Desired.Y);
	const FVector2D Front(AvoidFront.X, AvoidFront.Y);
	const FVector Adjusted(Move.X, Move.Y, Desired.Z);
	const double Speed = Move.Size();
	if (Distance < KINDA_SMALL_NUMBER || Speed < 1.0) return Adjusted;

	// 이미 너무 가까우면 바깥으로 밀어낸다.
	if (Distance < AvoidRadius)
	{
		const FVector2D Out = -ToCenter / Distance * (AvoidRadius - Distance) * 3.0;
		return FVector(Move.X + Out.X, Move.Y + Out.Y, Desired.Z);
	}

	// 목적지보다 모체가 가깝고, 가는 길이 모체를 스치면 접선 방향으로 비껴간다. 모체 뒤가 아니라 대상 쪽(앞)으로 돈다.
	const FVector2D Dir = Move / Speed;
	if (FVector2D::DotProduct(Dir, ToCenter) <= 0.0 || Distance > DestinationDistance) return Adjusted;
	if (FMath::Abs(Cross2D(Dir, ToCenter)) >= AvoidRadius) return Adjusted;
	const double Angle = FMath::Asin(FMath::Min(1.0, AvoidRadius / Distance));
	const FVector2D Left = Rotate2D(ToCenter / Distance, Angle), RightTangent = Rotate2D(ToCenter / Distance, -Angle);
	const FVector2D Tangent = Front.IsNearlyZero()
		? (Cross2D(ToCenter, Dir) >= 0.0 ? Left : RightTangent)
		: (FVector2D::DotProduct(Left, Front) >= FVector2D::DotProduct(RightTangent, Front) ? Left : RightTangent);
	return FVector(Tangent.X * Speed, Tangent.Y * Speed, Desired.Z);
}

void ATerStrafeDrone::TickLaunch(const float DeltaSeconds)
{
	// 하늘을 향해 솟구쳤다가, 기세가 꺾이면 기수를 내리고 떨어지면서 자세를 잡는다.
	Velocity.Z -= EjectGravity * DeltaSeconds;
	SetActorLocation(GetActorLocation() + Velocity * DeltaSeconds);

	if (Velocity.Z > 0.0)
	{
		const double Pitch = EjectPitch * FMath::Clamp(Velocity.Z / FMath::Max(1.0f, EjectSpeed), 0.0, 1.0);
		const FRotator Current = GetActorRotation();
		SetActorRotation(FMath::RInterpTo(Current, FRotator(Pitch, Current.Yaw, 0.0), DeltaSeconds, 6.0f));
	}
	else
	{
		FaceFocus(DeltaSeconds, 4.0f);
	}
	// 떨어지기 시작하면 자체 부력으로 낙하를 받아 내며 대형으로 간다.
	if (Velocity.Z < -120.0) SetState(ETerStrafeDroneState::Holding);
}

FVector ATerStrafeDrone::ConstrainFormationStep(const FVector& Start, const FVector& End) const
{
	if (AvoidRadius <= 0.0f) return End;
	const FVector FromCenter = Start - AvoidCenter;
	const double Radius = AvoidRadius;
	if (FromCenter.SizeSquared() < FMath::Square(Radius))
	{
		return AvoidCenter + FromCenter.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * (Radius + 1.0);
	}
	const FVector Step = End - Start;
	const double LengthSquared = Step.SizeSquared();
	if (LengthSquared < UE_SMALL_NUMBER) return End;
	const double B = FVector::DotProduct(FromCenter, Step);
	const double Discriminant = B * B - LengthSquared * (FromCenter.SizeSquared() - Radius * Radius);
	if (Discriminant <= 0.0) return End;
	const double HitTime = (-B - FMath::Sqrt(Discriminant)) / LengthSquared;
	// 끝점뿐 아니라 한 프레임의 전체 이동 선분을 검사해 관성·긴 프레임에도 구체를 관통하지 않는다.
	return HitTime >= 0.0 && HitTime <= 1.0 ? Start + Step * FMath::Max(0.0, HitTime - 0.001) : End;
}

void ATerStrafeDrone::TickHold(const float DeltaSeconds)
{
	// 대형 위치 주변을 느리게 떠다닌다(드론마다 위상이 다르다).
	const double Time = GetWorld()->GetTimeSeconds() * FloatSpeed;
	const FVector Float(
		FMath::Sin(Time * 0.83 + FloatPhase.X) * FloatAmplitude.X,
		FMath::Sin(Time * 0.71 + FloatPhase.Y) * FloatAmplitude.Y,
		FMath::Sin(Time * 0.97 + FloatPhase.Z) * FloatAmplitude.Z);
	const FVector Location = GetActorLocation();
	FVector Goal = HoldPoint + (State == ETerStrafeDroneState::Returning ? FVector::ZeroVector : Float);
	const double RouteRadius = AvoidRadius + 20.0;
	if (AvoidRadius > 0.0f && FVector::DistSquared(Goal, AvoidCenter) < FMath::Square(RouteRadius))
	{
		Goal = AvoidCenter + (Goal - AvoidCenter).GetSafeNormal(UE_SMALL_NUMBER,
			(Location - AvoidCenter).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)) * RouteRadius;
	}
	const FVector ToGoal = Goal - Location;
	// Do not copy the player's velocity immediately: each drone builds up tracking at its own rate.
	const float Step = FMath::Max(DeltaSeconds, 0.0f);
	SmoothedHoldVelocity = FMath::Lerp(SmoothedHoldVelocity, HoldVelocity, 1.0f - FMath::Exp(-2.0f * HoldResponseScale * Step));
	FVector Desired = (SmoothedHoldVelocity + ToGoal * HoldResponsiveness * HoldResponseScale).GetClampedToMaxSize(HoldMaxSpeed);
	if (AvoidRadius > 0.0f && FMath::PointDistToSegmentSquared(AvoidCenter, Location, Goal) < FMath::Square(RouteRadius))
	{
		const FVector Radial = (Location - AvoidCenter).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		FVector Tangent = FVector::VectorPlaneProject(ToGoal, Radial).GetSafeNormal();
		if (Tangent.IsNearlyZero()) Tangent = FVector::VectorPlaneProject(FVector::UpVector, Radial).GetSafeNormal();
		if (Tangent.IsNearlyZero()) Tangent = FVector::VectorPlaneProject(FVector::RightVector, Radial).GetSafeNormal();
		const double Sine = FMath::Clamp(RouteRadius / FMath::Max(1.0, FVector::Dist(Location, AvoidCenter)), 0.0, 1.0);
		const FVector Around = Tangent * Sine - Radial * FMath::Sqrt(FMath::Max(0.0, 1.0 - Sine * Sine));
		Desired = Around * Desired.Size();
	}
	Velocity = FMath::Lerp(Velocity, Desired, 1.0f - FMath::Exp(-2.5f * HoldResponseScale * Step));
	const FVector Proposed = Location + Velocity * DeltaSeconds;
	const FVector SafeLocation = ConstrainFormationStep(Location, Proposed);
	if (!SafeLocation.Equals(Proposed, 0.001))
	{
		const FVector Normal = (SafeLocation - AvoidCenter).GetSafeNormal();
		if (FVector::DotProduct(Velocity, Normal) < 0.0) Velocity = FVector::VectorPlaneProject(Velocity, Normal);
	}
	SetActorLocation(SafeLocation);
	FaceFocus(DeltaSeconds, 3.0f);
}

bool ATerStrafeDrone::BeginStrafe(AActor* Target, const FVector* FixedTargetLocation)
{
	if (State != ETerStrafeDroneState::Holding || !IsValid(Target)) return false;

	// 단독 공격은 예고가 끝날 때 조준한다. 교차 공격은 공유받은 목표 지점을 유지한다.
	StrafeTarget = Target;
	PlayerBulletHits = {};
	bStrafeTargetLocked = FixedTargetLocation != nullptr;
	StrafeTargetLocation = FixedTargetLocation ? *FixedTargetLocation : Target->GetActorLocation();
	bPathBuilt = false;
	NextFireTime = SpinUpTime;
	bFiring = false;
	bAimLocked = false;
	BarrelTarget = 1.0f;
	SetState(ETerStrafeDroneState::Strafing);
	return true;
}

bool ATerStrafeDrone::BeginAimedAttack(AActor* Target)
{
	if (State != ETerStrafeDroneState::Holding || bPoweredDown || !IsValid(Target)
		|| !CachedDroneMesh || !CachedMinigunMesh || !CachedMinigunMesh->DoesSocketExist(TerStrafeDronePrivate::MuzzleSocket)) return false;

	AimedTarget = Target;
	AimedTargetPoint = Target->GetActorLocation();
	PlayerBulletHits = {};
	bFiring = false;
	BarrelTarget = 1.0f;
	SetState(ETerStrafeDroneState::AimCharging);
	UpdateAimVisual(0.0f);
	return true;
}

void ATerStrafeDrone::FinishAimedAttack()
{
	bFiring = false;
	BarrelTarget = 0.0f;
	SetState(ETerStrafeDroneState::Holding);
}

void ATerStrafeDrone::UpdateAimVisual(const float Alpha)
{
	const FVector Origin = CachedDroneMesh->GetSocketTransform(TerStrafeDronePrivate::BodyBone).TransformPosition(AimLensOffset);
	if (State == ETerStrafeDroneState::AimCharging)
	{
		AimCone->SetVisibility(false);
		AimDot->SetVisibility(false);
		const FVector ToTarget = AimedTargetPoint - Origin;
		const double Distance = FMath::Max(ToTarget.Size(), 1.0);
		// 기존 원뿔의 반경을 그대로 사용한다. 각 광선은 새로 뽑은 방향에서 수명 동안 회전하지 않는다.
		const double Radius = FMath::Lerp(Distance * FMath::Tan(FMath::DegreesToRadians(AimConeHalfAngle)), 2.0, (double)Alpha);
		// 마지막 1/3에서 스캔 색을 집속 레이저의 빨간색으로 전환한다.
		AimScan->SetCustomPrimitiveDataFloat(0, FMath::Clamp(Alpha * 3.0f - 2.0f, 0.0f, 1.0f));
		UpdateAimScan(Origin, ToTarget.GetSafeNormal(), FMath::Atan(Radius / Distance));
		return;
	}
	static const FName FocusName(TEXT("Focus"));
	// 넓은 원뿔은 끝으로 갈수록 옅고, 집속할수록 끝까지 선명해진다.
	if (AimConeMID) AimConeMID->SetScalarParameterValue(FocusName, Alpha);
	// 조준이 고정된 뒤에는 탄이 나갈 방향으로 끝까지 뻗는다. 캐릭터가 피하면 그 너머 바닥에 닿는다.
	FVector End = State == ETerStrafeDroneState::AimBurst
		? Origin + LockedFireDirection * TerStrafeDronePrivate::ShotRange : AimedTargetPoint;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneAim), false, this);
	Params.AddIgnoredActor(GetOwner());
	FHitResult Hit;
	bool bHit = GetWorld()->LineTraceSingleByChannel(
		Hit, Origin, End, ECC_Visibility, Params, TerStrafeDronePrivate::EnemyShotTraceResponses);
	if (bHit)
	{
		End = Hit.ImpactPoint;
	}
	// 캐릭터는 Visibility를 막지 않으므로, 고정된 선이 아직 캐릭터 캡슐을 지나면 그 몸에서 끝낸다.
	const AActor* Target = AimedTarget.Get();
	if (State == ETerStrafeDroneState::AimBurst && Target)
	{
		float TargetRadius = 0.0f, TargetHalfHeight = 0.0f;
		Target->GetSimpleCollisionCylinder(TargetRadius, TargetHalfHeight);
		const FVector Center = Target->GetActorLocation();
		const FVector OnBeam = FMath::ClosestPointOnSegment(Center, Origin, End);
		if ((OnBeam - Center).Size2D() <= TargetRadius && FMath::Abs(OnBeam.Z - Center.Z) <= TargetHalfHeight)
		{
			End = OnBeam;
			bHit = true;
		}
	}
	const FVector ToEnd = End - Origin;
	const double Length = ToEnd.Size();
	const double Radius = FMath::Lerp(Length * FMath::Tan(FMath::DegreesToRadians(AimConeHalfAngle)), 2.0, (double)Alpha);
	AimCone->SetWorldLocationAndRotation(Origin, ToEnd.Rotation());
	AimCone->SetWorldScale3D(FVector(Length / 100.0, Radius / 50.0, Radius / 50.0));
	AimCone->SetVisibility(true);
	AimDot->SetWorldLocation(End);
	AimDot->SetWorldScale3D(FVector(0.04));
	AimDot->SetVisibility(bHit);
}

void ATerStrafeDrone::InitializeAimScan()
{
	AimScan->SetNumCustomDataFloats(1);
	AimScan->PreAllocateInstancesMemory(AimScanRayCount);
	for (int32 Index = AimScan->GetInstanceCount(); Index < AimScanRayCount; ++Index)
	{
		AimScan->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector));
	}
}

void ATerStrafeDrone::UpdateAimScan(const FVector& Origin, const FVector& Direction, const float HalfAngleRadians)
{
	using namespace TerStrafeDronePrivate;
	if (!AimScan->GetStaticMesh() || Direction.IsNearlyZero()) return;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneAimScan), false, this);
	Params.AddIgnoredActor(GetOwner());
	const ACharacter* Target = Cast<ACharacter>(AimedTarget.Get());
	USkeletalMeshComponent* TargetMesh = Target ? Target->GetMesh() : nullptr;
	// Scene traces must not stop on the character capsule before testing the posed body mesh.
	Params.AddIgnoredActor(Target);
	const double MinDot = FMath::Cos(HalfAngleRadians);
	// 프레임 지연이 있어도 무제한으로 따라잡지 않는다. 풀은 재사용하고 새 광선만 충돌을 확인한다.
	constexpr int32 MaxNewRaysPerUpdate = 3;
	int32 Spawned = 0;
	const int32 StartIndex = NextAimScanRay;
	for (int32 Offset = 0; Offset < AimScanRayCount; ++Offset)
	{
		const int32 Index = (StartIndex + Offset) % AimScanRayCount;
		FAimScanRay& Ray = AimScanRays[Index];
		// 원뿔이 좁아지거나 축이 바뀌면 범위를 벗어난 이전 광선은 즉시 지운다.
		if (FVector::DotProduct(Ray.Direction, Direction) < MinDot - UE_SMALL_NUMBER) Ray.ExpiresAt = -1.0f;
		if (Ray.ExpiresAt <= StateTime && Spawned < MaxNewRaysPerUpdate)
		{
			Ray.Direction = FMath::VRandCone(Direction, HalfAngleRadians);
			FVector End = Origin + Ray.Direction * ShotRange;
			FHitResult Hit;
			if (GetWorld()->LineTraceSingleByChannel(
				Hit, Origin, End, ECC_Visibility, Params, EnemyShotTraceResponses))
			{
				End = Hit.ImpactPoint;
			}
			// Direct mesh queries follow the animated physics bodies, independent of Visibility responses.
			if (TargetMesh && TargetMesh->LineTraceComponent(Hit, Origin, End, Params)) End = Hit.ImpactPoint;
			const double Width = FMath::FRandRange(0.084f, 0.264f);
			AimScan->UpdateInstanceTransform(Index,
				FTransform(Ray.Direction.Rotation(), Origin, FVector((End - Origin).Size() / 100.0, Width, Width)), true, false, true);
			Ray.ExpiresAt = StateTime + FMath::FRandRange(0.035f, 0.075f);
			Ray.Brightness = FMath::FRandRange(0.5f, 1.3f);
			NextAimScanRay = (Index + 1) % AimScanRayCount;
			++Spawned;
		}
		const float Fade = FMath::Clamp((Ray.ExpiresAt - StateTime) / 0.012f, 0.0f, 1.0f);
		AimScan->SetCustomDataValue(Index, 0, Ray.Brightness * Fade, false);
	}
	AimScan->SetVisibility(true);
	AimScan->MarkRenderInstancesDirty();
}

void ATerStrafeDrone::TickAimedAttack(const float DeltaSeconds)
{
	if (bPoweredDown)
	{
		FinishAimedAttack();
		return;
	}
	if (State == ETerStrafeDroneState::AimCharging)
	{
		const AActor* Target = AimedTarget.Get();
		if (!IsValid(Target))
		{
			FinishAimedAttack();
			return;
		}
		Velocity = FMath::VInterpTo(Velocity, FVector::ZeroVector, DeltaSeconds, 5.0f);
		SetActorLocation(GetActorLocation() + Velocity * DeltaSeconds);
		AimedTargetPoint = Target->GetActorLocation();
		// 고정 총구의 실제 축을 목표로 돌려 렌즈 아래 미니건이 같은 대상을 향하게 한다.
		const FTransform Muzzle = CachedMinigunMesh->GetSocketTransform(TerStrafeDronePrivate::MuzzleSocket);
		const FVector Direction = (AimedTargetPoint - Muzzle.GetLocation()).GetSafeNormal();
		const FQuat Desired = FQuat::FindBetweenNormals(Muzzle.GetUnitAxis(EAxis::X), Direction) * GetActorQuat();
		SetActorRotation(FMath::QInterpTo(GetActorQuat(), Desired, DeltaSeconds, 8.0f));
		const float Alpha = FMath::Clamp(StateTime / FMath::Max(AimChargeTime, 0.1f), 0.0f, 1.0f);
		UpdateAimVisual(Alpha);
		if (Alpha < 1.0f) return;

		// 마지막 조준 방향을 고정한다. 이후에는 캐릭터를 따라 돌지 않는다.
		SetActorRotation(Desired);
		LockedFireDirection = CachedMinigunMesh->GetSocketTransform(TerStrafeDronePrivate::MuzzleSocket).GetUnitAxis(EAxis::X);
		Velocity = FVector::ZeroVector;
		SetState(ETerStrafeDroneState::AimBurst);
		NextFireTime = FMath::Max(AimedFireDelay, 0.0f);
	}

	// 고정 후에도 매 틱 다시 그려, 캐릭터가 피하면 레이저가 바닥까지 늘어난다.
	UpdateAimVisual(1.0f);

	const float Duration = FMath::Max(AimedFireDelay, 0.0f) + FMath::Max(AimedBurstDuration, 0.01f);
	// 집속 후 대기는 유지하고, 연사 구간에 해당하는 발사만 따라잡는다.
	while (NextFireTime <= StateTime && NextFireTime < Duration)
	{
		FireShot();
		NextFireTime += FMath::Max(FireInterval, 0.01f);
	}
	if (StateTime >= Duration) FinishAimedAttack();
}

void ATerStrafeDrone::BuildStrafePath()
{
	using namespace TerStrafeDronePrivate;
	AActor* Target = StrafeTarget.Get();
	if (Target && !bStrafeTargetLocked) StrafeTargetLocation = Target->GetActorLocation();

	const FVector Start = GetActorLocation();
	FVector TargetPoint = StrafeTargetLocation;
	FHitResult Ground;
	if (TraceGround(TargetPoint + FVector(0.0, 0.0, 100.0), 1000.0f, Ground, Target)) TargetPoint = Ground.ImpactPoint;

	const FVector2D P0(Start.X, Start.Y);
	const FVector2D P1(TargetPoint.X, TargetPoint.Y);
	const double Chord = FMath::Max(1.0, FVector2D::Distance(P0, P1));
	FVector2D Dir = (P1 - P0) / Chord;
	if (Chord <= 1.0) Dir = FVector2D(GetActorForwardVector().GetSafeNormal2D());

	// 위에서 볼 때 모체 반대쪽으로 부풀었다가 대상을 관통하는 호를 그린다(출발은 바깥쪽, 대상 위에서는 안쪽으로 꺾여 지나간다).
	double Bulge = FMath::RandBool() ? 1.0 : -1.0;
	if (AvoidRadius > 0.0f)
	{
		const double CenterSide = Cross2D(Dir, FVector2D(AvoidCenter.X - Start.X, AvoidCenter.Y - Start.Y));
		if (!FMath::IsNearlyZero(CenterSide)) Bulge = CenterSide > 0.0 ? -1.0 : 1.0;
	}
	const double Curve = FMath::DegreesToRadians(StrafeCurveAngle) * Bulge;
	const FVector2D T0 = Rotate2D(Dir, Curve) * Chord;
	// 교차 공격은 목표를 지난 뒤에도 출발 반대편으로 뻗는다. 끝 접선까지 안으로 꺾으면 두 경로가 정면으로 마주칠 수 있다.
	const FVector2D T1 = (bStrafeTargetLocked ? Dir : Rotate2D(Dir, -Curve)) * Chord;

	// Hermite 곡선으로 대상까지, 이후 끝 방향으로 곧게 지나간다.
	PathPoints.Reset();
	PathDistances.Reset();
	for (int32 Index = 0; Index <= PathCurveSamples; ++Index)
	{
		const double T = static_cast<double>(Index) / PathCurveSamples;
		const double T2 = T * T, T3 = T2 * T;
		PathPoints.Add(P0 * (2 * T3 - 3 * T2 + 1) + T0 * (T3 - 2 * T2 + T) + P1 * (-2 * T3 + 3 * T2) + T1 * (T3 - T2));
	}
	PathEndDir = T1.GetSafeNormal();
	for (int32 Index = 1; Index <= PathExitSamples; ++Index)
	{
		PathPoints.Add(P1 + PathEndDir * (StrafeOvershoot * Index / PathExitSamples));
	}
	double Total = 0.0;
	for (int32 Index = 0; Index < PathPoints.Num(); ++Index)
	{
		if (Index > 0) Total += FVector2D::Distance(PathPoints[Index - 1], PathPoints[Index]);
		PathDistances.Add(Total);
	}
	PathTargetDistance = PathDistances[PathCurveSamples];
	PathTravel = 0.0;
	PathSpeed = 0.0;
	PathStartZ = Start.Z;
	GroundZ = TargetPoint.Z;
	StrafeTrackingOrigin = StrafeTargetLocation;
	StrafeTrackingYaw = 0.0;
	StrafeTrackingDisplacement = FVector::ZeroVector;
	bStrafeTrackingFinished = false;
	PathBottomZ = GroundZ + StrafeBottomHeight;

	StrafeDir = FVector(Dir.X, Dir.Y, 0.0);
	bPathBuilt = true;
}

FVector ATerStrafeDrone::GetPathPoint(const double Distance) const
{
	if (PathPoints.IsEmpty()) return GetActorLocation();
	const double Total = PathDistances.Last();
	if (Distance >= Total)
	{
		const FVector2D P = PathPoints.Last() + PathEndDir * (Distance - Total);
		return FVector(P.X, P.Y, 0.0);
	}
	int32 Index = 1;
	while (Index < PathDistances.Num() - 1 && PathDistances[Index] < Distance) ++Index;
	const double Segment = FMath::Max(KINDA_SMALL_NUMBER, PathDistances[Index] - PathDistances[Index - 1]);
	const double Alpha = FMath::Clamp((Distance - PathDistances[Index - 1]) / Segment, 0.0, 1.0);
	const FVector2D P = FMath::Lerp(PathPoints[Index - 1], PathPoints[Index], Alpha);
	return FVector(P.X, P.Y, 0.0);
}

double ATerStrafeDrone::GetPathHeight(const double Distance) const
{
	// 옆에서 볼 때: 출발 높이에서 완만하게 내려가 대상 위에서 가장 낮고, 지나가며 다시 올라가는 U자.
	const double Total = PathDistances.IsEmpty() ? 1.0 : PathDistances.Last();
	if (Distance <= PathTargetDistance)
	{
		const double Alpha = FMath::Clamp(Distance / FMath::Max(1.0, PathTargetDistance), 0.0, 1.0);
		return PathBottomZ + (PathStartZ - PathBottomZ) * (0.5 + 0.5 * FMath::Cos(UE_PI * Alpha));
	}
	const double Beta = FMath::Clamp((Distance - PathTargetDistance) / FMath::Max(1.0, Total - PathTargetDistance), 0.0, 1.0);
	return PathBottomZ + StrafeExitRise * (0.5 - 0.5 * FMath::Cos(UE_PI * Beta));
}

double ATerStrafeDrone::UpdateStrafeTracking(const float DeltaSeconds)
{
	const FVector A = GetPathPoint(PathTravel - 60.0), B = GetPathPoint(PathTravel), C = GetPathPoint(PathTravel + 60.0);
	const FVector2D H1 = FVector2D(B - A).GetSafeNormal(), H2 = FVector2D(C - B).GetSafeNormal();
	const double NominalTurnRate = FMath::Atan2(TerStrafeDronePrivate::Cross2D(H1, H2), FVector2D::DotProduct(H1, H2)) * PathSpeed / 120.0;
	const AActor* Target = StrafeTarget.Get();
	if (!Target || !bAimLocked || bStrafeTrackingFinished || DeltaSeconds <= 0.0f || PathSpeed <= UE_SMALL_NUMBER
		|| StrafeTrackingTurnRate <= 0.0f || StrafeTrackingMaxAngle <= 0.0f) return NominalTurnRate;
	// 드론 본체가 아니라, 경로를 앞서 훑는 탄착점의 도달 시각을 기준으로 한다.
	const double RemainingDistance = PathTargetDistance - (PathTravel + AimLead);
	if (RemainingDistance <= 0.0)
	{
		bStrafeTrackingFinished = true;
		return NominalTurnRate;
	}
	const double TimeToImpact = RemainingDistance / PathSpeed;
	if (TimeToImpact >= StrafeTrackingStartLeadTime) return NominalTurnRate;
	const double Ramp = StrafeTrackingRampDuration > UE_SMALL_NUMBER
		? FMath::Clamp((StrafeTrackingStartLeadTime - TimeToImpact) / StrafeTrackingRampDuration, 0.0, 1.0) : 1.0;
	const double Strength = Ramp * Ramp * (3.0 - 2.0 * Ramp);
	const FVector Forward = (GetPathPoint(PathTravel + StrafeMinAimLead) - GetPathPoint(PathTravel)).GetSafeNormal2D();
	const FVector Side(-Forward.Y, Forward.X, 0.0);
	const double LateralError = FVector::DotProduct(Target->GetActorLocation() - StrafeTrackingOrigin - StrafeTrackingDisplacement, Side);
	const double Desired = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(LateralError,
		FMath::Max(static_cast<double>(StrafeMinAimLead), PathTargetDistance - PathTravel))),
		-StrafeTrackingMaxAngle * Strength, StrafeTrackingMaxAngle * Strength);
	const double NextYaw = FMath::FInterpConstantTo(StrafeTrackingYaw, Desired, DeltaSeconds, StrafeTrackingTurnRate * Strength);
	const double NominalTurn = FMath::RadiansToDegrees(NominalTurnRate) * DeltaSeconds;
	// 원래 선회를 최소 25% 남기고 최대 두 배까지만 굽힌다. 강도를 올려도 직선 추격·역선회가 되지 않는다.
	const double Correction = NominalTurn > 0.0
		? FMath::Clamp(NextYaw - StrafeTrackingYaw, -NominalTurn * 0.75, NominalTurn)
		: FMath::Clamp(NextYaw - StrafeTrackingYaw, NominalTurn, -NominalTurn * 0.75);
	StrafeTrackingYaw += Correction;
	return NominalTurnRate + FMath::DegreesToRadians(Correction) / DeltaSeconds;
}

void ATerStrafeDrone::TickStrafe(const float DeltaSeconds)
{
	// 예고: 빨간 LED를 켠 채 제자리에서 멈춰 대상을 노려본다.
	if (StateTime < StrafeTelegraphTime)
	{
		Velocity = FMath::VInterpTo(Velocity, FVector::ZeroVector, DeltaSeconds, 5.0f);
		SetActorLocation(GetActorLocation() + Velocity * DeltaSeconds);
		FaceFocus(DeltaSeconds, 5.0f);
		return;
	}
	if (!bPathBuilt) BuildStrafePath();

	const float SpeedScale = GetSpeedScale();
	const float MotionTime = StateTime - StrafeTelegraphTime;
	const bool bWindUp = MotionTime < WindUpTime;

	// 예비 동작 동안은 앞으로 고꾸라지며 천천히 미끄러지기 시작하고, 이후 경로를 따라 가속한다.
	PathSpeed = FMath::FInterpTo(PathSpeed, bWindUp ? StrafeSpeed * 0.12 : (double)StrafeSpeed, DeltaSeconds, bWindUp ? 4.0f : 2.5f * SpeedScale);
	const FVector Old = GetActorLocation();
	const FVector OldPathPoint = GetPathPoint(PathTravel);
	const double OldTrackingYaw = StrafeTrackingYaw;
	PathTravel += PathSpeed * DeltaSeconds;
	const bool bShouldFire = StateTime >= SpinUpTime && !bWindUp;
	if (!bAimLocked)
	{
		AimLead = FMath::Max<double>(StrafeMinAimLead, PathTargetDistance - PathTravel - StrafeWalkBefore);
		bAimLocked = bShouldFire;
	}
	const double TurnRate = UpdateStrafeTracking(DeltaSeconds);
	const FVector PathPoint = GetPathPoint(PathTravel);
	const FVector PathStep = PathPoint - OldPathPoint;
	// 원래 곡선의 매 이동 방향에 작은 각도만 더한다. 횡이동이나 경로 재생성 없이 선회 곡률만 조금 달라진다.
	StrafeTrackingDisplacement += PathStep.RotateAngleAxis((OldTrackingYaw + StrafeTrackingYaw) * 0.5, FVector::UpVector) - PathStep;
	FVector Location = PathPoint + StrafeTrackingDisplacement;
	Location.Z = GetPathHeight(PathTravel);
	if (DeltaSeconds > 0.0f) Velocity = (Location - Old) / DeltaSeconds;
	SetActorLocation(Location);

	// 고정 총구라 기체 전체가 바닥의 조준점을 내려다본다. 조준점은 경로를 따라 AimLead만큼 앞서며
	// 대상 StrafeWalkBefore 앞에서 시작해 대상을 쓸고 지나간다. 사격을 시작하면 앞선 거리를 고정한다.
	// 사격은 총열 예열(빨간 LED부터 SpinUpTime)과 앞으로 고꾸라지는 예비 동작이 모두 끝난 뒤 시작한다.
	FVector AimPoint = Location + (GetPathPoint(PathTravel + AimLead) - PathPoint).RotateAngleAxis(StrafeTrackingYaw, FVector::UpVector);
	AimPoint.Z = GroundZ;
	const FVector ToAim = AimPoint - Location;
	if (bWindUp)
	{
		FaceAlong(ToAim, -WindUpPitch, DeltaSeconds, 9.0f);
	}
	else
	{
		const double Pitch = -FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Location.Z - GroundZ, FMath::Max(1.0, ToAim.Size2D()))), 5.0, (double)StrafeMaxNoseDownPitch);
		// 곡선을 도는 만큼 안쪽으로 기울인다.
		const double Bank = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(PathSpeed * TurnRate / 980.0)), -35.0, 35.0);
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(Pitch, ToAim.Rotation().Yaw, Bank), DeltaSeconds, 6.0f));
	}

	// 대상을 맞히든 아니든 경로 끝까지 계속 쏜다.
	if (bShouldFire && !bFiring) NextFireTime = StateTime;
	bFiring = bShouldFire;
	while (bFiring && StateTime >= NextFireTime)
	{
		FireShot();
		NextFireTime += FireInterval;
	}

	if (PathTravel >= PathDistances.Last())
	{
		bFiring = false;
		BarrelTarget = 0.0f;
		SetState(ETerStrafeDroneState::Recovering);
	}
}

void ATerStrafeDrone::TickRecover(const float DeltaSeconds)
{
	// 경로 끝의 관성을 이어받아 대형 쪽으로 선회하며 고도를 회복한다.
	// 감속·상승·선회 속도가 모두 기총소사 속도에 비례하므로 빠른 진입일수록 회복도 빠르다.
	const float SpeedScale = GetSpeedScale();
	const FVector Location = GetActorLocation();
	FVector Heading = Velocity.GetSafeNormal2D();
	if (Heading.IsNearlyZero()) Heading = StrafeDir;
	const double HorizontalSpeed = FMath::FInterpTo(Velocity.Size2D(), (double)HoldMaxSpeed, DeltaSeconds, 0.8f * SpeedScale);

	FVector ToHold = HoldPoint - Location;
	const FVector DesiredHeading = AvoidSphere(Location, FVector(ToHold.X, ToHold.Y, 0.0), ToHold.Size2D()).GetSafeNormal2D();
	double TurnRate = 0.0;
	if (!DesiredHeading.IsNearlyZero())
	{
		const double Cross = FVector::CrossProduct(Heading, DesiredHeading).Z;
		const double Angle = FMath::Atan2(Cross, FVector::DotProduct(Heading, DesiredHeading));
		const double MaxStep = HorizontalSpeed / FMath::Max(50.0f, RecoverTurnRadius) * DeltaSeconds;
		const double Step = FMath::Clamp(Angle, -MaxStep, MaxStep);
		Heading = Heading.RotateAngleAxisRad(Step, FVector::UpVector);
		TurnRate = DeltaSeconds > 0.0f ? Step / DeltaSeconds : 0.0;
	}

	const double MaxClimb = HorizontalSpeed * FMath::Tan(FMath::DegreesToRadians(RecoverClimbAngle));
	const double DesiredClimb = FMath::Clamp(ToHold.Z * 1.5 * SpeedScale, -150.0, MaxClimb);
	const double Climb = FMath::FInterpTo(Velocity.Z, DesiredClimb, DeltaSeconds, 2.5f * SpeedScale);
	Velocity = Heading * HorizontalSpeed + FVector(0.0, 0.0, Climb);
	const FVector Proposed = Location + Velocity * DeltaSeconds;
	const FVector SafeLocation = ConstrainFormationStep(Location, Proposed);
	SetActorLocation(SafeLocation);
	if (!SafeLocation.Equals(Proposed, 0.001))
	{
		// 복귀 선회의 관성으로 본체를 가로지르려 하면 대형 이동의 3D 우회 경로가 이어받는다.
		SetState(ETerStrafeDroneState::Holding);
		StrafeTarget.Reset();
		OnStrafeFinished.Broadcast(this);
		return;
	}

	// 상승각만큼 기수를 들고, 선회 구심력만큼 안쪽으로 기울인다.
	const double Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Climb, FMath::Max(HorizontalSpeed, 1.0))), -30.0, 30.0);
	const double Bank = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(HorizontalSpeed * TurnRate / 980.0)), -40.0, 40.0);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(Pitch, Heading.Rotation().Yaw, Bank), DeltaSeconds, 5.0f * SpeedScale));

	// 대형 쪽으로 기수를 돌렸고 고도도 거의 회복했으면 대상을 주시하는 경계 비행으로 넘어간다.
	ToHold = HoldPoint - GetActorLocation();
	const bool bFacingHome = DesiredHeading.IsNearlyZero() || FVector::DotProduct(Heading, DesiredHeading) > 0.9;
	if ((bFacingHome && FMath::Abs(ToHold.Z) < 120.0) || ToHold.Size() < 200.0 || StateTime > 5.0f / SpeedScale)
	{
		SetState(ETerStrafeDroneState::Holding);
		StrafeTarget.Reset();
		OnStrafeFinished.Broadcast(this);
	}
}

void ATerStrafeDrone::TickBarrel(const float DeltaSeconds)
{
	const float Rate = BarrelTarget > BarrelSpin ? 1.0f / FMath::Max(SpinUpTime, 0.01f) : 1.0f / FMath::Max(SpinDownTime, 0.01f);
	BarrelSpin = FMath::FInterpConstantTo(BarrelSpin, BarrelTarget, DeltaSeconds, Rate);
	if (CachedMinigunMesh) CachedMinigunMesh->SetPlayRate(BarrelSpin);
}

void ATerStrafeDrone::FPlayerBulletHitState::RecordResolution(const FTerDamageResolution& Resolution)
{
	if (Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard)
	{
		// Reserve all three parries even if the first one follows several normal guards.
		if (PerfectGuardCount == 0) ContactLimit = FMath::Max(ContactLimit, ContactCount + 2);
		++PerfectGuardCount;
	}
	else if ((Resolution.DefenseResult == ETerDamageDefenseResult::None
		|| Resolution.DefenseResult == ETerDamageDefenseResult::GuardBroken)
		&& (Resolution.HealthDamage > 0.0f || Resolution.RegenerativeArmorDamage > 0.0f
			|| Resolution.PoiseDamage > 0.0f || Resolution.bKilled))
	{
		bHit = true;
	}
}

void ATerStrafeDrone::FireShot()
{
	using namespace TerStrafeDronePrivate;
	if (!CachedMinigunMesh || !CachedMinigunMesh->DoesSocketExist(MuzzleSocket)) return;
	UWorld* World = GetWorld();
	if (!World) return;

	const FTransform Muzzle = CachedMinigunMesh->GetSocketTransform(MuzzleSocket);
	const FVector Start = Muzzle.GetLocation();
	const bool bAimedBurst = State == ETerStrafeDroneState::AimBurst;
	const FVector Dir = FMath::VRandCone(bAimedBurst ? LockedFireDirection : Muzzle.GetUnitAxis(EAxis::X), FMath::DegreesToRadians(FireSpread));
	FVector End = Start + Dir * ShotRange;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneBullet), false, this);
	Params.AddIgnoredActor(GetOwner());
	// 지형은 채널(Visibility) 트레이스로 찾는다. 대상 캐릭터에 막히지 않게 해 탄착 연출은 항상 바닥에 남긴다.
	FCollisionQueryParams GroundParams = Params;
	GroundParams.AddIgnoredActor(StrafeTarget.Get());
	if (bAimedBurst) GroundParams.AddIgnoredActor(AimedTarget.Get());
	FHitResult GroundHit;
	if (World->LineTraceSingleByChannel(
		GroundHit, Start, End, ECC_Visibility, GroundParams, EnemyShotTraceResponses))
	{
		End = GroundHit.ImpactPoint;
	}

	// 플레이어 판정: 적 공격 프로필은 Player 오브젝트만 겹친다.
	TArray<FHitResult> PlayerHits;
	if (PlayerBulletHits.CanHit())
	{
		World->SweepMultiByProfile(PlayerHits, Start, End, FQuat::Identity, EnemyAttackProfile, FCollisionShape::MakeSphere(BulletRadius), Params);
	}
	for (const FHitResult& Hit : PlayerHits)
	{
		AActor* Victim = Hit.GetActor();
		const APawn* VictimPawn = Cast<APawn>(Victim);
		if (!VictimPawn || !VictimPawn->IsPlayerControlled() || !Victim->Implements<UTerDamageable>()) continue;

		FTerCombatHitDispatchParams HitParams;
		HitParams.SourceAbilitySystem = AbilitySystem;
		HitParams.Target = Victim;
		HitParams.SourceObject = this;
		HitParams.HitResult = Hit;
		HitParams.HitId = bAimedBurst ? TEXT("DroneAimedBurst") : TEXT("DroneMinigun");
		HitParams.DroneParryAttack = &PlayerBulletHits.ParryAttack;
		// Actor DeltaSeconds includes CustomTimeDilation; receiver continuity uses world time.
		HitParams.DroneBulletInterval = FMath::Max(FireInterval, 0.01f) / FMath::Max(CustomTimeDilation, UE_SMALL_NUMBER);
		HitParams.AttackDirection = Dir;
		HitParams.bCanBeGuarded = true;
		HitParams.FixedDamage = BulletDamage;
		HitParams.PoiseDamage = BulletPoiseDamage;
		HitParams.ReactionStage = TerCombatGameplayTags::Reaction_Light;
		++PlayerBulletHits.ContactCount;
		// 방어 결과는 대상이 동기적으로 확정한다. 가드의 경감 피해를 일반 피격으로 세지 않는다.
		UTerDamageReceiverComponent* Receiver = Victim->FindComponentByClass<UTerDamageReceiverComponent>();
		FDelegateHandle ResolvedHandle;
		if (Receiver)
		{
			ResolvedHandle = Receiver->OnCombatResolved.AddLambda([this, HitId = HitParams.HitId](
				const FTerGameplayEffectContext& Context, const FTerCombatHitData& Data, const FTerDamageResolution& Resolution)
			{
				if (Context.GetSourceObject() == this && Data.GetHitId() == HitId)
				{
					PlayerBulletHits.RecordResolution(Resolution);
				}
			});
		}
		FTerCombatHitDispatcher::Dispatch(HitParams);
		if (Receiver) Receiver->OnCombatResolved.Remove(ResolvedHandle);
		break;
	}

	PlayShotFX(Start, End);
	if (BulletImpactFX && GroundHit.bBlockingHit)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, BulletImpactFX, GroundHit.ImpactPoint,
			GroundHit.ImpactNormal.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
	}
}

void ATerStrafeDrone::PlayShotFX(const FVector& Start, const FVector& End)
{
	using namespace TerStrafeDronePrivate;
	if (CachedMuzzleFlash) CachedMuzzleFlash->PlayFlash();
	// 한 발마다 재생해 연사 속도와 맞춘다. 동시 재생 수는 드론별 SCON_Drone_Shot이 제한한다.
	if (!ShotSounds.IsEmpty())
	{
		UGameplayStatics::PlaySoundAtLocation(this, ShotSounds[FMath::RandHelper(ShotSounds.Num())], Start,
			FRotator::ZeroRotator, 1.0f, FMath::FRandRange(0.95f, 1.05f), 0.0f, nullptr, nullptr, this);
	}
	UWorld* World = GetWorld();
	if (!World || !CachedMinigunMesh) return;

	const FVector Path = End - Start;
	if (BulletTrailFX && !Path.IsNearlyZero())
	{
		// 타격 판정은 기존 트레이스를 사용한다. 시각적인 탄은 같은 지점까지만 이동한다.
		const float TravelTime = FMath::Clamp(static_cast<float>(Path.Size() / 12000.0), 0.03f, 0.5f);
		UNiagaraComponent* Trail = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, BulletTrailFX, Start,
			Path.Rotation(), FVector::OneVector, true, false, ENCPoolMethod::None);
		if (Trail)
		{
			Trail->SetVariableFloat(TrailVelocityParameter, Path.Size() / TravelTime);
			Trail->SetVariableFloat(TrailScaleParameter, 1.0f);
			Trail->Activate(true);
			// 구체의 피격 상자는 Niagara 충돌 채널을 막지 않으므로 명중 지점에서 직접 정리한다.
			// 타이머가 풀에서 재사용된 컴포넌트를 건드리지 않도록 이 짧은 궤적은 풀링하지 않는다.
			FTimerHandle Handle;
			World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(Trail, [Trail]()
			{
				Trail->DestroyComponent();
			}), TravelTime, false);
		}
	}
	if (ShellEjectionFX)
	{
		const FVector Location = CachedMinigunMesh->GetComponentTransform().TransformPosition(ShellEjectionOffset);
		const FRotator Rotation = CachedMinigunMesh->GetSocketRotation(MuzzleSocket);
		UNiagaraComponent* Shells = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, ShellEjectionFX, Location, Rotation,
			FVector::OneVector, true, false, ENCPoolMethod::AutoRelease);
		if (Shells)
		{
			Shells->SetVariableFloat(ShellScaleParameter, 2.0f);
			Shells->Activate(true);
		}
	}
}

bool ATerStrafeDrone::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	if (AbilitySystem && AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
	{
		return false;
	}

	if (!IsAlive()) return false;

	// 퍼펙트 가드 반격은 원거리 공격 패링이므로 드론에 영향이 없어야 한다. HitId로 반격만 골라 무시한다.
	{
		const FGameplayEffectSpecHandle& Spec = Request.DamageSpec.IsValid() ? Request.DamageSpec : Request.PoiseDamageSpec;
		const FTerGameplayEffectContext* Context = Spec.IsValid()
			? FTerGameplayEffectContext::Extract(Spec.Data->GetContext()) : nullptr;
		const FTerCombatHitData* HitData = Context ? Context->GetCombatHitData() : nullptr;
		if (HitData && HitData->GetHitId() == TerCombatGameplayTags::Attack_PerfectGuardCounter.GetTag().GetTagName())
		{
			return false;
		}
	}

	// 때린 쪽에서 밀려나는 힘을 조금 더한다. 진행 방향 관성은 그대로 살린다.
	FVector Push = FVector::ZeroVector;
	if (Request.DamageSpec.IsValid())
	{
		if (const AActor* Attacker = Request.DamageSpec.Data->GetContext().GetInstigator())
		{
			Push = (GetActorLocation() - Attacker->GetActorLocation()).GetSafeNormal2D() * 300.0;
		}
	}
	StartCrash(Push);
	TerEnemyHitSound::PlayForRequest(this, Request);

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		const FTerEnemyDeathMessage Message = {this, KillNuxReward};
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerCombatGameplayTags::Event_EnemyDeath, Message);
	}

	return true;
}

void ATerStrafeDrone::ForceCrash()
{
	if (IsAlive()) StartCrash(FVector::ZeroVector);
	else if (State == ETerStrafeDroneState::Inactive) Deactivate();
}

void ATerStrafeDrone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SwordSparkTimer);
	// 탑승자가 붙은 채로 사라지면 탑승자가 허공에 매달리지 않게 끝을 알린다.
	if (bRideActive) EndRide(ETerRideEndReason::Destroyed);
	StopFlightSound();
	Super::EndPlay(EndPlayReason);
}

bool ATerStrafeDrone::CanBeRidden(const AActor* Rider) const
{
	if (State != ETerStrafeDroneState::Strafing || bRideActive || bPoweredDown || !IsValid(Rider)) return false;
	// 지면에서 충분히 내려왔을 때만(기총소사 최저점 부근).
	FHitResult Ground;
	return TraceGround(GetActorLocation() + FVector(0.0, 0.0, 10.0), RideableHeight + 10.0f, Ground, Rider);
}

bool ATerStrafeDrone::BeginRide(AActor* Rider)
{
	if (!CanBeRidden(Rider)) return false;
	RideRider = Rider;
	bRideActive = true;
	bRiderMounted = false;
	bThrowWindup = false;
	bEndingRide = false;
	FinisherCarrier.Reset();
	FinisherSurface.Reset();
	RideFallSteer = FVector::ZeroVector;
	RideStartZ = GetActorLocation().Z;
	RideBaseYaw = GetActorRotation().Yaw;
	// 기총소사의 이동량을 그대로 이어받는다(진행 방향과 속도).
	RideHeading = Velocity.GetSafeNormal2D();
	if (RideHeading.IsNearlyZero()) RideHeading = GetActorForwardVector().GetSafeNormal2D();
	RideHorizontalSpeed = Velocity.Size2D();
	// 기총소사로 내려가던 속도는 이어받지 않는다(올라타는 동안 바닥 아래로 파고들지 않게).
	Velocity.Z = FMath::Max(Velocity.Z, 0.0);
	bRideSettled = false;
	bRideAimValid = false;
	bRideLaserValid = false;
	bFiring = false;
	BarrelTarget = 0.0f;
	StrafeTarget.Reset();
	SetState(ETerStrafeDroneState::Startled);
	// 분대 입장에서는 이 드론이 더는 공격에 참여하지 않는다(한 번만 방송).
	BroadcastDownedOnce();
	return true;
}

void ATerStrafeDrone::NotifyRiderMounted()
{
	if (bRideActive) bRiderMounted = true;
}

void ATerStrafeDrone::BeginThrowWindup()
{
	if (bRideActive && IsRidden())
	{
		bThrowWindup = true;
		// 차기가 시작된 순간 미니건을 멈춘다.
		bFiring = false;
		BarrelTarget = 0.0f;
		GetWorldTimerManager().ClearTimer(SwordSparkTimer);
	}
}

bool ATerStrafeDrone::LockRideFinisher(const FVector& AimPoint)
{
	FinisherCarrier.Reset();
	FinisherSurface.Reset();
	UWorld* World = GetWorld();
	const FVector Origin = GetActorLocation();
	const FVector Direction = (AimPoint - Origin).GetSafeNormal();
	if (!World || !bRideActive || !IsRidden() || !bRideLaserValid || !bRideLaserHit || Direction.IsNearlyZero()) return false;

	// 레이저는 모체의 큰 피격 상자에서 끊기므로, 날아갈 선을 그 너머 실제 장갑까지 이어서 본다.
	constexpr double ProbeDepth = 600.0;
	const FVector End = AimPoint + Direction * ProbeDepth;
	AActor* Rider = RideRider.Get();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneRideFinisher), false, this);
	Params.AddIgnoredActor(Rider);
	TArray<FHitResult> Hits;
	World->SweepMultiByProfile(Hits, Origin, End, FQuat::Identity, TEXT("PlayerAttack"), FCollisionShape::MakeSphere(ThrowHitRadius), Params);
	for (const FHitResult& Hit : Hits)
	{
		AActor* Victim = Hit.GetActor();
		const APawn* VictimPawn = Cast<APawn>(Victim);
		if (!Victim || Victim == this || Victim == Rider || (VictimPawn && VictimPawn->IsPlayerControlled())
			|| !Victim->Implements<UTerDamageable>()) continue;
		// 레이저가 이 모체 위에서 끝나야 한다(앞을 가린 다른 드론에서 끊겼다면 이 모체를 겨눈 것이 아니다).
		ATerDroneCarrierSphere* Carrier = Cast<ATerDroneCarrierSphere>(Victim);
		const UPrimitiveComponent* CarrierBox = Hit.GetComponent();
		if (!Carrier || !CarrierBox || !CarrierBox->Bounds.GetBox().ExpandBy(ThrowHitRadius).IsInside(AimPoint)) continue;
		FHitResult Surface;
		bool bExposed = false;
		if (!Carrier->CanTakeFinisher() || !Carrier->TraceThrownDroneImpact(Origin, End, Surface, bExposed)
			|| !bExposed || !Surface.GetComponent()) return false;
		// 모체 앞을 지형이 가리면 막타가 아니다(모체와 그 자식 액터는 지형 검사에서 뺀다).
		FCollisionQueryParams GeometryParams(SCENE_QUERY_STAT(TerDroneRideFinisherGeometry), false, this);
		GeometryParams.AddIgnoredActor(Rider);
		GeometryParams.AddIgnoredActor(Carrier);
		TInlineComponentArray<UChildActorComponent*> CarrierChildren;
		Carrier->GetComponents(CarrierChildren, true);
		for (const UChildActorComponent* Child : CarrierChildren) GeometryParams.AddIgnoredActor(Child->GetChildActor());
		FHitResult Blocker;
		if (World->LineTraceSingleByChannel(Blocker, Origin, Surface.ImpactPoint, ECC_Visibility, GeometryParams)) return false;
		FinisherCarrier = Carrier;
		FinisherSurface = Surface.GetComponent();
		FinisherLocalPoint = Surface.GetComponent()->GetComponentTransform().InverseTransformPosition(Surface.ImpactPoint);
		return true;
	}
	return false;
}

void ATerStrafeDrone::NotifySwordPlanted(const FVector& SwordGripLocation)
{
	if (!bRideActive || State != ETerStrafeDroneState::Startled) return;
	EnterRidden();
	if (!CachedDroneMesh) return;
	// The physics asset query indexes the local pose directly when there is no leader.
	if (!CachedDroneMesh->LeaderPoseComponent.IsValid() &&
		CachedDroneMesh->GetComponentSpaceTransforms().Num() < CachedDroneMesh->GetNumBones()) return;

	// 기체 메시는 NoCollision이므로 물리 바디 트레이스 대신 PhysicsAsset의 표면을 직접 찾는다.
	// 검을 쥔 손에서 가장 가까운 지점을 한 번만 구하고, 이후에는 해당 본을 따라간다.
	FClosestPointOnPhysicsAsset Hit;
	if (!CachedDroneMesh->GetClosestPointOnPhysicsAsset(SwordGripLocation, Hit, false)) return;
	SwordImpactBone = Hit.BoneName;
	const FTransform Body = CachedDroneMesh->GetSocketTransform(SwordImpactBone);
	SwordImpactLocation = Body.InverseTransformPosition(Hit.ClosestWorldPosition);
	SwordImpactRotation = Body.InverseTransformVectorNoScale(Hit.Normal).Rotation();
	PlaySwordImpact(SwordPlantFX);
	GetWorldTimerManager().SetTimer(SwordSparkTimer, this, &ThisClass::PlaySwordSpark, FMath::FRandRange(0.8f, 1.6f));
}

void ATerStrafeDrone::PlaySwordImpact(UNiagaraSystem* System)
{
	if (!System || !CachedDroneMesh) return;
	UNiagaraFunctionLibrary::SpawnSystemAttached(System, CachedDroneMesh, SwordImpactBone,
		SwordImpactLocation, SwordImpactRotation, EAttachLocation::KeepRelativeOffset, true, true, ENCPoolMethod::AutoRelease);
}

void ATerStrafeDrone::PlaySwordSpark()
{
	if (!bRideActive || !IsRidden() || bThrowWindup) return;
	PlaySwordImpact(SwordSparkFX);
	GetWorldTimerManager().SetTimer(SwordSparkTimer, this, &ThisClass::PlaySwordSpark, FMath::FRandRange(0.8f, 1.6f));
}

void ATerStrafeDrone::EnterRidden()
{
	SetState(ETerStrafeDroneState::Ridden);
	bRideSettled = false;
	// 동력을 잃는다: 팬이 멈추고 총열만 제멋대로 돌며 쏜다.
	SetFansRunning(false);
	RideBaseYaw = GetActorRotation().Yaw;
	// 중심을 잃는다: 지금의 진행 방향과 속도(일부)를 유지한 채 한쪽으로 휘어 떨어진다.
	RideHorizontalSpeed = FMath::Max(RideHorizontalSpeed * RideMomentumKeep, (double)RideDriftMinSpeed);
	RideDriftSign = FMath::RandBool() ? 1.0f : -1.0f;
	// 흔들림은 처음엔 목표 조준에서 시작한다.
	RideSwayOffset = FVector2D::ZeroVector;
	RideSwayVelocity = FVector2D::ZeroVector;
	RideNextKickTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(RideKickIntervalMin, RideKickIntervalMax);
	RideNoiseSeed = FMath::FRandRange(0.0f, 1000.0f);
	BarrelTarget = 1.0f;
	NextFireTime = SpinUpTime;
	bFiring = false;
}

void ATerStrafeDrone::EndRide(const ETerRideEndReason Reason)
{
	if (!bRideActive || bEndingRide) return;
	GetWorldTimerManager().ClearTimer(SwordSparkTimer);
	bEndingRide = true;
	bRideActive = false;
	const TWeakObjectPtr<AActor> Rider = RideRider;
	RideRider.Reset();
	bFiring = false;
	BarrelTarget = 0.0f;
	const bool bThrown = Reason == ETerRideEndReason::Thrown && IsRidden();
	const bool bGrounded = Reason == ETerRideEndReason::Grounded && State == ETerStrafeDroneState::Ridden;
	if (bThrown)
	{
		// 던져졌다: 비행은 탑승자가 분리된 뒤에 시작한다(아래). 기체가 먼저 회전하면 붙어 있던 탑승자가 휘둘린다.
		ThrowRider = Rider;
	}
	else if (Reason != ETerRideEndReason::Destroyed && IsRidden())
	{
		// 그 밖의 종료는 떨어져 폭발하는 기존 추락 흐름으로 합류한다(사라지는 중이면 제외).
		StartCrash(FVector::ZeroVector, bGrounded ? 0.0 : 120.0);
	}
	OnRideEnded.Broadcast(Reason);
	// 방송 중 다른 곳에서 상태를 바꿨다면(분해·회수 등) 던지지 않는다.
	if (bThrown && State == ETerStrafeDroneState::Ridden)
	{
		EnterThrown();
	}
	// 바닥에 닿을 높이까지 내려왔다: 탑승자가 떨어진 뒤 그 자리에서 바로 터진다(굴러가다 터지지 않는다).
	if (bGrounded && State == ETerStrafeDroneState::Crashing && !bCrashGrounded)
	{
		Velocity = FVector::ZeroVector;
		CrashAt(RideGroundPoint);
	}
	bEndingRide = false;
}

bool ATerStrafeDrone::CanInteract_Implementation(const ATerCharacter* Interactor) const
{
	return IsValid(Interactor) && CanBeRidden(Interactor);
}

void ATerStrafeDrone::GetInteractionOptions_Implementation(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const
{
	OutOptions.Reset();
	if (!CanInteract_Implementation(Interactor)) return;

	FTerInteractionOption& Option = OutOptions.AddDefaulted_GetRef();
	Option.Target = const_cast<ATerStrafeDrone*>(this);
	Option.Prompt = RidePromptText;
	Option.StableId = TEXT("StrafeDroneRide");
}

bool ATerStrafeDrone::ExecuteInteractionOption_Implementation(ATerCharacter* Interactor, const FTerInteractionOption& Option)
{
	if (Option.Target != this || !CanInteract_Implementation(Interactor)) return false;
	// 탑승 세션 어빌리티가 붙기·검 꽂기·조종까지 맡는다.
	return UTerGameplayAbility_RideDrone::Start(Interactor, this);
}

USceneComponent* ATerStrafeDrone::GetRideAnchor(FName& OutSocket, FTransform& OutRelative) const
{
	OutSocket = NAME_None;
	OutRelative = RideRiderRelative;
	return RideAnchor;
}

double ATerStrafeDrone::GetRideCeilingZ() const
{
	// 목표 고도: 모체의 천장(회피 구 꼭대기). 모체 정보가 없으면 탑승 시작 고도 + StartledRiseHeight.
	return AvoidRadius > 0.0f ? AvoidCenter.Z + AvoidRadius : RideStartZ + StartledRiseHeight;
}

void ATerStrafeDrone::MoveDuringRide(FVector Delta, const FRotator& Rotation)
{
	const ACharacter* Rider = bRiderMounted ? Cast<ACharacter>(RideRider.Get()) : nullptr;
	const FCollisionShape Body = FCollisionShape::MakeSphere(ThrowHitRadius);
	for (int32 Pass = 0; Pass < 2 && !Delta.IsNearlyZero(); ++Pass)
	{
		const FVector Start = GetActorLocation();
		FHitResult Hit;
		bool bBlocked = TerRideWall::Sweep(*GetWorld(), Start, Start + Delta, Body, Hit);
		FHitResult RiderHit;
		if (Rider && TerRideWall::SweepRider(*Rider, Rider->GetActorLocation() + Delta, RiderHit) &&
			(!bBlocked || RiderHit.Time < Hit.Time))
		{
			Hit = RiderHit;
			bBlocked = true;
		}
		if (!bBlocked)
		{
			SetActorLocation(Start + Delta);
			break;
		}
		SetActorLocation(Start + Delta * Hit.Time);
		Delta = FVector::VectorPlaneProject(Delta * (1.0 - Hit.Time), Hit.Normal);
	}
	if (Rider)
	{
		const FVector Offset = GetActorQuat().UnrotateVector(Rider->GetActorLocation() - GetActorLocation());
		FHitResult Hit;
		if (TerRideWall::SweepRider(*Rider, GetActorLocation() + Rotation.RotateVector(Offset), Hit)) return;
	}
	SetActorRotation(Rotation);
}

void ATerStrafeDrone::TickStartled(const float DeltaSeconds)
{
	// 기총소사 뒤 복귀(TickRecover)와 같이 관성을 이어받아 대형 쪽으로 선회하며 감속한다.
	// 다만 대형으로 돌아가지 않고 구체의 천장 높이까지 오른다. 탑승자가 따라 뛰어오르므로 상승은 완만하게 시작한다.
	const float SpeedScale = GetSpeedScale();
	const FVector Location = GetActorLocation();
	FVector Heading = RideHeading;
	const double HorizontalSpeed = FMath::FInterpTo(RideHorizontalSpeed, (double)HoldMaxSpeed, DeltaSeconds, 0.8f * SpeedScale);

	const FVector ToHold = HoldPoint - Location;
	const FVector DesiredHeading = AvoidSphere(Location, FVector(ToHold.X, ToHold.Y, 0.0), ToHold.Size2D()).GetSafeNormal2D();
	double TurnRate = 0.0;
	if (!DesiredHeading.IsNearlyZero())
	{
		const double Cross = FVector::CrossProduct(Heading, DesiredHeading).Z;
		const double Angle = FMath::Atan2(Cross, FVector::DotProduct(Heading, DesiredHeading));
		const double MaxStep = HorizontalSpeed / FMath::Max(50.0f, RecoverTurnRadius) * DeltaSeconds;
		const double Step = FMath::Clamp(Angle, -MaxStep, MaxStep);
		Heading = Heading.RotateAngleAxisRad(Step, FVector::UpVector);
		TurnRate = DeltaSeconds > 0.0f ? Step / DeltaSeconds : 0.0;
	}
	RideHeading = Heading;
	RideHorizontalSpeed = HorizontalSpeed;

	const double CeilingZ = GetRideCeilingZ();
	// 올라탄 뒤 검이 꽂히기 전까지는 조금 더 빠르게 오른다(올라타는 동안은 탑승자가 따라 뛰므로 완만하게).
	const double MaxClimb = bRiderMounted ? StartledMountedClimbSpeed : StartledClimbSpeed;
	const double DesiredClimb = FMath::Clamp((CeilingZ - Location.Z) * 2.0, 0.0, MaxClimb);
	const double Climb = FMath::FInterpTo(Velocity.Z, DesiredClimb, DeltaSeconds, StartledClimbInterpSpeed);
	Velocity = Heading * HorizontalSpeed + FVector(0.0, 0.0, Climb);

	// 상승각만큼 기수를 들고, 선회만큼 기울이며, 당황해서 조금 흔들린다.
	const double Time = StateTime;
	const double Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Climb, FMath::Max(HorizontalSpeed, 1.0))), -40.0, 40.0);
	const double Bank = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(HorizontalSpeed * TurnRate / 980.0)), -40.0, 40.0);
	const FRotator Desired(Pitch + FMath::Sin(Time * 9.0) * 6.0, Heading.Rotation().Yaw, Bank + FMath::Sin(Time * 7.3) * 8.0);
	MoveDuringRide(Velocity * DeltaSeconds, FMath::RInterpTo(GetActorRotation(), Desired, DeltaSeconds, 6.0f));

	// 검이 꽂히지 않아도(어빌리티가 알리지 않아도) 일정 시간 뒤엔 동력을 잃는다.
	if (StateTime >= StartledMaxTime) EnterRidden();
}

void ATerStrafeDrone::TickRidden(const float DeltaSeconds)
{
	// 중심을 잃고 한쪽으로 꾸준히 휘어 떨어진다: 올라가던 관성이 풀리며 하강으로 넘어가고,
	// 수평 속도는 서서히 줄면서 진행 방향이 일정한 비율로 돌아간다.
	// 탑승자가 차기를 시작했으면 날아갈 때까지 고도와 위치를 멈추고 흔들리기만 한다(차는 발이 정확히 닿도록).
	if (bThrowWindup)
	{
		Velocity = FVector::ZeroVector;
	}
	else
	{
		const FVector Location = GetActorLocation();
		// 조종은 항상 같은 고도(모체의 천장)에서 내려가기 시작한다: 검이 꽂힐 때 아직 낮으면 먼저 그 고도까지 오른다.
		constexpr float SettleMaxTime = 4.0f;
		const double ToCeiling = GetRideCeilingZ() - Location.Z;
		if (!bRideSettled && (ToCeiling <= 10.0 || StateTime >= SettleMaxTime)) bRideSettled = true;
		const double Descent = bRideSettled
			? FMath::FInterpTo(Velocity.Z, -(double)RideDescentSpeed, DeltaSeconds, 1.5f)
			: FMath::FInterpTo(Velocity.Z, FMath::Clamp(ToCeiling * 2.0, 0.0, (double)StartledMountedClimbSpeed), DeltaSeconds,
				FMath::Max(StartledClimbInterpSpeed, 3.0f));
		// WASD로 고른 추락 방향이 있으면 진행 방향만 그쪽으로 돌린다(속도·하강·흔들림은 그대로). 없으면 옆으로 휘어 떨어진다.
		const double TurnDegrees = RideFallSteer.IsNearlyZero()
			? RideDriftTurnRate * RideDriftSign * DeltaSeconds
			: FMath::Clamp(FMath::FindDeltaAngleDegrees(RideHeading.Rotation().Yaw, RideFallSteer.Rotation().Yaw),
				-RideFallSteerTurnRate * DeltaSeconds, RideFallSteerTurnRate * DeltaSeconds);
		RideHeading = RideHeading.RotateAngleAxis(TurnDegrees, FVector::UpVector);
		RideHorizontalSpeed = FMath::FInterpTo(RideHorizontalSpeed, (double)RideDriftMinSpeed, DeltaSeconds, RideDriftSlowdown);
		Velocity = RideHeading * RideHorizontalSpeed + FVector(0.0, 0.0, Descent);
	}

	// 기수는 탑승자가 마우스로 조준한 방향을 따라 돈다(조준이 아직 안 왔으면 사선으로 내린 채 흔들린다).
	// 휘어 떨어지는 쪽으로 기울어져 중심을 잃은 느낌은 유지한다.
	const double Time = StateTime;
	const double Roll = RideDriftSign * 20.0 + FMath::Sin(Time * 3.1) * 3.0;
	FRotator Desired;
	if (bRideAimValid)
	{
		// 불안정한 기체: 마우스로 움직이는 목표 조준에서 무작위로 벗어났다가 복원력에 끌려오며, 이따금 확 쏠린다.
		// 카메라가 이 기체의 실제 방향을 따라 보므로 화면이 마음대로 휘청거린다.
		const double Now = GetWorld()->GetTimeSeconds();
		// 프레임이 크게 튀어도 적분이 발산하지 않게 시간 간격에 상한을 둔다.
		const float SwayDelta = FMath::Min(DeltaSeconds, 0.05f);
		const float RandomScale = FMath::Sqrt(SwayDelta) * RideSwayStrength * 1.732f;
		RideSwayVelocity.X += FMath::FRandRange(-1.0f, 1.0f) * RandomScale;
		RideSwayVelocity.Y += FMath::FRandRange(-1.0f, 1.0f) * RandomScale * 0.7f;
		if (RideKickStrength > 0.0f && Now >= RideNextKickTime)
		{
			const float Angle = FMath::FRandRange(0.0f, UE_TWO_PI);
			const float Strength = RideKickStrength * FMath::FRandRange(0.6f, 1.2f);
			RideSwayVelocity += FVector2D(FMath::Cos(Angle), FMath::Sin(Angle) * 0.7f) * Strength;
			RideNextKickTime = Now + FMath::FRandRange(RideKickIntervalMin, RideKickIntervalMax);
		}
		RideSwayVelocity -= RideSwayOffset * RideSwayStiffness * SwayDelta;
		RideSwayVelocity *= FMath::Exp(-RideSwayDamping * SwayDelta);
		RideSwayOffset += RideSwayVelocity * SwayDelta;
		const float JitterTime = static_cast<float>(Now) * 9.0f + RideNoiseSeed;
		const double JitterYaw = FMath::PerlinNoise1D(JitterTime) * RideJitterDegrees;
		const double JitterPitch = FMath::PerlinNoise1D(JitterTime + 71.3f) * RideJitterDegrees;
		// 마우스를 가만히 둬도 계속 크게 휘청이는 느린 흔들림(Perlin은 보통 ±0.5 안팎이라 폭에 맞게 키운다).
		const float WanderTime = static_cast<float>(Now) * RideWanderSpeed + RideNoiseSeed * 0.5f;
		const double WanderYaw = FMath::PerlinNoise1D(WanderTime) * RideWanderDegrees * 2.0;
		const double WanderPitch = FMath::PerlinNoise1D(WanderTime + 37.9f) * RideWanderDegrees * 1.4;

		Desired = FRotator(
			FMath::Clamp(FRotator::NormalizeAxis(RideAim.Pitch) + RideSwayOffset.Y + JitterPitch + WanderPitch,
				(double)RideAimMinPitch, (double)RideAimMaxPitch),
			RideAim.Yaw + RideSwayOffset.X + JitterYaw + WanderYaw, Roll);
	}
	else
	{
		Desired = FRotator(-RideNoseDownPitch, RideHeading.Rotation().Yaw + FMath::Sin(Time * 1.7) * 17.5, Roll);
	}
	MoveDuringRide(Velocity * DeltaSeconds, FMath::RInterpTo(GetActorRotation(), Desired, DeltaSeconds, RideAimTurnSpeed));
	UpdateRideLaser();

	// 던지면 바로 바닥에 닿을 높이(던진 드론의 충돌 반경)까지 내려왔거나 너무 오래 걸리면 끝난다.
	// 바닥에 닿은 경우엔 그 자리에서 터지고 탑승자는 내려선다(EndRide). 차기 중에는 기체가 멈춰 있어 더 내려가지 않는다.
	FHitResult Ground;
	const float GroundHeight = FMath::Max(RideGroundClearance, ThrowHitRadius + 20.0f);
	if (!bThrowWindup && TraceGround(GetActorLocation() + FVector(0.0, 0.0, 10.0), GroundHeight + 10.0f, Ground, RideRider.Get()))
	{
		RideGroundPoint = Ground.ImpactPoint;
		EndRide(ETerRideEndReason::Grounded);
		return;
	}
	if (!bThrowWindup && StateTime >= RideMaxTime)
	{
		EndRide(ETerRideEndReason::Interrupted);
		return;
	}

	// 총열이 돌기 시작한 뒤부터 쉬지 않고 쏜다. 차기가 시작되면 더 쏘지 않는다(찰 때 겨눈 장갑 상태가 날아가기 전에 바뀌지 않게).
	if (!bThrowWindup && StateTime >= SpinUpTime)
	{
		bFiring = true;
		while (StateTime >= NextFireTime)
		{
			FireRideShot();
			NextFireTime += FireInterval;
		}
	}
}

bool ATerStrafeDrone::ThrowFromRide(const FVector& Direction)
{
	if (!CanBeThrown()) return false;
	PendingThrowDir = Direction.IsNearlyZero() ? GetActorForwardVector() : Direction.GetSafeNormal();
	EndRide(ETerRideEndReason::Thrown);
	return true;
}

void ATerStrafeDrone::EnterThrown()
{
	ThrowDirection = PendingThrowDir;
	ThrowTravelled = 0.0;
	Velocity = ThrowDirection * ThrowSpeed;
	Hurtbox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetFansRunning(false);
	SetState(ETerStrafeDroneState::Thrown);
	SetActorRotation(FRotator(ThrowDirection.Rotation().Pitch, ThrowDirection.Rotation().Yaw, 0.0));
}

void ATerStrafeDrone::TickThrown(const float DeltaSeconds)
{
	UWorld* World = GetWorld();
	const FVector Old = GetActorLocation();
	// 확정된 막타: 모체가 움직이거나 돌아도 노출부의 그 지점을 따라가, 닿으면 무조건 노출부 폭발로 끝낸다.
	ATerDroneCarrierSphere* Finisher = FinisherCarrier.Get();
	UPrimitiveComponent* FinisherTarget = FinisherSurface.Get();
	if (Finisher && FinisherTarget && Finisher->CanTakeFinisher())
	{
		const FVector Target = FinisherTarget->GetComponentTransform().TransformPosition(FinisherLocalPoint);
		const FVector ToTarget = Target - Old;
		if (!ToTarget.IsNearlyZero()) ThrowDirection = ToTarget.GetSafeNormal();
		if (ToTarget.Size() <= ThrowSpeed * DeltaSeconds)
		{
			FHitResult Impact;
			Impact.HitObjectHandle = FActorInstanceHandle(Finisher);
			Impact.Component = FinisherTarget;
			Impact.Location = Impact.ImpactPoint = Target;
			Impact.Normal = Impact.ImpactNormal = -ThrowDirection;
			Impact.TraceStart = Old;
			Impact.TraceEnd = Target;
			Impact.bBlockingHit = true;
			Explode(Target, &Impact, true);
			return;
		}
	}
	else
	{
		Finisher = nullptr;
		FinisherCarrier.Reset();
		FinisherSurface.Reset();
	}
	const FVector Step = ThrowDirection * ThrowSpeed * DeltaSeconds;
	const FVector New = Old + Step;
	AActor* Rider = ThrowRider.Get();

	// 던진 드론은 출발한 모체에도 부딪힌다(모체 쪽으로 던지면 모체가 맞는다). 던진 탑승자만 제외한다.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneThrow), false, this);
	Params.AddIgnoredActor(Rider);
	const FCollisionShape Shape = FCollisionShape::MakeSphere(ThrowHitRadius);

	// 지형은 Visibility 채널로, 적은 플레이어 공격 프로필(Enemy 오브젝트와 겹침)로 찾아 더 먼저 닿는 쪽에서 폭발한다.
	TArray<FHitResult> Overlaps;
	World->SweepMultiByProfile(Overlaps, Old, New, FQuat::Identity, TEXT("PlayerAttack"), Shape, Params);
	double ImpactTime = 2.0;
	FHitResult CarrierImpact;
	bool bCarrierImpact = false;
	bool bCoreImpact = false;
	TArray<ATerDroneCarrierSphere*, TInlineAllocator<2>> CheckedCarriers;
	for (const FHitResult& Hit : Overlaps)
	{
		AActor* Victim = Hit.GetActor();
		const APawn* VictimPawn = Cast<APawn>(Victim);
		if (!Victim || Victim == this || Victim == Rider || (VictimPawn && VictimPawn->IsPlayerControlled())
			|| !Victim->Implements<UTerDamageable>()) continue;
		// 막타가 확정되면 그 모체 말고는 무엇에도 걸리지 않는다.
		if (Finisher && Victim != Finisher) continue;
		if (ATerDroneCarrierSphere* Carrier = Cast<ATerDroneCarrierSphere>(Victim))
		{
			Params.AddIgnoredActor(Carrier); // 큰 피격 상자는 후보 검색에만 쓰고 실제 표면으로 충돌을 정한다.
			if (CheckedCarriers.Contains(Carrier)) continue;
			CheckedCarriers.Add(Carrier);
			TInlineComponentArray<UChildActorComponent*> CarrierChildren;
			Carrier->GetComponents(CarrierChildren, true);
			for (const UChildActorComponent* Child : CarrierChildren) Params.AddIgnoredActor(Child->GetChildActor());
			FHitResult Surface;
			bool bCore = false;
			if (Carrier->TraceThrownDroneImpact(Old, New, Surface, bCore) && Surface.Time < ImpactTime)
			{
				ImpactTime = Surface.Time;
				CarrierImpact = Surface;
				bCarrierImpact = true;
				// 모체 폭발은 찰 때 확정된 막타만 일으킨다(노출부 가장자리 장갑에 먼저 스쳐도 폭발).
				// 확정되지 않은 차기는 노출부에 들어가도 장갑만 처리하고 모체를 부수지 않는다.
				bCoreImpact = Finisher != nullptr;
			}
		}
		else if (Hit.Time < ImpactTime)
		{
			ImpactTime = Hit.Time;
			bCarrierImpact = false;
			bCoreImpact = false;
		}
	}
	FHitResult Geometry;
	if (!Finisher && World->SweepSingleByChannel(Geometry, Old, New, FQuat::Identity, ECC_Visibility, Shape, Params)
		&& Geometry.Time < ImpactTime)
	{
		ImpactTime = Geometry.Time;
		bCarrierImpact = false;
		bCoreImpact = false;
	}
	if (ImpactTime <= 1.0)
	{
		Explode(Old + Step * FMath::Clamp(ImpactTime, 0.0, 1.0), bCarrierImpact ? &CarrierImpact : nullptr, bCoreImpact);
		return;
	}

	SetActorLocation(New);
	// 날아가는 방향을 보며 앞축으로 돈다.
	const FRotator Facing = ThrowDirection.Rotation();
	SetActorRotation(FRotator(Facing.Pitch, Facing.Yaw, FMath::Fmod(StateTime * ThrowSpinRate, 360.0)));
	ThrowTravelled += Step.Size();
	if (!Finisher && ThrowTravelled >= ThrowRange) Explode(New);
}

void ATerStrafeDrone::Explode(const FVector& Location, const FHitResult* CarrierImpact, const bool bCoreImpact)
{
	if (State != ETerStrafeDroneState::Thrown) return;
	FinisherCarrier.Reset();
	FinisherSurface.Reset();
	UWorld* World = GetWorld();
	SetActorLocation(Location);
	// 피해를 주는 동안 폭발이 다시 불리지 않게 먼저 Thrown을 벗어난다. 이 사이 폭발로 모체가 죽어
	// 분대가 이 드론을 분해·회수하면 아래 마무리는 건너뛴다.
	SetState(ETerStrafeDroneState::Wrecked);
	UNiagaraSystem* FX = ThrowExplosionFX ? ThrowExplosionFX.Get() : CrashExplosionFX.Get();
	if (FX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, FX, Location, ThrowDirection.Rotation(),
			FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
	}
	UGameplayStatics::PlaySoundAtLocation(this, ThrowExplosionSound, Location);
	OnDroneCrashed(Location);

	// 반경 안의 구체·다른 드론·적에게 피해. 탑승자와 플레이어, 자기 자신은 제외한다.
	AActor* Rider = ThrowRider.Get();
	UAbilitySystemComponent* SourceASC = Rider ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Rider) : nullptr;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneExplosion), false, this);
	Params.AddIgnoredActor(Rider);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByProfile(Overlaps, Location, FQuat::Identity, TEXT("PlayerAttack"),
		FCollisionShape::MakeSphere(ThrowExplosionRadius), Params);
	TSet<const AActor*> Damaged;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Victim = Overlap.GetActor();
		const APawn* VictimPawn = Cast<APawn>(Victim);
		if (!Victim || Victim == this || Victim == Rider || (VictimPawn && VictimPawn->IsPlayerControlled())
			|| !Victim->Implements<UTerDamageable>() || Damaged.Contains(Victim)) continue;
		Damaged.Add(Victim);

		FHitResult Hit;
		FVector Closest = Victim->GetActorLocation();
		if (const UPrimitiveComponent* Component = Overlap.GetComponent()) Component->GetClosestPointOnCollision(Location, Closest);
		Hit.HitObjectHandle = FActorInstanceHandle(Victim);
		Hit.Component = Overlap.Component;
		Hit.Location = Hit.ImpactPoint = Closest;
		Hit.ImpactNormal = (Location - Closest).GetSafeNormal();
		Hit.TraceStart = Location;
		Hit.TraceEnd = Closest;

		FTerCombatHitDispatchParams HitParams;
		HitParams.SourceAbilitySystem = SourceASC ? SourceASC : AbilitySystem.Get();
		HitParams.Target = Victim;
		HitParams.SourceObject = this;
		HitParams.HitResult = Hit;
		HitParams.HitId = TEXT("DroneThrowExplosion");
		HitParams.AttackSource = TerCombatGameplayTags::AttackSource_Player;
		HitParams.AttackDirection = (Victim->GetActorLocation() - Location).GetSafeNormal();
		HitParams.bCanBeGuarded = false;
		HitParams.FixedDamage = ThrowExplosionDamage;
		HitParams.PoiseDamage = ThrowExplosionPoiseDamage;
		HitParams.ReactionStage = TerCombatGameplayTags::Reaction_Medium;
		if (CarrierImpact && CarrierImpact->GetActor() == Victim && !bCoreImpact)
		{
			// 장갑에 직접 맞았다: 그 자리 장갑만 벗겨낸다(구체는 부서지지 않는다).
			HitParams.HitResult = *CarrierImpact;
			HitParams.HitId = TEXT("DroneThrowArmorBreak");
			HitParams.AttackDirection = ThrowDirection;
		}
		else if (CarrierImpact && CarrierImpact->GetActor() == Victim)
		{
			UAbilitySystemComponent* VictimASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Victim);
			HitParams.HitResult = *CarrierImpact;
			HitParams.HitId = TEXT("DroneCoreExplosion");
			HitParams.FixedDamage = VictimASC
				? FMath::Max(1.0f, VictimASC->GetNumericAttribute(UTerEnemyAttributeSet::GetHealthAttribute())) * 2.0f : 1.0f;
		}
		FTerCombatHitDispatcher::Dispatch(HitParams);
	}

	// 피해 처리 중 바깥에서 이미 분해되었거나 풀로 돌아갔다면(Wrecked가 아니거나 분해됨) 더 하지 않는다.
	if (State != ETerStrafeDroneState::Wrecked || bBrokenApart) return;

	// 폭발한 드론은 분해되어 흩어지고 잠시 뒤 풀로 돌아간다. 파편은 던진 방향으로 조금 밀린다.
	bCrashGrounded = true;
	Velocity = ThrowDirection * ThrowSpeed * 0.15;
	if (CachedDroneMesh && CachedDroneMesh->GetPhysicsAsset())
	{
		BreakApart(Location);
	}
	else
	{
		Velocity = FVector::ZeroVector;
	}
}

void ATerStrafeDrone::UpdateRideLaser()
{
	using namespace TerStrafeDronePrivate;
	if (!CachedDroneMesh || !CachedMinigunMesh || !CachedMinigunMesh->DoesSocketExist(MuzzleSocket)) return;
	static const FName FocusName(TEXT("Focus"));
	if (AimConeMID) AimConeMID->SetScalarParameterValue(FocusName, 1.0f);

	// 조준 연출의 렌즈에서 미니건이 향한 방향으로 가는 선(빨간 레이저). 가는 선이라 끝까지 선명하다.
	const FVector Origin = CachedDroneMesh->GetSocketTransform(BodyBone).TransformPosition(AimLensOffset);
	// 차기를 시작하면 클릭 당시 보였던 끝점을 유지한다. 기체가 흔들려도 목표를 다시 찾지 않는다.
	if (!bThrowWindup || !bRideLaserValid)
	{
		const FVector Direction = CachedMinigunMesh->GetSocketTransform(MuzzleSocket).GetUnitAxis(EAxis::X);
		FVector End = Origin + Direction * ShotRange;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneRideLaser), false, this);
		Params.AddIgnoredActor(RideRider.Get());
		FHitResult Hit;
		bRideLaserHit = GetWorld()->LineTraceSingleByChannel(Hit, Origin, End, ECC_Visibility, Params);
		if (bRideLaserHit) End = Hit.ImpactPoint;
		// 구체·드론은 Visibility를 막지 않으므로, 탄이 맞을 표면에서 레이저를 끊는다.
		AActor* Victim = nullptr;
		FHitResult VictimHit;
		FVector VictimPoint, VictimNormal;
		if (FindRideShotVictim(Origin, End, Direction, Victim, VictimHit, VictimPoint, VictimNormal))
		{
			End = VictimPoint;
			bRideLaserHit = true;
		}
		RideLaserPoint = End;
		bRideLaserValid = true;
	}
	const FVector ToEnd = RideLaserPoint - Origin;
	AimCone->SetWorldLocationAndRotation(Origin, ToEnd.Rotation());
	AimCone->SetWorldScale3D(FVector(ToEnd.Size() / 100.0, 2.0 / 50.0, 2.0 / 50.0));
	AimCone->SetVisibility(true);
	AimDot->SetWorldLocation(RideLaserPoint);
	AimDot->SetWorldScale3D(FVector(0.04));
	AimDot->SetVisibility(bRideLaserHit);
}

bool ATerStrafeDrone::TryGetRideAimPoint(FVector& OutPoint) const
{
	if (!bRideLaserValid) return false;
	OutPoint = RideLaserPoint;
	return true;
}

bool ATerStrafeDrone::FindRideShotVictim(const FVector& Start, const FVector& End, const FVector& Dir, AActor*& OutVictim,
	FHitResult& OutHit, FVector& OutPoint, FVector& OutNormal) const
{
	using namespace TerStrafeDronePrivate;
	OutVictim = nullptr;
	UWorld* World = GetWorld();
	if (!World) return false;

	// 탑승자의 공격으로 취급한다: 플레이어 공격 프로필은 Enemy 오브젝트와 겹친다. 탑승자와 자기 자신은 제외한다.
	// 이 드론을 소환한 모체(Owner)는 일부러 무시하지 않는다.
	AActor* Rider = RideRider.Get();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneRideVictim), false, this);
	Params.AddIgnoredActor(Rider);
	TArray<FHitResult> Hits;
	World->SweepMultiByProfile(Hits, Start, End, FQuat::Identity, TEXT("PlayerAttack"), FCollisionShape::MakeSphere(BulletRadius), Params);
	double NearestDistance = TNumericLimits<double>::Max();
	for (const FHitResult& Hit : Hits)
	{
		AActor* Victim = Hit.GetActor();
		const APawn* VictimPawn = Cast<APawn>(Victim);
		if (!Victim || Victim == this || Victim == Rider || (VictimPawn && VictimPawn->IsPlayerControlled())
			|| !Victim->Implements<UTerDamageable>()) continue;

		FVector Point = Hit.ImpactPoint;
		FVector Normal = -Dir;
		if (const UBoxComponent* Box = Cast<UBoxComponent>(Hit.GetComponent()))
		{
			// 피격 상자의 내접 타원체 표면에서 맞는다. 상자 모서리 쪽(몸 밖)을 지나는 탄은 빗나간 것이다.
			if (!SegmentVsInscribedEllipsoid(Box, Start, End, Point, Normal)) continue;
		}
		else
		{
			Point = FMath::ClosestPointOnSegment(Hit.GetComponent() ? Hit.GetComponent()->Bounds.Origin : Victim->GetActorLocation(), Start, End);
		}
		const double Distance = FVector::DistSquared(Start, Point);
		if (Distance < NearestDistance)
		{
			NearestDistance = Distance;
			OutVictim = Victim;
			OutHit = Hit;
			OutPoint = Point;
			OutNormal = Normal;
		}
	}
	return OutVictim != nullptr;
}

void ATerStrafeDrone::SpawnTimedFX(UNiagaraSystem* System, const FVector& Location, const FRotator& Rotation, const float Duration) const
{
	UWorld* World = GetWorld();
	if (!System || !World) return;
	// 풀 재사용과 섞이지 않게 풀링하지 않고 만들고, 끝나면 스스로 사라지게 한다.
	UNiagaraComponent* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System, Location, Rotation,
		FVector::OneVector, true, true, ENCPoolMethod::None);
	if (!Component || Duration <= 0.0f) return;
	FTimerHandle Handle;
	World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(Component, [Component]()
	{
		// 방출만 멈추고 남은 입자는 자연스럽게 사라진다.
		Component->Deactivate();
	}), Duration, false);
}

FRotator ATerStrafeDrone::GetRideLookRotation() const
{
	using namespace TerStrafeDronePrivate;
	if (CachedMinigunMesh && CachedMinigunMesh->DoesSocketExist(MuzzleSocket))
	{
		return CachedMinigunMesh->GetSocketTransform(MuzzleSocket).GetUnitAxis(EAxis::X).Rotation();
	}
	return GetActorRotation();
}

FVector ATerStrafeDrone::GetAttackOrigin() const
{
	return CachedMinigunMesh && CachedMinigunMesh->DoesSocketExist(TerStrafeDronePrivate::MuzzleSocket)
		? CachedMinigunMesh->GetSocketLocation(TerStrafeDronePrivate::MuzzleSocket) : GetActorLocation();
}

void ATerStrafeDrone::FireRideShot()
{
	using namespace TerStrafeDronePrivate;
	if (!CachedMinigunMesh || !CachedMinigunMesh->DoesSocketExist(MuzzleSocket)) return;
	UWorld* World = GetWorld();
	if (!World) return;

	const FTransform Muzzle = CachedMinigunMesh->GetSocketTransform(MuzzleSocket);
	const FVector Start = Muzzle.GetLocation();
	const FVector Dir = FMath::VRandCone(Muzzle.GetUnitAxis(EAxis::X), FMath::DegreesToRadians(RideFireSpread));
	FVector End = Start + Dir * ShotRange;

	AActor* Rider = RideRider.Get();
	// 모체(이 드론의 Owner)도 맞는다: 탑승자만 제외하고 Owner는 무시하지 않는다.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneRideBullet), false, this);
	Params.AddIgnoredActor(Rider);
	FHitResult GroundHit;
	if (World->LineTraceSingleByChannel(GroundHit, Start, End, ECC_Visibility, Params)) End = GroundHit.ImpactPoint;

	// 지형 트레이스는 구체·드론(Visibility를 막지 않음)을 통과하므로, 피격 대상은 따로 찾아 가장 가까운 표면을 맞힌 것으로 본다.
	AActor* HitVictim = nullptr;
	FHitResult VictimHit;
	FVector SurfacePoint = FVector::ZeroVector;
	FVector SurfaceNormal = FVector::UpVector;
	FindRideShotVictim(Start, End, Dir, HitVictim, VictimHit, SurfacePoint, SurfaceNormal);

	if (HitVictim)
	{
		// 탄은 맞힌 대상의 표면에서 멈춘다. 탄착과 스파크가 거기서 터진다(뒤편 바닥이 아니라).
		VictimHit.ImpactPoint = SurfacePoint;
		VictimHit.Location = SurfacePoint;
		VictimHit.ImpactNormal = SurfaceNormal;
		VictimHit.Normal = SurfaceNormal;

		UAbilitySystemComponent* SourceASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Rider);
		FTerCombatHitDispatchParams HitParams;
		HitParams.SourceAbilitySystem = SourceASC ? SourceASC : AbilitySystem.Get();
		HitParams.Target = HitVictim;
		HitParams.SourceObject = this;
		HitParams.HitResult = VictimHit;
		HitParams.HitId = TEXT("DroneRideMinigun");
		HitParams.AttackSource = TerCombatGameplayTags::AttackSource_Player;
		HitParams.AttackDirection = Dir;
		HitParams.bCanBeGuarded = true;
		HitParams.FixedDamage = RideBulletDamage;
		HitParams.PoiseDamage = RideBulletPoiseDamage;
		HitParams.ReactionStage = TerCombatGameplayTags::Reaction_Light;
		FTerCombatHitDispatcher::Dispatch(HitParams);

		PlayShotFX(Start, SurfacePoint);
		const FRotator ImpactRotation = SurfaceNormal.Rotation();
		// 구체 표면에는 기총소사·조준사격의 바닥 탄착과 같은 FX를 쓴다.
		if (Cast<ATerDroneCarrierSphere>(HitVictim))
		{
			if (BulletImpactFX)
			{
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, BulletImpactFX, SurfacePoint,
					ImpactRotation, FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
			}
			return;
		}
		UNiagaraSystem* ImpactFX = RideHitImpactFX ? RideHitImpactFX.Get() : BulletImpactFX.Get();
		// 반복(루프)하는 FX 에셋이어도 공중에 남지 않도록 짧게 방출한 뒤 멈춘다.
		SpawnTimedFX(ImpactFX, SurfacePoint, ImpactRotation, 1.0f);
		SpawnTimedFX(RideHitSparkFX, SurfacePoint, ImpactRotation, 0.35f);
		return;
	}

	PlayShotFX(Start, End);
	if (BulletImpactFX && GroundHit.bBlockingHit)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, BulletImpactFX, GroundHit.ImpactPoint,
			GroundHit.ImpactNormal.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
	}
}

void ATerStrafeDrone::StartCrash(const FVector& Push, const double MinHorizontalSpeed)
{
	SetState(ETerStrafeDroneState::Crashing);
	bFiring = false;
	StopFlightSound();
	BarrelTarget = 0.0f;
	bCrashGrounded = false;
	Hurtbox->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// 날아오던 방향으로 계속 나아가게 수평 속도를 최소값만큼 보장한다.
	FVector Horizontal = FVector(Velocity.X, Velocity.Y, 0.0) + Push;
	if (Horizontal.Size() < MinHorizontalSpeed)
	{
		const FVector Forward = Horizontal.IsNearlyZero() ? GetActorForwardVector().GetSafeNormal2D() : Horizontal.GetSafeNormal();
		Horizontal = Forward * MinHorizontalSpeed;
	}
	Velocity = FVector(Horizontal.X, Horizontal.Y, FMath::Min(Velocity.Z, 0.0) + 150.0);

	// 진행 방향으로 앞구르기하듯 회전하고, 약간 비튼다.
	CrashSpinAxis = (FVector::CrossProduct(FVector::UpVector, Horizontal.GetSafeNormal()) + FMath::VRand() * 0.3).GetSafeNormal();
	CrashSpinRate = FMath::FRandRange(260.0f, 420.0f);
	BroadcastDownedOnce();
}

void ATerStrafeDrone::BroadcastDownedOnce()
{
	if (bDownedBroadcast) return;
	bDownedBroadcast = true;
	OnDowned.Broadcast(this);
}

bool ATerStrafeDrone::CrashAt(const FVector& GroundPoint)
{
	bCrashGrounded = true;
	if (CrashExplosionFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), CrashExplosionFX, GroundPoint,
			FVector(Velocity.X, Velocity.Y, 0.0).Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
	}
	OnDroneCrashed(GroundPoint);
	// 물리 에셋이 있으면 그 자리에서 날개·총기까지 분해되며 흩어진다.
	if (CachedDroneMesh && CachedDroneMesh->GetPhysicsAsset())
	{
		BreakApart(GroundPoint);
		return true;
	}
	return false;
}

bool ATerStrafeDrone::TraceGround(const FVector& From, const float Distance, FHitResult& OutHit, const AActor* IgnoredActor) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneGround), false, this);
	Params.AddIgnoredActor(GetOwner());
	Params.AddIgnoredActor(IgnoredActor);
	return GetWorld()->LineTraceSingleByChannel(OutHit, From, From - FVector(0.0, 0.0, Distance), ECC_Visibility, Params);
}

void ATerStrafeDrone::TickCrash(const float DeltaSeconds)
{
	UWorld* World = GetWorld();
	const FVector Center = GetMeshCenter();
	const double Radius = CrashContactRadius;

	Velocity.Z -= 980.0 * CrashGravityScale * DeltaSeconds;

	// 벽에 부딪히면 수평으로 튕겨 나간다.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneCrash), false, this);
	Params.AddIgnoredActor(GetOwner());
	// 캐릭터 머리 위에서 격추돼도 캐릭터가 아니라 지면에 떨어져 터지게 한다.
	Params.AddIgnoredActor(FocusTarget.Get());
	Params.AddIgnoredActor(StrafeTarget.Get());
	const FVector HorizontalStep = FVector(Velocity.X, Velocity.Y, 0.0) * DeltaSeconds;
	FHitResult Wall;
	if (!HorizontalStep.IsNearlyZero() && World->LineTraceSingleByChannel(Wall, Center,
		Center + HorizontalStep + HorizontalStep.GetSafeNormal() * Radius, ECC_Visibility, Params) && Wall.ImpactNormal.Z < 0.5)
	{
		const FVector Flat = FVector(Velocity.X, Velocity.Y, 0.0);
		const FVector Reflected = Flat.MirrorByVector(Wall.ImpactNormal.GetSafeNormal2D()) * 0.35;
		Velocity = FVector(Reflected.X, Reflected.Y, Velocity.Z);
	}

	// 현재 위치부터 이번 프레임 이동 끝(접지 반경 아래)까지 훑어, 프레임이 길어도 바닥을 뚫지 않게 한다.
	FVector NewCenter = Center + Velocity * DeltaSeconds;
	FHitResult Ground;
	const bool bTouch = World->LineTraceSingleByChannel(Ground, Center + FVector(0.0, 0.0, Radius * 0.5),
		NewCenter - FVector(0.0, 0.0, Radius * 1.5), ECC_Visibility, Params)
		&& !Ground.bStartPenetrating && Ground.ImpactNormal.Z >= 0.5;
	double GroundSpeed = -1.0;
	if (bTouch && Velocity.Z <= 0.0)
	{
		if (!bCrashGrounded && CrashAt(Ground.ImpactPoint)) return;
		NewCenter = FVector(NewCenter.X, NewCenter.Y, Ground.ImpactPoint.Z + Radius);
		// 작게 튀었다가 굴러간다.
		Velocity.Z = Velocity.Z < -180.0 ? -Velocity.Z * 0.3 : 0.0;
		const FVector Flat = FVector(Velocity.X, Velocity.Y, 0.0);
		GroundSpeed = FMath::Max(0.0, Flat.Size() - CrashGroundFriction * DeltaSeconds);
		const FVector Slowed = Flat.GetSafeNormal() * GroundSpeed;
		Velocity = FVector(Slowed.X, Slowed.Y, Velocity.Z);
		// 구르는 회전은 속도에 비례한다.
		CrashSpinRate = FMath::RadiansToDegrees(GroundSpeed / FMath::Max(Radius, 30.0)) * 0.35f;
	}

	// 메시 중심을 축으로 돌린다. 거의 멈추면 바로 서거나 뒤집힌 자세로 눕는다.
	AddActorWorldRotation(FQuat(CrashSpinAxis, FMath::DegreesToRadians(CrashSpinRate * DeltaSeconds)));
	bool bSettled = false;
	if (GroundSpeed >= 0.0 && GroundSpeed < 200.0)
	{
		const FRotator Current = GetActorRotation();
		const double Roll = GetActorUpVector().Z >= 0.0 ? 0.0 : 180.0;
		const FRotator Rest(0.0, Current.Yaw, Roll);
		SetActorRotation(FMath::RInterpTo(Current, Rest, DeltaSeconds, 5.0f));
		bSettled = GetActorQuat().AngularDistance(Rest.Quaternion()) < FMath::DegreesToRadians(3.0);
	}
	SetActorLocation(NewCenter - GetActorQuat().RotateVector(LocalMeshCenter));

	// 바닥을 못 찾고 계속 떨어지는 경우(낭떠러지 등)에도 일정 시간 뒤 정리한다.
	if ((bCrashGrounded && bSettled && Velocity.Size() < 25.0) || StateTime > 8.0f)
	{
		Velocity = FVector::ZeroVector;
		SetState(ETerStrafeDroneState::Wrecked);
	}
}

namespace TerStrafeDronePrivate
{
	/** 파편끼리·지형하고만 부딪히고 캐릭터나 공격 판정에는 걸리지 않게 한다. */
	void SetupDebrisCollision(UPrimitiveComponent* Component)
	{
		Component->SetCollisionObjectType(ECC_PhysicsBody);
		Component->SetCollisionResponseToAllChannels(ECR_Ignore);
		Component->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		Component->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		Component->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
		Component->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	}

	void RestoreCollision(UPrimitiveComponent* Component, const ECollisionChannel ObjectType,
		const FCollisionResponseContainer& Responses, const ECollisionEnabled::Type Enabled)
	{
		Component->SetCollisionObjectType(ObjectType);
		Component->SetCollisionResponseToChannels(Responses);
		Component->SetCollisionEnabled(Enabled);
	}
}

void ATerStrafeDrone::BreakApart(const FVector& ImpactPoint)
{
	using namespace TerStrafeDronePrivate;
	bBrokenApart = true;

	FVector Forward = FVector(Velocity.X, Velocity.Y, 0.0);
	const FVector Carry = Forward * DebrisCarryMomentum;
	Forward = Forward.IsNearlyZero() ? GetActorForwardVector().GetSafeNormal2D() : Forward.GetSafeNormal();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
	const FVector Up = FVector::UpVector;

	// 몸체: 래그돌로 넘기고 진행 방향 관성을 남긴 채 튀어 오르며 구른다.
	CachedDroneMesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	SetupDebrisCollision(CachedDroneMesh);
	CachedDroneMesh->SetSimulatePhysics(true);
	CachedDroneMesh->SetAllPhysicsLinearVelocity(Carry + Up * DebrisUpSpeed * 0.5f);
	CachedDroneMesh->SetAllPhysicsAngularVelocityInDegrees(FMath::VRand() * DebrisSpin * 0.5f);

	// 날개: 몸체와의 연결을 끊고 각자 바깥으로 튕겨낸다. 굴러서 옆으로 누운 상태여도 서로 반대쪽으로 가게 한다.
	const FVector BodyLocation = CachedDroneMesh->GetSocketLocation(BodyBone);
	double PreviousSign = 0.0;
	for (const FName Bone : BreakOffBones)
	{
		if (CachedDroneMesh->GetBoneIndex(Bone) == INDEX_NONE) continue;
		CachedDroneMesh->BreakConstraint(FVector::ZeroVector, ImpactPoint, Bone);
		double SideSign = FVector::DotProduct(CachedDroneMesh->GetSocketLocation(Bone) - BodyLocation, Side) >= 0.0 ? 1.0 : -1.0;
		if (SideSign == PreviousSign) SideSign = -SideSign;
		PreviousSign = SideSign;
		const FVector Out = Side * (SideSign * WingEjectSpeed) + Up * DebrisUpSpeed + FMath::VRand() * WingEjectSpeed * 0.2f;
		CachedDroneMesh->AddImpulseToAllBodiesBelow(Out, Bone, true, true);
		CachedDroneMesh->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * DebrisSpin, true, Bone);
	}

	// 미니건: 소켓에서 떼어 진행 방향으로 날린다.
	if (CachedMinigunMesh && CachedMinigunMesh->GetPhysicsAsset())
	{
		CachedMinigunMesh->SetPlayRate(0.0f);
		CachedMinigunMesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		SetupDebrisCollision(CachedMinigunMesh);
		CachedMinigunMesh->SetSimulatePhysics(true);
		CachedMinigunMesh->SetAllPhysicsLinearVelocity(Carry + Forward * GunEjectSpeed + Up * DebrisUpSpeed);
		CachedMinigunMesh->SetAllPhysicsAngularVelocityInDegrees(FMath::VRand() * DebrisSpin);
	}

	Velocity = FVector::ZeroVector;
	SetState(ETerStrafeDroneState::Wrecked);
}

void ATerStrafeDrone::RestoreFromBreak()
{
	using namespace TerStrafeDronePrivate;
	if (!bBrokenApart) return;
	bBrokenApart = false;

	if (CachedDroneMesh)
	{
		CachedDroneMesh->SetSimulatePhysics(false);
		RestoreCollision(CachedDroneMesh, DroneMeshObjectType, DroneMeshResponses, DroneMeshCollision);
		CachedDroneMesh->AttachToComponent(SceneRoot, FAttachmentTransformRules::KeepRelativeTransform);
		CachedDroneMesh->SetRelativeTransform(DroneMeshRelative);
		// 끊었던 날개 연결을 포함해 물리 상태를 새로 만든다.
		CachedDroneMesh->RecreatePhysicsState();
	}
	if (CachedMinigunMesh)
	{
		CachedMinigunMesh->SetSimulatePhysics(false);
		RestoreCollision(CachedMinigunMesh, MinigunObjectType, MinigunResponses, MinigunCollision);
		if (USceneComponent* Parent = MinigunParent.Get())
		{
			CachedMinigunMesh->AttachToComponent(Parent, FAttachmentTransformRules::KeepRelativeTransform, MinigunSocket);
		}
		CachedMinigunMesh->SetRelativeTransform(MinigunRelative);
		CachedMinigunMesh->RecreatePhysicsState();
	}
}
