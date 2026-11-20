#include "TerCooperativeBitActor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/HitResult.h"
#include "Math/RotationMatrix.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFloat.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "VFX/Hit/TerHitVFXComponent.h"

const FName ATerCooperativeBitActor::BladeAmountParameter(TEXT("BladeAmount"));

namespace TerCooperativeBitTrail
{
	const FName BaseSamples(TEXT("User.BladeBaseSamples"));
	const FName TipSamples(TEXT("User.BladeTipSamples"));
	const FName SampleAges(TEXT("User.BladeSampleAges"));
	const FName SideSamples(TEXT("User.BladeSideSamples"));
	const FName BaseSocket(TEXT("Blade_Base"));
	const FName TipSocket(TEXT("Blade_Tip"));

	bool HasArrayParameter(const UNiagaraComponent* Effect, UClass* Type, const FName Name)
	{
		const FNiagaraVariableBase Parameter(FNiagaraTypeDefinition(Type), Name);
		return Effect->GetOverrideParameters().FindParameterOffset(Parameter) != nullptr;
	}

	void FinishTrail(UNiagaraComponent* Effect)
	{
		if (Effect->PoolingMethod == ENCPoolMethod::ManualRelease)
		{
			Effect->ReleaseToPool();
		}
		else
		{
			Effect->Deactivate();
		}
	}
}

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
	AttackHitVFX = CreateDefaultSubobject<UTerHitVFXComponent>(TEXT("AttackHitVFX"));
	SetActorEnableCollision(false);
	SurfaceImpactObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECC_WorldStatic));
	SurfaceImpactObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECC_WorldDynamic));
}

void ATerCooperativeBitActor::BeginPlay()
{
	Super::BeginPlay();
	BaseMeshScale = Mesh->GetRelativeScale3D();
}

void ATerCooperativeBitActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseActiveTrail();
	BeginTrailFrame();
	Super::EndPlay(EndPlayReason);
}

void ATerCooperativeBitActor::InitializeBit(int32 InBitIndex)
{
	BitIndex = InBitIndex;
	if (BitMeshes.IsValidIndex(BitIndex) && BitMeshes[BitIndex])
	{
		Mesh->SetStaticMesh(BitMeshes[BitIndex]);
	}
	OnBitInitialized(BitIndex);
	const int32 BladeSlot = Mesh->GetMaterialIndex(TEXT("Blade_B"));
	if (BladeSlot != INDEX_NONE)
	{
		BladeMaterial = Mesh->CreateDynamicMaterialInstance(BladeSlot);
	}
	if (BladeMaterial)
	{
		BladeMaterial->SetScalarParameterValue(BladeAmountParameter, CurrentBladeAmount);
	}
}

void ATerCooperativeBitActor::SetBladeVisible(const bool bVisible)
{
	bBladeVisible = bVisible;
}

void ATerCooperativeBitActor::UpdateBladeVisibility(const float DeltaSeconds)
{
	const float Target = bBladeVisible ? 1.0f : 0.0f;
	if (!BladeMaterial || CurrentBladeAmount == Target || DeltaSeconds <= 0.0f)
	{
		return;
	}
	CurrentBladeAmount = BladeTransitionDuration > 0.0f
		? FMath::FInterpConstantTo(CurrentBladeAmount, Target, DeltaSeconds, 1.0f / BladeTransitionDuration)
		: Target;
	BladeMaterial->SetScalarParameterValue(BladeAmountParameter, CurrentBladeAmount);
}

void ATerCooperativeBitActor::ApplyBitTransform(const FTransform& Transform)
{
	SetActorLocationAndRotation(Transform.GetLocation(), Transform.GetRotation());
	CurrentBitScale = Transform.GetScale3D();
	Mesh->SetRelativeScale3D(BaseMeshScale * Transform.GetScale3D());
}

void ATerCooperativeBitActor::SetTrailActive(bool bActive)
{
	if (bTrailActive == bActive)
	{
		return;
	}
	bTrailActive = bActive;
	FlushTrailSamples();
	ReleaseActiveTrail();
	bHasTrailSample = false;
	bTrailAcceptsSamples = false;
	bTrailAcceptsSides = false;
	if (bActive && Trail->GetAsset())
	{
		// A fresh copy per trail window, so the previous tail can keep fading while a new one starts.
		ActiveTrail = UNiagaraFunctionLibrary::SpawnSystemAttached(Trail->GetAsset(), Trail->GetAttachParent(),
			Trail->GetAttachSocketName(), Trail->GetRelativeLocation(), Trail->GetRelativeRotation(), Trail->GetRelativeScale3D(),
			EAttachLocation::KeepRelativeOffset, true, ENCPoolMethod::ManualRelease, false, false);
		if (ActiveTrail)
		{
			using namespace TerCooperativeBitTrail;
			bTrailAcceptsSamples = Mesh->DoesSocketExist(BaseSocket) && Mesh->DoesSocketExist(TipSocket) &&
				HasArrayParameter(ActiveTrail, UNiagaraDataInterfaceArrayPosition::StaticClass(), BaseSamples) &&
				HasArrayParameter(ActiveTrail, UNiagaraDataInterfaceArrayPosition::StaticClass(), TipSamples) &&
				HasArrayParameter(ActiveTrail, UNiagaraDataInterfaceArrayFloat::StaticClass(), SampleAges);
			bTrailAcceptsSides = bTrailAcceptsSamples &&
				HasArrayParameter(ActiveTrail, UNiagaraDataInterfaceArrayFloat3::StaticClass(), SideSamples);
			if (bTrailAcceptsSamples)
			{
				ActiveTrail->SetForceSolo(true);
				ActiveTrail->SetTickBehavior(ENiagaraTickBehavior::UsePrereqs);
				ActiveTrail->AddTickPrerequisiteActor(GetOwner());
				// Pooled components may still contain the previous window's arrays.
				FlushTrailSamples(true);
			}
			ActiveTrail->Activate(true);
		}
	}
	OnTrailChanged(bActive);
}

