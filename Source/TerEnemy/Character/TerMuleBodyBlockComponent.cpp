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
	SetComponentTickEnabled(bBlock);
}

void UTerMuleBodyBlockComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	PushOut(Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0)));
}

bool UTerMuleBodyBlockComponent::PushOut(ACharacter* Character)
{
	USkeletalMeshComponent* Mesh = GetBodyMesh();
	UCapsuleComponent* Capsule = Character ? Character->GetCapsuleComponent() : nullptr;
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	// 처형 중(캡슐 충돌 꺼짐)이거나 무엇인가에 붙어 있으면 건드리지 않는다.
	if (!bBlocking || !Mesh || !Capsule || !Movement || Capsule->GetCollisionEnabled() == ECollisionEnabled::NoCollision
		|| Mesh->GetCollisionResponseToChannel(TerObjectType::Player) != ECR_Block
		|| Character->GetAttachParentActor() || Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision) return false;
	const FVector Location = Capsule->GetComponentLocation();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	if (!Mesh->Bounds.GetBox().ExpandBy(FVector(Radius, Radius, HalfHeight)).IsInside(Location)) return false;

	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, HalfHeight);
	const FQuat Rotation = Capsule->GetComponentQuat();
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
	const bool bWasIgnoring = Capsule->GetMoveIgnoreActors().Contains(GetOwner());
	Capsule->IgnoreActorWhenMoving(GetOwner(), true);
	FHitResult Hit;
	Movement->MoveUpdatedComponent(Push, Rotation, true, &Hit);
	if (!bWasIgnoring) Capsule->IgnoreActorWhenMoving(GetOwner(), false);
	return true;
}
