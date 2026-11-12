#include "Common/TerDroneGroup.h"

#include "Character/TerStrafeDrone.h"
#include "Common/TerDroneStandaloneComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"

ATerDroneGroup::ATerDroneGroup()
{
	PrimaryActorTick.bCanEverTick = true;
	// 대상을 놓쳤는지만 본다. 매 프레임 볼 필요가 없다.
	PrimaryActorTick.TickInterval = 0.2f;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	PatrolArea = CreateDefaultSubobject<USphereComponent>(TEXT("PatrolArea"));
	PatrolArea->SetupAttachment(SceneRoot);
	PatrolArea->InitSphereRadius(PatrolRadius);
	PatrolArea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PatrolArea->SetGenerateOverlapEvents(false);
	PatrolArea->SetCanEverAffectNavigation(false);
	PatrolArea->SetHiddenInGame(true);
	PatrolArea->ShapeColor = FColor(255, 140, 0);
}

void ATerDroneGroup::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	PatrolArea->SetSphereRadius(PatrolRadius);
}

void ATerDroneGroup::BeginPlay()
{
	Super::BeginPlay();
	SpawnDrones();
}

void ATerDroneGroup::SpawnDrones()
{
	UWorld* World = GetWorld();
	if (!DroneClass || !World) return;
	const FVector Center = GetPatrolCenter();
	for (int32 Index = 0; Index < DroneCount; ++Index)
	{
		// 구역 안쪽에 흩어 놓아 처음부터 서로 겹치지 않게 한다.
		const FVector2D Offset = FMath::RandPointInCircle(PatrolRadius * 0.6f);
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ATerStrafeDrone* Drone = World->SpawnActor<ATerStrafeDrone>(DroneClass, Center + FVector(Offset.X, Offset.Y, 0.0),
			FRotator(0.0, FMath::FRandRange(0.0f, 360.0f), 0.0), Params);
		if (Drone) AddMember(Drone);
	}
}

void ATerDroneGroup::AddMember(ATerStrafeDrone* Drone)
{
	Members.Add(Drone);
	if (UTerDroneStandaloneComponent* Brain = Drone->FindComponentByClass<UTerDroneStandaloneComponent>()) Brain->JoinGroup(this);
}

void ATerDroneGroup::GetActiveMembers(TArray<ATerStrafeDrone*, TInlineAllocator<12>>& Out) const
{
	for (const TWeakObjectPtr<ATerStrafeDrone>& Member : Members)
	{
		if (ATerStrafeDrone* Drone = Member.Get(); Drone && Drone->IsAlive()) Out.Add(Drone);
	}
}

void ATerDroneGroup::ReportSighting(AActor* Seen)
{
	if (!Seen) return;
	LastSeenTime = GetWorld()->GetTimeSeconds();
	if (Target.IsValid()) return;
	// 한 대라도 봤다: 그룹 전체가 그 대상에게 모여든다.
	Target = Seen;
	Attackers.Reset();
	for (const TWeakObjectPtr<ATerStrafeDrone>& Member : Members)
	{
		if (ATerStrafeDrone* Drone = Member.Get())
		{
			if (UTerDroneStandaloneComponent* Brain = Drone->FindComponentByClass<UTerDroneStandaloneComponent>()) Brain->Alert(Seen);
		}
	}
}

void ATerDroneGroup::Disengage()
{
	Target.Reset();
	Attackers.Reset();
	for (const TWeakObjectPtr<ATerStrafeDrone>& Member : Members)
	{
		if (ATerStrafeDrone* Drone = Member.Get())
		{
			if (UTerDroneStandaloneComponent* Brain = Drone->FindComponentByClass<UTerDroneStandaloneComponent>()) Brain->StandDown();
		}
	}
}

void ATerDroneGroup::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Target.IsValid() || !Attackers.IsEmpty())
	{
		if (!Target.IsValid() || GetWorld()->GetTimeSeconds() - LastSeenTime >= LoseSightTime) Disengage();
	}
}

bool ATerDroneGroup::TryAcquireAttack(const ATerStrafeDrone* Drone)
{
	// 쓰러졌거나(탑승·추락) 공격을 마친 드론의 몫은 돌려받는다.
	Attackers.RemoveAll([](const TWeakObjectPtr<const ATerStrafeDrone>& Attacker)
	{
		const ATerStrafeDrone* Member = Attacker.Get();
		return !Member || !Member->IsAlive() || Member->IsAvailableForStrafe();
	});
	const float Now = GetWorld()->GetTimeSeconds();
	if (!Drone || Attackers.Num() >= MaxSimultaneousAttacks || Now - LastAttackTime < MinAttackGap) return false;
	Attackers.Add(Drone);
	LastAttackTime = Now;
	return true;
}

void ATerDroneGroup::ReleaseAttack(const ATerStrafeDrone* Drone)
{
	Attackers.RemoveAll([Drone](const TWeakObjectPtr<const ATerStrafeDrone>& Attacker) { return Attacker.Get() == Drone; });
}

FVector ATerDroneGroup::GetSlotDirection(const ATerStrafeDrone* Drone) const
{
	const AActor* TargetActor = Target.Get();
	if (!TargetActor || !Drone) return FVector::ForwardVector;
	// 그룹 구역 쪽을 기준으로 대상 둘레에 부채꼴로 나눠 선다(죽은 드론은 빼고 다시 나눈다).
	FVector Base = (GetPatrolCenter() - TargetActor->GetActorLocation()).GetSafeNormal2D();
	if (Base.IsNearlyZero()) Base = -TargetActor->GetActorForwardVector().GetSafeNormal2D();
	TArray<ATerStrafeDrone*, TInlineAllocator<12>> Active;
	GetActiveMembers(Active);
	const int32 Rank = Active.IndexOfByKey(Drone);
	if (Rank == INDEX_NONE) return Base;
	const float Angle = (Rank - (Active.Num() - 1) * 0.5f) * SlotSpacing;
	return Base.RotateAngleAxis(Angle, FVector::UpVector);
}
