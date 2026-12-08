#include "Common/TerDroneSquadComponent.h"

#include "Character/TerStrafeDrone.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

UTerDroneSquadComponent::UTerDroneSquadComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	static ConstructorHelpers::FObjectFinder<USoundBase> LaunchWave(TEXT("/Game/Ter/Enemy/DroneCarrier/Audio/SW_DC_LaunchDrone"));
	LaunchSound = LaunchWave.Object;
}

void UTerDroneSquadComponent::StartSquad(AActor* NewTarget)
{
	if (bActive || !DroneClass) return;
	Target = NewTarget;
	PendingStrafeDrone.Reset();
	AimedAttacker.Reset();
	bActive = true;
	RemainingDrones = TotalDrones;
	BodyComponent = FindOwnerComponent(BodyComponentName);
	if (const UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(BodyComponent.Get()))
	{
		BodyHalfHeight = Body->CalcBounds(FTransform(FQuat::Identity, FVector::ZeroVector, Body->GetComponentScale())).BoxExtent.Z;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	NextLaunchTime = Now;
	FormationForward = GetFacingDirection();
	AttackPhase = ETerDroneSquadAttackPhase::WaitingForStrafe;
	NextAttackTime = Now + FMath::Max(InitialAttackDelay, 0.0f);
	SetComponentTickEnabled(true);
}

void UTerDroneSquadComponent::StopSquad()
{
	bActive = false;
	bRecalling = false;
	Target.Reset();
	PendingStrafeDrone.Reset();
	AimedAttacker.Reset();
	SetComponentTickEnabled(false);
	for (ATerStrafeDrone* Drone : Drones)
	{
		if (IsValid(Drone) && Drone->IsAlive()) Drone->PowerDown();
	}
}

void UTerDroneSquadComponent::RecallSquad()
{
	bActive = false;
	bRecalling = true;
	Target.Reset();
	PendingStrafeDrone.Reset();
	AimedAttacker.Reset();
	for (int32& Slot : DroneSlots) Slot = INDEX_NONE;
	UpdateRecall();
}

void UTerDroneSquadComponent::UpdateRecall()
{
	const FVector Center = GetBodyCenter();
	const FVector Entry = Center + FVector::UpVector * (BodyHalfHeight + AvoidMargin + 100.0f);
	bool bHasReturningDrone = false;
	for (ATerStrafeDrone* Drone : Drones)
	{
		if (!IsValid(Drone) || !Drone->IsAlive()) continue;
		Drone->SetAvoidSphere(Center, BodyHalfHeight + AvoidMargin, GetOwner()->GetActorForwardVector());
		Drone->ReturnToCarrier(Entry, Center);
		bHasReturningDrone |= Drone->GetState() == ETerStrafeDroneState::Returning;
	}
	bRecalling = bHasReturningDrone;
	SetComponentTickEnabled(bActive || bRecalling);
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
	Super::EndPlay(EndPlayReason);
}

void UTerDroneSquadComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bRecalling)
	{
		UpdateRecall();
		return;
	}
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

	UpdateAttackPattern();
	UpdateFormation(DeltaTime);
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
	Drone->AddTickPrerequisiteComponent(this);
	Drones.Add(Drone);
	DroneSlots.Add(INDEX_NONE);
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
	const USceneComponent* Body = BodyComponent.Get();
	if (const UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Body)) return Primitive->Bounds.Origin;
	return Body ? Body->GetComponentLocation() : GetOwner()->GetActorLocation();
}

bool UTerDroneSquadComponent::HasClearCarrierLine(const ATerStrafeDrone* Drone, const FVector& TargetPoint) const
{
	if (!Drone) return false;
	// 모체는 Visibility를 막지 않으므로 본체 구와 사선을 직접 비교한다. 회피 여유 반경은 사선 검사에 쓰지 않는다.
	return BodyHalfHeight <= 0.0f || FMath::PointDistToSegmentSquared(GetBodyCenter(), Drone->GetAttackOrigin(), TargetPoint)
		> FMath::Square(BodyHalfHeight + 10.0f);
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

	// 본체 안에서 하늘을 보며 사출된다. 자기 슬롯 쪽으로 벌어지며 대상 쪽으로 조금 기운다.
	const FVector Forward = GetFacingDirection();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	const FVector SideDir = (Right * (Side == 0 ? 1.0 : -1.0) + Forward * 0.35).GetSafeNormal();

	if (RemainingDrones > 0) --RemainingDrones;
	NextLaunchTime = GetWorld()->GetTimeSeconds() + LaunchInterval;
	Drone->SetFocusTarget(Target.Get());
	Drone->Launch(GetBodyCenter(), SideDir);
	UGameplayStatics::PlaySoundAtLocation(this, LaunchSound, GetBodyCenter());
	CompactFormationSlots();
	OnDroneLaunched.Broadcast(Drone);
}

