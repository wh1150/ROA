#include "Skill/TerSkillSet.h"

#include "Skill/TerSkillDefinition.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerSkillSet)

const UTerSkillDefinition* UTerSkillSet::FindDefinition(const FGameplayTag SkillTag) const
{
	const UTerSkillDefinition* Result = nullptr;
	for (const UTerSkillDefinition* Definition : Skills)
	{
		if (!Definition || Definition->SkillTag != SkillTag) continue;
		if (Result) return nullptr;
		Result = Definition;
	}
	return Result;
}

#if WITH_EDITOR
EDataValidationResult UTerSkillSet::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	TSet<FGameplayTag> SeenTags;
	for (int32 Index = 0; Index < Skills.Num(); ++Index)
	{
		const UTerSkillDefinition* Definition = Skills[Index];
		if (!Definition)
		{
			Context.AddError(FText::FromString(FString::Printf(TEXT("%s: Skills[%d] is empty."), *GetPathName(), Index)));
			Result = EDataValidationResult::Invalid;
			continue;
		}
		bool bAlreadySeen = false;
		SeenTags.Add(Definition->SkillTag, &bAlreadySeen);
		if (bAlreadySeen)
		{
			Context.AddError(FText::FromString(FString::Printf(TEXT("%s: skill tag '%s' is registered more than once."),
				*GetPathName(), *Definition->SkillTag.ToString())));
			Result = EDataValidationResult::Invalid;
		}
	}
	for (const FGameplayTag& DefaultTag : DefaultSkills)
	{
		if (!SeenTags.Contains(DefaultTag))
		{
			Context.AddError(FText::FromString(FString::Printf(TEXT("%s: default skill '%s' has no definition in Skills."),
				*GetPathName(), *DefaultTag.ToString())));
			Result = EDataValidationResult::Invalid;
		}
	}
	return Result == EDataValidationResult::Invalid ? Result : EDataValidationResult::Valid;
}
#endif
