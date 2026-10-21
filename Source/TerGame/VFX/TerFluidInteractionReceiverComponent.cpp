#include "VFX/TerFluidInteractionReceiverComponent.h"
#include "VFX/TerFluidInteractionProfile.h"
#include "VFX/TerFluidTrailPath.h"
#include "VFX/TerFluidInteractionSubsystem.h"
#include "Engine/World.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Texture2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraDataChannelPublic.h"
#include "NiagaraDataChannelAccessor.h"
#include "UObject/UnrealType.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace
{
	const FName TrailStartNames[] = { TEXT("TerTrailStartRadius0"), TEXT("TerTrailStartRadius1"), TEXT("TerTrailStartRadius2"), TEXT("TerTrailStartRadius3"), TEXT("TerTrailStartRadius4"), TEXT("TerTrailStartRadius5"), TEXT("TerTrailStartRadius6"), TEXT("TerTrailStartRadius7"), TEXT("TerTrailStartRadius8"), TEXT("TerTrailStartRadius9"), TEXT("TerTrailStartRadius10"), TEXT("TerTrailStartRadius11") };
	const FName TrailEndNames[] = { TEXT("TerTrailEndEdge0"), TEXT("TerTrailEndEdge1"), TEXT("TerTrailEndEdge2"), TEXT("TerTrailEndEdge3"), TEXT("TerTrailEndEdge4"), TEXT("TerTrailEndEdge5"), TEXT("TerTrailEndEdge6"), TEXT("TerTrailEndEdge7"), TEXT("TerTrailEndEdge8"), TEXT("TerTrailEndEdge9"), TEXT("TerTrailEndEdge10"), TEXT("TerTrailEndEdge11") };
	const FName TrailSettingsNames[] = { TEXT("TerTrailSettings0"), TEXT("TerTrailSettings1"), TEXT("TerTrailSettings2"), TEXT("TerTrailSettings3"), TEXT("TerTrailSettings4"), TEXT("TerTrailSettings5"), TEXT("TerTrailSettings6"), TEXT("TerTrailSettings7"), TEXT("TerTrailSettings8"), TEXT("TerTrailSettings9"), TEXT("TerTrailSettings10"), TEXT("TerTrailSettings11") };
	const FName DomeCenterNames[] = { TEXT("TerDomeCenterRadius0"), TEXT("TerDomeCenterRadius1"), TEXT("TerDomeCenterRadius2"), TEXT("TerDomeCenterRadius3"), TEXT("TerDomeCenterRadius4"), TEXT("TerDomeCenterRadius5"), TEXT("TerDomeCenterRadius6"), TEXT("TerDomeCenterRadius7") };
	const FName DomeSettingsNames[] = { TEXT("TerDomeSettings0"), TEXT("TerDomeSettings1"), TEXT("TerDomeSettings2"), TEXT("TerDomeSettings3"), TEXT("TerDomeSettings4"), TEXT("TerDomeSettings5"), TEXT("TerDomeSettings6"), TEXT("TerDomeSettings7") };
	const FName MaskCenterNames[] = { TEXT("TerMaskCenter0"), TEXT("TerMaskCenter1"), TEXT("TerMaskCenter2"), TEXT("TerMaskCenter3"), TEXT("TerMaskCenter4"), TEXT("TerMaskCenter5"), TEXT("TerMaskCenter6"), TEXT("TerMaskCenter7") };
	const FName MaskTransformNames[] = { TEXT("TerMaskTransform0"), TEXT("TerMaskTransform1"), TEXT("TerMaskTransform2"), TEXT("TerMaskTransform3"), TEXT("TerMaskTransform4"), TEXT("TerMaskTransform5"), TEXT("TerMaskTransform6"), TEXT("TerMaskTransform7") };
	const FName MaskSettingsNames[] = { TEXT("TerMaskSettings0"), TEXT("TerMaskSettings1"), TEXT("TerMaskSettings2"), TEXT("TerMaskSettings3"), TEXT("TerMaskSettings4"), TEXT("TerMaskSettings5"), TEXT("TerMaskSettings6"), TEXT("TerMaskSettings7") };
	const FName MaskTextureNames[] = { TEXT("TerMaskTexture0"), TEXT("TerMaskTexture1"), TEXT("TerMaskTexture2"), TEXT("TerMaskTexture3"), TEXT("TerMaskTexture4"), TEXT("TerMaskTexture5"), TEXT("TerMaskTexture6"), TEXT("TerMaskTexture7") };
	struct FVelocitySample { FVector2D Offset; float Distance; };
	const TArray<FVelocitySample> VelocitySamples = []
	{
		TArray<FVelocitySample> Result;
		Result.Reserve(100);
		for (int32 Y = 0; Y < 10; ++Y) for (int32 X = 0; X < 10; ++X)
		{
			const FVector2D Q((X + .5) / 10 * 2 - 1, (Y + .5) / 10 * 2 - 1);
			Result.Add({Q, static_cast<float>(Q.Size())});
		}
		return Result;
	}();
}

