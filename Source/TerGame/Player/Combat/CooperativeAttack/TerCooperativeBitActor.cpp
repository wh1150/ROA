#include "TerCooperativeBitActor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "NiagaraComponent.h"

ATerCooperativeBitActor::ATerCooperativeBitActor()
{
	PrimaryActorTick.bCanEverTick = false;
	BitRoot = CreateDefaultSubobject<USceneComponent>(TEXT("BitRoot"));
	BitRoot->SetMobility(EComponentMobility::Movable);
	SetRootComponent(BitRoot);
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(BitRoot);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Trail = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Trail"));
	Trail->SetupAttachment(BitRoot);
	Trail->SetAutoActivate(false);
	SetActorEnableCollision(false);
}

void ATerCooperativeBitActor::BeginPlay()
{
	Super::BeginPlay();
	BaseMeshScale = Mesh->GetRelativeScale3D();
}

void ATerCooperativeBitActor::InitializeBit(int32 InBitIndex)
{
	BitIndex = InBitIndex;
	OnBitInitialized(BitIndex);
}

void ATerCooperativeBitActor::ApplyBitTransform(const FTransform& Transform)
{
	SetActorLocationAndRotation(Transform.GetLocation(), Transform.GetRotation());
	Mesh->SetRelativeScale3D(BaseMeshScale * Transform.GetScale3D());
}

void ATerCooperativeBitActor::SetTrailActive(bool bActive)
{
	if (bTrailActive == bActive)
	{
		return;
	}
	bTrailActive = bActive;
	if (Trail->GetAsset())
	{
		if (bActive)
		{
			Trail->Activate(true);
		}
		else
		{
			Trail->Deactivate();
		}
	}
	OnTrailChanged(bActive);
}
