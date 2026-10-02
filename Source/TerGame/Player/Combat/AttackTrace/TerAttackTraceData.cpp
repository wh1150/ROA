#include "TerAttackTraceData.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"

EDataValidationResult UTerAttackTraceData::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult SuperResult = Super::IsDataValid(Context);
	if (BaseSocket.IsNone() || TipSocket.IsNone() || BaseSocket == TipSocket)
	{
		Context.AddError(NSLOCTEXT("TerAttackTrace", "Sockets", "Specify two different Base and Tip sockets."));
	}
	if (SampleCount < 2 || !FMath::IsFinite(TraceRadius) || TraceRadius <= 0.0f)
	{
		Context.AddError(NSLOCTEXT("TerAttackTrace", "Sampling", "SampleCount must be at least 2 and TraceRadius must be positive and finite."));
	}
	return Context.GetNumErrors() > 0 ? EDataValidationResult::Invalid :
		(SuperResult == EDataValidationResult::Invalid ? SuperResult : EDataValidationResult::Valid);
}
#endif
