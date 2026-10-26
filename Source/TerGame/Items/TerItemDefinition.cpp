// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/TerItemDefinition.h"

#include "Items/TerItemRowData.h"
#include "Items/TerItemFragment.h"
#include "Items/Fragment/TerItemFragment_Usable.h"
#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"
#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#if WITH_EDITORONLY_DATA
#include "Items/Fragment/TerItemFragment_BurstSlotUpgradeModule.h"
#include "Player/Combat/SwordWave/TerSwordWaveModuleData.h"
#endif
#include "System/TerAssetManager.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemDefinition)

#define LOCTEXT_NAMESPACE "TerItemDefinition"

#if WITH_EDITORONLY_DATA
void UTerItemDefinition::UpdateAssetBundleData()
{
	Super::UpdateAssetBundleData();
	if (const auto* Fragment = FindFragment<UTerItemFragment_BurstSlotUpgradeModule>())
	{
		if (const auto* Module = Cast<UTerSwordWaveModuleData>(Fragment->Module.Get()))
		{
			TArray<FSoftObjectPath> Paths;
			Module->GetPreloadAssets(Paths);
			AssetBundleData.AddBundleAssetsTruncated(FTerBundles::Equipped, Paths);
		}
	}
	if (const auto* Equipment = FindFragment<UTerItemFragment_EquipmentEffects>())
	{
		for (const auto& Ability : Equipment->PassiveAbilities)
		{
			// Editor bundle authoring only; gameplay never loads a class synchronously.
			if (UClass* Class = Ability.LoadSynchronous())
			{
				TArray<FSoftObjectPath> Paths;
				Class->GetDefaultObject<UTerGameplayAbility_EquipmentPassive>()->GetPreloadAssets(Paths);
				AssetBundleData.AddBundleAssetsTruncated(FTerBundles::Equipped, Paths);
			}
		}
	}
}
#endif

const FTerItemCommonRow* UTerItemDefinition::GetCommonData() const
{
	if (CommonDataRow.IsNull())
	{
		return nullptr;
	}

	return CommonDataRow.GetRow<FTerItemCommonRow>(TEXT("UTerItemDefinition::GetCommonData"));
}

int32 UTerItemDefinition::GetMaxStackCount() const
{
	const FTerItemCommonRow* CommonData = GetCommonData();
	return !HasRuntimeState() && CommonData ? FMath::Max(1, CommonData->MaxStackCount) : 1;
}

int32 UTerItemDefinition::GetPrice() const
{
	const FTerItemCommonRow* CommonData = GetCommonData();
	return CommonData ? FMath::Max(0, CommonData->Price) : 0;
}

bool UTerItemDefinition::IsSellable() const
{
	const FTerItemCommonRow* Row = GetCommonData();
	return Row && Row->bSellable;
}

bool UTerItemDefinition::IsRemovalBlocked() const
{
	const FTerItemCommonRow* Row = GetCommonData();
	return Row && Row->bRemovalBlocked;
}

bool UTerItemDefinition::HasRuntimeState() const
{
	for (const UTerItemFragment* Fragment : Fragments)
	{
		TArray<TInstancedStruct<FTerItemRuntimeState>> InitialStates;
		if (Fragment)
		{
			Fragment->GetInitialRuntimeState(InitialStates);
		}
		if (!InitialStates.IsEmpty())
		{
			return true;
		}
	}
	return false;
}

bool UTerItemDefinition::ValidateRuntimeStateDeclarations(FString& OutError) const
{
	TSet<const UScriptStruct*> DeclaredTypes;
	for (const UTerItemFragment* Fragment : Fragments)
	{
		if (!Fragment)
		{
			continue;
		}
		TArray<TInstancedStruct<FTerItemRuntimeState>> InitialStates;
		Fragment->GetInitialRuntimeState(InitialStates);
		for (const auto& State : InitialStates)
		{
			const UScriptStruct* Type = State.GetScriptStruct();
			if (!Type || Type == FTerItemRuntimeState::StaticStruct() ||
				!Type->IsChildOf(FTerItemRuntimeState::StaticStruct()) || DeclaredTypes.Contains(Type))
			{
				OutError = FString::Printf(TEXT("Item '%s' declares an invalid or duplicate RuntimeState type '%s'."),
					*GetName(), *GetNameSafe(Type));
				return false;
			}
			DeclaredTypes.Add(Type);
		}
	}
	return true;
}

const UTerItemFragment* UTerItemDefinition::FindFragmentByClass(TSubclassOf<UTerItemFragment> FragmentClass) const
{
	if (!FragmentClass)
	{
		return nullptr;
	}

	for (const TObjectPtr<UTerItemFragment>& Fragment : Fragments)
	{
		if (Fragment && Fragment->IsA(FragmentClass))
		{
			return Fragment;
		}
	}

	return nullptr;
}

