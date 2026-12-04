#include "TerRifleWalkerCharacter.h"
#include "Engine/World.h"
#include "Physics/TerPhysics.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Character/TerCharacter.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Player/TerPlayerActionStateMessage.h"
#include "Player/TerPlayerTags.h"
#include "TimerManager.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"

const FName ATerRifleWalkerCharacter::MuzzleSocket(TEXT("Muzzle"));

ATerRifleWalkerCharacter::ATerRifleWalkerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void ATerRifleWalkerCharacter::BeginPlay()
{
	Super::BeginPlay();

	// 스태틱 메시 총을 먼저 찾고, 없으면 스켈레탈 메시 총(미니건)을 쓴다.
	static const FName RifleTag(TEXT("Rifle"));
	TInlineComponentArray<UStaticMeshComponent*> StaticMeshes(this);
	for (UStaticMeshComponent* Component : StaticMeshes)
	{
		if (!Component->ComponentHasTag(RifleTag)) continue;

		RifleMesh = Component;
		break;
	}
	if (!IsValid(RifleMesh))
	{
		TInlineComponentArray<USkeletalMeshComponent*> SkeletalMeshes(this);
		for (USkeletalMeshComponent* Component : SkeletalMeshes)
		{
			if (!Component->ComponentHasTag(RifleTag)) continue;

			RifleMesh = Component;
			break;
		}
	}

	static const FName WarningEyeSocket(TEXT("EyeWarning"));
	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (IsValid(WarningEyeLightSystem) && IsValid(BodyMesh) && BodyMesh->DoesSocketExist(WarningEyeSocket))
	{
		WarningEyeLightComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(WarningEyeLightSystem, BodyMesh, WarningEyeSocket, FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::SnapToTarget, false, false, ENCPoolMethod::None, false);
	}
}

bool ATerRifleWalkerCharacter::GetMuzzleRay(FVector& OutStart, FVector& OutDirection) const
{
	OutStart = FVector::ZeroVector;
	OutDirection = FVector::ZeroVector;
	if (!IsValid(RifleMesh) || !RifleMesh->DoesSocketExist(MuzzleSocket)) return false;

	// Muzzle의 +X는 실제 총열의 전방 축이다.
	const FTransform MuzzleTransform = RifleMesh->GetSocketTransform(MuzzleSocket, RTS_World);
	OutStart = MuzzleTransform.GetLocation();
	OutDirection = MuzzleTransform.GetUnitAxis(EAxis::X);
	return true;
}

void ATerRifleWalkerCharacter::PlayMuzzleFlash(const FVector& ShotStart, const FVector& ShotDirection)
{
	if (MuzzleFlashSystems.IsEmpty()) return;

	NextMuzzleFlashIndex %= MuzzleFlashSystems.Num();
	UNiagaraSystem* System = MuzzleFlashSystems[NextMuzzleFlashIndex].Get();
	NextMuzzleFlashIndex = (NextMuzzleFlashIndex + 1) % MuzzleFlashSystems.Num();
	if (!IsValid(System)) return;

	UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, System, ShotStart, ShotDirection.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
}

void ATerRifleWalkerCharacter::PlayWarningEyeLightVFX()
{
	if (IsValid(WarningEyeLightComponent))
	{
		WarningEyeLightComponent->Activate(true);
	}
}

void ATerRifleWalkerCharacter::StopWarningEyeLightVFX()
{
	if (IsValid(WarningEyeLightComponent))
	{
		WarningEyeLightComponent->DeactivateImmediate();
	}
}

void ATerRifleWalkerCharacter::BeginFireWarning(ATerCharacter* Player)
{
	EndFireWarning();

	if (!IsValid(Player) || !IsValid(WarningEyeLightComponent)) return;

	WarningTarget = Player;
	WarningEyeLightComponent->Activate(true);

	if (HasAuthority() && UGameplayMessageSubsystem::HasInstance(this))
	{
		WarningDashListener = UGameplayMessageSubsystem::Get(this).RegisterListener(TerPlayerTags::Message_Player_ActionStateChanged, this, &ThisClass::HandleWarningDash);
	}
}

