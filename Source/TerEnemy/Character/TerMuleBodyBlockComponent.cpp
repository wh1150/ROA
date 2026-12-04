#include "Character/TerMuleBodyBlockComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Physics/TerPhysics.h"
#include "PhysicsEngine/BodyInstance.h"

UTerMuleBodyBlockComponent::UTerMuleBodyBlockComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// 그 프레임의 애니메이션과 키네마틱 바디 갱신이 끝난 뒤에 겹침을 본다.
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	InitBoxExtent(FVector(155.0, 105.0, 130.0));
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCollisionObjectType(ECC_Vehicle);
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetCollisionResponseToChannel(TerObjectType::Player, ECR_Block);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	CanCharacterStepUpOn = ECB_No;
	SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable, 0.0f));
}

USkeletalMeshComponent* UTerMuleBodyBlockComponent::GetBodyMesh() const
{
	const ACharacter* Owner = Cast<ACharacter>(GetOwner());
	return Owner ? Owner->GetMesh() : nullptr;
}

void UTerMuleBodyBlockComponent::BeginPlay()
{
	Super::BeginPlay();
	if (USkeletalMeshComponent* Mesh = GetBodyMesh()) PrimaryComponentTick.AddPrerequisite(Mesh, Mesh->PrimaryComponentTick);
	SetBlocking(true);
}

void UTerMuleBodyBlockComponent::SetBlocking(const bool bBlock)
{
	USkeletalMeshComponent* Mesh = GetBodyMesh();
	if (!Mesh) return;
	bBlocking = bBlock;
	if (bBlock)
	{
		UpdateUnderbodyTransform();
		// 다른 오브젝트 쿼리에 걸리지 않는 Vehicle 타입으로, 플레이어 채널만 막는다(공격·카메라·시야·지뢰·적과 무관).
		Mesh->SetCollisionObjectType(ECC_Vehicle);
		Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Block);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->CanCharacterStepUpOn = ECB_No;
		// 몸 위에 올라서지 못하고 미끄러져 내려온다.
		Mesh->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable, 0.0f));
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	else
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	SetCollisionEnabled(bBlock ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	SetComponentTickEnabled(bBlock);
}

void UTerMuleBodyBlockComponent::UpdateUnderbodyTransform()
{
	const ACharacter* Mule = CastChecked<ACharacter>(GetOwner());
	const USkeletalMeshComponent* Mesh = Mule->GetMesh();
	static const FName FrontBone(TEXT("Body_000")), RearBone(TEXT("Body_003"));
	const FVector Front = Mesh->GetSocketLocation(FrontBone);
	const FVector Rear = Mesh->GetSocketLocation(RearBone);
	FVector Center = (Front + Rear) * 0.5;
	const double HalfHeight = GetScaledBoxExtent().Z;
	// Follow the airborne capsule up. When the chassis crouches, keep the box top inside the metal.
	const double FeetZ = Mule->GetCapsuleComponent()->GetComponentLocation().Z - Mule->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	Center.Z = FMath::Min(FeetZ + HalfHeight, Center.Z - HalfHeight);
	const FVector Axis = (Front - Rear).GetSafeNormal2D();
	SetWorldLocationAndRotation(Center, Axis.IsNearlyZero() ? Mule->GetActorRotation() : Axis.Rotation());
}

FVector UTerMuleBodyBlockComponent::GetUnderbodyExit(const FVector& Position, double Radius, double HalfHeight) const
{
	const FVector P = GetComponentQuat().UnrotateVector(Position - GetComponentLocation());
	const FVector E = GetScaledBoxExtent();
	// Test the rounded ends of Ellie's vertical capsule as the box descends onto her.
	const double Dz = FMath::Max(0.0, FMath::Abs(P.Z) - E.Z - (HalfHeight - Radius));
	if (Dz >= Radius) return FVector::ZeroVector;
	const FVector Closest(FMath::Clamp(P.X, -E.X, E.X), FMath::Clamp(P.Y, -E.Y, E.Y), P.Z);
	FVector Out = P - Closest;
	const double DistanceSq = Out.SizeSquared2D();
	if (DistanceSq + Dz * Dz >= Radius * Radius) return FVector::ZeroVector;
	// Move fully past a side on the first contact, even when the smallest 3D correction points down.
	if (DistanceSq > UE_SMALL_NUMBER)
	{
		const double Distance = FMath::Sqrt(DistanceSq);
		Out *= (Radius + 1.0 - Distance) / Distance;
	}
	else if (E.X - FMath::Abs(P.X) < E.Y - FMath::Abs(P.Y))
	{
		const double Edge = E.X + Radius + 1.0;
		Out = FVector((P.X >= 0.0 ? Edge : -Edge) - P.X, 0, 0);
	}
	else
	{
		const double Edge = E.Y + Radius + 1.0;
		Out = FVector(0, (P.Y >= 0.0 ? Edge : -Edge) - P.Y, 0);
	}
	return GetComponentQuat().RotateVector(Out);
}

void UTerMuleBodyBlockComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateUnderbodyTransform();
	PushOut(Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0)));
}

bool UTerMuleBodyBlockComponent::PushOut(ACharacter* Character)
{
	USkeletalMeshComponent* Mesh = GetBodyMesh();
	UCapsuleComponent* Capsule = Character ? Character->GetCapsuleComponent() : nullptr;
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	// 처형 중(캡슐 충돌 꺼짐)이거나 무엇인가에 붙어 있으면 건드리지 않는다.
	if (!bBlocking || !Mesh || !Capsule || !Movement || !Capsule->IsQueryCollisionEnabled() || Character->GetAttachParentActor()) return false;
	const FVector Location = Capsule->GetComponentLocation();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FVector BodyExit = IsQueryCollisionEnabled() && GetCollisionResponseToChannel(Capsule->GetCollisionObjectType()) == ECR_Block
		&& Capsule->GetCollisionResponseToChannel(GetCollisionObjectType()) == ECR_Block
		? GetUnderbodyExit(Location, Radius, HalfHeight) : FVector::ZeroVector;
	const FQuat Rotation = Capsule->GetComponentQuat();
	auto MovePastMule = [&](const FVector& Delta)
	{
		const bool bWasIgnoring = Capsule->GetMoveIgnoreActors().Contains(GetOwner());
		Capsule->IgnoreActorWhenMoving(GetOwner(), true);
		FHitResult Hit;
		Movement->MoveUpdatedComponent(Delta, Rotation, true, &Hit);
		if (!bWasIgnoring) Capsule->IgnoreActorWhenMoving(GetOwner(), false);
		return Hit;
	};
	if (!BodyExit.IsNearlyZero())
	{
		const FHitResult Hit = MovePastMule(BodyExit);
		if (Hit.IsValidBlockingHit())
		{
			// A wall can close the nearest exit. Try a tangent along it while still sweeping the world.
			FVector Tangent(-Hit.Normal.Y, Hit.Normal.X, 0.0);
			if (Tangent.Normalize())
			{
				const FVector FromCenter = Capsule->GetComponentLocation() - GetComponentLocation();
				if (FVector::DotProduct(Tangent, FromCenter) < 0.0) Tangent = -Tangent;
				const FVector Local = GetComponentQuat().UnrotateVector(FromCenter);
				const FVector Dir = GetComponentQuat().UnrotateVector(Tangent);
				const FVector Extent = GetScaledBoxExtent() + FVector(Radius + 1.0);
				auto ToSide = [](double Pos, double Axis, double Limit)
				{
					return FMath::Abs(Axis) > UE_KINDA_SMALL_NUMBER ? (FMath::Sign(Axis) * Limit - Pos) / Axis : DBL_MAX;
				};
				const double Distance = FMath::Min(ToSide(Local.X, Dir.X, Extent.X), ToSide(Local.Y, Dir.Y, Extent.Y));
				if (Distance > 0.0) MovePastMule(Tangent * Distance);
			}
		}
		return true;
	}
	if (!Mesh->IsQueryCollisionEnabled() || Mesh->GetCollisionResponseToChannel(TerObjectType::Player) != ECR_Block) return false;
	if (!Mesh->Bounds.GetBox().ExpandBy(FVector(Radius, Radius, HalfHeight)).IsInside(Location)) return false;

	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, HalfHeight);
	FVector Push = FVector::ZeroVector;
	bool bOverlapping = false;
	for (const FBodyInstance* Body : Mesh->Bodies)
	{
		FMTDResult MTD;
		if (!Body || !Body->IsValidBodyInstance() || !Body->OverlapTest(Location, Rotation, Shape, &MTD) || MTD.Distance <= 0.0f) continue;
		bOverlapping = true;
		// 겹친 바디마다 수평으로만 빼낸다(위에서 덮쳐도 튀어 오르지 않는다).
		Push += FVector(MTD.Direction.X, MTD.Direction.Y, 0.0) * MTD.Distance;
	}
	if (!bOverlapping) return false;
	if (Push.SizeSquared2D() < 1.0)
	{
		// 위에서 덮치거나 양쪽 다리 사이에 끼었다: MULE 중심에서 바깥으로 민다.
		FVector Away = (Location - GetOwner()->GetActorLocation()).GetSafeNormal2D();
		if (Away.IsNearlyZero()) Away = -Character->GetActorForwardVector().GetSafeNormal2D();
		Push = Away * MaxPushStep;
	}
	Push = Push.GetClampedToMaxSize2D(MaxPushStep);
	Push.Z = 0.0;
	// 이번 이동에서만 MULE을 무시해 겹친 채 시작해도 이동 컴포넌트의 수직 디펜트레이션이 돌지 않게 하고, 벽 같은 다른 것에는 막힌다.
	MovePastMule(Push);
	return true;
}