const FName UTerFluidInteractionReceiverComponent::OwnerTag(TEXT("TerFluidSourceOwner"));

UTerFluidInteractionReceiverComponent::UTerFluidInteractionReceiverComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	VelocityPositions.Reserve(100);
	VelocityValues.Reserve(100);
}

void UTerFluidInteractionReceiverComponent::BeginPlay()
{
	Super::BeginPlay();
	GetWorld()->GetSubsystem<UTerFluidInteractionSubsystem>()->RegisterReceiver(this);
}

float UTerFluidInteractionReceiverComponent::GetInteractionRadius() const
{
	return Active.IsEmpty() ? 0.f : RadiusAt(Active[0]);
}

bool UTerFluidInteractionReceiverComponent::ResolveSimulation()
{
	AActor* Target = NinjaLiveActor ? NinjaLiveActor.Get() : GetOwner();
	if (!IsValid(Target) || !InputChannel || !DensityInputMaterial) { return false; }
	if (IsValid(NinjaComponent) && NinjaComponent->GetOwner() != Target)
	{
		StopInteractions();
		NinjaComponent = nullptr;
		MaskMID = nullptr;
		MaskTargets.Reset();
	}
	if (!IsValid(NinjaComponent))
	{
		TInlineComponentArray<UNiagaraComponent*> Components(Target);
		for (auto* C : Components)
		{
			if (C->GetClass()->FindPropertyByName(TEXT("VelocityDensityInputTexture"))) { NinjaComponent = C; break; }
		}
	}
	if (!NinjaComponent) { return false; }
	// The current bitmap source mapping is stationary, horizontal and unscaled.
	if (!NinjaComponent->GetComponentQuat().Equals(FQuat::Identity, .001f) || !NinjaComponent->GetComponentScale().Equals(FVector::OneVector, .001f))
	{
		UE_LOG(LogTemp, Warning, TEXT("TerFluid: receiver requires an unrotated, unscaled XY NinjaLive."));
		NinjaComponent = nullptr;
		return false;
	}
	SimCenter = NinjaComponent->GetComponentLocation();
	SimSize = ReadFluid<FVector>(NinjaComponent, TEXT("ExtentsXYZ"), FVector(32, 32, 4)) * 100;
	if (SimSize.X <= 0 || SimSize.Y <= 0) { NinjaComponent = nullptr; return false; }
	return true;
}

bool UTerFluidInteractionReceiverComponent::InitializeFluid()
{
	if (!ResolveSimulation()) { return false; }
	if (!MaskMID)
	{
		float Capacity = 0;
		bBatchSourceMask = DensityInputMaterial->GetScalarParameterValue(TEXT("TerMaskBatchCapacity"), Capacity) && Capacity >= 8;
		for (int32 I = 0; I < (bBatchSourceMask ? 1 : 2); ++I) { MaskTargets.Add(UKismetRenderingLibrary::CreateRenderTarget2D(this, FMath::Clamp(MaskResolution, 64, 1024), FMath::Clamp(MaskResolution, 64, 1024), RTF_RGBA16f)); }
		MaskMID = UMaterialInstanceDynamic::Create(DensityInputMaterial, this);
	}
	MaskMID->SetVectorParameterValue(TEXT("SimCenterSize"), FLinearColor(SimCenter.X, SimCenter.Y, SimSize.X, SimSize.Y));
	return true;
}

bool UTerFluidInteractionReceiverComponent::TriggerInteraction(UTerFluidInteractionProfile* Profile, FTransform Transform)
{
	return TriggerRegisteredInteraction(Profile, Transform, FGuid::NewGuid());
}

bool UTerFluidInteractionReceiverComponent::CanAffect(UTerFluidInteractionProfile* Profile, const FTransform& Transform)
{
	if (!IsValid(Profile) || !ResolveSimulation()) { return false; }
	const FTransform Adjusted = Profile->LocalOffset * Transform;
	const FVector Delta = Adjusted.GetLocation() - SimCenter;
	const float Radius = FMath::Max(Profile->Radius, 10.f) * Adjusted.GetScale3D().GetAbsMax();
	return FMath::Abs(Delta.X) <= SimSize.X * .5 + Radius && FMath::Abs(Delta.Y) <= SimSize.Y * .5 + Radius && FMath::Abs(Delta.Z) <= SimSize.Z * .5;
}

bool UTerFluidInteractionReceiverComponent::TriggerRegisteredInteraction(UTerFluidInteractionProfile* Profile, FTransform Transform, const FGuid& InteractionId)
{
	if (!CanAffect(Profile, Transform) || Active.Num() >= 8 || !InitializeFluid()) { return false; }
	if (Profile->Shape == ETerFluidShape::MeshFootprint && !Profile->HasValidFootprint()) { return false; }
	Transform = Profile->LocalOffset * Transform;
	if (!BindInput()) { return false; }
	FTerFluidInteractionInstance& Instance = Active.AddDefaulted_GetRef();
	Instance.Profile = Profile;
	Instance.Transform = Transform;
	Instance.InteractionId = InteractionId;
	SetComponentTickEnabled(true);
	return true;
}