bool ATerRifleWalkerCharacter::EndFireWarning(const ATerCharacter* ShotTarget)
{
	const bool bDodged = bWarningDodged && IsValid(ShotTarget) && WarningTarget.Get() == ShotTarget;

	WarningDashListener.Unregister();
	WarningTarget.Reset();
	bWarningDodged = false;

	if (IsValid(WarningEyeLightComponent))
	{
		WarningEyeLightComponent->DeactivateImmediate();
	}

	return bDodged;
}

bool ATerRifleWalkerCharacter::TraceCombatLine(const FVector& Start, const FVector& End, FHitResult& OutHit, const AActor* IgnoredActor) const
{
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RifleWalkerShot), false, this);
	if (IgnoredActor) QueryParams.AddIgnoredActor(IgnoredActor);

	while (GetWorld()->LineTraceSingleByChannel(OutHit, Start, End, TerTraceChannel::Combat, QueryParams))
	{
		const ATerWalkerCharacter* Walker = Cast<ATerWalkerCharacter>(OutHit.GetActor());
		if (!Walker) return true;

		QueryParams.AddIgnoredActor(Walker);
	}

	return false;
}

// 탄 경로(Start→End)에 걸친 부서지는 액터를 부순다. 탄 판정(CombatTrace)은 Breakable 을 통과하므로 따로 찾는다.
void ATerRifleWalkerCharacter::BreakBreakablesAlongShot(const FVector& Start, const FVector& End) const
{
	UWorld* World = GetWorld();
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
	if (!World || !AbilitySystem || !HasAuthority()) return;

	TArray<FHitResult> Hits;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RifleWalkerShotBreakable), false, this);
	World->LineTraceMultiByObjectType(Hits, Start, End, FCollisionObjectQueryParams(TerObjectType::Breakable), QueryParams);

	static const FName ShotBreakHitId(TEXT("RifleShotBreakable"));
	const FVector Direction = (End - Start).GetSafeNormal();
	for (const FHitResult& Hit : Hits)
	{
		FTerCombatHitDispatchParams Params;
		Params.SourceAbilitySystem = AbilitySystem;
		Params.Target = Hit.GetActor();
		Params.HitResult = Hit;
		Params.HitId = ShotBreakHitId;
		Params.AttackDirection = Direction;
		// 부서지는 액터는 피해량을 쓰지 않지만 Dispatch 가 피해 0 을 거르므로 1 을 넣는다.
		Params.FixedDamage = 1.f;
		FTerCombatHitDispatcher::Dispatch(Params);
	}
}

