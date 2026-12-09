#include "Private/TerMuleNuxDrop.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Currency/TerCurrencyComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Physics/TerPhysics.h"
#include "UObject/ConstructorHelpers.h"

ATerMuleNuxDrop::ATerMuleNuxDrop()
{
	bReplicates = true;
	SetReplicateMovement(true);
	USphereComponent* Shell = CreateDefaultSubobject<USphereComponent>(TEXT("Shell"));
	SetRootComponent(Shell);
	Shell->InitSphereRadius(8.f);
	Shell->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Shell->SetCollisionResponseToAllChannels(ECR_Ignore);
	Shell->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Shell->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Shell->SetGenerateOverlapEvents(false);
	Shell->SetCanEverAffectNavigation(false);

	PickupArea = CreateDefaultSubobject<USphereComponent>(TEXT("PickupArea"));
	PickupArea->SetupAttachment(Shell);
	PickupArea->InitSphereRadius(82.f);
	PickupArea->SetCollisionResponseToAllChannels(ECR_Ignore);
	PickupArea->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Overlap);
	PickupArea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PickupArea->SetCanEverAffectNavigation(false);

	Chip = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("NUX"));
	Chip->SetupAttachment(Shell);
	Chip->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Chip->SetCanEverAffectNavigation(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/Ter/Enemy/MULE/Mesh/SM_MuleExecution_CircuitCore"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glow(TEXT("/Game/Ter/Enemy/DroneCarrier/Material/MI_DC_PowerCore_Glow"));
	Chip->SetStaticMesh(Mesh.Object);
	Chip->SetMaterial(0, Glow.Object);
	Flight = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Flight"));
	Flight->SetUpdatedComponent(Shell);
	Flight->bAutoActivate = false;
	Flight->bInitialVelocityInLocalSpace = false;
	Flight->bShouldBounce = true;
	Flight->Bounciness = 0.16f;
	Flight->Friction = 0.75f;
	Flight->BounceVelocityStopSimulatingThreshold = 100.f;
	Flight->OnProjectileStop.AddDynamic(this, &ThisClass::Land);
}

void ATerMuleNuxDrop::Launch(int32 Value, const FVector& Velocity)
{
	Amount = Value;
	UpdateAppearance();
	Flight->Velocity = Velocity;
}

void ATerMuleNuxDrop::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		CastChecked<UPrimitiveComponent>(RootComponent)->IgnoreActorWhenMoving(GetOwner(), true);
		Flight->Activate();
	}
}

void ATerMuleNuxDrop::Land(const FHitResult& Hit)
{
	if (HasAuthority()) PickupArea->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
}

void ATerMuleNuxDrop::NotifyActorBeginOverlap(AActor* OtherActor)
{
	Super::NotifyActorBeginOverlap(OtherActor);
	const APawn* Pawn = Cast<APawn>(OtherActor);
	if (!HasAuthority() || Amount <= 0 || !Pawn || !Pawn->IsPlayerControlled()) return;
	const APlayerState* State = Pawn->GetPlayerState();
	UTerCurrencyComponent* Wallet = State ? State->FindComponentByClass<UTerCurrencyComponent>() : nullptr;
	if (!Wallet) return;
	const int32 Collected = Amount;
	Amount = 0;

	const FTerNuxGainSource Source
	{
		GetActorLocation(),
		ETerNuxGainPresentation::BurstOnly
	};
	Wallet->GrantNux(Collected, Source);
	Destroy();
}

void ATerMuleNuxDrop::UpdateAppearance()
{
	Chip->SetRelativeScale3D(FVector(Amount >= 100 ? 0.55 : 0.28));
	Chip->SetRelativeLocation(FVector(0, 0, -5));
}

void ATerMuleNuxDrop::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATerMuleNuxDrop, Amount);
}
