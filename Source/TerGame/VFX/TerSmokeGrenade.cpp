#include "VFX/TerSmokeGrenade.h"
#include "VFX/TerFluidInteractionReceiverComponent.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraDataChannelAsset.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace TerSmoke
{
	void Number(UObject* Object, FName Name, double Value)
	{
		if (FNumericProperty* P = FindFProperty<FNumericProperty>(Object->GetClass(), Name))
		{
			void* Address = P->ContainerPtrToValuePtr<void>(Object);
			if (P->IsFloatingPoint()) P->SetFloatingPointPropertyValue(Address, Value);
			else P->SetIntPropertyValue(Address, static_cast<int64>(Value));
		}
	}
	void Bool(UObject* Object, FName Name, bool Value)
	{
		if (FBoolProperty* P = FindFProperty<FBoolProperty>(Object->GetClass(), Name)) P->SetPropertyValue_InContainer(Object, Value);
	}
	void Object(UObject* Target, FName Name, UObject* Value)
	{
		if (FObjectPropertyBase* P = FindFProperty<FObjectPropertyBase>(Target->GetClass(), Name)) P->SetObjectPropertyValue_InContainer(Target, Value);
	}
	void Vector(UObject* Object, FName Name, FVector Value)
	{
		if (FStructProperty* P = FindFProperty<FStructProperty>(Object->GetClass(), Name))
			if (P->Struct == TBaseStructure<FVector>::Get()) *P->ContainerPtrToValuePtr<FVector>(Object) = Value;
	}
	bool Call(UObject* Object, FName Name)
	{
		UFunction* Function = Object->FindFunction(Name);
		if (!Function) return false;
		FStructOnScope Parameters(Function);
		Object->ProcessEvent(Function, Parameters.GetStructMemory());
		return true;
	}
}

