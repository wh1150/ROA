#include "Common/TerDroneSquadComponent.h"

#include "Character/TerStrafeDrone.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UTerDroneSquadComponent::UTerDroneSquadComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UTerDroneSquadComponent::StartSquad(AActor* NewTarget)
{
	if (bActive || !DroneClass) return;
	Target = NewTarget;
	PendingStrafeDrone.Reset();
	bActive = true;
	RemainingDrones = TotalDrones;
	if (const UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(FindOwnerComponent(BodyComponentName)))
	{
		BodyHalfHeight = Body->CalcBounds(FTransform(FQuat::Identity, FVector::ZeroVector, Body->GetComponentScale())).BoxExtent.Z;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	NextLaunchTime = Now;
	NextStrafeTime = Now + StrafeCooldownMax;
	NextAimedAttackTime = Now + AimedAttackCooldown;
	SetComponentTickEnabled(true);
}

void UTerDroneSquadComponent::StopSquad()
{
	bActive = false;
	PendingStrafeDrone.Reset();
	SetComponentTickEnabled(false);
	for (ATerStrafeDrone* Drone : Drones)
	{
		if (IsValid(Drone) && Drone->IsAlive()) Drone->PowerDown();
	}
}

void UTerDroneSquadComponent::NotifyOwnerAttacked()
{
	if (!bActive) return;
	const float Now = GetWorld()->GetTimeSeconds();
	LastOwnerHitTime = Now;
	// 이미 길게 잡힌 대기도 압박 배율만큼 당긴다.
	NextStrafeTime = FMath::Min(NextStrafeTime, Now + StrafeCooldownMin * PressuredCooldownScale);
}

void UTerDroneSquadComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	PendingStrafeDrone.Reset();
	for (ATerStrafeDrone* Drone : Drones)
	{
		if (IsValid(Drone)) Drone->Destroy();
	}
	Drones.Reset();
	DroneSlots.Reset();
	DroneSlotTimes.Reset();
	Super::EndPlay(EndPlayReason);
}

void UTerDroneSquadComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bActive) return;

	int32 Alive = 0;
	for (const ATerStrafeDrone* Drone : Drones)
	{
		if (IsValid(Drone) && Drone->IsAlive()) ++Alive;
	}
	if (Alive < MaxActive && RemainingDrones != 0 && GetWorld()->GetTimeSeconds() >= NextLaunchTime)
	{
		LaunchDrone();
	}

	UpdateFormation(DeltaTime);
	UpdateAttackToken();
	UpdateAimedAttack();
}

ATerStrafeDrone* UTerDroneSquadComponent::AcquireDrone()
{
	for (ATerStrafeDrone* Drone : Drones)
	{
		if (IsValid(Drone) && Drone->IsInactive()) return Drone;
	}

	AActor* Owner = GetOwner();
	FActorSpawnParameters Params;
	Params.Owner = Owner;
	Params.Instigator = Cast<APawn>(Owner);
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATerStrafeDrone* Drone = GetWorld()->SpawnActor<ATerStrafeDrone>(DroneClass, Owner->GetActorTransform(), Params);
	if (!Drone) return nullptr;
	Drone->OnStrafeFinished.AddUObject(this, &ThisClass::HandleStrafeFinished);
	Drone->OnDowned.AddUObject(this, &ThisClass::HandleDroneDowned);
	Drones.Add(Drone);
	DroneSlots.Add(INDEX_NONE);
	DroneSlotTimes.Add(0.0f);
	return Drone;
}

USceneComponent* UTerDroneSquadComponent::FindOwnerComponent(const FName Name) const
{
	TInlineComponentArray<USceneComponent*> Components(GetOwner());
	for (USceneComponent* Component : Components)
	{
		if (Component->GetFName() == Name) return Component;
	}
	return nullptr;
}

FVector UTerDroneSquadComponent::GetBodyCenter() const
{
	const USceneComponent* Body = FindOwnerComponent(BodyComponentName);
	return Body ? Body->GetComponentLocation() : GetOwner()->GetActorLocation();
}