#if WITH_EDITOR
EDataValidationResult UTerItemDefinition::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	FString StateError;
	if (!ValidateRuntimeStateDeclarations(StateError))
	{
		Context.AddError(FText::FromString(StateError));
		Result = EDataValidationResult::Invalid;
	}

	if (!ItemCategory.IsValid())
	{
		Context.AddError(LOCTEXT("MissingItemCategory", "ItemCategory must be valid."));
		Result = EDataValidationResult::Invalid;
	}

	if (!CommonDataRow.DataTable)
	{
		Context.AddError(LOCTEXT("MissingCommonTable", "CommonDataRow must reference the item common DataTable."));
		Result = EDataValidationResult::Invalid;
	}
	else if (CommonDataRow.DataTable->GetRowStruct() != FTerItemCommonRow::StaticStruct())
	{
		Context.AddError(FText::Format(
			LOCTEXT("WrongCommonTableRowStruct", "CommonDataRow table {0} must use FTerItemCommonRow."),
			FText::FromString(GetNameSafe(CommonDataRow.DataTable))));
		Result = EDataValidationResult::Invalid;
	}
	else if (CommonDataRow.RowName.IsNone())
	{
		Context.AddError(LOCTEXT("MissingRowName", "CommonDataRow must select a RowName."));
		Result = EDataValidationResult::Invalid;
	}
	else if (const FTerItemCommonRow* CommonData = CommonDataRow.DataTable->FindRow<FTerItemCommonRow>(CommonDataRow.RowName, TEXT("UTerItemDefinition::IsDataValid"), false))
	{
		if (CommonData->MaxStackCount < 1)
		{
			Context.AddError(LOCTEXT("InvalidMaxStackCount", "CommonDataRow MaxStackCount must be at least 1."));
			Result = EDataValidationResult::Invalid;
		}
		if (HasRuntimeState() && CommonData->MaxStackCount != 1)
		{
			Context.AddError(LOCTEXT("StateRequiresSingleStack", "Items declaring RuntimeState must have MaxStackCount 1."));
			Result = EDataValidationResult::Invalid;
		}

		if (CommonData->Price < 0)
		{
			Context.AddError(LOCTEXT("InvalidPrice", "CommonDataRow Price cannot be negative."));
			Result = EDataValidationResult::Invalid;
		}
	}
	else
	{
		Context.AddError(FText::Format(
			LOCTEXT("MissingCommonRow", "RowName {0} has no row in {1}."),
			FText::FromName(CommonDataRow.RowName),
			FText::FromString(GetNameSafe(CommonDataRow.DataTable))));
		Result = EDataValidationResult::Invalid;
	}

	TSet<const UClass*> FragmentClasses;
	FGameplayTagContainer DeclaredActions;
	int32 UsableFragmentCount = 0;
	for (int32 Index = 0; Index < Fragments.Num(); ++Index)
	{
		const UTerItemFragment* Fragment = Fragments[Index];
		if (!Fragment)
		{
			Context.AddError(FText::Format(LOCTEXT("NullFragment", "Null Fragment at index {0}."), FText::AsNumber(Index)));
			Result = EDataValidationResult::Invalid;
			continue;
		}

		FGameplayTagContainer FragmentActions;
		Fragment->GetProvidedActions(FragmentActions);
		for (FGameplayTag Action : FragmentActions)
		{
			if (DeclaredActions.HasTagExact(Action))
			{
				Context.AddError(FText::FromString(FString::Printf(TEXT("Multiple Fragments declare action '%s'."), *Action.ToString())));
				Result = EDataValidationResult::Invalid;
			}
			DeclaredActions.AddTag(Action);
		}
		bool bAlreadyInSet = false;
		if (Fragment->IsA<UTerItemFragment_Usable>() && ++UsableFragmentCount > 1)
		{
			Context.AddError(LOCTEXT("MultipleUsableFragments", "An item may have only one usable Fragment."));
			Result = EDataValidationResult::Invalid;
		}
		FragmentClasses.Add(Fragment->GetClass(), &bAlreadyInSet);
		if (bAlreadyInSet)
		{
			Context.AddError(FText::Format(
				LOCTEXT("DuplicateFragment", "Fragment class {0} is used more than once."),
				FText::FromString(Fragment->GetClass()->GetName())));
			Result = EDataValidationResult::Invalid;
		}

		Result = CombineDataValidationResults(Result, Fragment->ValidateFragment(*this, Context));
	}

	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