void UTerDroneSquadComponent::CompactFormationSlots()
{
	for (int32 Side = 0; Side < 2; ++Side)
	{
		TArray<int32, TInlineAllocator<8>> Members;
		for (int32 Index = 0; Index < Drones.Num(); ++Index)
		{
			if (IsValid(Drones[Index]) && Drones[Index]->IsAlive() && DroneSlots[Index] != INDEX_NONE && DroneSlots[Index] % 2 == Side) Members.Add(Index);
		}
		Members.Sort([this](const int32 A, const int32 B)
		{
			const auto IsReturning = [](const ATerStrafeDrone* Drone)
			{
				return Drone->GetState() == ETerStrafeDroneState::Strafing || Drone->GetState() == ETerStrafeDroneState::Recovering;
			};
			const bool ReturningA = IsReturning(Drones[A]), ReturningB = IsReturning(Drones[B]);
			if (ReturningA != ReturningB) return !ReturningA;
			return DroneSlots[A] < DroneSlots[B];
		});
		for (int32 Rank = 0; Rank < Members.Num(); ++Rank) DroneSlots[Members[Rank]] = Side + Rank * 2;
	}
}

FVector UTerDroneSquadComponent::GetFormationPoint(const int32 Slot, const FVector& TargetLocation) const
{
	const int32 Side = Slot % 2, Rank = Slot / 2;
	const double Yaw = FMath::DegreesToRadians(FMath::Clamp(FormationInnerAngle + Rank * FormationSlotAngle, 0.0f, 75.0f)) * (Side == 0 ? 1.0 : -1.0);
	const double Elevation = FMath::DegreesToRadians((Rank + Side) % 2 == 0 ? FormationUpperElevation : FormationLowerElevation);
	const FVector Away = -FormationForward;
	const FVector Right = FVector::CrossProduct(FVector::UpVector, FormationForward);
	const FVector Direction = (Away * FMath::Cos(Yaw) + Right * FMath::Sin(Yaw)) * FMath::Cos(Elevation) + FVector::UpVector * FMath::Sin(Elevation);
	return TargetLocation + Direction * FormationRadius;
}

void UTerDroneSquadComponent::UpdateFormation(const float DeltaTime)
{
	const AActor* TargetActor = Target.Get();
	if (!TargetActor) return;
	const FVector Forward = GetFacingDirection();
	FormationForward = FMath::RInterpConstantTo(FormationForward.Rotation(), Forward.Rotation(), DeltaTime, 45.0f).Vector().GetSafeNormal2D();
	const FVector Center = GetBodyCenter();
	const FVector TargetLocation = TargetActor->GetActorLocation();
	const FVector TargetVelocity = TargetActor->GetVelocity();
	for (int32 Index = 0; Index < Drones.Num(); ++Index)
	{
		ATerStrafeDrone* Drone = Drones[Index];
		if (!IsValid(Drone) || !Drone->IsAlive() || DroneSlots[Index] == INDEX_NONE) continue;
		// The carrier is an obstacle, not the formation anchor. Every goal follows the player directly.
		Drone->SetAvoidSphere(Center, BodyHalfHeight + AvoidMargin, Forward);
		Drone->SetHoldPoint(GetFormationPoint(DroneSlots[Index], TargetLocation), TargetVelocity);
	}
}

void UTerDroneSquadComponent::UpdateAttackPattern()
{
	if (!Target.IsValid()) return;
	const float Now = GetWorld()->GetTimeSeconds();
	if (AttackPhase == ETerDroneSquadAttackPhase::Strafing)
	{
		if (ATerStrafeDrone* Pending = PendingStrafeDrone.Get(); Pending && Now >= PendingStrafeTime)
		{
			const int32 Index = Drones.Find(Pending);
			PendingStrafeDrone.Reset();
			if (Index != INDEX_NONE) StartStrafe(Index, Target.Get(), &PendingStrafeTargetLocation);
		}
		if (PendingStrafeDrone.IsValid()) return;
		for (const ATerStrafeDrone* Drone : Drones)
		{
			if (IsValid(Drone) && Drone->GetState() == ETerStrafeDroneState::Strafing) return;
		}
		// Recovery is flight back to the formation; the firing wave has already ended.
		AttackPhase = ETerDroneSquadAttackPhase::WaitingForAimedAttack;
		NextAttackTime = Now + FMath::Max(StrafeToAimedDelay, 0.0f);
		return;
	}
	if (AttackPhase == ETerDroneSquadAttackPhase::AimedAttack)
	{
		if (AimedAttacker.IsValid() && AimedAttacker->IsAimedAttacking()) return;
		AimedAttacker.Reset();
		AttackPhase = ETerDroneSquadAttackPhase::WaitingForStrafe;
		NextAttackTime = Now + FMath::Max(AimedToStrafeDelay, 0.0f);
		return;
	}
	if (Now < NextAttackTime) return;
	if (AttackPhase == ETerDroneSquadAttackPhase::WaitingForStrafe) UpdateAttackToken();
	else UpdateAimedAttack();
}