FVector UTerDroneSquadComponent::GetFacingDirection() const
{
	const FVector Center = GetBodyCenter();
	const AActor* TargetActor = Target.Get();
	const FVector ToTarget = TargetActor ? (TargetActor->GetActorLocation() - Center).GetSafeNormal2D() : FVector::ZeroVector;
	return ToTarget.IsNearlyZero() ? GetOwner()->GetActorForwardVector().GetSafeNormal2D() : ToTarget;
}

bool UTerDroneSquadComponent::IsSlotTaken(const int32 Slot, const ATerStrafeDrone* Except) const
{
	for (int32 Index = 0; Index < Drones.Num(); ++Index)
	{
		if (Drones[Index] != Except && IsValid(Drones[Index]) && Drones[Index]->IsAlive() && DroneSlots[Index] == Slot) return true;
	}
	return false;
}

int32 UTerDroneSquadComponent::FindFreeSlot(const int32 Side, const ATerStrafeDrone* Except) const
{
	int32 Slot = Side;
	while (IsSlotTaken(Slot, Except)) Slot += 2;
	return Slot;
}

int32 UTerDroneSquadComponent::CountSide(const int32 Side, const ATerStrafeDrone* Except) const
{
	int32 Count = 0;
	for (int32 Index = 0; Index < Drones.Num(); ++Index)
	{
		if (Drones[Index] != Except && IsValid(Drones[Index]) && Drones[Index]->IsAlive()
			&& DroneSlots[Index] != INDEX_NONE && DroneSlots[Index] % 2 == Side) ++Count;
	}
	return Count;
}

void UTerDroneSquadComponent::LaunchDrone()
{
	ATerStrafeDrone* Drone = AcquireDrone();
	if (!Drone) return;

	// 드론이 적은 쪽으로 보내 양옆 1:2(혹은 고른) 비율을 맞춘다.
	const int32 Side = CountSide(1, Drone) < CountSide(0, Drone) ? 1 : 0;
	const int32 Slot = FindFreeSlot(Side, Drone);
	const int32 DroneIndex = Drones.Find(Drone);
	DroneSlots[DroneIndex] = Slot;
	DroneSlotTimes[DroneIndex] = GetWorld()->GetTimeSeconds();

	// 본체 안에서 하늘을 보며 사출된다. 자기 슬롯 쪽으로 벌어지며 대상 쪽으로 조금 기운다.
	const FVector Forward = GetFacingDirection();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	const FVector SideDir = (Right * (Side == 0 ? 1.0 : -1.0) + Forward * 0.35).GetSafeNormal();

	if (RemainingDrones > 0) --RemainingDrones;
	NextLaunchTime = GetWorld()->GetTimeSeconds() + LaunchInterval;
	Drone->SetFocusTarget(Target.Get());
	Drone->Launch(GetBodyCenter(), SideDir);
	OnDroneLaunched.Broadcast(Drone);
}