bool UTerFluidInteractionReceiverComponent::BindInput()
{
	if (!bBound)
	{
		if (NinjaComponent->ComponentTags.Contains(OwnerTag)) { UE_LOG(LogTemp, Warning, TEXT("TerFluid: another receiver already owns this simulation.")); return false; }
		OriginalTexture = ReadFluid<UTexture*>(NinjaComponent, TEXT("VelocityDensityInputTexture"), nullptr);
		OriginalRenderTarget = ReadFluid<UTexture*>(NinjaComponent, TEXT("VelocityDensityInputRenderTarget"), nullptr);
		if (OriginalRenderTarget) { OriginalTexture = OriginalRenderTarget; }
		if (!OriginalTexture) { return false; }
		OriginalDensityFilter = ReadFluid<int32>(NinjaComponent, TEXT("SelectivelyKillBrushDensityKeepVelocity"), 2);
		if (OriginalDensityFilter != 0 && OriginalDensityFilter != 2 && OriginalDensityFilter != 5)
		{
			UE_LOG(LogTemp, Warning, TEXT("TerFluid: density filter %d cannot be combined with velocity-only DataChannel without changing other inputs."), OriginalDensityFilter);
			OriginalTexture = nullptr;
			OriginalRenderTarget = nullptr;
			return false;
		}
		NinjaComponent->ComponentTags.Add(OwnerTag);
		// DataChannel contributes velocity only: it must not delete or manufacture smoke.
		SetFilter(NinjaComponent, OriginalDensityFilter == 5 ? 5 : 2);
		bBound = true;
	}
	return true;
}

bool UTerFluidInteractionReceiverComponent::AddTrailSegment(UTerFluidInteractionProfile* Profile, FVector Start, FVector End, float Scale, float DeltaTime, const FGuid& SegmentId, USkeletalMeshComponent* Mesh, FName SocketName)
{
	if (!IsValid(Profile) || Scale <= 0 || DeltaTime <= 0 || !ResolveSimulation()) { return false; }
	const float Radius = FMath::Max(Profile->Radius, 10.f) * Scale;
	FBox SweepBounds(Start, Start);
	SweepBounds += End;
	SweepBounds = SweepBounds.ExpandBy(Radius);
	if (!SweepBounds.Intersect(FBox(SimCenter - SimSize * .5, SimCenter + SimSize * .5))) { return false; }
	if (!BindInput()) { return false; }
	auto* Existing = Trails.FindByPredicate([&SegmentId](const auto& I) { return I.InteractionId == SegmentId; });
	if (!Existing && Trails.Num() >= MaxTrailSegments)
	{
		if (auto* EvictedMesh = Trails[0].TrailMesh.Get()) { RemoveTickPrerequisiteComponent(EvictedMesh); }
		Trails.RemoveAt(0);
		// Another active trail can still depend on the same mesh.
		for (const auto& I : Trails) { if (auto* TrailMesh = I.TrailMesh.Get()) { AddTickPrerequisiteComponent(TrailMesh); } }
	}
	auto& Segment = Existing ? *Existing : Trails.AddDefaulted_GetRef();
	Segment.Profile = Profile;
	Segment.TrailStart = Start;
	Segment.Transform = FTransform(FQuat::Identity, End, FVector(Scale));
	Segment.InteractionId = SegmentId;
	Segment.TrailMesh = Mesh;
	Segment.TrailSocket = SocketName;
	if (Mesh) { AddTickPrerequisiteComponent(Mesh); }
	// Refresh one impact-anchored funnel while attacking, then recover from its wide base.
	Segment.Age = FMath::Max(Profile->ExpansionTime, .05f);
	SetComponentTickEnabled(true);
	UpdateTrailMasks();
	const FVector Tangent = (End - Start).GetSafeNormal2D();
	const FVector Side(-Tangent.Y, Tangent.X, 0);
	VelocityPositions.Reset();
	VelocityValues.Reset();
	auto& Positions = VelocityPositions;
	auto& Velocities = VelocityValues;
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(FVector::Dist(Start, End) / FMath::Max(Radius * .5f, 1.f)), 1, 16);
	for (int32 I = 0; I <= Steps; ++I) for (int32 S = -1; S <= 1; ++S)
	{
		Positions.Add(FMath::Lerp(Start, End, static_cast<float>(I) / Steps) + Side * (S * Radius * .65f));
		const FVector Direction = Profile->Flow == ETerFluidFlow::Forward ? Tangent : Side * S + Tangent * .35f;
		Velocities.Add(Direction * FMath::Max(Profile->PushSpeed, 0.f));
	}
	WriteVelocityPoints(Positions, Velocities, Radius * .8f, DeltaTime, SegmentId);
	return true;
}

