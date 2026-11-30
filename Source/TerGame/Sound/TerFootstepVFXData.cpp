#include "Sound/TerFootstepVFXData.h"

#include "NiagaraSystem.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerFootstepVFXData)

namespace TerFootstepVFXDataPrivate
{
	/** True when the rule decides the result (including an explicit None). */
	bool TryResolve(const FTerFootstepVFXRule& Rule, EPhysicalSurface Surface, UNiagaraSystem*& OutEffect)
	{
		const TObjectPtr<UNiagaraSystem>* Found = Rule.Surfaces.Find(Surface);
		if (!Found) Found = Rule.Surfaces.Find(SurfaceType_Default);
		if (!Found) return false;
		OutEffect = Found->Get();
		return true;
	}
}

UNiagaraSystem* UTerFootstepVFXData::FindEffect(FGameplayTag FoleyEvent, EPhysicalSurface Surface) const
{
	UNiagaraSystem* Effect = nullptr;
	for (const FTerFootstepVFXRule& Rule : Rules)
	{
		if (Rule.Events.HasTagExact(FoleyEvent))
		{
			if (TerFootstepVFXDataPrivate::TryResolve(Rule, Surface, Effect)) return Effect;
			break;
		}
	}
	TerFootstepVFXDataPrivate::TryResolve(Default, Surface, Effect);
	return Effect;
}

#if WITH_EDITOR
EDataValidationResult UTerFootstepVFXData::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	TSet<FGameplayTag> SeenEvents;
	for (int32 Index = 0; Index < Rules.Num(); ++Index)
	{
		if (Rules[Index].Events.IsEmpty())
		{
			Context.AddError(FText::Format(NSLOCTEXT("TerFootstepVFX", "EmptyRule",
				"Footstep VFX rule {0} has no Foley events."), FText::AsNumber(Index)));
			Result = EDataValidationResult::Invalid;
		}
		for (const FGameplayTag& Event : Rules[Index].Events)
		{
			bool bAlreadySeen = false;
			SeenEvents.Add(Event, &bAlreadySeen);
			if (bAlreadySeen)
			{
				Context.AddWarning(FText::Format(NSLOCTEXT("TerFootstepVFX", "DuplicateEvent",
					"Foley event '{0}' appears in more than one rule; rule {1} is ignored for it."),
					FText::FromName(Event.GetTagName()), FText::AsNumber(Index)));
			}
		}
	}
	return Result;
}
#endif
