#include "Boss/Projectile/TerStalkerHookActor.h"

#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Physics/TerPhysics.h"

AStalkerHookActor::AStalkerHookActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	HookMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HookMesh"));
	HookMesh->SetupAttachment(Root);
	HookMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ChainLinks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ChainLinks"));
	ChainLinks->SetupAttachment(Root);
	ChainLinks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Instances are written in world space every tick: keep the component itself at the world origin.
	ChainLinks->SetUsingAbsoluteLocation(true);
	ChainLinks->SetUsingAbsoluteRotation(true);
	ChainLinks->SetUsingAbsoluteScale(true);
}

FVector AStalkerHookActor::GetPortLocation() const
{
	const USceneComponent* Anchor = PortAnchor.Get();
	return Anchor ? Anchor->GetSocketTransform(PortSocket).TransformPosition(PortOffset) : GetActorLocation();
}

void AStalkerHookActor::Launch(USceneComponent* Anchor, FName Socket, const FVector& SocketOffset, const FVector& Direction,
	float Speed, float MaxRange)
{
	PortAnchor = Anchor;
	PortSocket = Socket;
	PortOffset = SocketOffset;
	if (Anchor)
	{
		if (AActor* AnchorOwner = Anchor->GetOwner()) { Ignored.Add(AnchorOwner); }
	}
	Velocity = Direction.GetSafeNormal() * Speed;
	RangeLeft = MaxRange;
	SetActorRotation(Velocity.Rotation());
	State = EState::Flying;
	StateTime = 0.0f;
	SetActorTickEnabled(true);
}

void AStalkerHookActor::Latch(USceneComponent* Parent, FName Socket)
{
	State = EState::Latched;
	StateTime = 0.0f;
	if (Parent)
	{
		AttachToComponent(Parent, FAttachmentTransformRules(EAttachmentRule::SnapToTarget, EAttachmentRule::KeepWorld,
			EAttachmentRule::KeepWorld, false), Socket);
	}
}

void AStalkerHookActor::Deflect()
{
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	State = EState::Deflected;
	StateTime = 0.0f;
	// Bounce back toward the port and up: the chain whips.
	const FVector Back = (GetPortLocation() - GetActorLocation()).GetSafeNormal2D();
	Velocity = Back * 900.0f + FVector::UpVector * 900.0f;
}

void AStalkerHookActor::Retract()
{
	if (State == EState::Retracting || State == EState::Snapped) { return; }
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	State = EState::Retracting;
	StateTime = 0.0f;
}

void AStalkerHookActor::Snap()
{
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	State = EState::Snapped;
	StateTime = 0.0f;
	bChainBroken = true;
	ChainLinks->ClearInstances();
	Velocity = FVector(0, 0, 200.0f);
	SetLifeSpan(1.0f);
}

void AStalkerHookActor::SetSpent()
{
	State = EState::Lying;
	StateTime = 0.0f;
	Velocity = FVector::ZeroVector;
	OnSpent.ExecuteIfBound(this);
}

void AStalkerHookActor::TickFlying(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	const FVector Start = GetActorLocation();
	const float Step = FMath::Min(Velocity.Size() * DeltaSeconds, RangeLeft);
	const FVector End = Start + Velocity.GetSafeNormal() * Step;
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(TerObjectType::Player);   // the player capsule is the custom Player object type
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(StalkerHook), false, this);
	for (const TWeakObjectPtr<AActor>& Actor : Ignored)
	{
		if (Actor.IsValid()) { Params.AddIgnoredActor(Actor.Get()); }
	}
	TArray<FHitResult> Hits;
	World->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, Objects, FCollisionShape::MakeSphere(ContactRadius), Params);
	for (const FHitResult& Hit : Hits)
	{
		AActor* Actor = Hit.GetActor();
		// Weapons and other actors attached to a pawn count as that pawn (not as a wall).
		if (Actor && !Cast<APawn>(Actor))
		{
			if (APawn* Holder = Cast<APawn>(Actor->GetAttachParentActor() ? Actor->GetAttachParentActor() : Actor->GetOwner()))
			{
				Actor = Holder;
			}
		}
		if (Cast<APawn>(Actor))
		{
			if (Ignored.Contains(Actor)) { continue; }
			SetActorLocation(Hit.Location);
			if (OnContact.IsBound() && OnContact.Execute(this, Actor, Hit)) { return; }
			Ignored.Add(Actor);
			continue;
		}
		// Triggers and other overlap-only colliders don't stop the hook.
		const UPrimitiveComponent* Component = Hit.GetComponent();
		if (!Component || Component->GetCollisionResponseToChannel(ECC_WorldDynamic) != ECR_Block) { continue; }
		// Ground or wall: the hook bites into it and stops.
		UE_LOG(LogTemp, Log, TEXT("StalkerHook: stopped by %s (%s)"), *GetNameSafe(Actor), *GetNameSafe(Hit.GetComponent()));
		SetActorLocation(Hit.Location);
		SetSpent();
		return;
	}
	SetActorLocation(End);
	RangeLeft -= Step;
	if (RangeLeft <= 1.0f) { SetSpent(); }
}

void AStalkerHookActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	StateTime += DeltaSeconds;
	switch (State)
	{
	case EState::Flying:
		TickFlying(DeltaSeconds);
		break;
	case EState::Latched:
		// Point along the chain (tip into the body).
		SetActorRotation((GetActorLocation() - GetPortLocation()).Rotation());
		break;
	case EState::Deflected:
		Velocity.Z -= 2400.0f * DeltaSeconds;
		SetActorLocation(GetActorLocation() + Velocity * DeltaSeconds);
		if (StateTime >= DeflectTime) { Retract(); }
		break;
	case EState::Lying:
		if (StateTime >= SpentLingerTime) { Retract(); }
		break;
	case EState::Retracting:
	{
		const FVector Port = GetPortLocation();
		const FVector ToPort = Port - GetActorLocation();
		const float Step = RetractSpeed * DeltaSeconds;
		if (ToPort.Size() <= Step + 20.0f || !PortAnchor.IsValid())
		{
			Destroy();
			return;
		}
		SetActorLocationAndRotation(GetActorLocation() + ToPort.GetSafeNormal() * Step, (-ToPort).Rotation());
		break;
	}
	case EState::Snapped:
		Velocity.Z -= 980.0f * DeltaSeconds;
		SetActorLocation(GetActorLocation() + Velocity * DeltaSeconds);
		break;
	default:
		break;
	}
	UpdateChain();
}

void AStalkerHookActor::UpdateChain()
{
	if (bChainBroken) { return; }
	// A straight, taut chain from the port to the hook's back eye; neighbouring links turn 90 deg about the chain.
	// Links are counted from the hook end, so they travel with the hook and new ones appear at the port (paid out).
	const FVector Start = GetPortLocation();
	const FVector End = GetActorLocation() + GetActorForwardVector() * ChainAttachOffset;
	const FVector Line = End - Start;
	const double Length = Line.Size();
	const int32 Count = Length > KINDA_SMALL_NUMBER ? FMath::CeilToInt32(Length / LinkPitch) : 0;
	const FVector Dir = Count > 0 ? Line / Length : FVector::ForwardVector;
	const FQuat Base = Dir.ToOrientationQuat();
	const FQuat Turn(FVector::ForwardVector, UE_HALF_PI);
	LinkTransforms.Reset(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const double Back = FMath::Min((Index + 0.5) * LinkPitch, Length);
		LinkTransforms.Emplace(Index % 2 ? Base * Turn : Base, End - Dir * Back);
	}
	// Grow / shrink at the port end only (no full rebuild while the chain pays out or reels in).
	const int32 Existing = ChainLinks->GetInstanceCount();
	if (Existing < Count)
	{
		ChainLinks->AddInstances(TArray<FTransform>(LinkTransforms.GetData() + Existing, Count - Existing), false, true);
	}
	else if (Existing > Count)
	{
		TArray<int32> Extra;
		for (int32 Index = Existing - 1; Index >= Count; --Index) { Extra.Add(Index); }
		ChainLinks->RemoveInstances(Extra);
	}
	if (Count > 0)
	{
		ChainLinks->BatchUpdateInstancesTransforms(0, LinkTransforms, true, true, true);
	}
}