void ATerCooperativeBitActor::ReleaseActiveTrail()
{
	if (UNiagaraComponent* Released = ActiveTrail.Get())
	{
		ActiveTrail = nullptr;
		// Keep the final batch alive until Niagara has consumed it after the cooperative actor's tick.
		Released->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		if (bTrailAcceptsSamples)
		{
			TrailsToFinish.Add(Released);
		}
		else
		{
			TerCooperativeBitTrail::FinishTrail(Released);
		}
	}
}

void ATerCooperativeBitActor::BeginTrailFrame()
{
	for (const TWeakObjectPtr<UNiagaraComponent>& TrailToFinish : TrailsToFinish)
	{
		if (UNiagaraComponent* Effect = TrailToFinish.Get())
		{
			Effect->RemoveTickPrerequisiteActor(GetOwner());
			TerCooperativeBitTrail::FinishTrail(Effect);
		}
	}
	TrailsToFinish.Reset();
	TrailBaseSamples.Reset();
	TrailTipSamples.Reset();
	TrailSideSamples.Reset();
	TrailSampleAges.Reset();
	FlushTrailSamples(true);
}

void ATerCooperativeBitActor::AddTrailSample(const FTransform& BitTransform, const float Age)
{
	if (!ActiveTrail || !bTrailAcceptsSamples)
	{
		return;
	}
	const FTransform MeshWorld = GetMeshWorldTransform(BitTransform);
	const FVector Base = MeshWorld.TransformPosition(Mesh->GetSocketTransform(TerCooperativeBitTrail::BaseSocket, RTS_Component).GetLocation());
	const FVector Tip = MeshWorld.TransformPosition(Mesh->GetSocketTransform(TerCooperativeBitTrail::TipSocket, RTS_Component).GetLocation());
	if (bHasTrailSample && Base.Equals(LastTrailBase, 0.1f) && Tip.Equals(LastTrailTip, 0.1f))
	{
		return;
	}
	TrailBaseSamples.Add(Base);
	TrailTipSamples.Add(Tip);
	TrailSampleAges.Add(FMath::Max(0.0f, Age));
	TrailSideSamples.Add((Tip - Base).GetSafeNormal());
	LastTrailBase = Base;
	LastTrailTip = Tip;
	bHasTrailSample = true;
}

void ATerCooperativeBitActor::FlushTrailSamples(const bool bClear)
{
	if (ActiveTrail && bTrailAcceptsSamples && (bClear || !TrailBaseSamples.IsEmpty()))
	{
		using namespace TerCooperativeBitTrail;
		UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayPosition(ActiveTrail, BaseSamples, TrailBaseSamples);
		UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayPosition(ActiveTrail, TipSamples, TrailTipSamples);
		UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayFloat(ActiveTrail, SampleAges, TrailSampleAges);
		if (bTrailAcceptsSides)
		{
			UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector(ActiveTrail, SideSamples, TrailSideSamples);
		}
	}
	TrailBaseSamples.Reset();
	TrailTipSamples.Reset();
	TrailSideSamples.Reset();
	TrailSampleAges.Reset();
}

void ATerCooperativeBitActor::SampleDisplayedTrail()
{
	FTransform Transform = GetActorTransform();
	Transform.SetScale3D(CurrentBitScale);
	AddTrailSample(Transform, 0.0f);
	FlushTrailSamples();
}

FTransform ATerCooperativeBitActor::GetMeshWorldTransform(const FTransform& BitTransform) const
{
	FTransform MeshRelative = Mesh->GetRelativeTransform();
	MeshRelative.SetScale3D(BaseMeshScale * BitTransform.GetScale3D());
	FTransform Placement = BitTransform;
	Placement.SetScale3D(FVector::OneVector);
	return MeshRelative * Placement;
}

bool ATerCooperativeBitActor::CanCheckSurfaceImpact() const
{
	return SurfaceImpactVFX.System && !SurfaceImpactObjectTypes.IsEmpty() &&
		Mesh->DoesSocketExist(TerCooperativeBitTrail::TipSocket);
}

FVector ATerCooperativeBitActor::GetBladeTipPosition(const FTransform& BitTransform) const
{
	return GetMeshWorldTransform(BitTransform).TransformPosition(
		Mesh->GetSocketTransform(TerCooperativeBitTrail::TipSocket, RTS_Component).GetLocation());
}

void ATerCooperativeBitActor::PlaySurfaceImpact(const FHitResult& Hit)
{
	AActor* Player = GetOwner() ? GetOwner()->GetOwner() : nullptr;
	if (Player)
	{
		const FTransform Impact(FRotationMatrix::MakeFromZ(Hit.ImpactNormal).ToQuat(), Hit.ImpactPoint);
		UTerHitVFXComponent::PlayEffect(SurfaceImpactVFX, Player, Hit, Impact);
	}
}