void UTerFluidInteractionReceiverComponent::UpdateTrailMasks()
{
	auto* Material = VolumeMaskMaterial(NinjaComponent, TEXT("TerTrailMask"));
	if (PreviousTrailMaterial.Get() != Material)
	{
		if (auto* Previous = PreviousTrailMaterial.Get())
		{
			for (int32 Slot = 0; Slot < PreviousTrailSlots; ++Slot) { Previous->SetVectorParameterValue(TrailStartNames[Slot], FLinearColor::Transparent); }
		}
		PreviousTrailMaterial = Material;
		PreviousTrailSlots = Material ? MaxTrailSegments : 0;
	}
	if (!Material) { return; }
	int32 Slot = 0;
	for (const auto& I : Trails)
	{
		const auto& P = *I.Profile;
		const float Radius = I.AuthoredPath ? I.StartRadius : FMath::Max(P.Radius, 10.f) * I.Transform.GetScale3D().GetAbsMax();
		const float Recovery = FMath::Clamp((I.Age - FMath::Max(P.ExpansionTime, .05f) - FMath::Max(P.HoldTime, 0.f)) / FMath::Max(P.RecoveryTime, .1f), 0.f, 1.f);
		const FVector End = I.Transform.GetLocation();
		Material->SetVectorParameterValue(TrailStartNames[Slot], FLinearColor(I.TrailStart.X, I.TrailStart.Y, I.TrailStart.Z, Radius));
		Material->SetVectorParameterValue(TrailEndNames[Slot], FLinearColor(End.X, End.Y, End.Z, FMath::Min(P.EdgeWidth * I.Transform.GetScale3D().GetAbsMax(), Radius * .5f)));
		const float Ratio = I.AuthoredPath ? I.EndRadius / FMath::Max(Radius, 1.f) : FMath::Clamp(P.TrailTipRadiusRatio, .05f, 1.f);
		const float Strength = I.AuthoredPath ? I.AuthoredPath->GetSegmentStrength(I.PathSegment, Recovery) : 1.f - FMath::SmoothStep(.85f, 1.f, Recovery);
		Material->SetVectorParameterValue(TrailSettingsNames[Slot], FLinearColor(Ratio, I.AuthoredPath ? 0.f : P.GetRecovery(Recovery), FMath::Clamp(P.SourceSuppression, 0.f, 1.f) * Strength, I.AuthoredPath ? 1.f : 0.f));
		++Slot;
	}
	const int32 ActiveSlots = Slot;
	for (; Slot < PreviousTrailSlots; ++Slot)
	{
		Material->SetVectorParameterValue(TrailStartNames[Slot], FLinearColor::Transparent);
	}
	PreviousTrailSlots = ActiveSlots;
}

bool UTerFluidInteractionReceiverComponent::UpdateAuthoredTrail(UTerFluidTrailPath* Path, const FTransform& Anchor, float PreviousTime, float Time, float DeltaTime, const TArray<FGuid>& SegmentIds)
{
	if (!Path || !Path->IsValidPath() || SegmentIds.Num() != Path->Points.Num() - 1 || DeltaTime <= 0 || !ResolveSimulation()) { return false; }
	FBox Bounds(ForceInit);
	float MaxRadius = 0;
	for (const auto& Point : Path->Points) { Bounds += Anchor.TransformPosition(Point.Position); MaxRadius = FMath::Max(MaxRadius, Point.Radius); }
	const float Scale = Anchor.GetScale3D().GetAbsMax();
	if (!Bounds.ExpandBy(MaxRadius * Scale).Intersect(FBox(SimCenter - SimSize * .5, SimCenter + SimSize * .5)) || !BindInput()) { return false; }
	for (int32 Index = 0; Index < SegmentIds.Num(); ++Index)
	{
		const auto& A = Path->Points[Index];
		const auto& B = Path->Points[Index + 1];
		if (Time <= A.Time) { break; }
		const float Progress = FMath::Clamp((Time - A.Time) / (B.Time - A.Time), 0.f, 1.f);
		const FVector Start = Anchor.TransformPosition(A.Position);
		const FVector End = Anchor.TransformPosition(FMath::Lerp(A.Position, B.Position, Progress));
		auto* Existing = Trails.FindByPredicate([&SegmentIds, Index](const auto& I) { return I.InteractionId == SegmentIds[Index]; });
		if (!Existing && Trails.Num() >= MaxTrailSegments) { continue; }
		auto& I = Existing ? *Existing : Trails.AddDefaulted_GetRef();
		I.AuthoredPath = Path;
		I.Profile = Path->Profile;
		I.PathSegment = Index;
		I.TrailStart = Start;
		I.Transform = FTransform(FQuat::Identity, End, FVector(Scale));
		I.InteractionId = SegmentIds[Index];
		I.StartRadius = A.Radius * Scale;
		I.EndRadius = FMath::Lerp(A.Radius, B.Radius, Progress) * Scale;
		I.Age = FMath::Max(Path->Profile->ExpansionTime, .05f);
		// Only the advancing front injects velocity; old cleared segments stay fixed.
		if (Time <= PreviousTime || PreviousTime >= B.Time) { continue; }
		const float PreviousProgress = FMath::Clamp((PreviousTime - A.Time) / (B.Time - A.Time), 0.f, 1.f);
		const FVector PreviousEnd = Anchor.TransformPosition(FMath::Lerp(A.Position, B.Position, PreviousProgress));
		const FVector Tangent = (End - PreviousEnd).GetSafeNormal2D();
		const FVector Side(-Tangent.Y, Tangent.X, 0);
		VelocityPositions.Reset();
		VelocityValues.Reset();
		auto& Positions = VelocityPositions;
		auto& Velocities = VelocityValues;
		for (int32 Step = 0; Step < 3; ++Step) for (int32 S = -1; S <= 1; ++S)
		{
			Positions.Add(FMath::Lerp(PreviousEnd, End, Step * .5f) + Side * (S * I.EndRadius * .6f));
			const FVector Direction = Path->Profile->Flow == ETerFluidFlow::Forward ? Tangent : Tangent * .5f + Side * S;
			Velocities.Add(Direction.GetSafeNormal() * FMath::Max(Path->Profile->PushSpeed, 0.f));
		}
		WriteVelocityPoints(Positions, Velocities, I.EndRadius * .75f, DeltaTime, I.InteractionId);
	}
	SetComponentTickEnabled(true);
	UpdateTrailMasks();
	return true;
}

