#include "Items/TerItemGradeStyleLibrary.h"

#include "Items/TerItemGradeSettings.h"
#include "Items/TerItemGradeStyleSet.h"
#include "UObject/Class.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemGradeStyleLibrary)

DEFINE_LOG_CATEGORY_STATIC(LogTerItemGrade, Log, All);

namespace TerItemGradeStyleLibraryPrivate
{
	const FTerItemGradeStyle* FindStyle(ETerItemGrade Grade)
	{
		const TSoftObjectPtr<UTerItemGradeStyleSet>& StyleSetReference = GetDefault<UTerItemGradeSettings>()->StyleSet;
		if (StyleSetReference.IsNull())
		{
			static bool bLoggedUnconfigured = false;
			if (!bLoggedUnconfigured)
			{
				bLoggedUnconfigured = true;
				UE_LOG(LogTerItemGrade, Warning, TEXT("Item grade style set is not configured in Project Settings."));
			}

			return nullptr;
		}

		const UTerItemGradeStyleSet* StyleSet = StyleSetReference.Get();
		if (!StyleSet)
		{
			static bool bLoggedUnloaded = false;
			if (!bLoggedUnloaded)
			{
				bLoggedUnloaded = true;
				UE_LOG(LogTerItemGrade, Warning, TEXT("Item grade style set is not loaded: %s."), *StyleSetReference.ToString());
			}

			return nullptr;
		}

		const FTerItemGradeStyle* Style = StyleSet->Styles.Find(Grade);
		if (!Style)
		{
			static TSet<ETerItemGrade> LoggedMissingGrades;
			if (!LoggedMissingGrades.Contains(Grade))
			{
				LoggedMissingGrades.Add(Grade);
				UE_LOG(LogTerItemGrade, Warning, TEXT("Item grade style set %s is missing grade %s."),
					*GetNameSafe(StyleSet), *UEnum::GetValueAsString(Grade));
			}
		}

		return Style;
	}
}

FText UTerItemGradeStyleLibrary::GetGradeName(const UObject*, ETerItemGrade Grade)
{
	const FTerItemGradeStyle* Style = TerItemGradeStyleLibraryPrivate::FindStyle(Grade);
	return Style ? Style->DisplayName : FText::GetEmpty();
}

FLinearColor UTerItemGradeStyleLibrary::GetGradeColor(const UObject*, ETerItemGrade Grade)
{
	const FTerItemGradeStyle* Style = TerItemGradeStyleLibraryPrivate::FindStyle(Grade);
	return Style ? Style->Color : FLinearColor::White;
}
