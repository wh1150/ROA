#include "Character/TerStrafeDrone.h"

#include "AbilitySystemComponent.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Common/TerRandomMuzzleFlashComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraFunctionLibrary.h"
#include "UObject/ConstructorHelpers.h"

namespace TerStrafeDronePrivate
{
	static const FName MuzzleSocket(TEXT("Muzzle"));
	static const FName BodyBone(TEXT("body"));
	static const FName EnemyAttackProfile(TEXT("EnemyAttack"));
	constexpr int32 PathCurveSamples = 24;
	constexpr int32 PathExitSamples = 6;
	/** 탄과 조준 레이저가 닿는 최대 거리. */
	constexpr double ShotRange = 6000.0;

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

	AbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));

	LedMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LedMesh"));
	LedMesh->SetupAttachment(SceneRoot);
	LedMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LedMesh->SetGenerateOverlapEvents(false);
	LedMesh->SetCastShadow(false);
	LedMesh->SetCanEverAffectNavigation(false);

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
	// 클래스 초기화 때 한 번 참조를 확보한다. 전투 중에는 로딩·컴포넌트 생성이 없다.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Game/Ter/Enemy/Drone/FX/SM_DroneAimCone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DotMesh(TEXT("/Engine/BasicShapes/Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ConeMaterial(TEXT("/Game/Ter/Enemy/Drone/FX/M_DroneAimCone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> DotMaterial(TEXT("/Game/Ter/Enemy/Drone/FX/MI_DroneAimDot"));
	AimCone->SetStaticMesh(ConeMesh.Object);
	AimCone->SetMaterial(0, ConeMaterial.Object);
	AimDot->SetStaticMesh(DotMesh.Object);
	AimDot->SetMaterial(0, DotMaterial.Object);
}

UAbilitySystemComponent* ATerStrafeDrone::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void ATerStrafeDrone::BeginPlay()
{
	Super::BeginPlay();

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
	CurrentWreckLifetime = WreckLifetime;

	// 분대가 소환한 드론은 Launch 전까지 숨겨 둔다. 레벨에 직접 둔 드론은 그 자리에서 대기한다(테스트용).
	if (GetOwner())
	{
		Deactivate();
	}
	else
	{
		HoldPoint = GetActorLocation();
		SetState(ETerStrafeDroneState::Holding);
	}
}

void ATerStrafeDrone::SetState(const ETerStrafeDroneState NewState)
{
	State = NewState;
	StateTime = 0.0f;
	if (!IsAimedAttacking())
	{
		AimCone->SetVisibility(false);
		AimDot->SetVisibility(false);
		AimedTarget.Reset();
	}
	UpdateLed();
}

void ATerStrafeDrone::UpdateLed()
{
	const bool bAttack = State == ETerStrafeDroneState::Strafing || IsAimedAttacking();
	// 빨강으로 바뀌는 순간 한 번 강하게 번쩍인다.
	LedFlashRemaining = bAttack ? LedFlashDuration : 0.0f;
	ApplyLedFlash();
	const bool bAlert = State == ETerStrafeDroneState::Launching || State == ETerStrafeDroneState::Holding
		|| State == ETerStrafeDroneState::Recovering;
	const bool bOn = bAttack || bAlert;
	LedMesh->SetVisibility(bOn, true);
	if (!bOn) return;

	const FLinearColor Color = bAttack ? AttackLedColor : AlertLedColor;
	LedLight->SetLightColor(Color);
	if (LedMID) LedMID->SetVectorParameterValue(LedColorParameter, Color);
}

bool ATerStrafeDrone::TryGetLockOnLocation(FVector& OutLocation) const
{
	if (!IsAlive() || IsHidden()) return false;
	OutLocation = GetMeshCenter();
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
	CurrentWreckLifetime = WreckLifetime;
	SetFansRunning(true);
	if (CachedMinigunMesh) CachedMinigunMesh->SetPlayRate(0.0f);
	HoldPoint = Start;
	SetState(ETerStrafeDroneState::Launching);
}