void UTerFluidInteractionReceiverComponent::RenderSourceMask()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TerFluid_RenderSourceMask);
	UTexture* Source = OriginalTexture;
	int32 Index = 0;
	int32 Slot = 0;
	const bool bHemisphere = VolumeMaskMaterial(NinjaComponent, TEXT("TerHemisphereMask")) != nullptr;
	if (bBatchSourceMask) { MaskMID->SetTextureParameterValue(TEXT("DensitySource"), OriginalTexture); }
	for (const auto& I : Active)
	{
		const auto& P = *I.Profile;
		// A 2D source blocker would erase the whole vertical column, hiding the dome.
		// Materials without volume-mask support keep the original circular fallback.
		if (P.bHemisphereVolume && P.Shape == ETerFluidShape::Circle && bHemisphere) { continue; }
		const FVector Center = I.Transform.GetLocation();
		const FVector Scale = I.Transform.GetScale3D();
		const float Radius = RadiusAt(I);
		const float Recovery = FMath::Clamp((I.Age - FMath::Max(P.ExpansionTime, .05f) - FMath::Max(P.HoldTime, 0.f)) / FMath::Max(P.RecoveryTime, .1f), 0.f, 1.f);
		// A fixed feather width would cover the entire hole as its radius gets smaller.
		const float EdgeWidth = P.EdgeWidth * (Recovery > 0 ? Radius / FMath::Max(P.Radius, 10.f) : 1.f);
		const float Radians = FMath::DegreesToRadians(I.Transform.Rotator().Yaw);
		const FLinearColor CenterRadius(Center.X, Center.Y, Radius, EdgeWidth);
		const FLinearColor ShapeTransform(FMath::Cos(Radians), FMath::Sin(Radians), FMath::Max(FMath::Abs(Scale.X), .001), FMath::Max(FMath::Abs(Scale.Y), .001));
		const float Suppression = FMath::Clamp(P.SourceSuppression, 0.f, 1.f) * (1.f - FMath::SmoothStep(.85f, 1.f, Recovery));
		if (bBatchSourceMask)
		{
			MaskMID->SetVectorParameterValue(MaskCenterNames[Slot], CenterRadius);
			MaskMID->SetVectorParameterValue(MaskTransformNames[Slot], ShapeTransform);
			MaskMID->SetVectorParameterValue(MaskSettingsNames[Slot], FLinearColor(static_cast<uint8>(P.Shape), Suppression, 0, 0));
			if (P.MeshFootprint) { MaskMID->SetTextureParameterValue(MaskTextureNames[Slot], P.MeshFootprint); }
			++Slot;
		}
		else
		{
			// Preserve the contract of externally authored single-mask materials.
			MaskMID->SetTextureParameterValue(TEXT("DensitySource"), Source);
			MaskMID->SetVectorParameterValue(TEXT("SlamCenterRadius"), CenterRadius);
			MaskMID->SetVectorParameterValue(TEXT("ShapeTransform"), ShapeTransform);
			MaskMID->SetScalarParameterValue(TEXT("ShapeMode"), static_cast<uint8>(P.Shape));
			if (P.MeshFootprint) { MaskMID->SetTextureParameterValue(TEXT("ShapeMask"), P.MeshFootprint); }
			MaskMID->SetScalarParameterValue(TEXT("Suppression"), Suppression);
			UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, MaskTargets[Index], MaskMID);
			Source = MaskTargets[Index];
			Index = 1 - Index;
		}
	}
	if (bBatchSourceMask && Slot > 0)
	{
		MaskMID->SetScalarParameterValue(TEXT("TerMaskCount"), Slot);
		UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, MaskTargets[0], MaskMID);
		Source = MaskTargets[0];
	}
	SetTexture(NinjaComponent, Source, Source == OriginalTexture ? OriginalRenderTarget.Get() : Source);
	CurrentMaskTarget = Cast<UTextureRenderTarget2D>(Source);
}

