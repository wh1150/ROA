#include "AI/Combat/AIAttackTraceData.h"
#include "UObject/ObjectSaveContext.h"

bool FAIAttackTracePart::IsConfigurationValid() const
{
	if (BaseSocket.IsNone() || BaseOffset.ContainsNaN()) { return false; }
	if (Shape == EAIAttackTraceShape::Box)
	{
		return !BoxHalfExtent.ContainsNaN() && BoxHalfExtent.GetMin() > 0.0f && !BoxRotation.ContainsNaN();
	}
	return Shape == EAIAttackTraceShape::Sphere && SampleCount >= 1 && SampleCount <= 32 &&
		FMath::IsFinite(TraceRadius) && TraceRadius > 0.0f &&
		(SampleCount == 1 || (!TipSocket.IsNone() && !TipOffset.ContainsNaN()));
}

bool UAIAttackTraceData::IsTraceConfigurationValid() const
{
	if (Parts.IsEmpty() || TraceChannel >= ECC_OverlapAll_Deprecated) { return false; }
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
	if (TraceChannel >= ECC_OverlapAll_Deprecated)
	{
		Context.AddError(NSLOCTEXT("AIAttackTrace", "Channel", "Select a valid collision channel."));
	}
	return Context.GetNumErrors() > 0 || SuperResult == EDataValidationResult::Invalid
		? EDataValidationResult::Invalid : EDataValidationResult::Valid;
}
#endif
