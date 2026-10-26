#include "TerCooperativeBitActor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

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

void ATerCooperativeBitActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseActiveTrail();
	Super::EndPlay(EndPlayReason);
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
	ReleaseActiveTrail();
	if (bActive && Trail->GetAsset())
	{
		// A fresh copy per trail window, so the previous tail can keep fading while a new one starts.
		ActiveTrail = UNiagaraFunctionLibrary::SpawnSystemAttached(Trail->GetAsset(), Trail->GetAttachParent(),
			Trail->GetAttachSocketName(), Trail->GetRelativeLocation(), Trail->GetRelativeRotation(), Trail->GetRelativeScale3D(),
			EAttachLocation::KeepRelativeOffset, false, ENCPoolMethod::AutoRelease, true, false);
	}
	OnTrailChanged(bActive);
}

void ATerCooperativeBitActor::ReleaseActiveTrail()
{
	if (UNiagaraComponent* Released = ActiveTrail.Get())
	{
		ActiveTrail = nullptr;
		// Left in the world, it stops emitting and goes back to the pool once its tail has faded.
		Released->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		Released->Deactivate();
	}
}