void UTerDroneSquadComponent::UpdateFormation(const float DeltaTime)
{
	const FVector Center = GetBodyCenter();
	const float AvoidRadius = BodyHalfHeight + AvoidMargin;

	// 슬롯: 대상에서 볼 때 오른쪽·왼쪽을 번갈아, 바깥으로 갈수록 한 칸씩 벌어진다. 높이는 띠 안에서 엇갈린다.
	static constexpr float HeightPattern[] = { 0.55f, 0.25f, 0.85f, 0.4f, 0.7f, 0.15f };
	const FVector Forward = GetFacingDirection();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	const float BandBottom = Center.Z + BodyHalfHeight * (2.0f * BandBottomRatio - 1.0f);
	const float BandTop = Center.Z + BodyHalfHeight * (2.0f * BandTopRatio - 1.0f);
	for (int32 Index = 0; Index < Drones.Num(); ++Index)
	{
		ATerStrafeDrone* Drone = Drones[Index];
		if (!IsValid(Drone) || !Drone->IsAlive() || DroneSlots[Index] == INDEX_NONE) continue;

		// 같은 쪽 안쪽 슬롯이 비면 대기 중인 드론이 안쪽으로 당겨 선다.
		if (Drone->GetState() == ETerStrafeDroneState::Holding)
		{
			const int32 Inner = FindFreeSlot(DroneSlots[Index] % 2, Drone);
			if (Inner < DroneSlots[Index]) DroneSlots[Index] = Inner;
		}
		const int32 Slot = DroneSlots[Index];
		Drone->SetAvoidSphere(Center, AvoidRadius, Forward);
		const double SideSign = Slot % 2 == 0 ? 1.0 : -1.0;
		const double Lateral = BodyHalfHeight + SlotClearance + (Slot / 2) * SlotSpacing;
		const float Height = FMath::Lerp(BandBottom, BandTop, HeightPattern[Slot % UE_ARRAY_COUNT(HeightPattern)]);
		const FVector Point = Center + Right * (SideSign * Lateral) + Forward * SlotForward;
		Drone->SetHoldPoint(FVector(Point.X, Point.Y, Height));
	}
}

void UTerDroneSquadComponent::UpdateAttackToken()
{
	AActor* TargetActor = Target.Get();
	const float Now = GetWorld()->GetTimeSeconds();
	// 후속 출격은 선행 드론의 공격·복귀 상태나 새 공격 쿨다운과 별도로 실행한다.
	if (ATerStrafeDrone* Pending = PendingStrafeDrone.Get())
	{
		if (Now < PendingStrafeTime) return;
		const int32 Index = Drones.Find(Pending);
		PendingStrafeDrone.Reset();
		if (TargetActor && Index != INDEX_NONE)
		{
			StartStrafe(Index, TargetActor, &PendingStrafeTargetLocation);
		}
		return;
	}
	if (!TargetActor || Now < NextStrafeTime) return;

	int32 Alive = 0;
	for (const ATerStrafeDrone* Drone : Drones)
	{
		if (!IsValid(Drone) || !Drone->IsAlive()) continue;
		++Alive;
		// 누군가 공격 중이면 새 공격권은 없다. 끝나면 대기 시간이 다시 잡힌다.
		const ETerStrafeDroneState State = Drone->GetState();
		if (State == ETerStrafeDroneState::Strafing || State == ETerStrafeDroneState::Recovering) return;
	}

	// 드론이 많은 쪽에서, 그쪽에 가장 오래 있던 드론이 덮친다. 양쪽이 같으면 어느 쪽이든 가장 오래 있던 드론.
	const int32 RightCount = CountSide(0, nullptr), LeftCount = CountSide(1, nullptr);
	const int32 AttackSide = RightCount == LeftCount ? INDEX_NONE : (RightCount > LeftCount ? 0 : 1);
	const int32 First = FindStrafeCandidate(AttackSide);
	if (First == INDEX_NONE) return;

	// 양쪽에서 한 대씩, 많은 쪽을 먼저 보낸다. 슬롯이 바뀌기 전에 반대편 후보를 고른다.
	const bool bCrossStrafe = Alive >= 4 && FMath::FRand() < SecondStraferChance;
	const int32 Second = bCrossStrafe ? FindStrafeCandidate(1 - DroneSlots[First] % 2) : INDEX_NONE;
	const FVector SharedTargetLocation = TargetActor->GetActorLocation();
	if (!StartStrafe(First, TargetActor, Second != INDEX_NONE ? &SharedTargetLocation : nullptr)) return;
	if (Second != INDEX_NONE)
	{
		PendingStrafeDrone = Drones[Second];
		PendingStrafeTargetLocation = SharedTargetLocation;
		PendingStrafeTime = Now + 0.3f;
	}
}

