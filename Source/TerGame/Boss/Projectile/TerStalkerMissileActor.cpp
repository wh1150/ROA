#include "Boss/Projectile/TerStalkerMissileActor.h"

#include "Boss/Projectile/TerMissileImpactIndicator.h"
#include "Boss/TerBossGameplayTags.h"
#include "Engine/World.h"

AStalkerMissileActor::AStalkerMissileActor()
{
	// 소리 에셋은 크런치와 같고, 스토커 카탈로그의 태그로 찾는다.
	LaunchSoundTag = BossGameplayTags::Sound_Stalker_Missile_Launcher;
	WarningSoundTag = BossGameplayTags::Sound_Stalker_Missile_Warning;
	ExplodeSoundTag = BossGameplayTags::Sound_Stalker_Missile_Explode;
}

bool AStalkerMissileActor::Arm(const FVector& InTargetLocation, const FVector& InGroundNormal, float ExpectedLeadTime)
{
	if (bArmed || bIsFlying || bHasImpacted || InTargetLocation.ContainsNaN()) { return false; }
	ArmedTarget = InTargetLocation;
	ArmedNormal = InGroundNormal.GetSafeNormal(SMALL_NUMBER, FVector::UpVector);
	ExpectedLead = FMath::Max(0.0f, ExpectedLeadTime);
	ArmElapsed = 0.0f;
	bArmed = true;
	// 발사 전에는 숨기고 충돌을 끈다(발사 소켓 근처에서 대기).
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	if (ImpactIndicatorClass && FMath::IsFinite(ExplosionRadius) && ExplosionRadius > 0.0f)
	{
		FActorSpawnParameters Spawn;
		Spawn.Owner = GetOwner();
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		IndicatorActor = GetWorld()->SpawnActor<ATerMissileImpactIndicator>(ImpactIndicatorClass,
			ArmedTarget + ArmedNormal * ImpactIndicatorHeight, FRotator::ZeroRotator, Spawn);
		if (IndicatorActor)
		{
			IndicatorActor->WarningSoundTag = WarningSoundTag;
			IndicatorActor->Initialize(ExplosionRadius, ArmedNormal, ExpectedLead + FlightDuration);
		}
	}
	SetActorTickEnabled(true);
	return true;
}

bool AStalkerMissileActor::Fire(const FTransform& LaunchTransform)
{
	if (!IsArmed()) { return false; }
	SetActorLocationAndRotation(LaunchTransform.GetLocation(), LaunchTransform.Rotator());
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	LeadAtFire = ArmElapsed;
	FlightElapsed = 0.0f;
	// 경고는 이미 띄웠으므로 Launch가 새로 만들지 않게 잠시 비워 둔다.
	ATerMissileImpactIndicator* Indicator = IndicatorActor;
	const TSubclassOf<ATerMissileImpactIndicator> IndicatorClass = ImpactIndicatorClass;
	IndicatorActor = nullptr;
	ImpactIndicatorClass = nullptr;
	const bool bLaunched = Launch(ArmedTarget, ArmedNormal);
	ImpactIndicatorClass = IndicatorClass;
	IndicatorActor = Indicator;
	UpdateIndicatorProgress();
	return bLaunched;
}

void AStalkerMissileActor::Tick(float DeltaSeconds)
{
	if (bArmed && !bIsFlying && !bHasImpacted) { ArmElapsed += DeltaSeconds; }
	if (bIsFlying) { FlightElapsed += DeltaSeconds; }
	Super::Tick(DeltaSeconds);
	// 부모는 비행 진행도만으로 경고를 갱신하므로, 대기 시간까지 합친 진행도로 덮어쓴다.
	if (!bHasImpacted) { UpdateIndicatorProgress(); }
}

void AStalkerMissileActor::UpdateIndicatorProgress()
{
	if (!IsValid(IndicatorActor)) { return; }
	const float Lead = bIsFlying ? LeadAtFire : FMath::Max(ExpectedLead, ArmElapsed);
	const float Total = Lead + FlightDuration;
	const float Elapsed = bIsFlying ? LeadAtFire + FlightElapsed : ArmElapsed;
	IndicatorActor->SetFlightProgress(Total > 0.0f ? FMath::Clamp(Elapsed / Total, 0.0f, 1.0f) : 1.0f);
}