void ATerRifleWalkerCharacter::PlayShotVFX(const FVector& ShotStart, const FVector& TraceEnd, const FVector& ShotDirection, const FHitResult& ShotVFXHit)
{
	PlayMuzzleFlash(ShotStart, ShotDirection);

	UWorld* World = GetWorld();
	if (!World) return;

	// 탄피 배출 VFX 재생
	static const FName EjectionSocket(TEXT("Ejection"));
	if (IsValid(ShellEjectionVFX) && IsValid(RifleMesh) && RifleMesh->DoesSocketExist(EjectionSocket))
	{
		const FTransform EjectionTransform = RifleMesh->GetSocketTransform(EjectionSocket, RTS_World);
		if (UNiagaraComponent* Shells = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, ShellEjectionVFX, EjectionTransform.GetLocation(), EjectionTransform.Rotator(), FVector::OneVector, true, false, ENCPoolMethod::AutoRelease))
		{
			static const FName ShellScaleParameter(TEXT("User.Bullet Scale"));
			static const FName ShellCountParameter(TEXT("User.Bullet Spawn Multiplier"));
			Shells->SetVariableFloat(ShellScaleParameter, 2.f);
			Shells->SetVariableInt(ShellCountParameter, 1);
			Shells->Activate(true);
		}
	}

	// 총알 트레일 VFX 재생
	const FVector ShotEnd = ShotVFXHit.bBlockingHit ? ShotVFXHit.ImpactPoint : TraceEnd;
	const FVector ShotPath = ShotEnd - ShotStart;
	const float ShotDistance = static_cast<float>(ShotPath.Size());
	constexpr float TrailStartOffset = 50.f;
	const FVector TrailStart = ShotStart + ShotPath.GetSafeNormal() * TrailStartOffset;
	
	// 근거리에서도 위치 이벤트가 트레일을 그릴 시간을 확보한다.
	const float TravelTime = FMath::Clamp(ShotDistance / BulletSpeed, 0.08f, 0.5f);

	UNiagaraComponent* Trail = nullptr;
	if (IsValid(BulletVFX) && !ShotPath.IsNearlyZero())
	{
		// 미니건은 초당 12발이라 탄마다 컴포넌트를 만들고 지우지 않게 풀에서 꺼내 쓴다(User 파라미터는 아래에서 매번 다시 넣는다).
		Trail = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, BulletVFX, TrailStart, ShotPath.Rotation(), FVector::OneVector, true, false, ENCPoolMethod::AutoRelease);
		if (IsValid(Trail))
		{
			static const FName ShotStartParameter(TEXT("User.ShotStart"));
			static const FName ShotEndParameter(TEXT("User.ShotEnd"));
			static const FName TravelTimeParameter(TEXT("User.TravelTime"));
			static const FName TrailScaleParameter(TEXT("User.BulletScaleFactor"));
			Trail->SetVariablePosition(ShotStartParameter, TrailStart);
			Trail->SetVariablePosition(ShotEndParameter, ShotEnd);
			Trail->SetVariableFloat(TravelTimeParameter, TravelTime);
			Trail->SetVariableFloat(TrailScaleParameter, 1.f);
			Trail->Activate(true);
		}
	}

	// WorldStatic, WorldDynamic, Obstacle 오브젝트 타입에 콘크리트 착탄 VFX 적용
	const UPrimitiveComponent* HitComponent = ShotVFXHit.GetComponent();
	UNiagaraSystem* ImpactSystem = nullptr;
	if (ShotVFXHit.bBlockingHit && IsValid(HitComponent))
	{
	    const ECollisionChannel ObjectType = HitComponent->GetCollisionObjectType();
	    if (ObjectType == ECC_WorldStatic || ObjectType == ECC_WorldDynamic || ObjectType == TerObjectType::Obstacle)
	    {
	        ImpactSystem = ObstacleImpactVFX.Get();
	    }
	}

	const TWeakObjectPtr<UNiagaraSystem> WeakImpactSystem(ImpactSystem);
	const FVector ImpactPoint = ShotVFXHit.ImpactPoint;
	const FRotator ImpactRotation = ShotVFXHit.ImpactNormal.Rotation();

	const auto FinishShotVFX = [World, WeakImpactSystem, ImpactPoint, ImpactRotation]()
	{
	    if (UNiagaraSystem* System = WeakImpactSystem.Get())
	    {
	        UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System, ImpactPoint, ImpactRotation, FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
	    }
	};

	if (IsValid(Trail))
	{
	    FTimerHandle TrailTimerHandle;
	    World->GetTimerManager().SetTimer(TrailTimerHandle, FTimerDelegate::CreateWeakLambda(World, FinishShotVFX), TravelTime, false);
	}
	else if (IsValid(ImpactSystem))
	{
	    FinishShotVFX();
	}
}

void ATerRifleWalkerCharacter::HandleWarningDash(FGameplayTag Channel, const FTerPlayerActionStateMessage& Message)
{
	ATerCharacter* Player = WarningTarget.Get();
	if (bWarningDodged || !IsValid(Player) || TargetPlayer != Player
		|| Message.Character.Get() != Player || Message.State != TerPlayerTags::State_Action_Dash)
	{
		return;
	}

	if (bPlayerDead || CombatComponent->IsDead() || CombatComponent->IsReacting()) return;

	if (UTerPlayerCombatComponent* PlayerCombat = Player->GetPlayerCombatComponent())
	{
		FVector MuzzleStart;
		FVector AttackDirection;
		if (!GetMuzzleRay(MuzzleStart, AttackDirection))
		{
			AttackDirection = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal();
		}

		bWarningDodged = PlayerCombat->TryConfirmWarningJustDodge(this, AttackDirection);
	}
}

void ATerRifleWalkerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EndFireWarning();
	Super::EndPlay(EndPlayReason);
}

// 인식 중에는 화면 밖에서도 총구 소켓이 실제 조준 포즈를 따라야 한다(조준 보정·미니건 바닥 전조·탄 시작점).
void ATerRifleWalkerCharacter::SetCombatAnimUpdate(const bool bInCombat)
{
	Super::SetCombatAnimUpdate(bInCombat);
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		MeshComp->VisibilityBasedAnimTickOption = bInCombat
			? EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones
			: DefaultAnimTickOption;
	}
}