void UTerDroneSquadComponent::UpdateAttackToken()
{
	AActor* TargetActor = Target.Get();
	if (!TargetActor) return;
	const int32 RightCount = CountSide(0, nullptr), LeftCount = CountSide(1, nullptr);
	const int32 AttackSide = RightCount == LeftCount ? INDEX_NONE : (RightCount > LeftCount ? 0 : 1);
	const int32 First = FindStrafeCandidate(AttackSide);
	if (First == INDEX_NONE) return;

	// Select both candidates before moving the first drone to the opposite side's tail.
	const int32 Second = FMath::FRand() < SecondStraferChance ? FindStrafeCandidate(1 - DroneSlots[First] % 2) : INDEX_NONE;
	const FVector SharedTargetLocation = TargetActor->GetActorLocation();
	if (!StartStrafe(First, TargetActor, Second != INDEX_NONE ? &SharedTargetLocation : nullptr)) return;
	AttackPhase = ETerDroneSquadAttackPhase::Strafing;
	if (Second != INDEX_NONE)
	{
		PendingStrafeDrone = Drones[Second];
		PendingStrafeTargetLocation = SharedTargetLocation;
		PendingStrafeTime = GetWorld()->GetTimeSeconds() + 0.3f;
	}
}

int32 UTerDroneSquadComponent::FindStrafeCandidate(const int32 Side) const
{
	const AActor* TargetActor = Target.Get();
	if (!TargetActor) return INDEX_NONE;
	int32 Candidate = INDEX_NONE, Count = 0;
	bool bHasFarCandidate = false;
	for (int32 Index = 0; Index < Drones.Num(); ++Index)
	{
		const ATerStrafeDrone* Drone = Drones[Index];
		if (!IsValid(Drone) || !Drone->IsAvailableForStrafe() || DroneSlots[Index] == INDEX_NONE) continue;
		if (!HasClearCarrierLine(Drone, TargetActor->GetActorLocation())) continue;
		if (Side != INDEX_NONE && DroneSlots[Index] % 2 != Side) continue;
		const bool bFarEnough = FVector::DistSquared2D(Drone->GetActorLocation(), TargetActor->GetActorLocation()) >= FMath::Square(MinStrafeStartDistance);
		if (bHasFarCandidate && !bFarEnough) continue;
		if (bFarEnough && !bHasFarCandidate)
		{
			bHasFarCandidate = true;
			Count = 0;
		}
		// Reservoir sampling is uniform without allocating a candidate array.
		if (FMath::RandHelper(++Count) == 0) Candidate = Index;
	}
	return Candidate;
}

bool UTerDroneSquadComponent::StartStrafe(const int32 Index, AActor* TargetActor, const FVector* FixedTargetLocation)
{
	if (!Drones.IsValidIndex(Index) || DroneSlots[Index] == INDEX_NONE) return false;
	ATerStrafeDrone* Drone = Drones[Index];
	if (!IsValid(Drone) || !IsValid(TargetActor)
		|| !HasClearCarrierLine(Drone, TargetActor->GetActorLocation())
		|| (FixedTargetLocation && !HasClearCarrierLine(Drone, *FixedTargetLocation))
		|| !Drone->BeginStrafe(TargetActor, FixedTargetLocation)) return false;
	const int32 OtherSide = 1 - DroneSlots[Index] % 2;
	DroneSlots[Index] = FindFreeSlot(OtherSide, Drone);
	CompactFormationSlots();
	return true;
}

void UTerDroneSquadComponent::UpdateAimedAttack()
{
	AActor* TargetActor = Target.Get();
	if (!TargetActor) return;
	ATerStrafeDrone* Candidate = nullptr;
	int32 Count = 0;
	for (ATerStrafeDrone* Drone : Drones)
	{
		if (IsValid(Drone) && Drone->IsAvailableForStrafe() && HasClearCarrierLine(Drone, TargetActor->GetActorLocation())
			&& FMath::RandHelper(++Count) == 0) Candidate = Drone;
	}
	if (Candidate && Candidate->BeginAimedAttack(TargetActor))
	{
		AimedAttacker = Candidate;
		AttackPhase = ETerDroneSquadAttackPhase::AimedAttack;
	}
}

void UTerDroneSquadComponent::HandleStrafeFinished(ATerStrafeDrone* Drone)
{
	CompactFormationSlots();
}

void UTerDroneSquadComponent::HandleDroneDowned(ATerStrafeDrone* Drone)
{
	if (PendingStrafeDrone.Get() == Drone) PendingStrafeDrone.Reset();
	const int32 Index = Drones.Find(Drone);
	if (Index != INDEX_NONE) DroneSlots[Index] = INDEX_NONE;
	CompactFormationSlots();
	NextLaunchTime = FMath::Max(NextLaunchTime, GetWorld()->GetTimeSeconds() + RespawnDelay);
}