void UTerFluidInteractionReceiverComponent::WriteVelocity(const FTerFluidInteractionInstance& I, float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TerFluid_WriteVelocity);
	const auto& P = *I.Profile;
	const bool bPush = I.Age <= FMath::Max(P.ExpansionTime, .05f);
	const float RecoveryStart = FMath::Max(P.ExpansionTime, .05f) + FMath::Max(P.HoldTime, 0.f);
	if (!bPush && I.Age < RecoveryStart) { return; }
	const float Radius = RadiusAt(I);
	if (Radius < 10) { return; }
	const float Recovery = FMath::Clamp((I.Age - RecoveryStart) / FMath::Max(P.RecoveryTime, .1f), 0.f, 1.f);
	// Smaller holes need proportionally less inflow; a fixed world speed closes them abruptly.
	const float RemainingRadius = FMath::Clamp(Radius / FMath::Max(P.Radius, 10.f), 0.f, 1.f);
	const float Speed = bPush ? FMath::Max(P.PushSpeed, 0.f) : FMath::Max(P.RecoverySpeed, 0.f) * FMath::Sin(PI * Recovery) * RemainingRadius;
	if (Speed < 1) { return; }
	VelocityPositions.Reset();
	VelocityValues.Reset();
	auto& Positions = VelocityPositions;
	auto& Velocities = VelocityValues;
	constexpr int32 Grid = 10;
	const FTransform FlatTransform(FRotator(0, I.Transform.Rotator().Yaw, 0), I.Transform.GetLocation(), FVector(I.Transform.GetScale3D().X, I.Transform.GetScale3D().Y, 1));
	for (const auto& Sample : VelocitySamples)
	{
		const FVector2D Q = Sample.Offset;
		const float Distance = Sample.Distance;
		if (P.SampleShape(Q) < .5f || (P.Shape != ETerFluidShape::MeshFootprint && (Distance < .45 || Distance > 1))) { continue; }
		const FVector Local(Q.X * Radius, Q.Y * Radius, 0);
		const FVector World = FlatTransform.TransformPosition(Local);
		FVector Direction = bPush && P.Flow == ETerFluidFlow::Forward ? FlatTransform.GetUnitAxis(EAxis::X) : (World - FlatTransform.GetLocation()).GetSafeNormal();
		if (!bPush) { Direction *= -1; }
		Positions.Add(World);
		Velocities.Add(Direction * Speed);
	}
	WriteVelocityPoints(Positions, Velocities, Radius * 2.f / Grid * FlatTransform.GetScale3D().GetAbsMax(), DeltaTime, I.InteractionId);
}

void UTerFluidInteractionReceiverComponent::WriteVelocityPoints(const TArray<FVector>& Positions, const TArray<FVector>& Velocities, float BrushSize, float DeltaTime, const FGuid& InteractionId)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TerFluid_WriteVelocityPoints);
	if (Positions.IsEmpty() || !GetWorld()->GetSubsystem<UTerFluidInteractionSubsystem>()->ClaimVelocityWrite(InteractionId, InputChannel)) { return; }
	FNiagaraDataChannelSearchParameters Search;
	Search.Location = Positions[0];
	Search.bOverrideLocation = true;
	auto* Writer = UNiagaraDataChannelLibrary::WriteToNiagaraDataChannel(this, InputChannel, Search, Positions.Num(), true, true, true, TEXT("TerFluidVelocity"));
	if (!Writer) { return; }
	auto* Channel = InputChannel->Get();
	FGuid ChannelVersion;
#if WITH_EDITORONLY_DATA
	ChannelVersion = Channel->GetVersion();