void ATerStrafeDrone::Deactivate()
{
	RestoreFromBreak();
	SetState(ETerStrafeDroneState::Inactive);
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	SetActorTickEnabled(false);
	Velocity = FVector::ZeroVector;
	StrafeTarget.Reset();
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
	// 공격 중이던 드론은 맞은 것처럼 그대로 날아가 떨어진다. 떠 있던 드론은 점멸이 끝나면 떨어진다.
	if (State == ETerStrafeDroneState::Strafing || State == ETerStrafeDroneState::Recovering)
	{
		SetFansRunning(false);
		StartCrash(FVector::ZeroVector);
	}
}

void ATerStrafeDrone::BlowApart(const FVector& InVelocity, const float Lifetime)
{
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
		// 폭발 속도를 모든 파편에 더한다.
		CachedDroneMesh->SetAllPhysicsLinearVelocity(InVelocity, true);
		if (CachedMinigunMesh && CachedMinigunMesh->IsSimulatingPhysics()) CachedMinigunMesh->SetAllPhysicsLinearVelocity(InVelocity, true);
	}
	else
	{
		StartCrash(FVector::ZeroVector);
	}
}

void ATerStrafeDrone::SetFansRunning(const bool bRunning)
{
	// 팬 회전은 메시 애님(ABP)이 돌린다. 멈추면 애님 갱신을 세운다.
	if (CachedDroneMesh) CachedDroneMesh->bPauseAnims = !bRunning;
}

void ATerStrafeDrone::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	StateTime += DeltaSeconds;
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
	case ETerStrafeDroneState::Crashing: TickCrash(DeltaSeconds); break;
	case ETerStrafeDroneState::Wrecked:
		if (StateTime >= CurrentWreckLifetime) Deactivate();
		return;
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
	// 모체보다 뒤(대상 반대쪽)에 있으면 앞쪽으로 당겨 모체 뒤를 지나지 않게 한다.
	const FVector2D Front(AvoidFront.X, AvoidFront.Y);
	const double Behind = FVector2D::DotProduct(-ToCenter, Front);
	if (Behind < 0.0) Move += Front * FMath::Min(-Behind * 2.0, (double)HoldMaxSpeed);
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

void ATerStrafeDrone::TickHold(const float DeltaSeconds)
{
	// 대형 위치 주변을 느리게 떠다닌다(드론마다 위상이 다르다).
	const double Time = GetWorld()->GetTimeSeconds() * FloatSpeed;
	const FVector Float(
		FMath::Sin(Time * 0.83 + FloatPhase.X) * FloatAmplitude.X,
		FMath::Sin(Time * 0.71 + FloatPhase.Y) * FloatAmplitude.Y,
		FMath::Sin(Time * 0.97 + FloatPhase.Z) * FloatAmplitude.Z);
	const FVector Location = GetActorLocation();
	const FVector ToGoal = HoldPoint + Float - Location;
	FVector Desired = (ToGoal * HoldResponsiveness).GetClampedToMaxSize(HoldMaxSpeed);
	Desired = AvoidSphere(Location, Desired, ToGoal.Size2D());
	Velocity = FMath::VInterpTo(Velocity, Desired, DeltaSeconds, 3.0f);
	SetActorLocation(Location + Velocity * DeltaSeconds);
	FaceFocus(DeltaSeconds, 3.0f);
}

