#include "AI/Combat/TerAIAttackTraceData.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/HitResult.h"
#include "UObject/ObjectSaveContext.h"

bool FAIAttackTracePart::IsConfigurationValid() const
{
	if (BaseSocket.IsNone() || BaseOffset.ContainsNaN()) { return false; }
	if (Shape == EAIAttackTraceShape::Box)
	{
		return !BoxHalfExtent.ContainsNaN() && BoxHalfExtent.GetMin() > 0.0f && !BoxRotation.ContainsNaN();
	}
	if (Shape == EAIAttackTraceShape::Sector)
	{
		return FMath::IsFinite(SectorRadius) && SectorRadius > 0.0f && SectorHalfAngle > 0.0f &&
			SectorHalfAngle <= 180.0f && FMath::IsFinite(SectorHalfHeight) && SectorHalfHeight > 0.0f;
	}
	return Shape == EAIAttackTraceShape::Sphere && SampleCount >= 1 && SampleCount <= 32 &&
		FMath::IsFinite(TraceRadius) && TraceRadius > 0.0f &&
		(SampleCount == 1 || (!TipSocket.IsNone() && !TipOffset.ContainsNaN()));
}

bool FAIAttackTracePart::IsHitInSector(const FVector& Apex, const FQuat& Rotation, const FHitResult& Hit) const
{
	const UPrimitiveComponent* Component = Hit.GetComponent();
	const FVector Point = Component ? Component->Bounds.Origin : Hit.ImpactPoint;
	const float BodyRadius = Component ? FVector2D(Component->Bounds.BoxExtent).Size() : 0.0f;
	const float BodyHalfHeight = Component ? Component->Bounds.BoxExtent.Z : 0.0f;
	if (FMath::Abs(Point.Z - Apex.Z) > SectorHalfHeight + BodyHalfHeight) { return false; }
	const FVector2D Offset(Point - Apex);
	const float Distance = Offset.Size();
	if (Distance <= BodyRadius) { return true; }
	if (Distance > SectorRadius + BodyRadius) { return false; }
	const FVector2D Forward = FVector2D(Rotation.GetForwardVector()).GetSafeNormal();
	const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2D::DotProduct(Offset / Distance, Forward), -1.0f, 1.0f)));
	const float BodyAngle = FMath::RadiansToDegrees(FMath::Asin(FMath::Min(1.0f, BodyRadius / Distance)));
	return Angle <= SectorHalfAngle + BodyAngle;
}

void FAIAttackTracePart::DrawDebugSector(const UWorld* World, const FVector& Apex, const FQuat& Rotation, FColor Color,
	float LifeTime) const
{
#if ENABLE_DRAW_DEBUG
	constexpr int32 Segments = 16;
	const FVector Up = FVector::UpVector * SectorHalfHeight;
	const FVector Forward = Rotation.GetForwardVector();
	FVector Previous = Apex;
	for (int32 Index = 0; Index <= Segments; ++Index)
	{
		const float Yaw = FMath::Lerp(-SectorHalfAngle, SectorHalfAngle, float(Index) / Segments);
		const FVector Edge = Apex + FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw)).RotateVector(Forward) * SectorRadius;
		if (Index > 0)
		{
			DrawDebugLine(World, Previous + Up, Edge + Up, Color, false, LifeTime);
			DrawDebugLine(World, Previous - Up, Edge - Up, Color, false, LifeTime);
		}
		if (Index == 0 || Index == Segments)
		{
			DrawDebugLine(World, Apex + Up, Edge + Up, Color, false, LifeTime);
			DrawDebugLine(World, Apex - Up, Edge - Up, Color, false, LifeTime);
			DrawDebugLine(World, Edge + Up, Edge - Up, Color, false, LifeTime);
		}
		Previous = Edge;
	}
	DrawDebugLine(World, Apex + Up, Apex - Up, Color, false, LifeTime);
#endif
}

bool UAIAttackTraceData::IsTraceConfigurationValid() const
{
	if (Parts.IsEmpty()) { return false; }
	int32 QueryCount = 0;
	for (const FAIAttackTracePart& Part : Parts)
	{
		if (!Part.IsConfigurationValid()) { return false; }
		QueryCount += Part.GetQueryCount();
		if (QueryCount > 32) { return false; }
	}
	return true;
}

void UAIAttackTraceData::PostLoad()
{
	Super::PostLoad();
	if (ProfileVersion == 0 && Parts.IsEmpty())
	{
		FAIAttackTracePart& Part = Parts.AddDefaulted_GetRef();
		Part.BaseSocket = BaseSocket;
		Part.TipSocket = TipSocket;
		Part.SampleCount = SampleCount;
		Part.TraceRadius = TraceRadius;
	}
	ProfileVersion = 1;
}

void UAIAttackTraceData::PreSave(FObjectPreSaveContext SaveContext)
{
	// An intentionally empty new profile must remain invalid after reopening it.
	ProfileVersion = 1;
	Super::PreSave(SaveContext);
}

#if WITH_EDITOR
#include "Misc/DataValidation.h"

EDataValidationResult UAIAttackTraceData::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult SuperResult = Super::IsDataValid(Context);
	if (Parts.IsEmpty())
	{
		Context.AddError(NSLOCTEXT("AIAttackTrace", "Parts", "Specify at least one attack trace part."));
	}
	int32 QueryCount = 0;
	for (int32 Index = 0; Index < Parts.Num(); ++Index)
	{
		const FAIAttackTracePart& Part = Parts[Index];
		if (!Part.IsConfigurationValid())
		{
			Context.AddError(FText::Format(NSLOCTEXT("AIAttackTrace", "PartInvalid",
				"Trace part {0} has invalid sockets, dimensions, samples, or offsets."), FText::AsNumber(Index)));
			continue;
		}
		QueryCount += Part.GetQueryCount();
	}
	if (QueryCount > 32)
	{
		Context.AddError(NSLOCTEXT("AIAttackTrace", "Samples", "All parts together may use at most 32 sweep queries."));
	}
	return Context.GetNumErrors() > 0 || SuperResult == EDataValidationResult::Invalid
		? EDataValidationResult::Invalid : EDataValidationResult::Valid;
}
#endif