#endif
	if (CachedChannel.Get() != Channel || CachedChannelVersion != ChannelVersion)
	{
		CachedChannel = Channel;
		CachedChannelVersion = ChannelVersion;
		bVelocityIsColor = false;
		for (const auto& Variable : Channel->GetVariables()) { if (Variable.GetName() == TEXT("VelocityAndSize")) { bVelocityIsColor = Variable.GetType() == FNiagaraTypeDefinition::GetColorDef(); break; } }
	}
	const float BrushScale = ReadFluid<float>(NinjaComponent, TEXT("ParticleBrushSize"), 1.f);
	BrushSize /= FMath::Max(BrushScale, .01f);
	for (int32 N = 0; N < Positions.Num(); ++N)
	{
		Writer->WritePosition(TEXT("Position"), N, Positions[N]);
		Writer->WritePosition(TEXT("PositionPrevious"), N, Positions[N] - Velocities[N] * DeltaTime);
		const auto& V = Velocities[N];
		if (bVelocityIsColor) { Writer->WriteLinearColor(TEXT("VelocityAndSize"), N, FLinearColor(V.X, V.Y, 0, BrushSize)); }
		else { Writer->WriteVector4(TEXT("VelocityAndSize"), N, FVector4(V.X, V.Y, 0, BrushSize)); }
	}
}

void UTerFluidInteractionReceiverComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!IsValid(NinjaComponent)) { StopInteractions(); return; }
	for (auto& I : Active) { I.Age += DeltaTime; }
	for (auto& I : Trails)
	{
		I.Age += DeltaTime;
		if (auto* Mesh = I.TrailMesh.Get(); Mesh && Mesh->DoesSocketExist(I.TrailSocket)) { I.Transform.SetLocation(Mesh->GetSocketLocation(I.TrailSocket)); }
	}
	Active.RemoveAll([](const auto& I) { return I.Age >= I.Profile->GetDuration(); });
	const int32 RemovedTrails = Trails.RemoveAll([this](const auto& I)
	{
		if (I.Age < I.Profile->GetDuration()) { return false; }
		if (auto* Mesh = I.TrailMesh.Get()) { RemoveTickPrerequisiteComponent(Mesh); }
		return true;
	});
	if (RemovedTrails > 0)
	{
		for (const auto& I : Trails) { if (auto* Mesh = I.TrailMesh.Get()) { AddTickPrerequisiteComponent(Mesh); } }
	}
	if (Active.IsEmpty() && Trails.IsEmpty()) { StopInteractions(); return; }
	if (!Active.IsEmpty()) { RenderSourceMask(); }
	else
	{
		SetTexture(NinjaComponent, OriginalTexture, OriginalRenderTarget);
		CurrentMaskTarget = nullptr;
	}
	UpdateHemisphereMasks(NinjaComponent, Active, SimCenter.Z);
	UpdateTrailMasks();
	for (const auto& I : Active) { WriteVelocity(I, DeltaTime); }
}

void UTerFluidInteractionReceiverComponent::RestoreInput()
{
	if (bBound && IsValid(NinjaComponent))
	{
		SetTexture(NinjaComponent, OriginalTexture, OriginalRenderTarget);
		SetFilter(NinjaComponent, OriginalDensityFilter);
		NinjaComponent->ComponentTags.Remove(OwnerTag);
	}
	bBound = false;
	OriginalTexture = nullptr;
	OriginalRenderTarget = nullptr;
}

void UTerFluidInteractionReceiverComponent::StopInteractions()
{
	Active.Reset();
	for (const auto& I : Trails) { if (auto* Mesh = I.TrailMesh.Get()) { RemoveTickPrerequisiteComponent(Mesh); } }
	Trails.Reset();
	UpdateHemisphereMasks(NinjaComponent, Active, 0.f);
	UpdateTrailMasks();
	RestoreInput();
	CurrentMaskTarget = nullptr;
	SetComponentTickEnabled(false);
}

void UTerFluidInteractionReceiverComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* Registry = GetWorld()->GetSubsystem<UTerFluidInteractionSubsystem>()) { Registry->UnregisterReceiver(this); }
	StopInteractions();
	Super::EndPlay(Reason);
}

FProperty* UTerFluidInteractionReceiverComponent::FluidProperty(UObject* Object, FName Name)
{
	if (!Object) { return nullptr; }
	if (CachedFluidClass.Get() != Object->GetClass())
	{
		CachedFluidClass = Object->GetClass();
		FluidProperties.Reset();
	}
	if (const auto* Cached = FluidProperties.Find(Name)) { return Cached->Get(); }
	FProperty* Property = Object->GetClass()->FindPropertyByName(Name);
	FluidProperties.Add(Name, TFieldPath<FProperty>(Property));
	return Property;
}

template<typename T> T UTerFluidInteractionReceiverComponent::ReadFluid(UObject* Object, FName Name, T Default)
{
	const FProperty* Property = FluidProperty(Object, Name);
	if constexpr (std::is_same_v<T, bool>)
	{
		const FBoolProperty* Boolean = CastField<FBoolProperty>(Property);
		return Boolean ? Boolean->GetPropertyValue_InContainer(Object) : Default;
	}
	else if constexpr (std::is_floating_point_v<T>)
	{
		const FNumericProperty* Numeric = CastField<FNumericProperty>(Property);
		return Numeric ? static_cast<T>(Numeric->GetFloatingPointPropertyValue(Property->ContainerPtrToValuePtr<void>(Object))) : Default;
	}
	else
	{
		return Property ? *Property->ContainerPtrToValuePtr<T>(Object) : Default;
	}
}

