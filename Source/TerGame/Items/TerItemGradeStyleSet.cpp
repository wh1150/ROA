#include "Items/TerItemGradeStyleSet.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#include "UObject/Class.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemGradeStyleSet)

#if WITH_EDITOR
EDataValidationResult UTerItemGradeStyleSet::IsDataValid(FDataValidationContext& Context) const
{
	bool bHasErrors = Super::IsDataValid(Context) == EDataValidationResult::Invalid;
	for (uint8 GradeValue = static_cast<uint8>(ETerItemGrade::Common);
		GradeValue <= static_cast<uint8>(ETerItemGrade::Set);
		++GradeValue)
	{
		const ETerItemGrade Grade = static_cast<ETerItemGrade>(GradeValue);
		if (!Styles.Contains(Grade))
		{
			const FString GradeName = StaticEnum<ETerItemGrade>()->GetNameStringByValue(GradeValue);
			Context.AddError(FText::Format(
				NSLOCTEXT("TerItemGrade", "MissingGradeStyle", "The item grade style for {0} is missing."),
				FText::FromString(GradeName)));
			bHasErrors = true;
		}
	}

	return bHasErrors ? EDataValidationResult::Invalid : EDataValidationResult::Valid;
}
#endif
