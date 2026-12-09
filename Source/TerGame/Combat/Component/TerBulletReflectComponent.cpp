#include "Combat/Component/TerBulletReflectComponent.h"

#include "AbilitySystemComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Character/TerCharacter.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/Damage/TerReflectableShot.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Physics/TerPhysics.h"
#include "Player/Component/TerLockOnComponent.h"
#include "Skill/TerSkillTags.h"
#include "TimerManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerBulletReflectComponent)

UTerBulletReflectComponent::UTerBulletReflectComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UTerBulletReflectComponent::TryReflect(const FTerReflectableShot& Shot, const FHitResult& GuardHit)
{
	ATerCharacter* Defender = Cast<ATerCharacter>(GetOwner());
	UWorld* World = GetWorld();
	UAbilitySystemComponent* AbilitySystem = Defender ? Defender->GetAbilitySystemComponent() : nullptr;
	if (!World || !Defender || !Defender->HasAuthority() || !AbilitySystem
		|| !AbilitySystem->HasMatchingGameplayTag(TerSkillTags::Guard_BulletReflect))
	{
		return false;
	}
	const double Now = World->GetTimeSeconds();
	if (ReflectInternalCooldown > 0.0f && Now - LastReflectTime < ReflectInternalCooldown)
	{
		return false;
	}
	LastReflectTime = Now;

	// 들어온 탄 트레일이 끝나는 지점에서 꺾여 나가야 끊김 없이 보인다.
	const FVector Pivot = GuardHit.ImpactPoint;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ReflectedShot), false, Defender);
	Query.bReturnPhysicalMaterial = true;
	TArray<AActor*> DefenderAttached;
	Defender->GetAttachedActors(DefenderAttached, true, true);
	Query.AddIgnoredActors(DefenderAttached);

	FVector Direction = (ResolveAimPoint(Pivot, Query) - Pivot).GetSafeNormal();
	if (Direction.IsNearlyZero()) Direction = Defender->GetActorForwardVector();

	FHitResult Impact;
	const FVector TraceEnd = Pivot + Direction * ReflectRange;
	const bool bHit = World->LineTraceSingleByChannel(Impact, Pivot, TraceEnd, TerTraceChannel::Combat, Query);
	const FVector End = bHit ? FVector(Impact.ImpactPoint) : TraceEnd;
	// 들어온 탄과 같은 속도로 날아간다.
	const float Duration = FMath::Clamp(static_cast<float>(FVector::Distance(Pivot, End)) / FMath::Max(1.0f, Shot.BulletSpeed), 0.05f, 1.0f);

	const UTerPlayerCombatComponent* PlayerCombat = Defender->GetPlayerCombatComponent();
	const TWeakObjectPtr<UNiagaraSystem> WeakTrail(PlayerCombat ? PlayerCombat->GetBulletDeflectionTrailEffect() : nullptr);
	const TWeakObjectPtr<UNiagaraSystem> WeakImpact(PlayerCombat ? PlayerCombat->GetBulletReflectImpactEffect() : nullptr);
	const TWeakObjectPtr<UAbilitySystemComponent> WeakSource(AbilitySystem);
	const TWeakObjectPtr<AActor> WeakDefender(Defender);
	const float AttackPowerMultiplier = ReflectAttackPowerMultiplier;
	const float PoiseDamage = Shot.PoiseDamage;

	FTimerHandle ArrivalTimer;
	World->GetTimerManager().SetTimer(ArrivalTimer, FTimerDelegate::CreateWeakLambda(World,
		[World, WeakTrail, WeakImpact, WeakSource, WeakDefender, Pivot, End, Direction, Duration, Impact, bHit, AttackPowerMultiplier, PoiseDamage]()
	{
		if (UNiagaraSystem* System = WeakTrail.Get())
		{
			if (UNiagaraComponent* Trail = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System, Pivot,
				Direction.Rotation(), FVector::OneVector, true, false, ENCPoolMethod::AutoRelease))
			{
				static const FName StartParameter(TEXT("User.ShotStart"));
				static const FName EndParameter(TEXT("User.ShotEnd"));
				static const FName TimeParameter(TEXT("User.TravelTime"));
				static const FName ScaleParameter(TEXT("User.BulletScaleFactor"));
				Trail->SetVariablePosition(StartParameter, Pivot);
				Trail->SetVariablePosition(EndParameter, End);
				Trail->SetVariableFloat(TimeParameter, Duration);
				Trail->SetVariableFloat(ScaleParameter, 1.0f);
				Trail->Activate(true);
			}
		}
		if (!bHit) return;
		FTimerHandle ImpactTimer;
		World->GetTimerManager().SetTimer(ImpactTimer, FTimerDelegate::CreateWeakLambda(World,
			[World, WeakImpact, WeakSource, WeakDefender, Direction, Impact, AttackPowerMultiplier, PoiseDamage]()
		{
			AActor* Target = Impact.GetActor();
			if (Cast<APawn>(Target))
			{
				// 날아가는 동안 대상이 사라졌으면 맞히지 않는다. 사망·무적 대상은 Dispatch가 거른다.
				UAbilitySystemComponent* Source = WeakSource.Get();
				if (!Source || !IsValid(Target) || Target == WeakDefender.Get()) return;
				static const FName ReflectedShotHitId(TEXT("ReflectedShot"));
				FTerCombatHitDispatchParams Params;
				Params.SourceAbilitySystem = Source;
				Params.Target = Target;
				Params.HitResult = Impact;
				Params.HitId = ReflectedShotHitId;
				Params.AttackSource = TerCombatGameplayTags::AttackSource_Player;
				Params.AttackDirection = Direction;
				Params.AttackPowerMultiplier = AttackPowerMultiplier;
				Params.PoiseDamage = PoiseDamage;
				Params.ReactionStage = TerCombatGameplayTags::Reaction_Medium;
				FTerCombatHitDispatcher::Dispatch(Params);
				return;
			}
			if (UNiagaraSystem* System = WeakImpact.Get(); System && Impact.GetComponent())
			{
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System, Impact.ImpactPoint,
					Impact.ImpactNormal.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
			}
		}), Duration, false);
	}), FMath::Max(0.0f, Shot.ArrivalDelay), false);
	return true;
}

FVector UTerBulletReflectComponent::ResolveAimPoint(const FVector& Pivot, const FCollisionQueryParams& Query) const
{
	const ATerCharacter* Defender = Cast<ATerCharacter>(GetOwner());
	FVector AimPoint;
	if (const UTerLockOnComponent* LockOn = Defender->GetLockOnComponent(); LockOn && LockOn->GetLockOnTargetLocation(AimPoint))
	{
		return AimPoint;
	}
	const APlayerController* PlayerController = Cast<APlayerController>(Defender->GetController());
	if (PlayerController && PlayerController->PlayerCameraManager)
	{
		const FVector CameraLocation = PlayerController->PlayerCameraManager->GetCameraLocation();
		const FVector CameraEnd = CameraLocation + PlayerController->PlayerCameraManager->GetCameraRotation().Vector() * ReflectRange;
		FHitResult CameraHit;
		return GetWorld()->LineTraceSingleByChannel(CameraHit, CameraLocation, CameraEnd, TerTraceChannel::Combat, Query)
			? FVector(CameraHit.ImpactPoint) : CameraEnd;
	}
	return Pivot + Defender->GetActorForwardVector() * ReflectRange;
}