bool ATerStrafeDrone::BeginStrafe(AActor* Target, const FVector* FixedTargetLocation)
{
	if (State != ETerStrafeDroneState::Holding || !IsValid(Target)) return false;

	// 단독 공격은 예고가 끝날 때 조준한다. 교차 공격은 공유받은 목표 지점을 유지한다.
	StrafeTarget = Target;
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
	bAimedBurstHit = false;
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
	static const FName FocusName(TEXT("Focus"));
	// 넓은 원뿔은 끝으로 갈수록 옅고, 집속할수록 끝까지 선명해진다.
	if (AimConeMID) AimConeMID->SetScalarParameterValue(FocusName, Alpha);
	const FVector Origin = CachedDroneMesh->GetSocketTransform(TerStrafeDronePrivate::BodyBone).TransformPosition(AimLensOffset);
	// 조준이 고정된 뒤에는 탄이 나갈 방향으로 끝까지 뻗는다. 캐릭터가 피하면 그 너머 바닥에 닿는다.
	FVector End = State == ETerStrafeDroneState::AimBurst
		? Origin + LockedFireDirection * TerStrafeDronePrivate::ShotRange : AimedTargetPoint;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDroneAim), false, this);
	Params.AddIgnoredActor(GetOwner());
	FHitResult Hit;
	bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Origin, End, ECC_Visibility, Params);
	if (bHit) End = Hit.ImpactPoint;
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
	PathTravel += PathSpeed * DeltaSeconds;
	FVector Location = GetPathPoint(PathTravel);
	Location.Z = GetPathHeight(PathTravel);
	if (DeltaSeconds > 0.0f) Velocity = (Location - Old) / DeltaSeconds;
	SetActorLocation(Location);

	// 고정 총구라 기체 전체가 바닥의 조준점을 내려다본다. 조준점은 경로를 따라 AimLead만큼 앞서며
	// 대상 StrafeWalkBefore 앞에서 시작해 대상을 쓸고 지나간다. 사격을 시작하면 앞선 거리를 고정한다.
	// 사격은 총열 예열(빨간 LED부터 SpinUpTime)과 앞으로 고꾸라지는 예비 동작이 모두 끝난 뒤 시작한다.
	const bool bShouldFire = StateTime >= SpinUpTime && !bWindUp;
	if (!bAimLocked)
	{
		AimLead = FMath::Max<double>(StrafeMinAimLead, PathTargetDistance - PathTravel - StrafeWalkBefore);
		bAimLocked = bShouldFire;
	}
	FVector AimPoint = GetPathPoint(PathTravel + AimLead);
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
		const FVector A = GetPathPoint(PathTravel - 60.0), B = GetPathPoint(PathTravel), C = GetPathPoint(PathTravel + 60.0);
		const FVector2D H1 = FVector2D(B - A).GetSafeNormal(), H2 = FVector2D(C - B).GetSafeNormal();
		const double TurnRate = FMath::Atan2(TerStrafeDronePrivate::Cross2D(H1, H2), FVector2D::DotProduct(H1, H2)) * PathSpeed / 120.0;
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
	SetActorLocation(Location + Velocity * DeltaSeconds);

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
	if (World->LineTraceSingleByChannel(GroundHit, Start, End, ECC_Visibility, GroundParams)) End = GroundHit.ImpactPoint;

	// 플레이어 판정: 적 공격 프로필은 Player 오브젝트만 겹친다.
	TArray<FHitResult> PlayerHits;
	if (!bAimedBurst || !bAimedBurstHit)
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
		HitParams.AttackDirection = Dir;
		HitParams.bCanBeGuarded = true;
		HitParams.FixedDamage = BulletDamage;
		HitParams.PoiseDamage = BulletPoiseDamage;
		HitParams.ReactionStage = TerCombatGameplayTags::Reaction_Light;
		// 가드·무적을 포함해 최초 접촉 한 번만 판정하고 나머지 탄은 연출만 재생한다.
		if (bAimedBurst) bAimedBurstHit = true;
		FTerCombatHitDispatcher::Dispatch(HitParams);
		break;
	}

	if (CachedMuzzleFlash) CachedMuzzleFlash->PlayFlash();
	if (BulletImpactFX && GroundHit.bBlockingHit)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, BulletImpactFX, GroundHit.ImpactPoint,
			GroundHit.ImpactNormal.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
	}
}

bool ATerStrafeDrone::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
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
	return true;
}

void ATerStrafeDrone::ForceCrash()
{
	if (IsAlive()) StartCrash(FVector::ZeroVector);
	else if (State == ETerStrafeDroneState::Inactive) Deactivate();
}

void ATerStrafeDrone::StartCrash(const FVector& Push, const double MinHorizontalSpeed)
{
	SetState(ETerStrafeDroneState::Crashing);
	bFiring = false;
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
	OnDowned.Broadcast(this);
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
		if (!bCrashGrounded)
		{
			bCrashGrounded = true;
			if (CrashExplosionFX)
			{
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, CrashExplosionFX, Ground.ImpactPoint,
					FVector(Velocity.X, Velocity.Y, 0.0).Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
			}
			OnDroneCrashed(Ground.ImpactPoint);

			// 물리 에셋이 있으면 그 자리에서 날개·총기까지 분해되며 흩어진다.
			if (CachedDroneMesh && CachedDroneMesh->GetPhysicsAsset())
			{
				BreakApart(Ground.ImpactPoint);
				return;
			}
		}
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
