#include "Character/TerMuleShockwaveComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace TerMuleShockwavePrivate
{
	/** The ring sits at this UV radius on the 100cm engine plane, i.e. 40cm at scale 1. */
	constexpr float RingUVRadius = 0.4f;
	constexpr float PlaneHalfSize = 50.0f;
	const FName RingRadiusParam(TEXT("RingRadius"));
	const FName BendParam(TEXT("Bend"));
	const FName StrengthParam(TEXT("Strength"));
}

UTerMuleShockwaveComponent::UTerMuleShockwaveComponent()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (Plane.Succeeded()) SetStaticMesh(Plane.Object);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	CastShadow = false;
	bReceivesDecals = false;
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
}

void UTerMuleShockwaveComponent::Begin(UMaterialInterface* Material, const FTerMuleShockwaveSettings& InSettings, const float Scale)
{
	Settings = InSettings;
	RadiusScale = FMath::Max(Scale, 0.01f);
	Elapsed = 0.0f;
	Dynamic = Material ? UMaterialInstanceDynamic::Create(Material, this) : nullptr;
	if (Dynamic)
	{
		SetMaterial(0, Dynamic);
		Dynamic->SetScalarParameterValue(TerMuleShockwavePrivate::RingRadiusParam, TerMuleShockwavePrivate::RingUVRadius);
	}
	bRunning = true;
	Evaluate(0.0f);
	FaceCamera();
	SetComponentTickEnabled(true);
}

void UTerMuleShockwaveComponent::Evaluate(const float Time)
{
	using namespace TerMuleShockwavePrivate;
	const float Compress = FMath::Max(Settings.CompressTime, 0.01f);
	const float Expand = FMath::Max(Settings.ExpandTime, 0.05f);
	if (Time < Compress)
	{
		// The air pulls in: the ring tightens around the blast while the inward bend builds up.
		const float A = FMath::SmoothStep(0.0f, 1.0f, Time / Compress);
		RingRadius = FMath::Lerp(Settings.StartRadius, Settings.CompressRadius, A);
		Bend = Settings.CompressBend * A;
		StrengthAlpha = A;
	}
	else
	{
		// Then it is shoved out: the ring bursts outward (sharp ease-out), the bend flips outward at once and the distortion fades.
		const float U = FMath::Clamp((Time - Compress) / Expand, 0.0f, 1.0f);
		const float Out = 1.0f - FMath::Pow(1.0f - U, 4.0f);
		RingRadius = FMath::Lerp(Settings.CompressRadius, Settings.EndRadius, Out);
		Bend = FMath::Lerp(Settings.CompressBend, Settings.PushBend, FMath::SmoothStep(0.0f, 0.10f, U));
		StrengthAlpha = FMath::Pow(1.0f - U, 1.5f);
	}
	RingRadius *= RadiusScale;
	SetWorldScale3D(FVector(RingRadius / (RingUVRadius * PlaneHalfSize * 2.0f)));
	if (Dynamic)
	{
		Dynamic->SetScalarParameterValue(BendParam, Bend);
		Dynamic->SetScalarParameterValue(StrengthParam, 1.0f + (FMath::Max(Settings.Strength, 1.0f) - 1.0f) * StrengthAlpha);
	}
}

void UTerMuleShockwaveComponent::FaceCamera()
{
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) return;
	const FVector ToCamera = PC->PlayerCameraManager->GetCameraLocation() - GetComponentLocation();
	if (!ToCamera.IsNearlyZero()) SetWorldRotation(FRotationMatrix::MakeFromZ(ToCamera.GetSafeNormal()).Rotator());
}

void UTerMuleShockwaveComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Advance(DeltaTime);
}

void UTerMuleShockwaveComponent::Advance(const float DeltaTime)
{
	if (!bRunning) return;
	// World delta, so the execution finale slow motion slows the wave with everything else.
	Elapsed += DeltaTime * FMath::Max(Settings.PlayRate, 0.05f);
	if (Elapsed >= FMath::Max(Settings.CompressTime, 0.01f) + FMath::Max(Settings.ExpandTime, 0.05f))
	{
		bRunning = false;
		SetComponentTickEnabled(false);
		DestroyComponent();
		return;
	}
	Evaluate(Elapsed);
	FaceCamera();
}
