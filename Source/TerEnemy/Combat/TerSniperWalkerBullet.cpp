#include "TerSniperWalkerBullet.h"
#include "AbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "Character/TerWalkerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Physics/TerPhysics.h"

ATerSniperWalkerBullet::ATerSniperWalkerBullet()
{
	PrimaryActorTick.bCanEverTick = true;
	BulletRoot = CreateDefaultSubobject<USceneComponent>(TEXT("BulletRoot"));
	SetRootComponent(BulletRoot);
	// 초기화되지 않았거나 아무것도 맞히지 못한 총알이 남지 않게 한다.
	InitialLifeSpan = 5.f;
}

void ATerSniperWalkerBullet::InitializeBullet(ATerWalkerCharacter* InShooter, const FVector& InDirection, float InDamage, float InPoiseDamage)
{
	Shooter = InShooter;
	Direction = InDirection.GetSafeNormal();
	if (Direction.IsNearlyZero()) Direction = GetActorForwardVector();
	Damage = InDamage;
	PoiseDamage = InPoiseDamage;
	TravelledDistance = 0.f;
	SetActorRotation(Direction.Rotation());
}

void ATerSniperWalkerBullet::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const FVector Start = GetActorLocation();
	const float StepDistance = Speed * DeltaTime;
	const FVector End = Start + Direction * StepDistance;

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SniperBullet), false, this);
	for (const TWeakObjectPtr<AActor>& Passed : PassedActors)
	{
		if (Passed.IsValid()) QueryParams.AddIgnoredActor(Passed.Get());
	}

	FHitResult Hit;
	const FCollisionShape Shape = FCollisionShape::MakeSphere(CollisionRadius);
	while (GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, TerTraceChannel::Combat, Shape, QueryParams))
	{
		AActor* HitActor = Hit.GetActor();
		// 아군 Walker 는 통과한다.
		if (HitActor && HitActor->IsA<ATerWalkerCharacter>())
		{
			QueryParams.AddIgnoredActor(HitActor);
			continue;
		}

		ATerCharacter* Player = Cast<ATerCharacter>(HitActor);
		if (Player && !HandleTargetHit(*Player, Hit))
		{
			PassedActors.Add(Player);
			QueryParams.AddIgnoredActor(Player);
			continue;
		}

		// 벽이나 플레이어(피격·가드)에 맞으면 사라진다.
		SetActorLocation(Hit.Location);
		Destroy();
		return;
	}

	SetActorLocation(End);
	TravelledDistance += StepDistance;
	if (TravelledDistance >= MaxDistance) Destroy();
}

// 플레이어에게 피해를 전달한다. 대쉬 무적 중이면 회피 판정(저스트 회피 포함)만 받고 총알은 계속 날아가므로 false.
bool ATerSniperWalkerBullet::HandleTargetHit(ATerCharacter& Player, const FHitResult& Hit)
{
	const UAbilitySystemComponent* PlayerASC = Player.GetAbilitySystemComponent();
	const bool bDodging = PlayerASC && PlayerASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_DodgeInvulnerable);

	ATerWalkerCharacter* ShooterCharacter = Shooter.Get();
	if (IsValid(ShooterCharacter))
	{
		// Rifle Walker 총격과 같은 ID 로 가드 시 항상 퍼펙트 가드 처리되게 한다.
		static const FName RifleShotHitId(TEXT("RifleShot"));

		FTerCombatHitDispatchParams Params;
		Params.SourceAbilitySystem = ShooterCharacter->GetAbilitySystemComponent();
		Params.SourceObject = this;
		Params.Target = &Player;
		Params.HitResult = Hit;
		Params.HitId = RifleShotHitId;
		Params.AttackDirection = Direction;
		Params.FixedDamage = Damage;
		Params.PoiseDamage = PoiseDamage;
		Params.bCanBeGuarded = true;
		Params.ReactionStage = TerCombatGameplayTags::Reaction_Light;
		FTerCombatHitDispatcher::Dispatch(Params);
	}

	return !bDodging;
}