ATerSmokeGrenade::ATerSmokeGrenade()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("TerGrenadeCollision"));
	RootComponent = Collision;
	Collision->InitSphereRadius(10);
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Collision->OnComponentHit.AddDynamic(this, &ATerSmokeGrenade::OnGrenadeHit);
	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("TerGrenadeMovement"));
	Movement->SetUpdatedComponent(Collision);
	Movement->ProjectileGravityScale = 1;
	Movement->bRotationFollowsVelocity = true;
	UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TerGrenadeMesh"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetRelativeScale3D(FVector(0.15,0.15,0.25));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
	Mesh->SetStaticMesh(Cylinder.Object);
	FluidReceiver = CreateDefaultSubobject<UTerFluidInteractionReceiverComponent>(TEXT("FluidReceiver"));
	static ConstructorHelpers::FObjectFinder<UNiagaraDataChannelAsset> Channel(TEXT("/Game/FluidNinjaLive/Core/DataChannels/NinjaDataChannel1_Global"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mask(TEXT("/Game/Ter/VFX/FluidInteraction/M_TerFluidSourceMask"));
	FluidReceiver->InputChannel = Channel.Object;
	FluidReceiver->DensityInputMaterial = Mask.Object;
}

void ATerSmokeGrenade::BeginPlay()
{
	Super::BeginPlay();
	if (bStartOnGround) StartAtLocation(GetActorLocation());
	else Launch(InitialVelocity);
}

void ATerSmokeGrenade::Launch(FVector WorldVelocity)
{
	if (bLanded) return;
	Movement->Velocity = WorldVelocity;
	Movement->Activate();
	if (GetOwner()) Collision->IgnoreActorWhenMoving(GetOwner(), true);
	if (GetInstigator()) Collision->IgnoreActorWhenMoving(GetInstigator(), true);
}

void ATerSmokeGrenade::OnGrenadeHit(UPrimitiveComponent*, AActor*, UPrimitiveComponent*, FVector, const FHitResult& Hit)
{
	StartAtLocation(Hit.ImpactPoint);
}

void ATerSmokeGrenade::StartAtLocation(FVector GroundLocation)
{
	if (bLanded) return;
	bLanded = true;
	Movement->StopMovementImmediately();
	Movement->Deactivate();
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorLocation(GroundLocation + FVector(0,0,12));
	SetActorRotation(FRotator::ZeroRotator);
	SmokeCenter = GroundLocation;
	SmokeAge = 0;
	if (!CreateFluid())
	{
		UE_LOG(LogTemp, Error, TEXT("TerSmokeGrenade: missing/incompatible NinjaLive class, preset or source material"));
		Destroy();
	}
}

bool ATerSmokeGrenade::CreateFluid()
{
	if (!NinjaLiveClass || !SmokePreset || !SourceMaterial) return false;
	SourceRenderTarget = UKismetRenderingLibrary::CreateRenderTarget2D(this, 512,512,RTF_RGBA16f);
	SourceMID = UMaterialInstanceDynamic::Create(SourceMaterial, this);
	SmokeArea = SmokeArea.ComponentMax(FVector(2,2,1));
	SourceMID->SetVectorParameterValue(TEXT("AreaSize"), FLinearColor(SmokeArea.X*100, SmokeArea.Y*100,0,0));
	UpdateSource(0,0);
	RuntimePreset = DuplicateObject<UObject>(SmokePreset, this);
	RuntimePreset->ClearFlags(RF_Public | RF_Standalone);
	RuntimePreset->SetFlags(RF_Transient);
	if (!RuntimePreset->GetClass()->FindPropertyByName(TEXT("ExtentsXYZ"))) return false;
	if (FObjectPropertyBase* P=FindFProperty<FObjectPropertyBase>(RuntimePreset->GetClass(),TEXT("VelocityDensityInputTexture")))
		if (UTexture* Texture=Cast<UTexture>(P->GetObjectPropertyValue_InContainer(RuntimePreset)))
			SourceMID->SetTextureParameterValue(TEXT("SourceNoise"),Texture);
	TerSmoke::Vector(RuntimePreset,TEXT("ExtentsXYZ"),SmokeArea);
	TerSmoke::Vector(RuntimePreset,TEXT("InteractionVolumeSize"),SmokeArea);
	TerSmoke::Bool(RuntimePreset,TEXT("SimActivatedByPawnProximity"),false);
	TerSmoke::Bool(RuntimePreset,TEXT("ExtentsFromInteractionVolume"),false);
	TerSmoke::Bool(RuntimePreset,TEXT("ForceHideVisualizationMesh"),true);
	TerSmoke::Bool(RuntimePreset,TEXT("TryToReadVelocityFromRGChannels"),false);
	if (FNumericProperty* P=FindFProperty<FNumericProperty>(RuntimePreset->GetClass(),TEXT("DensityTxtMult")))
	{
		const double PresetStrength=P->GetFloatingPointPropertyValue(P->ContainerPtrToValuePtr<void>(RuntimePreset));
		TerSmoke::Number(RuntimePreset,TEXT("DensityTxtMult"),PresetStrength*EmissionStrength);
	}
	TerSmoke::Object(RuntimePreset,TEXT("VelocityDensityInputTexture"),nullptr);
	TerSmoke::Object(RuntimePreset,TEXT("VelocityDensityInputRenderTarget"),SourceRenderTarget);
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnedNinja = GetWorld()->SpawnActor<AActor>(NinjaLiveClass,SmokeCenter,FRotator::ZeroRotator,Params);
	if (!SpawnedNinja) return false;
	SpawnedNinja->SetActorHiddenInGame(true);
	TArray<UNiagaraComponent*> Components;
	SpawnedNinja->GetComponents(Components);
	for (UNiagaraComponent* C : Components)
		if (C->GetClass()->FindPropertyByName(TEXT("Preset"))) { NinjaComponent=C; break; }
	if (!NinjaComponent) return false;
	TerSmoke::Object(NinjaComponent,TEXT("Preset"),RuntimePreset);
	TerSmoke::Bool(NinjaComponent,TEXT("InitSystemStateFromPreset"),true);
	if (!TerSmoke::Call(NinjaComponent,TEXT("RePlay"))) return false;
	if (FMulticastDelegateProperty* P = FindFProperty<FMulticastDelegateProperty>(SpawnedNinja->GetClass(),TEXT("OwnerRePlayEvent")))
		P->GetMulticastDelegate(P->ContainerPtrToValuePtr<void>(SpawnedNinja))->ProcessDelegate<UObject>(nullptr);
	return true;
}

void ATerSmokeGrenade::BindSource()
{
	// Explicitly bind the texture UObject as well as Ninja's exposed RT property.
	TerSmoke::Object(NinjaComponent,TEXT("VelocityDensityInputRenderTarget"),SourceRenderTarget);
	TerSmoke::Object(NinjaComponent,TEXT("VelocityDensityInputTexture"),SourceRenderTarget);
	NinjaComponent->SetVariableTexture(TEXT("VelocityDensityInputTexture"),SourceRenderTarget);
	FluidReceiver->NinjaLiveActor = SpawnedNinja;
	if (FNumericProperty* P=FindFProperty<FNumericProperty>(NinjaComponent->GetClass(),TEXT("DensityAccumulation")))
		BaseAccumulation=P->GetFloatingPointPropertyValue(P->ContainerPtrToValuePtr<void>(NinjaComponent));
	TArray<UPrimitiveComponent*> Primitives;
	SpawnedNinja->GetComponents(Primitives);
	for (UPrimitiveComponent* C : Primitives)
	{
		// Retain overlap detection without creating invisible movement blockers.
		C->SetCollisionResponseToAllChannels(ECR_Overlap);
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	SpawnedNinja->SetActorHiddenInGame(false);
	bFluidReady=true;
}

void ATerSmokeGrenade::UpdateSource(float Radius, float Strength)
{
	SourceMID->SetScalarParameterValue(TEXT("SourceRadius"),Radius);
	SourceMID->SetScalarParameterValue(TEXT("Emission"),Strength);
	SourceMID->SetScalarParameterValue(TEXT("SmokeTime"),FMath::Max(SmokeAge-WaitTime,0.0f));
	UKismetRenderingLibrary::DrawMaterialToRenderTarget(this,SourceRenderTarget,SourceMID);
}

void ATerSmokeGrenade::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bLanded)
	{
		FlightAge+=DeltaSeconds;
		if (FlightAge>30) Destroy();
		return;
	}
	SmokeAge+=DeltaSeconds;
	if (!bFluidReady && SmokeAge>=0.2f) BindSource();
	const float Age=SmokeAge-FMath::Max(WaitTime,0.2f);
	const float SupplyTime=FMath::Max(Duration,0.1f);
	const float FadeTime=FMath::Max(FadeOutTime,0.1f);
	Emission=Age>=0 && Age<SupplyTime ? FMath::SmoothStep(0.0f,0.75f,Age)*(1-FMath::SmoothStep(FMath::Max(SupplyTime-1,0.0f),SupplyTime,Age)) : 0;
	const float MaxRadius=FMath::Min(SmokeRadius,FMath::Min(SmokeArea.X,SmokeArea.Y)*40.0f);
	const float Radius=FMath::Lerp(30.0f,MaxRadius,FMath::SmoothStep(0.0f,FMath::Max(SpreadTime,0.1f),FMath::Max(Age,0.0f)));
	UpdateSource(Radius,Emission);
	if (bFluidReady && Age>=SupplyTime)
	{
		const float Fade=FMath::Clamp((Age-SupplyTime)/FadeTime,0.0f,1.0f);
		// Fade the actual per-container output MIDs. HVolumeMaterialTemp is only a template.
		if (OutputDensityDefaults.IsEmpty())
		{
			for (UObject* Object : NinjaComponent->GetOverrideParameters().GetUObjects())
			{
				if (UMaterialInstanceDynamic* MID=Cast<UMaterialInstanceDynamic>(Object))
				{
					float Density;
					if (MID->GetScalarParameterValue(FMaterialParameterInfo(TEXT("DensityMult")),Density))
						OutputDensityDefaults.Add(MID,Density);
				}
			}
		}
		for (const auto& Pair : OutputDensityDefaults)
			Pair.Key->SetScalarParameterValue(TEXT("DensityMult"),Pair.Value*(1-FMath::SmoothStep(0.0f,1.0f,Fade)));
		// Retain residual density during the visual fade, then clear it before disposal.
		const float Accumulation=OutputDensityDefaults.IsEmpty() ? FMath::Lerp(BaseAccumulation,0.0f,Fade) : 1-FMath::SmoothStep(0.8f,1.0f,Fade);
		TerSmoke::Number(NinjaComponent,TEXT("DensityAccumulation"),Accumulation);
		NinjaComponent->SetVariableFloat(TEXT("Composite.DensityAccumulation"),Accumulation);
	}
	if (Age>=SupplyTime+FadeTime) Destroy();
}

void ATerSmokeGrenade::EndPlay(const EEndPlayReason::Type Reason)
{
	FluidReceiver->StopInteractions();
	if (IsValid(SpawnedNinja)) SpawnedNinja->Destroy();
	Super::EndPlay(Reason);
}