void UTerFluidInteractionReceiverComponent::SetFilter(UNiagaraComponent* Component, int32 Value)
{
	if (FIntProperty* P = CastField<FIntProperty>(FluidProperty(Component, TEXT("SelectivelyKillBrushDensityKeepVelocity")))) { P->SetPropertyValue_InContainer(Component, Value); }
	Component->SetVariableInt(TEXT("Painter.SelectivelyKillBrushDensityKeepVelocity"), Value);
}

void UTerFluidInteractionReceiverComponent::SetTexture(UNiagaraComponent* Component, UTexture* Texture, UObject* RenderTarget)
{
	Component->SetVariableTexture(TEXT("VelocityDensityInputTexture"), Texture);
	if (FObjectPropertyBase* P = CastField<FObjectPropertyBase>(FluidProperty(Component, TEXT("VelocityDensityInputRenderTarget")))) { P->SetObjectPropertyValue_InContainer(Component, RenderTarget); }
}

float UTerFluidInteractionReceiverComponent::RadiusAt(const FTerFluidInteractionInstance& I)
{
	const auto& P = *I.Profile;
	const float Expansion = P.GetExpansion(I.Age / FMath::Max(P.ExpansionTime, .05f));
	const float Recovery = P.GetRecovery((I.Age - FMath::Max(P.ExpansionTime, .05f) - FMath::Max(P.HoldTime, 0.f)) / FMath::Max(P.RecoveryTime, .1f));
	return FMath::Max(P.Radius, 10.f) * Expansion * (1.f - Recovery);
}

UMaterialInstanceDynamic* UTerFluidInteractionReceiverComponent::VolumeMaskMaterial(UNiagaraComponent* Component, FName EnableParameter)
{
	if (!ReadFluid<bool>(Component, TEXT("HVolumeRender"), false)) { return nullptr; }
	const FName Names[] = { TEXT("MI_Output"), TEXT("MI_SecondaryOutput"), TEXT("MI_TertiaryOutput") };
	const uint8 Selected = ReadFluid<uint8>(Component, TEXT("HVolumeOutputMaterialUsage"), 0);
	if (Selected >= UE_ARRAY_COUNT(Names)) { return nullptr; }
	auto* Material = Cast<UMaterialInstanceDynamic>(ReadFluid<UObject*>(Component, Names[Selected], nullptr));
	float Enabled = 0;
	return Material && Material->GetScalarParameterValue(EnableParameter, Enabled) && Enabled > .5f ? Material : nullptr;
}

void UTerFluidInteractionReceiverComponent::UpdateHemisphereMasks(UNiagaraComponent* Component, const TArray<FTerFluidInteractionInstance>& Interactions, float GroundZ)
{
	auto* Material = VolumeMaskMaterial(Component, TEXT("TerHemisphereMask"));
	if (PreviousDomeMaterial.Get() != Material)
	{
		if (auto* Previous = PreviousDomeMaterial.Get())
		{
			for (int32 Slot = 0; Slot < PreviousDomeSlots; ++Slot) { Previous->SetVectorParameterValue(DomeCenterNames[Slot], FLinearColor::Transparent); }
		}
		PreviousDomeMaterial = Material;
		PreviousDomeSlots = Material ? 8 : 0;
	}
	if (Material)
	{
		int32 Slot = 0;
		for (const auto& I : Interactions)
		{
			const auto& P = *I.Profile;
			if (!P.bHemisphereVolume || P.Shape != ETerFluidShape::Circle) { continue; }
			const float Scale = I.Transform.GetScale3D().GetAbsMax();
			const float Radius = RadiusAt(I) * Scale;
			const float Recovery = FMath::Clamp((I.Age - FMath::Max(P.ExpansionTime, .05f) - FMath::Max(P.HoldTime, 0.f)) / FMath::Max(P.RecoveryTime, .1f), 0.f, 1.f);
			const FVector Center = I.Transform.GetLocation();
			// The stationary simulation plane is the ground, not the boss capsule's center.
			Material->SetVectorParameterValue(DomeCenterNames[Slot], FLinearColor(Center.X, Center.Y, GroundZ, Radius));
			Material->SetVectorParameterValue(DomeSettingsNames[Slot], FLinearColor(FMath::Min(P.EdgeWidth * Scale, Radius * .3f), FMath::Clamp(P.SourceSuppression, 0.f, 1.f) * (1.f - FMath::SmoothStep(.85f, 1.f, Recovery)), 0, 0));
			++Slot;
		}
		const int32 ActiveSlots = Slot;
		for (; Slot < PreviousDomeSlots; ++Slot)
		{
			Material->SetVectorParameterValue(DomeCenterNames[Slot], FLinearColor::Transparent);
		}
		PreviousDomeSlots = ActiveSlots;
	}
}