int32 UTerDroneSquadComponent::FindStrafeCandidate(const int32 Side) const
{
	const AActor* TargetActor = Target.Get();
	if (!TargetActor) return INDEX_NONE;
	int32 Candidate = INDEX_NONE;
	bool bCandidateFarEnough = false;
	for (int32 Index = 0; Index < Drones.Num(); ++Index)
	{
		const ATerStrafeDrone* Drone = Drones[Index];
		if (!IsValid(Drone) || !Drone->IsAvailableForStrafe() || DroneSlots[Index] == INDEX_NONE) continue;
		if (Side != INDEX_NONE && DroneSlots[Index] % 2 != Side) continue;
		const double Distance = FVector::Dist2D(Drone->GetActorLocation(), TargetActor->GetActorLocation());
		const bool bFarEnough = Distance >= MinStrafeStartDistance;
		// 거리 조건을 만족하는 후보를 우선하고, 같은 조건이면 오래 대기한 드론부터 고른다.
		if (Candidate == INDEX_NONE || (bFarEnough && !bCandidateFarEnough)
			|| (bFarEnough == bCandidateFarEnough && DroneSlotTimes[Index] < DroneSlotTimes[Candidate]))
		{
			Candidate = Index;
			bCandidateFarEnough = bFarEnough;
		}
	}
	return Candidate;
}

bool UTerDroneSquadComponent::StartStrafe(const int32 Index, AActor* TargetActor, const FVector* FixedTargetLocation)
{
	ATerStrafeDrone* Drone = Drones[Index];
	if (!IsValid(Drone) || !Drone->BeginStrafe(TargetActor, FixedTargetLocation)) return false;
	// 공격한 드론은 대상을 지나 반대편 대형으로 건너간다.
	const int32 OtherSide = 1 - DroneSlots[Index] % 2;
	DroneSlots[Index] = FindFreeSlot(OtherSide, Drone);
	DroneSlotTimes[Index] = GetWorld()->GetTimeSeconds();
	return true;
}

void UTerDroneSquadComponent::UpdateAimedAttack()
{
	AActor* TargetActor = Target.Get();
	const float Now = GetWorld()->GetTimeSeconds();
	if (!TargetActor || Now < NextAimedAttackTime) return;

	ATerStrafeDrone* Candidate = nullptr;
	float OldestTime = TNumericLimits<float>::Max();
	for (int32 Index = 0; Index < Drones.Num(); ++Index)
	{
		ATerStrafeDrone* Drone = Drones[Index];
		if (!IsValid(Drone)) continue;
		if (Drone->IsAimedAttacking()) return;
		if (Drone != PendingStrafeDrone.Get() && Drone->IsAvailableForStrafe() && DroneSlotTimes[Index] < OldestTime)
		{
			Candidate = Drone;
			OldestTime = DroneSlotTimes[Index];
		}
	}
	if (Candidate && Candidate->BeginAimedAttack(TargetActor))
	{
		NextAimedAttackTime = Now + AimedAttackCooldown;
	}
}

float UTerDroneSquadComponent::RollCooldown() const
{
	const float Cooldown = FMath::FRandRange(StrafeCooldownMin, StrafeCooldownMax);
	const bool bPressured = GetWorld()->GetTimeSeconds() - LastOwnerHitTime <= PressureWindow;
	return bPressured ? Cooldown * PressuredCooldownScale : Cooldown;
}

void UTerDroneSquadComponent::HandleStrafeFinished(ATerStrafeDrone* Drone)
{
	NextStrafeTime = GetWorld()->GetTimeSeconds() + RollCooldown();
}

void UTerDroneSquadComponent::HandleDroneDowned(ATerStrafeDrone* Drone)
{
	if (PendingStrafeDrone.Get() == Drone) PendingStrafeDrone.Reset();
	const float Now = GetWorld()->GetTimeSeconds();
	NextLaunchTime = FMath::Max(NextLaunchTime, Now + RespawnDelay);
	// 공격 중 격추되면 공격권을 돌려준다.
	NextStrafeTime = FMath::Max(NextStrafeTime, Now + RollCooldown());
}
